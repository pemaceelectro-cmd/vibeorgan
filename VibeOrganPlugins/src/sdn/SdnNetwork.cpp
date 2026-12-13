#include "SdnNetwork.h"
#include "SdnCoupling.h"
#include "SdnProfile.h"
#include "../ScopedDenormals.h"
#include "SdnDecayAnalysis.h"
#include "SdnScattering.h"
#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace organ::sdn {

namespace {
constexpr double pi = 3.14159265358979323846;
constexpr double ln10 = 2.302585092994046;
// Upper bound of every recursive line magnitude over the complete frequency range.
constexpr double maximumPassiveGain = .99999;
// Fractions closer than this to an integer are rounded: no interpolation needed.
constexpr double fractionThreshold = .01;
constexpr double maximumPropagationSeconds = 2;
// Reference output diffuser delays in milliseconds (scaled per preset).
constexpr double leftDiffuserMs[SdnOutputDiffusion::maximumStages] = {5.3, 7.9, 11.7,
                                                                      17.1, 3.7, 13.9};
constexpr double rightDiffuserMs[SdnOutputDiffusion::maximumStages] = {6.1, 8.7, 10.9,
                                                                       15.7, 4.3, 12.7};

// Deterministic per-connection variation in [0, 1): golden-ratio sequences.
double variation(int edge, double step) noexcept {
    const double value = (edge + 1) * step;
    return value - std::floor(value);
}

std::size_t powerOfTwoAtLeast(std::size_t value) noexcept {
    std::size_t size = 1;
    while (size < value)
        size <<= 1;
    return size;
}

// |(1 - f) + f e^{-jw}|: magnitude of linear interpolation (<= 1).
double interpolationMagnitude(double fraction, double omega) noexcept {
    return std::sqrt(std::max(0., 1 - 2 * fraction * (1 - fraction) * (1 - std::cos(omega))));
}

// Incoherent energy model of the network, used to fit and predict the decay.
// The energy of line i, after one traversal of T_i samples with energy gain
// e_i, is scattered at its target node to the outgoing lines with the squared
// entries of S = 2 v v^T / |v|^2 - I, which sum to one. A late field decaying
// as exp(-sigma n) is stationary for the matrix
//   A_ji(sigma) = |S_ji|^2 e_i exp(sigma T_i)
// when its Perron root equals one. Unlike a mean of the line gains, this
// accounts for energy gathering on the least absorbing paths.
// `weight` gives v per flat port (1 when empty). `include` restricts the model
// to a set of lines (all when empty): a volume on its own, openings closed, has
// weight 0 on its crossing ports and only its inside lines.
class EnergyModel {
public:
    EnergyModel(const SdnTopology &topology, std::vector<double> traversal,
                const std::vector<double> &weight = {}, const std::vector<char> &include = {})
        : traversal_(std::move(traversal)), vector_(traversal_.size(), 0.),
          next_(traversal_.size()) {
        const int lines = int(traversal_.size());
        const auto included = [&](int line) { return include.empty() || include[line] != 0; };
        const auto v = [&](int node, int port) {
            return weight.empty() ? 1. : weight[topology.portBase(node) + port];
        };
        first_.assign(lines + 1, 0);
        for (int line = 0; line < lines; ++line) {
            if (included(line)) {
                lines_.push_back(line);
                vector_[line] = 1;
                const int node = topology.lineTarget(line), degree = topology.degree(node);
                double norm = 0, in = 0;
                for (int port = 0; port < degree; ++port) {
                    norm += v(node, port) * v(node, port);
                    if (topology.incomingLine(node, port) == line)
                        in = v(node, port);
                }
                for (int port = 0; port < degree; ++port) {
                    const int out = topology.outgoingLine(node, port);
                    if (!included(out))
                        continue;
                    const double entry = 2 * in * v(node, port) / norm -
                                         (out == SdnTopology::reverseLine(line) ? 1 : 0);
                    to_.push_back(out);
                    weight_.push_back(entry * entry);
                }
            }
            first_[line + 1] = int(to_.size());
        }
    }
    // Perron root of A for per-line factors e_i exp(sigma T_i), by power
    // iteration on A + I (aperiodic), warm-started from the last vector.
    double perronRoot(const std::vector<double> &energyGain, double sigma) {
        const int lines = int(traversal_.size());
        std::vector<double> factor(lines);
        for (int i : lines_)
            factor[i] = energyGain[i] * std::exp(sigma * traversal_[i]);
        double root = 1;
        for (int iteration = 0; iteration < 2000; ++iteration) {
            std::copy(vector_.begin(), vector_.end(), next_.begin());
            double before = 0, after = 0;
            for (int i : lines_) {
                before += vector_[i];
                const double flow = factor[i] * vector_[i];
                for (int k = first_[i]; k < first_[i + 1]; ++k)
                    next_[to_[k]] += weight_[k] * flow;
            }
            for (int i : lines_)
                after += next_[i];
            const double estimate = after / before - 1;
            for (int i : lines_)
                vector_[i] = next_[i] / after;
            if (iteration > 20 && std::abs(estimate - root) < 1e-12 * std::max(1., root)) {
                root = estimate;
                break;
            }
            root = estimate;
        }
        return root;
    }
    // Energy decay rate per sample (0 if the network does not decay).
    double decayRate(const std::vector<double> &energyGain) {
        if (perronRoot(energyGain, 0) >= 1 - 1e-12)
            return 0;
        double low = 0, high = 1e-5;
        while (perronRoot(energyGain, high) < 1 && high < 1)
            high *= 2;
        for (int iteration = 0; iteration < 60; ++iteration) {
            const double middle = .5 * (low + high);
            (perronRoot(energyGain, middle) < 1 ? low : high) = middle;
        }
        return .5 * (low + high);
    }

private:
    std::vector<double> traversal_, vector_, next_;
    std::vector<int> first_, to_, lines_;
    std::vector<double> weight_;
};

// Port weights of one volume on its own: 1 on the ports between two nodes of
// the group, 0 elsewhere (its openings closed).
void closedWeights(const SdnTopology &topology, const SdnCoupling &coupling, int group,
                   std::vector<double> &weights) {
    weights.assign(topology.portTotal(), 0.);
    for (int node = 0; node < topology.nodeCount(); ++node)
        if (coupling.nodeGroup[node] == group)
            for (int port = 0; port < topology.degree(node); ++port)
                if (coupling.nodeGroup[topology.neighbour(node, port)] == group)
                    weights[topology.portBase(node) + port] = 1;
}

bool validBands(const SdnBandArray &values, double low, double high) noexcept {
    for (double v : values)
        if (!(v >= low && v <= high))
            return false;
    return true;
}
} // namespace

void SdnNetwork::loadLineFilter(int line, const SdnBandFilterDesign &design) noexcept {
    lines_[line].filterGain = design.gain;
    for (int s = 0; s < sdnShelfCount; ++s) {
        auto &bank = sections_[s];
        const SdnBiquadCoefficients identity{};
        const auto &c = s < design.sectionCount ? design.sections[s] : identity;
        bank.b0[line] = c.b0;
        bank.b1[line] = c.b1;
        bank.b2[line] = c.b2;
        bank.a1[line] = c.a1;
        bank.a2[line] = c.a2;
        bank.z1[line] = bank.z2[line] = 0;
    }
}

double SdnNetwork::lineTraversal(int line) const noexcept {
    const auto &l = lines_[line];
    return double(l.delay) + l.fraction + double(l.allpassDelay);
}

double SdnNetwork::lineMagnitude(int line, double frequency) const noexcept {
    return bandFilterMagnitude(lineDesigns_[line], 2 * pi * frequency / sampleRate_);
}

double SdnNetwork::lineLoopMagnitude(int line, double frequency) const noexcept {
    const double omega = 2 * pi * frequency / sampleRate_;
    return bandFilterMagnitude(lineDesigns_[line], omega) *
           interpolationMagnitude(lines_[line].fraction, omega);
}

SdnBandArray SdnNetwork::predictedRt60() const {
    std::vector<double> traversal(lines_.size()), energyGain(lines_.size());
    for (int line = 0; line < int(lines_.size()); ++line)
        traversal[line] = lineTraversal(line);
    EnergyModel model(topology_, traversal, coupling_.portWeight);
    SdnBandArray rt60{};
    for (int band = 0; band < sdnBandCount; ++band) {
        for (int line = 0; line < int(lines_.size()); ++line) {
            const double g = lineLoopMagnitude(line, sdnBandCentres[band]);
            energyGain[line] = g * g;
        }
        const double rate = model.decayRate(energyGain);
        rt60[band] = rate > 0 ? 6 * ln10 / (rate * sampleRate_) : 1e9;
    }
    return rt60;
}

SdnBandArray SdnNetwork::predictedGroupRt60(int group) const {
    if (!volumeFit_)
        return predictedRt60();
    std::vector<double> traversal(lines_.size()), energyGain(lines_.size());
    for (int line = 0; line < int(lines_.size()); ++line)
        traversal[line] = lineTraversal(line);
    std::vector<double> closed;
    closedWeights(topology_, coupling_, group, closed);
    EnergyModel model(topology_, traversal, closed, groupLines_[group]);
    SdnBandArray rt60{};
    for (int band = 0; band < sdnBandCount; ++band) {
        for (int line = 0; line < int(lines_.size()); ++line) {
            const double g = lineLoopMagnitude(line, sdnBandCentres[band]);
            energyGain[line] = g * g;
        }
        const double rate = model.decayRate(energyGain);
        rt60[band] = rate > 0 ? 6 * ln10 / (rate * sampleRate_) : 1e9;
    }
    return rt60;
}

bool SdnNetwork::prepare(const SdnTopology &topology, const SdnGeometry &geometry,
                         const SdnSettings &settings, std::string &error) {
    prepared_ = false;
    const double sampleRate = settings.sampleRate;
    if (!(sampleRate >= 22050 && sampleRate <= 384000)) {
        error = "SDN sample rate is outside 22050..384000 Hz";
        return false;
    }
    if (!validateAtmosphere(settings.atmosphere, error))
        return false;
    if (settings.decayFit.enabled && !validBands(settings.decayFit.rt60, .05, 30)) {
        error = "SDN RT60 target is outside 0.05..30 s";
        return false;
    }
    if (settings.decayFit.refinementIterations < 0 || settings.decayFit.refinementIterations > 8) {
        error = "SDN decay refinement iterations are outside 0..8";
        return false;
    }
    const auto &diffusion = settings.diffusion;
    if (diffusion.enabled &&
        (!(std::abs(diffusion.allpassGain) < .95) ||
         !(diffusion.allpassFraction > 0 && diffusion.allpassFraction <= .5) ||
         diffusion.minimumAllpassDelay < 1)) {
        error = "SDN all-pass settings are invalid (|gain| < 0.95, fraction in (0, 0.5])";
        return false;
    }
    const auto &output = settings.outputDiffusion;
    if (output.enabled &&
        (output.stages < 0 || output.stages > SdnOutputDiffusion::maximumStages ||
         !(std::abs(output.gain) < .95) || !(output.delayScale > 0 && output.delayScale <= 4))) {
        error = "SDN output diffusion is invalid (0..6 stages, |gain| < 0.95, scale in (0, 4])";
        return false;
    }
    if (!(settings.firstOrderGain >= 0 && settings.firstOrderGain <= 4)) {
        error = "SDN first-order gain is outside 0..4";
        return false;
    }
    if (!validBands(settings.outputBandGains, 0, 4)) {
        error = "SDN output band gains are outside 0..4";
        return false;
    }
    if (!validateGeometry(geometry, topology, error))
        return false;
    const auto &ratios = settings.decayFit.volumeRatio;
    const bool volumeFit = settings.decayFit.enabled && !settings.lossless && !ratios.empty();
    if (!ratios.empty()) {
        if (ratios.size() != geometry.volumes.size()) {
            error = "SDN volume decay ratios need one entry per volume";
            return false;
        }
        for (const auto &ratio : ratios)
            if (!validBands(ratio, .05, 20)) {
                error = "SDN volume decay ratio is outside 0.05..20";
                return false;
            }
    }
    auto coupling = computeSdnCoupling(geometry, topology, settings.apertureWeights);
    // Per-volume fit: every group needs connections of its own.
    std::vector<std::vector<char>> groupLines;
    if (volumeFit)
        for (int group = 0; group < coupling.groupCount(); ++group) {
            std::vector<char> inside(topology.lineCount(), 0);
            bool any = false;
            for (int line = 0; line < topology.lineCount(); ++line)
                if (coupling.nodeGroup[topology.lineSource(line)] == group &&
                    coupling.nodeGroup[topology.lineTarget(line)] == group)
                    any = inside[line] = 1;
            if (!any) {
                error = "SDN volume '" + geometry.volumes[coupling.groupVolume[group]].name +
                        "' has no connection of its own";
                return false;
            }
            groupLines.push_back(std::move(inside));
        }

    sampleRate_ = sampleRate;
    const auto plan = planPropagation(geometry, topology, sampleRate);
    const double maxDelay = maximumPropagationSeconds * sampleRate;
    const auto validDelays = [maxDelay](const auto &delays) {
        return std::all_of(delays.begin(), delays.end(),
                           [maxDelay](double delay) { return delay >= 0 && delay <= maxDelay; });
    };
    if (!validDelays(plan.lineLengthSamples) ||
        !std::all_of(plan.injectionDelaySamples.begin(), plan.injectionDelaySamples.end(),
                     validDelays) ||
        !validDelays(plan.outputDelaySamples[0]) || !validDelays(plan.outputDelaySamples[1])) {
        error = "SDN propagation delay is nonfinite or exceeds two seconds";
        return false;
    }
    const double samplesPerMetre = sampleRate / geometry.speedOfSound;
    topology_ = topology;
    sourceCount_ = int(geometry.sources.size());
    excludeFirstOrder_ = settings.excludeFirstOrder;
    firstOrderGain_ = settings.excludeFirstOrder ? 0. : settings.firstOrderGain;
    const int nodeCount = topology.nodeCount(), lineCount = topology.lineCount();
    coupling_ = std::move(coupling);
    volumeFit_ = volumeFit;
    groupLines_ = std::move(groupLines);
    const int groups = volumeFit ? coupling_.groupCount() : 1;
    lineGroup_.assign(lineCount, 0);
    if (volumeFit)
        for (int line = 0; line < lineCount; ++line)
            lineGroup_[line] = coupling_.nodeGroup[topology.lineTarget(line)];
    // The refinement measures the listener: its volume's group is the reference.
    referenceGroup_ = 0;
    if (volumeFit) {
        const Vec3 &ear = geometry.listenerLeft;
        for (int group = 0; group < groups; ++group)
            if (geometry.volumes[coupling_.groupVolume[group]].contains(ear, 1e-6)) {
                referenceGroup_ = group;
                break;
            }
    }
    // Requested targets per group: decayFit.rt60 in the listener's volume, the
    // other volumes in proportion to their ratios.
    groupTargets_.assign(groups, settings.decayFit.rt60);
    if (volumeFit) {
        const auto &listener = ratios[coupling_.groupVolume[referenceGroup_]];
        for (int group = 0; group < groups; ++group)
            for (int band = 0; band < sdnBandCount; ++band)
                groupTargets_[group][band] =
                    std::clamp(settings.decayFit.rt60[band] *
                                   ratios[coupling_.groupVolume[group]][band] / listener[band],
                               .05, 30.);
    }

    // 1. Delays. Both directions of a connection share delay and all-pass.
    lines_.assign(lineCount, Line{});
    std::size_t delayTotal = 0, allpassTotal = 0;
    for (int index = 0; index < lineCount; ++index) {
        auto &line = lines_[index];
        const int edge = SdnTopology::lineEdge(index);
        const double length = plan.lineLengthSamples[index];
        const auto whole = std::max<std::size_t>(2, std::size_t(std::lround(length)));
        line.physicalLength = length;
        if (diffusion.enabled) {
            const double target =
                diffusion.allpassFraction * length * (.75 + .5 * variation(edge, .7548776662));
            const auto limit = std::max<std::size_t>(diffusion.minimumAllpassDelay, whole / 3);
            line.allpassDelay =
                std::clamp<std::size_t>(std::size_t(std::lround(target)),
                                        std::size_t(diffusion.minimumAllpassDelay), limit);
            line.allpassDelay = std::min(line.allpassDelay, whole - 1);
            const double varied = diffusion.allpassGain * (.92 + .16 * variation(edge, .6180339887));
            line.allpassGain = std::clamp(varied, -.95, .95);
        }
        const double remaining = std::max(1., length - double(line.allpassDelay));
        if (settings.fractionalLineDelays) {
            line.delay = std::size_t(std::floor(remaining));
            line.fraction = remaining - double(line.delay);
            if (line.fraction < fractionThreshold)
                line.fraction = 0;
            else if (line.fraction > 1 - fractionThreshold) {
                line.fraction = 0;
                ++line.delay;
            }
        } else
            line.delay = std::size_t(std::lround(remaining));
        line.delay = std::max<std::size_t>(1, line.delay);
        // Room for the delay, the interpolation neighbour and the write slot.
        line.delayMask = powerOfTwoAtLeast(line.delay + 2) - 1;
        line.delayOffset = delayTotal;
        delayTotal += line.delayMask + 1;
        if (line.allpassDelay) {
            line.allpassMask = powerOfTwoAtLeast(line.allpassDelay + 1) - 1;
            line.allpassOffset = allpassTotal;
            allpassTotal += line.allpassMask + 1;
        }
    }

    // 2. Band targets: surface of the target node x air over the line length.
    lineTargets_.assign(lineCount, uniformBands(1));
    lineDesigns_.assign(lineCount, SdnBandFilterDesign{});
    linePeaks_.assign(lineCount, 1.);
    groupScale_.assign(groups, uniformBands(1));
    groupLimited_.assign(groups, std::array<char, sdnBandCount>{});
    std::vector<SdnBandArray> air(lineCount), interpolation(lineCount), surfaceLog(lineCount);
    for (int index = 0; index < lineCount; ++index) {
        air[index] = airAmplitudeGains(lines_[index].physicalLength / samplesPerMetre,
                                       settings.atmosphere);
        const auto &alpha = geometry.nodes[topology.lineTarget(index)].absorption;
        for (int band = 0; band < sdnBandCount; ++band) {
            interpolation[index][band] = interpolationMagnitude(
                lines_[index].fraction, 2 * pi * sdnBandCentres[band] / sampleRate);
            // ln of the reflection amplitude sqrt(1 - alpha). A floor keeps the
            // fit defined for perfectly reflecting surfaces.
            surfaceLog[index][band] = .5 * std::log(1 - std::max(alpha[band], 1e-4));
        }
    }
    // Energy model of each fit group: the whole coupled network, or each
    // volume on its own with its openings closed.
    const auto groupModel = [&](int group, const std::vector<double> &traversal) {
        if (!volumeFit)
            return EnergyModel(topology, traversal, coupling_.portWeight);
        std::vector<double> closed;
        closedWeights(topology, coupling_, group, closed);
        return EnergyModel(topology, traversal, closed, groupLines_[group]);
    };
    // Fit the absorption to `fitRt60` (per group) and design every line filter.
    auto designLines = [&](const std::vector<SdnBandArray> &fitRt60) {
        for (auto &limited : groupLimited_)
            limited.fill(0);
        if (settings.decayFit.enabled && !settings.lossless) {
            // Solve the exponent k of (1 - alpha) per band so that the energy
            // model decays at the target rate: Perron root of A(sigma_target) = 1.
            // The root falls as k rises; air and interpolation are fixed losses.
            std::vector<double> traversal(lineCount), energyGain(lineCount);
            for (int index = 0; index < lineCount; ++index)
                traversal[index] = lineTraversal(index);
            for (int group = 0; group < groups; ++group) {
                auto model = groupModel(group, traversal);
                for (int band = 0; band < sdnBandCount; ++band) {
                    const double sigma = 6 * ln10 / (sampleRate * fitRt60[group][band]);
                    auto rootFor = [&](double scale) {
                        for (int index = 0; index < lineCount; ++index)
                            energyGain[index] = std::exp(
                                2 * (scale * surfaceLog[index][band] +
                                     std::log(air[index][band]) +
                                     std::log(interpolation[index][band])));
                        return model.perronRoot(energyGain, sigma);
                    };
                    double scale = 0;
                    if (rootFor(0) < 1) {
                        // Air and interpolation alone decay faster than requested:
                        // the surfaces become perfect reflectors; no gain is ever added.
                        groupLimited_[group][band] = 1;
                    } else {
                        double low = 0, high = 1;
                        while (rootFor(high) > 1 && high < 1e6)
                            high *= 2;
                        for (int iteration = 0; iteration < 60; ++iteration) {
                            const double middle = .5 * (low + high);
                            (rootFor(middle) > 1 ? low : high) = middle;
                        }
                        scale = .5 * (low + high);
                    }
                    groupScale_[group][band] = scale;
                }
            }
        }
        for (int index = 0; index < lineCount; ++index) {
            auto &target = lineTargets_[index];
            if (settings.lossless)
                continue;
            const auto &scale = groupScale_[lineGroup_[index]];
            for (int band = 0; band < sdnBandCount; ++band) {
                const double surface = settings.decayFit.enabled
                                           ? std::exp(scale[band] * surfaceLog[index][band])
                                           : std::sqrt(1 - geometry.nodes[topology.lineTarget(index)]
                                                               .absorption[band]);
                target[band] = surface * air[index][band];
            }
            auto design = designBandFilter(target, sampleRate);
            double peak = bandFilterPeak(design, sampleRate);
            if (peak > maximumPassiveGain) {
                design.gain *= maximumPassiveGain / peak;
                peak = bandFilterPeak(design, sampleRate);
            }
            if (!bandFilterStable(design) || !(peak <= maximumPassiveGain * (1 + 1e-12))) {
                error = "SDN line filter " + std::to_string(index) + " is unstable or not passive";
                return false;
            }
            lineDesigns_[index] = design;
            linePeaks_[index] = peak;
            loadLineFilter(index, design);
        }
        activeSections_ = 0;
        for (const auto &design : lineDesigns_)
            activeSections_ = std::max(activeSections_, design.sectionCount);
        return true;
    };
    for (auto &bank : sections_) {
        bank.b0.assign(lineCount, 1.);
        for (auto *v : {&bank.b1, &bank.b2, &bank.a1, &bank.a2, &bank.z1, &bank.z2})
            v->assign(lineCount, 0.);
    }
    activeSections_ = 0;
    std::vector<SdnBandArray> fitRt60 = groupTargets_;
    if (!designLines(fitRt60))
        return false;
    // The eight-band line filters meet steep absorption contrasts between
    // octaves only approximately: correct the fit targets until the energy
    // model of the designed lines decays at the requested rate.
    if (settings.decayFit.enabled && !settings.lossless) {
        for (int pass = 0; pass < 4; ++pass) {
            bool moved = false;
            for (int group = 0; group < groups; ++group) {
                const auto predicted = predictedGroupRt60(group);
                for (int band = 0; band < sdnBandCount; ++band) {
                    if (groupLimited_[group][band] || !(predicted[band] > 0) ||
                        !std::isfinite(predicted[band]))
                        continue;
                    const double ratio = predicted[band] / groupTargets_[group][band];
                    if (std::abs(ratio - 1) > .002) {
                        fitRt60[group][band] = std::clamp(fitRt60[group][band] / ratio, .05, 30.);
                        moved = true;
                    }
                }
            }
            if (!moved)
                break;
            if (!designLines(fitRt60))
                return false;
        }
    }

    // 3. Scratch, injection and output taps.
    arriving_.assign(lineCount, 0.);
    portWaves_.assign(topology.maximumDegree(), 0.);
    nodeInjection_.assign(nodeCount, 0.);
    nodePortGain_.resize(nodeCount);
    nodeWeightScale_.assign(nodeCount, 0.);
    nodeWeighted_.assign(nodeCount, 0);
    for (int node = 0; node < nodeCount; ++node) {
        double norm = 0;
        for (int port = 0; port < topology.degree(node); ++port) {
            const double v = coupling_.weight(topology, node, port);
            norm += v * v;
            if (v != 1.)
                nodeWeighted_[node] = 1;
        }
        nodeWeightScale_[node] = 2 / norm;
        // Injection along v / |v| (unit energy); 1 / sqrt(k) when v = 1.
        nodePortGain_[node] = nodeWeighted_[node] ? 1 / std::sqrt(norm)
                                                  : injectionPortGain(topology.degree(node));
    }
    std::size_t longestInjection = 0, longestOutput = 0;
    injectionTaps_.clear();
    for (int source = 0; source < sourceCount_; ++source)
        for (int node = 0; node < nodeCount; ++node) {
            const Tap tap{std::size_t(std::lround(plan.injectionDelaySamples[source][node])),
                          plan.injectionGains[source][node]};
            longestInjection = std::max(longestInjection, tap.delay);
            injectionTaps_.push_back(tap);
        }
    for (int ear = 0; ear < 2; ++ear) {
        outputTaps_[ear].clear();
        for (int node = 0; node < nodeCount; ++node) {
            const Tap tap{std::size_t(std::lround(plan.outputDelaySamples[ear][node])),
                          plan.outputGains[ear][node]};
            longestOutput = std::max(longestOutput, tap.delay);
            outputTaps_[ear].push_back(tap);
        }
    }
    sourceMask_ = powerOfTwoAtLeast(longestInjection + 1) - 1;
    nodeMask_ = powerOfTwoAtLeast(longestOutput + 1) - 1;
    const std::size_t sourceSamples = (sourceMask_ + 1) * sourceCount_;
    const std::size_t nodeSamples = (nodeMask_ + 1) * nodeCount;
    constexpr std::size_t maximumDelaySamples = 256 * 1024 * 1024 / sizeof(double);
    if (delayTotal + allpassTotal + sourceSamples + nodeSamples > maximumDelaySamples) {
        error = "SDN propagation buffers exceed 256 MiB";
        return false;
    }
    delayMemory_.assign(delayTotal, 0.);
    allpassMemory_.assign(allpassTotal, 0.);
    sourceHistory_.assign(sourceSamples, 0.);
    nodeHistory_.assign(nodeSamples, 0.);

    // 4. Output band gains and diffusers, outside the loop.
    outputEqualised_ = false;
    outputDesign_ = SdnBandFilterDesign{};
    for (double gain : settings.outputBandGains)
        outputEqualised_ |= std::abs(gain - 1) > 1e-9;
    if (outputEqualised_) {
        outputDesign_ = designBandFilter(settings.outputBandGains, sampleRate);
        if (!bandFilterStable(outputDesign_)) {
            error = "SDN output band filter is unstable";
            return false;
        }
    }
    for (auto &filter : outputFilters_)
        filter.load(outputDesign_);
    outputStages_ = output.enabled ? output.stages : 0;
    std::size_t diffuserTotal = 0, diffuserLength = 0;
    for (int ear = 0; ear < 2; ++ear)
        for (int stage = 0; stage < outputStages_; ++stage) {
            auto &diffuser = outputDiffusers_[ear][stage];
            const double ms = (ear ? rightDiffuserMs : leftDiffuserMs)[stage];
            diffuser.delay = std::max<std::size_t>(
                1, std::size_t(std::lround(ms * .001 * sampleRate * output.delayScale)));
            diffuser.gain = output.gain;
            diffuser.mask = powerOfTwoAtLeast(diffuser.delay + 1) - 1;
            diffuser.offset = diffuserTotal;
            diffuserTotal += diffuser.mask + 1;
            diffuserLength = std::max(diffuserLength, diffuser.delay);
        }
    diffuserMemory_.assign(diffuserTotal, 0.);

    // 5. Refinement by simulation (control thread, not real-time). The energy
    // model ignores coherent low-frequency modes that avoid strongly absorbing
    // surfaces; render the impulse response, measure T20 per octave and correct
    // the fit target. A correction only ever moves the absorption; the
    // passivity limit of every line filter is enforced again. The correction
    // stays within a factor of two of the analytic fit, and the analytic fit is
    // restored if the refined filters make any band ring far longer than its
    // target in the energy model: a single response near the source can
    // mismeasure a fast-decaying octave, and a steep absorption contrast then
    // leaks into the neighbouring octave of the eight-band line filters.
    // With a fit per volume the response is measured in the listener's volume
    // (its early decay); the correction moves every volume's fit alike.
    groupRefined_ = fitRt60;
    if (settings.decayFit.enabled && !settings.lossless) {
        const auto analyticFit = fitRt60;
        const auto &reference = groupTargets_[referenceGroup_];
        double longest = 0;
        for (double t : reference)
            longest = std::max(longest, t);
        const int frames = int(std::lround((.75 * longest + .2) * sampleRate));
        std::vector<double> response(frames), right(frames), impulse(frames, 0.);
        // Measure the late field itself: output band gains and diffusers are
        // bypassed during the simulation, so they never change the decay fit.
        const bool equalised = outputEqualised_;
        const int stages = outputStages_;
        outputEqualised_ = false;
        outputStages_ = 0;
        for (int iteration = 0; iteration < settings.decayFit.refinementIterations; ++iteration) {
            reset();
            std::fill(response.begin(), response.end(), 0.);
            std::fill(right.begin(), right.end(), 0.);
            impulse.assign(std::size_t(frames) * sourceCount_, 0.);
            for (int source = 0; source < sourceCount_; ++source)
                impulse[source] = 1;
            {
                ScopedDenormals flushDenormals;
                for (int i = 0; i < frames; ++i)
                    processSample(impulse.data() + std::size_t(i) * sourceCount_,
                                  response[i], right[i]);
            }
            for (int i = 0; i < frames; ++i)
                response[i] += right[i];
            for (int band = 0; band < sdnBandCount; ++band) {
                if (groupLimited_[referenceGroup_][band])
                    continue;
                const double measured = measureBandDecay(response, sampleRate,
                                                         sdnBandCentres[band]);
                if (!(measured > 0) || !std::isfinite(measured))
                    continue;
                const double ratio = std::clamp(measured / reference[band], .5, 2.);
                for (int group = 0; group < groups; ++group) {
                    if (groupLimited_[group][band])
                        continue;
                    const double analytic = analyticFit[group][band];
                    fitRt60[group][band] =
                        std::clamp(fitRt60[group][band] / ratio, std::max(.05, .5 * analytic),
                                   std::min(30., 2 * analytic));
                }
            }
            if (!designLines(fitRt60))
                return false;
        }
        // Slowest mode of the coupled network against the longest target.
        const auto predicted = predictedRt60();
        for (int band = 0; band < sdnBandCount; ++band) {
            double longestTarget = 0;
            bool limited = false;
            for (int group = 0; group < groups; ++group) {
                longestTarget = std::max(longestTarget, groupTargets_[group][band]);
                limited |= groupLimited_[group][band] != 0;
            }
            if (!limited && !(predicted[band] < 1.5 * longestTarget)) {
                fitRt60 = analyticFit;
                if (!designLines(fitRt60))
                    return false;
                break;
            }
        }
        outputEqualised_ = equalised;
        outputStages_ = stages;
        groupRefined_ = fitRt60;
    }

    // 6. Tail: slowest line decay (peak magnitude over all frequencies).
    double longestTail = 0, longestLine = 0;
    for (int index = 0; index < lineCount; ++index) {
        const double traversal = lineTraversal(index);
        longestLine = std::max(longestLine, traversal);
        if (!settings.lossless)
            longestTail = std::max(longestTail, -3 * traversal /
                                                    (sampleRate * std::log10(linePeaks_[index])));
    }
    // Lossless networks never decay; the tail then only covers the paths.
    tailSeconds_ = 1.2 * longestTail +
                   (double(longestInjection + longestOutput) + 4 * longestLine +
                    double(outputStages_ * diffuserLength) * 8) /
                       sampleRate;
    reset();
    prepared_ = true;
    return true;
}

void SdnNetwork::reset() noexcept {
    std::fill(delayMemory_.begin(), delayMemory_.end(), 0.);
    std::fill(allpassMemory_.begin(), allpassMemory_.end(), 0.);
    std::fill(diffuserMemory_.begin(), diffuserMemory_.end(), 0.);
    std::fill(arriving_.begin(), arriving_.end(), 0.);
    std::fill(sourceHistory_.begin(), sourceHistory_.end(), 0.);
    sourceRemaining_.fill(0);
    std::fill(nodeHistory_.begin(), nodeHistory_.end(), 0.);
    for (auto &bank : sections_) {
        std::fill(bank.z1.begin(), bank.z1.end(), 0.);
        std::fill(bank.z2.begin(), bank.z2.end(), 0.);
    }
    for (auto &filter : outputFilters_)
        filter.reset();
    position_ = 0;
}

void SdnNetwork::process(const double *sources, double &left, double &right) noexcept {
    if (prepared_)
        processSample(sources, left, right);
}

void SdnNetwork::processSample(const double *sources, double &left, double &right) noexcept {
    const int nodeCount = topology_.nodeCount(), lineCount = int(lines_.size());
    const std::uint64_t position = position_;
#ifdef ORGAN_SDN_PROFILE
    profile::Sample timing(position % 257 == 0);
#endif

    // 1. Source histories and per-node injection.
    std::fill(nodeInjection_.begin(), nodeInjection_.end(), 0.);
    const std::size_t sourceRow = sourceMask_ + 1;
    for (int source = 0; source < sourceCount_; ++source) {
        const double sample = sources[source];
        auto &remaining = sourceRemaining_[source];
        if (sample != 0.)
            remaining = sourceRow;
        else if (remaining == 0)
            continue;
        --remaining; // Drain a full row so skipped reads would all return zero.
        double *history = &sourceHistory_[std::size_t(source) * sourceRow];
        history[position & sourceMask_] = sample;
        const Tap *taps = &injectionTaps_[std::size_t(source) * nodeCount];
        for (int node = 0; node < nodeCount; ++node)
            nodeInjection_[node] += history[(position - taps[node].delay) & sourceMask_] *
                                    taps[node].gain;
    }

#ifdef ORGAN_SDN_PROFILE
    timing.finish(profile::Stage::Injection);
#endif
    // 2. Waves arriving at the end of every line: delay, all-pass, absorption.
    for (int index = 0; index < lineCount; ++index) {
        auto &line = lines_[index];
        const double *buffer = &delayMemory_[line.delayOffset];
        double wave = buffer[(position - line.delay) & line.delayMask];
        if (line.fraction != 0) {
            const double older = buffer[(position - line.delay - 1) & line.delayMask];
            wave += line.fraction * (older - wave);
        }
        if (line.allpassDelay) {
            // w[n] = x[n] + g w[n - M], y[n] = w[n - M] - g w[n].
            double *state = &allpassMemory_[line.allpassOffset];
            const double delayed = state[(position - line.allpassDelay) & line.allpassMask];
            const double w = wave + line.allpassGain * delayed;
            wave = delayed - line.allpassGain * w;
            state[position & line.allpassMask] = w;
        }
        arriving_[index] = wave * line.filterGain;
    }
#ifdef ORGAN_SDN_PROFILE
    timing.finish(profile::Stage::DelaysAndLineAllpass);
#endif
    for (int s = 0; s < activeSections_; ++s) {
        auto &bank = sections_[s];
        const double *b0 = bank.b0.data(), *b1 = bank.b1.data(), *b2 = bank.b2.data();
        const double *a1 = bank.a1.data(), *a2 = bank.a2.data();
        double *z1 = bank.z1.data(), *z2 = bank.z2.data(), *wave = arriving_.data();
        for (int index = 0; index < lineCount; ++index) {
            const double x = wave[index];
            const double y = b0[index] * x + z1[index];
            z1[index] = b1[index] * x - a1[index] * y + z2[index];
            z2[index] = b2[index] * x - a2[index] * y;
            wave[index] = y;
        }
    }

#ifdef ORGAN_SDN_PROFILE
    timing.finish(profile::Stage::Absorption);
#endif
    // 3. Scattering at every node; outgoing waves enter their lines.
    const std::size_t nodeRow = nodeMask_ + 1;
    for (int node = 0; node < nodeCount; ++node) {
        const int degree = topology_.degree(node);
        const double portGain = nodePortGain_[node];
        if (nodeWeighted_[node]) {
            // S = 2 v v^T / |v|^2 - I; the injection u enters along v / |v|.
            const double *v = &coupling_.portWeight[topology_.portBase(node)];
            const double scale = nodeWeightScale_[node];
            const double u = nodeInjection_[node] * portGain; // u / |v|
            double arrivingDot = 0, dot = 0;
            for (int port = 0; port < degree; ++port) {
                const double wave = arriving_[topology_.incomingLine(node, port)];
                const double x = wave + u * v[port];
                arrivingDot += v[port] * wave;
                dot += v[port] * x;
                portWaves_[port] = x;
            }
            const double pressure = scale * dot;
            for (int port = 0; port < degree; ++port) {
                const auto &line = lines_[topology_.outgoingLine(node, port)];
                delayMemory_[line.delayOffset + (position & line.delayMask)] =
                    pressure * v[port] - portWaves_[port];
            }
            // Pressure = (2 / |v|^2) v.arriving + 2 u (the first-order term).
            nodeHistory_[std::size_t(node) * nodeRow + (position & nodeMask_)] =
                firstOrderGain_ == 1 ? pressure
                                     : scale * arrivingDot + firstOrderGain_ * 2 * u;
            continue;
        }
        const double injected = nodeInjection_[node] * portGain;
        double arrivingSum = 0;
        for (int port = 0; port < degree; ++port) {
            const double wave = arriving_[topology_.incomingLine(node, port)];
            arrivingSum += wave;
            portWaves_[port] = wave + injected;
        }
        const double pressure = householderScatter(portWaves_.data(), portWaves_.data(), degree);
        for (int port = 0; port < degree; ++port) {
            const auto &line = lines_[topology_.outgoingLine(node, port)];
            delayMemory_[line.delayOffset + (position & line.delayMask)] = portWaves_[port];
        }
        // Pressure = (2/k) sum(arriving) + 2 x injected; the second term is
        // first order. 2/k = 2 x portGain^2.
        // The node output keeps the full pressure unless the first order is
        // reweighted (calibration) or left out (image sources render it).
        nodeHistory_[std::size_t(node) * nodeRow + (position & nodeMask_)] =
            firstOrderGain_ == 1 ? pressure
                                 : 2 * portGain * portGain * arrivingSum +
                                       firstOrderGain_ * 2 * injected;
    }

#ifdef ORGAN_SDN_PROFILE
    timing.finish(profile::Stage::Scattering);
#endif
    // 4. Listener taps, output band gains and diffusers (outside the loop).
    double out[2]{};
    for (int ear = 0; ear < 2; ++ear) {
#ifdef ORGAN_SDN_PROFILE
        profile::Sample outputTiming(position % 257 == 0);
#endif
        const Tap *taps = outputTaps_[ear].data();
        double sum = 0;
        for (int node = 0; node < nodeCount; ++node)
            sum += nodeHistory_[std::size_t(node) * nodeRow +
                                ((position - taps[node].delay) & nodeMask_)] *
                   taps[node].gain;
        if (outputEqualised_)
            sum = outputFilters_[ear].tick(sum);
#ifdef ORGAN_SDN_PROFILE
        outputTiming.finish(profile::Stage::Reception);
#endif
        for (int stage = 0; stage < outputStages_; ++stage) {
            const auto &diffuser = outputDiffusers_[ear][stage];
            double *state = &diffuserMemory_[diffuser.offset];
            const double delayed = state[(position - diffuser.delay) & diffuser.mask];
            const double w = sum + diffuser.gain * delayed;
            sum = delayed - diffuser.gain * w;
            state[position & diffuser.mask] = w;
        }
#ifdef ORGAN_SDN_PROFILE
        outputTiming.finish(profile::Stage::OutputAllpass);
#endif
        out[ear] = sum;
    }
    position_ = position + 1;
    left += out[0];
    right += out[1];
}

void SdnNetwork::processBlock(const double *sources, int frames, double *left,
                              double *right) noexcept {
    if (!prepared_)
        return;
    ScopedDenormals flushDenormals;
    for (int frame = 0; frame < frames; ++frame)
        processSample(sources + std::size_t(frame) * sourceCount_, left[frame], right[frame]);
}

double SdnNetwork::storedEnergy() const noexcept {
    if (!prepared_)
        return 0.;
    double energy = 0;
    for (const auto &line : lines_) {
        // The last `delay` written samples are in flight.
        const double *buffer = &delayMemory_[line.delayOffset];
        for (std::size_t j = 1; j <= line.delay; ++j) {
            const double v = buffer[(position_ - j) & line.delayMask];
            energy += v * v;
        }
        double allpass = 0;
        const double *state = line.allpassDelay ? &allpassMemory_[line.allpassOffset] : nullptr;
        for (std::size_t j = 1; j <= line.allpassDelay; ++j) {
            const double v = state[(position_ - j) & line.allpassMask];
            allpass += v * v;
        }
        energy += (1 - line.allpassGain * line.allpassGain) * allpass;
    }
    return energy;
}

std::size_t SdnNetwork::allocatedBytes() const noexcept {
    return sizeof(double) *
               (delayMemory_.size() + allpassMemory_.size() + diffuserMemory_.size() +
                arriving_.size() + portWaves_.size() + nodeInjection_.size() +
                nodePortGain_.size() + nodeWeightScale_.size() + coupling_.portWeight.size() +
                sourceHistory_.size() + nodeHistory_.size()) +
           sizeof(double) * 7 * sections_.size() * lines_.size() + sizeof(Line) * lines_.size() +
           sizeof(Tap) * (injectionTaps_.size() + outputTaps_[0].size() + outputTaps_[1].size());
}

} // namespace organ::sdn
