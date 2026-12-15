// Scattering delay network: topology, geometry, delays, energy, absorption,
// air, filters, decay, stability, block continuity, sample rates and rejection.
#include "sdn/SdnAtmosphere.h"
#include "sdn/SdnFilters.h"
#include "sdn/SdnNetwork.h"
#include "sdn/SdnPresets.h"
#include "sdn/SdnRoomMetrics.h"
#include "sdn/SdnScattering.h"
#include "ScopedDenormals.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace organ::sdn;

namespace {
int failures = 0;

void check(bool condition, const std::string &message) {
    if (!condition) {
        ++failures;
        std::cerr << "FAIL: " << message << '\n';
    }
}

std::string presetLabel(const SdnPresetDefinition &preset) {
    return preset.name;
}

SdnTopology buildOrFail(int nodes, const std::vector<SdnEdge> &edges, const std::string &label) {
    SdnTopology topology;
    std::string error;
    check(SdnTopology::build(nodes, edges, topology, error), label + ": " + error);
    return topology;
}

bool rejected(int nodes, const std::vector<SdnEdge> &edges, const SdnTopologyLimits &limits = {}) {
    SdnTopology topology;
    std::string error;
    const bool ok = SdnTopology::build(nodes, edges, topology, error, limits);
    return !ok && !error.empty();
}

void testTopology() {
    // Ring of five with two chords: every node has degree 2..4.
    const std::vector<SdnEdge> edges{{0, 1}, {1, 2}, {2, 3}, {3, 4}, {4, 0}, {0, 2}, {1, 3}};
    const auto topology = buildOrFail(5, edges, "ring topology");
    check(topology.lineCount() == 14, "two directional lines per connection");
    std::vector<int> asOutgoing(topology.lineCount(), 0), asIncoming(topology.lineCount(), 0);
    for (int node = 0; node < topology.nodeCount(); ++node)
        for (int port = 0; port < topology.degree(node); ++port) {
            const int in = topology.incomingLine(node, port);
            const int out = topology.outgoingLine(node, port);
            const int other = topology.neighbour(node, port);
            ++asOutgoing[out];
            ++asIncoming[in];
            check(out == SdnTopology::reverseLine(in), "port lines are reciprocal");
            check(topology.lineSource(out) == node && topology.lineTarget(out) == other,
                  "outgoing line leaves the node towards its neighbour");
            check(topology.lineSource(in) == other && topology.lineTarget(in) == node,
                  "incoming line arrives from the neighbour");
        }
    for (int line = 0; line < topology.lineCount(); ++line) {
        check(asOutgoing[line] == 1 && asIncoming[line] == 1,
              "every line has exactly one source port and one target port");
        check(topology.lineSource(line) ==
                  topology.lineTarget(SdnTopology::reverseLine(line)),
              "reverse line swaps the endpoints");
    }
    check(topology.degree(0) == 3 && topology.degree(4) == 2, "degrees");
    check(!topology.fullyConnected(), "ring is not fully connected");

    // Connectivity.
    const std::vector<SdnEdge> twoTriangles{{0, 1}, {1, 2}, {2, 0}, {3, 4}, {4, 5}, {5, 3}};
    check(!SdnTopology::isConnected(6, twoTriangles), "two triangles are disconnected");
    check(SdnTopology::isConnected(5, edges), "ring is connected");
    check(rejected(6, twoTriangles), "disconnected graph is rejected");

    // Invalid configurations.
    check(rejected(1, {}), "single node is rejected");
    check(rejected(3, {{0, 0}, {0, 1}, {1, 2}, {2, 0}}), "self connection is rejected");
    check(rejected(3, {{0, 1}, {1, 0}, {1, 2}, {2, 0}}), "duplicate connection is rejected");
    check(rejected(3, {{0, 1}, {1, 3}, {2, 0}}), "missing node is rejected");
    check(rejected(3, {{0, 1}, {1, 2}}), "node of degree one is rejected");
    check(rejected(4, {{0, 1}, {1, 2}, {2, 0}}), "isolated node is rejected");
    std::vector<SdnEdge> complete;
    for (int a = 0; a < 10; ++a)
        for (int b = a + 1; b < 10; ++b)
            complete.push_back({a, b});
    check(rejected(10, complete), "degree 9 exceeds the default limit of 8");
    SdnTopologyLimits wide;
    wide.maximumDegree = 9;
    SdnTopology full;
    std::string error;
    check(SdnTopology::build(10, complete, full, error, wide) && full.fullyConnected(),
          "fully connected graph is accepted with a wider limit");
}

void testScattering() {
    std::mt19937 random(7);
    std::uniform_real_distribution<double> uniform(-1, 1);
    for (int degree = 1; degree <= 8; ++degree) {
        const auto matrix = householderMatrix(degree);
        double worst = 0;
        for (int i = 0; i < degree; ++i)
            for (int j = 0; j < degree; ++j) {
                double product = 0;
                for (int k = 0; k < degree; ++k)
                    product += matrix[k * degree + i] * matrix[k * degree + j];
                worst = std::max(worst, std::abs(product - (i == j ? 1 : 0)));
                check(matrix[i * degree + j] == matrix[j * degree + i], "Householder symmetric");
            }
        check(worst < 1e-14, "Householder orthogonal for degree " + std::to_string(degree));

        std::vector<double> in(degree), out(degree), dense(degree, 0.);
        double inEnergy = 0, outEnergy = 0;
        for (auto &v : in) {
            v = uniform(random);
            inEnergy += v * v;
        }
        householderScatter(in.data(), out.data(), degree);
        for (int i = 0; i < degree; ++i) {
            for (int j = 0; j < degree; ++j)
                dense[i] += matrix[i * degree + j] * in[j];
            check(std::abs(dense[i] - out[i]) < 1e-14, "fast scatter equals the matrix");
            outEnergy += out[i] * out[i];
        }
        check(std::abs(inEnergy - outEnergy) < 1e-13 * std::max(1., inEnergy),
              "scattering preserves energy");
        // In-place use.
        auto inPlace = in;
        householderScatter(inPlace.data(), inPlace.data(), degree);
        for (int i = 0; i < degree; ++i)
            check(std::abs(inPlace[i] - out[i]) < 1e-15, "in-place scattering");
        const double port = injectionPortGain(degree);
        check(std::abs(degree * port * port - 1) < 1e-14, "injection vector has unit norm");
    }
}

void testPresets() {
    const int expectedNodes[] = {6, 8, 10, 12, 14, 8, 13, 20}; // per family
    for (auto id : allSdnPresets()) {
        const auto &preset = sdnPresetDefinition(id);
        const auto label = presetLabel(preset);
        check(preset.nodeCount == expectedNodes[int(preset.family)], label + ": node count");
        const auto topology = buildOrFail(preset.nodeCount, preset.edges, label);
        check(!topology.fullyConnected(), label + ": not fully connected");
        for (int node = 0; node < topology.nodeCount(); ++node)
            check(topology.degree(node) >= 3 && topology.degree(node) <= 5,
                  label + ": node " + std::to_string(node) + " degree within 3..5");
        std::string error;
        check(validateGeometry(preset.geometry, topology, error), label + ": " + error);
        for (const auto &edge : topology.edges())
            check(connectionVisible(preset.geometry, edge.first, edge.second),
                  label + ": visible connection");
        check(preset.geometry.volumes.size() == 1 || !preset.geometry.openings.empty(),
              label + ": adjacent volumes are joined by openings");

        for (double rate : {44100., 48000., 88200., 96000.}) {
            SdnNetwork network;
            auto settings = sdnPresetSettings(id, rate);
            settings.decayFit.refinementIterations = 0;
            check(prepareSdnPreset(id, settings, network, error), label + ": " + error);
            if (!network.prepared())
                continue;
            const auto plan = planPropagation(preset.geometry, topology, rate);
            for (int line = 0; line < topology.lineCount(); ++line) {
                const int reverse = SdnTopology::reverseLine(line);
                check(network.lineDelay(line) == network.lineDelay(reverse) &&
                          network.lineAllpassDelay(line) == network.lineAllpassDelay(reverse) &&
                          network.lineAllpassGain(line) == network.lineAllpassGain(reverse),
                      label + ": reciprocal line pair");
                const double physical =
                    distance(preset.geometry.nodes[topology.lineSource(line)].position,
                             preset.geometry.nodes[topology.lineTarget(line)].position) *
                    rate / preset.geometry.speedOfSound;
                const double total =
                    double(network.lineDelay(line) + network.lineAllpassDelay(line));
                check(std::abs(total - physical) <= .5 + 1e-9,
                      label + ": line delay follows the physical distance");
                check(std::abs(network.linePhysicalLength(line) - physical) < 1e-9,
                      label + ": planned length");
                check(network.lineDelay(line) >= 1 && network.lineAllpassDelay(line) >= 1,
                      label + ": delay and all-pass present");
                check(network.lineAllpassDelay(line) * 3 <= total + 3,
                      label + ": all-pass is a small part of the line");
                check(network.linePeakGain(line) <= .99999 * (1 + 1e-12),
                      label + ": absorption is passive over the full range");
                check(bandFilterStable(network.lineFilterDesign(line)),
                      label + ": absorption poles inside the unit circle");
                const auto size = network.lineBufferSize(line);
                check((size & (size - 1)) == 0 && size >= network.lineDelay(line) + 2,
                      label + ": power-of-two line buffer");
            }
            for (const auto &gains : plan.injectionGains) {
                double energy = 0;
                for (double g : gains)
                    energy += g * g;
                check(std::abs(energy - 1) < 1e-12, label + ": unit injection energy");
            }
            for (const auto &gains : plan.outputGains) {
                double energy = 0;
                for (double g : gains)
                    energy += g * g;
                check(std::abs(energy - 1) < 1e-12, label + ": unit output energy");
            }
            double nearest = 1e9;
            for (const auto &delays : plan.outputDelaySamples)
                for (double d : delays)
                    nearest = std::min(nearest, d);
            check(std::abs(nearest) < 1e-12, label + ": output delays are relative");
        }
    }
}

SdnPresetDefinition chapelCopy() {
    return sdnPresetDefinition(SdnPreset::ChapelNeutral);
}

bool geometryRejected(const SdnPresetDefinition &preset) {
    SdnTopology topology;
    std::string error;
    if (!SdnTopology::build(int(preset.geometry.nodes.size()), preset.edges, topology, error))
        return true;
    return !validateGeometry(preset.geometry, topology, error) && !error.empty();
}

void testGeometryRejection() {
    check(!geometryRejected(chapelCopy()), "chapel geometry is valid");

    auto outside = chapelCopy();
    outside.geometry.nodes[6].position.y = 17; // sanctuary node moved into the nave
    check(geometryRejected(outside), "node outside its volume is rejected");

    auto hidden = chapelCopy();
    hidden.edges.push_back({3, 7}); // passes beside the sanctuary arch, through the wall
    check(geometryRejected(hidden), "connection through a wall is rejected");

    auto closed = chapelCopy();
    closed.geometry.openings.clear();
    check(geometryRejected(closed), "volumes without an opening cannot be connected");

    auto misplaced = chapelCopy();
    misplaced.geometry.openings[0].plane = 17;
    check(geometryRejected(misplaced), "opening off the shared face is rejected");

    auto oversized = chapelCopy();
    oversized.geometry.openings[0].maximum.x = 7.5; // wider than the sanctuary
    check(geometryRejected(oversized), "opening larger than the shared face is rejected");

    auto shortLink = chapelCopy();
    shortLink.geometry.nodes[1].position = {0.6, 3.4, 3.2}; // next to node 0
    check(geometryRejected(shortLink), "connection shorter than the minimum is rejected");

    auto mismatch = chapelCopy();
    mismatch.geometry.nodes.pop_back();
    SdnTopology topology;
    std::string error;
    SdnTopology::build(8, mismatch.edges, topology, error);
    check(!validateGeometry(mismatch.geometry, topology, error), "node count mismatch");

    auto noSource = chapelCopy();
    noSource.geometry.sources.clear();
    check(geometryRejected(noSource), "geometry without a source is rejected");

    auto badAbsorption = chapelCopy();
    badAbsorption.geometry.nodes[3].absorption[5] = 1;
    check(geometryRejected(badAbsorption), "absorption of 1 is rejected");

    auto badVolume = chapelCopy();
    badVolume.geometry.nodes[2].volume = 5;
    check(geometryRejected(badVolume), "node naming a missing volume is rejected");

    // Cathedral: aisle to choir crosses two openings and is not adjacent.
    auto cathedral = sdnPresetDefinition(SdnPreset::CathedralNeutral);
    cathedral.edges.push_back({6, 13});
    check(geometryRejected(cathedral), "non-adjacent volumes cannot be connected");

    // Free geometry (no volumes): visibility is not checked, membership must be -1.
    auto free = chapelCopy();
    free.geometry.volumes.clear();
    free.geometry.openings.clear();
    for (auto &node : free.geometry.nodes)
        node.volume = -1;
    free.edges.push_back({3, 7});
    check(!geometryRejected(free), "geometry without volumes skips visibility");
    free.geometry.nodes[0].volume = 0;
    check(geometryRejected(free), "volume index without volumes is rejected");
}

void testSettingsRejection() {
    const auto preset = chapelCopy();
    SdnTopology topology = buildOrFail(preset.nodeCount, preset.edges, "chapel");
    std::string error;
    SdnNetwork network;
    SdnSettings settings;
    settings.diffusion.allpassGain = .97;
    check(!network.prepare(topology, preset.geometry, settings, error), "all-pass gain too high");
    settings = {};
    settings.decayFit.enabled = true;
    settings.decayFit.rt60[3] = 0;
    check(!network.prepare(topology, preset.geometry, settings, error), "zero RT60 target");
    settings = {};
    settings.atmosphere.relativeHumidityPercent = 120;
    check(!network.prepare(topology, preset.geometry, settings, error), "humidity above 100 %");
    settings = {};
    settings.atmosphere.temperatureCelsius = 80;
    check(!network.prepare(topology, preset.geometry, settings, error), "temperature too high");
    settings = {};
    settings.outputDiffusion.stages = 7;
    check(!network.prepare(topology, preset.geometry, settings, error), "too many diffusers");
    settings = {};
    settings.outputDiffusion.gain = .97;
    check(!network.prepare(topology, preset.geometry, settings, error), "diffuser gain too high");
    settings = {};
    settings.outputBandGains[2] = 5;
    check(!network.prepare(topology, preset.geometry, settings, error), "band gain too high");
    settings = {};
    settings.sampleRate = 16000;
    check(!network.prepare(topology, preset.geometry, settings, error), "sample rate too low");
    check(!network.prepared(), "rejected settings leave the network unprepared");
    auto huge = preset.geometry;
    huge.sources[0].x = 1e100;
    huge.absoluteDelays = true;
    check(!network.prepare(topology, huge, SdnSettings{}, error),
          "excessive source delay is rejected before integer conversion");
    double source = 1., left = 2., right = 3.;
    network.process(&source, left, right);
    network.processBlock(&source, 1, &left, &right);
    check(left == 2. && right == 3. && network.storedEnergy() == 0.,
          "failed preparation leaves processing and energy inspection inert");
}

// Lossless network: once the injection has drained, the stored energy is constant.
void testEnergyConservation(bool diffusion) {
    for (auto id : allSdnPresets()) {
        const auto &preset = sdnPresetDefinition(id);
        const auto topology = buildOrFail(preset.nodeCount, preset.edges, preset.name);
        SdnSettings settings;
        settings.lossless = true;
        settings.diffusion.enabled = diffusion;
        SdnNetwork network;
        std::string error;
        check(network.prepare(topology, preset.geometry, settings, error), error);
        double left = 0, right = 0;
        const double impulse = 1;
        network.process(&impulse, left, right);
        const double silence = 0;
        // Relative injection delays reach about 14 000 samples in the cathedral.
        for (int i = 0; i < 24000; ++i)
            network.process(&silence, left, right);
        const double before = network.storedEnergy();
        for (int i = 0; i < 48000; ++i)
            network.process(&silence, left, right);
        const double after = network.storedEnergy();
        // Unit-energy injection gains and unit-norm port weights: all of the
        // impulse energy enters the network.
        check(std::abs(before - 1) < 1e-9, preset.name + ": injected energy is one, " +
                                              std::to_string(before));
        check(std::abs(after - before) < 1e-9 * before,
              preset.name + (diffusion ? " (all-pass)" : " (no all-pass)") +
                  ": lossless network conserves energy, " + std::to_string(before) + " -> " +
                  std::to_string(after));
    }
}

// Aperture weights: every opening side leaves with its statistical hitting
// probability (area / volume surface) unless the graph already couples less;
// one fit group per volume, each at its ratio of the listener's target.
void testCoupledVolumes() {
    for (auto id : {SdnPreset::ChapelNeutral, SdnPreset::ChurchNeutral,
                    SdnPreset::CathedralNeutral}) {
        const auto &preset = sdnPresetDefinition(id);
        const auto &geometry = preset.geometry;
        auto settings = sdnPresetSettings(id, 48000);
        settings.decayFit.refinementIterations = 0;
        SdnNetwork network;
        std::string error;
        check(prepareSdnPreset(id, settings, network, error), preset.name + ": " + error);
        const auto &topology = network.topology();
        const auto &coupling = network.coupling();
        check(!coupling.portWeight.empty(), preset.name + ": openings are weighted");
        bool bounded = true;
        for (double v : coupling.portWeight)
            bounded &= v > 0 && v <= 1 && v * v >= sdnMinimumApertureWeight * (1 - 1e-9);
        check(bounded, preset.name + ": weights within (0, 1]");
        for (int o = 0; o < int(geometry.openings.size()); ++o)
            for (int volume : {geometry.openings[o].firstVolume, geometry.openings[o].secondVolume}) {
                double sum = 0, weight = 1;
                int members = 0;
                for (int n = 0; n < topology.nodeCount(); ++n) {
                    if (geometry.nodes[n].volume != volume)
                        continue;
                    sum += sdnOpeningExitProbability(geometry, topology, coupling, n, o);
                    ++members;
                    for (int port = 0; port < topology.degree(n); ++port)
                        if (connectionOpening(geometry, n, topology.neighbour(n, port)) == o)
                            weight = network.portWeight(n, port);
                }
                const double target =
                    openingArea(geometry.openings[o]) / volumeSurface(geometry.volumes[volume]);
                const double mean = sum / members;
                check(weight == 1 ? mean <= target * (1 + 1e-6)
                                  : std::abs(mean / target - 1) < 1e-3,
                      preset.name + ": " + geometry.openings[o].name +
                          " exit probability matches its area");
            }
        check(network.fitGroupCount() == int(geometry.volumes.size()),
              preset.name + ": one fit group per volume");
        for (int g = 0; g < network.fitGroupCount(); ++g)
            for (int b = 0; b < sdnBandCount; ++b) {
                const int volume = coupling.groupVolume[g];
                const double expected = std::clamp(
                    settings.decayFit.rt60[b] * preset.volumeRt60[volume][b] /
                        preset.volumeRt60[0][b],
                    .05, 30.);
                check(std::abs(network.groupTargets(g)[b] / expected - 1) < 1e-9,
                      preset.name + ": volume target follows its Eyring ratio");
            }
        settings.apertureWeights = false;
        SdnNetwork uniform;
        check(prepareSdnPreset(id, settings, uniform, error), error);
        check(uniform.coupling().portWeight.empty(), preset.name + ": weights can be disabled");
    }
    // The cathedral decays with two slopes at 1 kHz: the coupled volumes ring on.
    auto settings = sdnPresetSettings(SdnPreset::CathedralNeutral, 48000);
    settings.outputDiffusion.enabled = false;
    SdnNetwork network;
    std::string error;
    check(prepareSdnPreset(SdnPreset::CathedralNeutral, settings, network, error), error);
    const int frames = 48000 * 13;
    std::vector<double> input(std::size_t(frames) * network.sourceCount(), 0.), left(frames),
        right(frames);
    input[0] = 1;
    network.processBlock(input.data(), frames, left.data(), right.data());
    const auto metrics = analyseImpulseResponse(left, right, 48000);
    const auto &slope = metrics.bands[4].multiSlope;
    check(slope.detected && slope.lateSeconds > 1.1 * slope.earlySeconds,
          "Cathedral Neutral: double-slope decay at 1 kHz (" +
              std::to_string(slope.earlySeconds) + " / " + std::to_string(slope.lateSeconds) +
              " s)");
}

void testProcessAndReset() {
    SdnNetwork network;
    std::string error;
    const auto &preset = sdnPresetDefinition(SdnPreset::ChurchClear);
    check(prepareSdnPreset(SdnPreset::ChurchClear, sdnPresetSettings(preset.id, 48000), network,
                           error),
          error);
    std::mt19937 random(3);
    std::uniform_real_distribution<double> uniform(-1, 1);
    double peak = 0, sumLeft = 0, sumRight = 0;
    bool finite = true;
    for (int i = 0; i < 48000; ++i) {
        const double input = i < 4800 ? uniform(random) : 0.;
        double left = 0, right = 0;
        network.process(&input, left, right);
        finite &= std::isfinite(left) && std::isfinite(right);
        peak = std::max(peak, std::max(std::abs(left), std::abs(right)));
        sumLeft += left * left;
        sumRight += right * right;
    }
    check(finite, "SDN output is finite");
    check(peak > 1e-3 && peak < 100, "SDN output has a sensible level");
    check(sumLeft > 0 && sumRight > 0 && std::abs(sumLeft - sumRight) > 1e-9 * sumLeft,
          "left and right differ");
    network.reset();
    check(network.storedEnergy() == 0, "reset clears the network");
    const double silence = 0;
    double left = 0, right = 0;
    for (int i = 0; i < 1000; ++i)
        network.process(&silence, left, right);
    check(left == 0 && right == 0, "silent after reset");
}

constexpr double pi = 3.14159265358979323846;

// ISO 9613-2 table 2 (octave bands, nominal 63 Hz..8 kHz), dB/km.
void testAirAbsorption() {
    const double nominal[8] = {63, 125, 250, 500, 1000, 2000, 4000, 8000};
    const double table20c70[8] = {.1, .3, 1.1, 2.8, 5.0, 9.0, 22.9, 76.6};
    const double table10c70[8] = {.1, .4, 1.0, 1.9, 3.7, 9.7, 32.8, 117};
    SdnAtmosphere warm;
    warm.relativeHumidityPercent = 70;
    SdnAtmosphere cool = warm;
    cool.temperatureCelsius = 10;
    for (int b = 0; b < 8; ++b) {
        const double a = airAttenuationDbPerMetre(nominal[b], warm) * 1000;
        const double c = airAttenuationDbPerMetre(nominal[b], cool) * 1000;
        check(std::abs(a - table20c70[b]) < std::max(.05, .03 * table20c70[b]),
              "ISO 9613 20 C 70 % at " + std::to_string(nominal[b]) + " Hz: " +
                  std::to_string(a));
        check(std::abs(c - table10c70[b]) < std::max(.05, .03 * table10c70[b]),
              "ISO 9613 10 C 70 % at " + std::to_string(nominal[b]) + " Hz: " +
                  std::to_string(c));
    }
    const SdnAtmosphere standard; // 20 C, 50 %, 1013.25 hPa
    double previous = 0;
    for (double f : sdnBandCentres) {
        const double a = airAttenuationDbPerMetre(f, standard);
        check(a > previous, "air absorption rises with frequency");
        previous = a;
    }
    const auto gains = airAmplitudeGains(100, standard);
    check(std::abs(20 * std::log10(gains[7]) +
                   100 * airAttenuationDbPerMetre(8000, standard)) < 1e-9,
          "amplitude gain follows dB per metre and distance");
    SdnAtmosphere off;
    off.enabled = false;
    for (double g : airAmplitudeGains(100, off))
        check(g == 1, "disabled atmosphere is transparent");
    SdnAtmosphere thin = standard;
    thin.pressureHectopascal = 800;
    check(airAttenuationDbPerMetre(4000, thin) != airAttenuationDbPerMetre(4000, standard),
          "pressure is taken into account");
    std::string error;
    check(validateAtmosphere(standard, error), "default atmosphere is valid");
    check(std::abs(speedOfSound(20) - 343.2) < .1, "speed of sound at 20 C");
}

double dbOf(double x) {
    return 20 * std::log10(x);
}

// Smooth targets (surfaces, air, output gains) are met within 0.05 dB at the
// centres. An isolated band cannot be fully reached by octave-spaced shelves:
// `centreTolerance` is larger there, and the response must stay bounded.
void checkBandResponse(const SdnBandArray &targets, double rate, const std::string &label,
                       double centreTolerance = .05) {
    double errorDb = 0;
    const auto design = designBandFilter(targets, rate, &errorDb);
    check(errorDb < centreTolerance,
          label + ": centre error " + std::to_string(errorDb) + " dB");
    check(bandFilterStable(design), label + ": stable shelves");
    // Complete response: between two centres the magnitude stays within the
    // range of their targets, with a small tolerance for the shelf transitions.
    auto at = [&](double f) { return dbOf(bandFilterMagnitude(design, 2 * pi * f / rate)); };
    for (int b = 0; b + 1 < sdnBandCount; ++b) {
        const double low = std::min(dbOf(targets[b]), dbOf(targets[b + 1])) - 1;
        const double high = std::max(dbOf(targets[b]), dbOf(targets[b + 1])) + 1;
        for (int k = 1; k < 16; ++k) {
            const double f = sdnBandCentres[b] * std::pow(2., k / 16.);
            const double value = at(f);
            check(value >= low && value <= high,
                  label + ": response between bands at " + std::to_string(f) + " Hz: " +
                      std::to_string(value));
        }
    }
    for (double f : {10., 20., 40.})
        check(std::abs(at(f) - dbOf(targets[0])) < 1, label + ": response below 63 Hz");
    for (double f = 8000; f < rate / 2; f *= 1.2)
        check(std::abs(at(f) - dbOf(targets[7])) < 1, label + ": response above 8 kHz");
}

void testBandFilters() {
    for (double rate : {44100., 48000., 96000.}) {
        const std::string r = " at " + std::to_string(int(rate));
        checkBandResponse(uniformBands(.9), rate, "flat" + r);
        checkBandResponse({.97, .975, .98, .975, .97, .96, .93, .8}, rate, "stone + air" + r);
        checkBandResponse({.6, .55, .7, .85, .9, .96, .97, .98}, rate, "glass" + r);
        checkBandResponse({1, 1.4, 2, 1, .5, .7, 1.2, 1}, rate, "output gains" + r);
        checkBandResponse({.9, .9, .9, .9, .6, .9, .9, .9}, rate, "isolated band" + r, 1);
    }
    const auto flat = designBandFilter(uniformBands(1), 48000);
    check(flat.sectionCount == 0 && std::abs(flat.gain - 1) < 1e-12,
          "unity targets need no shelf");
    // Shelf extremes and stability.
    for (double gain : {-30., -6., 6., 30.})
        for (int j = 0; j < sdnShelfCount; ++j)
            check(biquadStable(designLowShelf(sdnBandCrossover(j), gain, 44100)),
                  "low shelf stable");
}

// Physical absorption: reflection amplitude sqrt(1 - alpha), exactly at the centres.
void testAbsorptionConversion() {
    const auto &preset = sdnPresetDefinition(SdnPreset::ChapelNeutral);
    SdnSettings settings = sdnPresetSettings(preset.id, 48000);
    settings.decayFit.enabled = false;
    settings.atmosphere.enabled = false;
    SdnNetwork network;
    std::string error;
    check(prepareSdnPreset(preset.id, settings, network, error), error);
    const auto &topology = network.topology();
    for (int line = 0; line < topology.lineCount(); ++line) {
        const auto &alpha = preset.geometry.nodes[topology.lineTarget(line)].absorption;
        for (int b = 0; b < sdnBandCount; ++b) {
            const double expected = std::sqrt(1 - alpha[b]);
            check(std::abs(network.lineBandTargets(line)[b] - expected) < 1e-12,
                  "energy absorption converted to amplitude");
            check(std::abs(dbOf(network.lineMagnitude(line, sdnBandCentres[b])) -
                           dbOf(expected)) < .05,
                  "line filter meets the surface reflection");
        }
    }
    // Air: same network with the atmosphere enabled loses more at 8 kHz on long lines.
    settings.atmosphere.enabled = true;
    SdnNetwork withAir;
    check(prepareSdnPreset(preset.id, settings, withAir, error), error);
    for (int line = 0; line < topology.lineCount(); ++line) {
        const double metres = withAir.linePhysicalLength(line) * 343 / 48000;
        const double expected = std::sqrt(1 - preset.geometry.nodes[topology.lineTarget(line)]
                                                  .absorption[7]) *
                                airAmplitudeGains(metres, SdnAtmosphere{})[7];
        check(std::abs(withAir.lineBandTargets(line)[7] - expected) < 1e-12,
              "air absorption over the line length");
    }
}

// Octave-band T20 of an impulse response (Schroeder integration, -5..-25 dB).
double measureT20(const std::vector<double> &response, double rate, double centre) {
    const double w = 2 * pi * centre / rate;
    const double alpha = std::sin(w) * std::sinh(std::log(2.) / 2 * w / std::sin(w));
    const double a0 = 1 + alpha;
    SdnBiquad filter;
    filter.c = {alpha / a0, 0, -alpha / a0, -2 * std::cos(w) / a0, (1 - alpha) / a0};
    SdnBiquad second = filter;
    std::vector<double> energy(response.size());
    for (std::size_t i = 0; i < response.size(); ++i) {
        const double y = second.tick(filter.tick(response[i]));
        energy[i] = y * y;
    }
    for (std::size_t i = energy.size() - 1; i-- > 0;)
        energy[i] += energy[i + 1];
    const double total = energy[0];
    double sx = 0, sy = 0, sxx = 0, sxy = 0;
    int count = 0;
    for (std::size_t i = 0; i < energy.size(); i += 16) {
        const double level = 10 * std::log10(energy[i] / total + 1e-300);
        if (level > -5 || level < -25)
            continue;
        const double t = i / rate;
        sx += t;
        sy += level;
        sxx += t * t;
        sxy += t * level;
        ++count;
    }
    const double slope = (count * sxy - sx * sy) / (count * sxx - sx * sx);
    return -60 / slope;
}

std::vector<double> impulseResponse(SdnNetwork &network, double seconds) {
    const int frames = int(seconds * network.sampleRate());
    std::vector<double> sources(frames * network.sourceCount(), 0.), left(frames), right(frames);
    sources[0] = 1;
    network.processBlock(sources.data(), frames, left.data(), right.data());
    for (int i = 0; i < frames; ++i)
        left[i] += right[i];
    return left;
}

// Every fit group (each volume on its own, openings closed) decays with its
// target in the energy model of the designed lines; `refined` compares with
// the refined fit targets instead of the requested ones.
void checkGroupFit(const SdnNetwork &network, const std::string &label, bool refined) {
    for (int group = 0; group < network.fitGroupCount(); ++group) {
        const auto predicted = network.predictedGroupRt60(group);
        const auto &target =
            refined ? network.refinedFitTargets(group) : network.groupTargets(group);
        for (int b = 0; b < sdnBandCount; ++b) {
            if (network.bandFitLimited(b, group))
                check(predicted[b] <= network.groupTargets(group)[b] * 1.02,
                      label + ": limited band never decays slower than requested");
            else
                check(std::abs(predicted[b] / target[b] - 1) < .02,
                      label + " (group " + std::to_string(group) + ", band " +
                          std::to_string(b) + ": " + std::to_string(predicted[b]) +
                          " s, target " + std::to_string(target[b]) + " s)");
            check(network.bandAbsorptionScale(b, group) >= 0, "absorption scale is never negative");
        }
    }
}

void testDecayFit() {
    for (auto id : {SdnPreset::ChapelNeutral, SdnPreset::ChurchNeutral, SdnPreset::CathedralNeutral}) {
        const auto &preset = sdnPresetDefinition(id);
        auto settings = sdnPresetSettings(id, 48000);
        settings.outputDiffusion.enabled = false;
        // The network property itself: it meets the decay it is asked for. The
        // calibrated fit input (target x rt60Scale) deliberately differs from
        // the target; its effect is measured by tools/sdn_calibration.
        settings.decayFit.rt60 = preset.rt60;
        SdnNetwork network;
        std::string error;
        check(prepareSdnPreset(id, settings, network, error), error);
        // The energy model reproduces the refined fit targets; the refinement
        // moved them to correct coherent low-frequency modes.
        checkGroupFit(network, preset.name + ": energy model", true);
        const auto predicted = network.predictedGroupRt60(network.referenceGroup());
        const double longest = *std::max_element(settings.decayFit.rt60.begin(), settings.decayFit.rt60.end());
        const auto response = impulseResponse(network, 1.2 * longest);
        for (int b = 0; b < sdnBandCount; ++b) {
            const double measured = measureT20(response, 48000, sdnBandCentres[b]);
            const double target = network.bandFitLimited(b) ? predicted[b] : settings.decayFit.rt60[b];
            check(std::abs(measured / target - 1) < .1,
                  preset.name + ": measured T20 at " + std::to_string(int(sdnBandCentres[b])) +
                      " Hz " + std::to_string(measured) + " s, target " +
                      std::to_string(target) + " s");
        }
    }
}

// Highest possible recursive gain (no absorption, no air, no fit): the
// passivity limit alone must keep the network bounded and decaying.
void testRecursiveStability(bool fractional) {
    auto preset = sdnPresetDefinition(SdnPreset::ChurchClear);
    for (auto &node : preset.geometry.nodes)
        node.absorption = uniformBands(0);
    const auto topology = buildOrFail(preset.nodeCount, preset.edges, "stability");
    SdnSettings settings;
    settings.atmosphere.enabled = false;
    settings.fractionalLineDelays = fractional;
    SdnNetwork network;
    std::string error;
    check(network.prepare(topology, preset.geometry, settings, error), error);
    for (int line = 0; line < topology.lineCount(); ++line)
        check(network.linePeakGain(line) <= .99999 * (1 + 1e-12), "worst-case line is passive");
    std::mt19937 random(11);
    std::uniform_real_distribution<double> uniform(-1, 1);
    const int frames = 48000;
    std::vector<double> input(frames), left(frames), right(frames);
    for (auto &x : input)
        x = uniform(random);
    network.processBlock(input.data(), frames, left.data(), right.data());
    std::fill(input.begin(), input.end(), 0.);
    // The first silent second moves energy from filter and all-pass states into
    // the lines; the reference is taken after it.
    network.processBlock(input.data(), frames, left.data(), right.data());
    double previous = network.storedEnergy();
    bool finite = true, decaying = true;
    for (int second = 0; second < 6; ++second) {
        std::fill(left.begin(), left.end(), 0.);
        std::fill(right.begin(), right.end(), 0.);
        network.processBlock(input.data(), frames, left.data(), right.data());
        for (int i = 0; i < frames; ++i)
            finite &= std::isfinite(left[i]) && std::isfinite(right[i]);
        const double energy = network.storedEnergy();
        decaying &= energy < previous * 1.0001;
        previous = energy;
    }
    const std::string label = fractional ? " (fractional)" : "";
    check(finite, "worst-case network stays finite" + label);
    check(decaying, "worst-case network never gains energy" + label);
}

// Correlated feeds add coherently. Check the maximum documented input count
// and diffuser gain under sustained excitation, followed by a long release.
void testCorrelatedSignals() {
    auto preset = sdnPresetDefinition(SdnPreset::CathedralNeutral);
    auto &geometry = preset.geometry;
    const auto sourcePosition = geometry.sources.front();
    geometry.sources.assign(maximumSdnSources, sourcePosition);
    const auto topology = buildOrFail(preset.nodeCount, preset.edges, "correlated excitation");
    for (int rate : {44100, 48000, 96000}) {
        auto settings = sdnPresetSettings(preset.id, rate);
        settings.diffusion.allpassGain = rate == 44100 ? -.949 : .949;
        settings.decayFit.enabled = false;
        SdnNetwork network;
        std::string error;
        if (!network.prepare(topology, geometry, settings, error)) {
            check(false, error);
            continue;
        }
        for (int line = 0; line < topology.lineCount(); ++line)
            check(std::abs(network.lineAllpassGain(line)) <= .95, "varied all-pass remains stable");

        constexpr int block = 512;
        constexpr double twoPi = 6.283185307179586;
        std::vector<double> input(block * maximumSdnSources);
        std::array<double, block> left{}, right{};
        std::mt19937 random(519);
        std::uniform_real_distribution<double> noise(-.1, .1);
        bool finite = true;
        double driven = 0., middleTail = 0., finalTail = 0., peak = 0.;
        for (int begin = 0; begin < 18 * rate; begin += block) {
            for (int i = 0; i < block; ++i) {
                const int frame = begin + i;
                double sample = 0.;
                if (frame == 0)
                    sample = .5;
                else if (frame < rate)
                    sample = .05; // DC tests the lower edge of the recursive filter.
                else if (frame < 2 * rate)
                    sample = .1 * std::sin(twoPi * 125 * frame / rate) +
                             .1 * std::sin(twoPi * 7900 * frame / rate);
                else if (frame < 3 * rate)
                    sample = noise(random);
                std::fill_n(input.data() + i * maximumSdnSources, maximumSdnSources, sample);
            }
            left.fill(0.);
            right.fill(0.);
            network.processBlock(input.data(), block, left.data(), right.data());
            for (int i = 0; i < block; ++i) {
                finite &= std::isfinite(left[i]) && std::isfinite(right[i]);
                peak = std::max({peak, std::abs(left[i]), std::abs(right[i])});
                const double energy = left[i] * left[i] + right[i] * right[i];
                if (begin < 4 * rate)
                    driven += energy;
                if (begin + i >= 8 * rate && begin + i < 9 * rate)
                    middleTail += energy;
                if (begin + i >= 17 * rate && begin + i < 18 * rate)
                    finalTail += energy;
            }
        }
        const auto label = std::to_string(rate) + " Hz, 16 correlated sources";
        check(finite && peak < 100., label + ": finite and bounded");
        const double dropDb = 10 * std::log10(finalTail / middleTail);
        std::cout << label << ": peak " << peak << ", tail drop " << dropDb << " dB\n";
        check(driven > 0. && middleTail > 0. && dropDb < -3.,
              label + ": late-window energy decays after release");
    }
}

// Block size must not change the output: random blocks equal one large block.
void testBlockContinuity() {
    const auto id = SdnPreset::ChurchNeutral;
    SdnNetwork whole, pieces, single;
    std::string error;
    const auto settings = sdnPresetSettings(id, 48000);
    check(prepareSdnPreset(id, settings, whole, error) &&
              prepareSdnPreset(id, settings, pieces, error) &&
              prepareSdnPreset(id, settings, single, error),
          error);
    std::mt19937 random(5);
    std::uniform_real_distribution<double> uniform(-1, 1);
    const int frames = 24000;
    std::vector<double> input(frames);
    for (int i = 0; i < frames; ++i)
        input[i] = i < 6000 ? uniform(random) : 0.;
    std::vector<double> l1(frames), r1(frames), l2(frames), r2(frames), l3(frames), r3(frames);
    whole.processBlock(input.data(), frames, l1.data(), r1.data());
    std::uniform_int_distribution<int> sizes(1, 700);
    for (int at = 0; at < frames;) {
        const int n = std::min(frames - at, sizes(random));
        pieces.processBlock(input.data() + at, n, l2.data() + at, r2.data() + at);
        at += n;
    }
    {
        organ::ScopedDenormals flush;
        for (int i = 0; i < frames; ++i)
            single.process(&input[i], l3[i], r3[i]);
    }
    bool same = true;
    for (int i = 0; i < frames; ++i)
        same &= l1[i] == l2[i] && r1[i] == r2[i] && l1[i] == l3[i] && r1[i] == r3[i];
    check(same, "output is independent of the block size");
}

void testSampleRates() {
    for (double rate : {44100., 48000., 88200., 96000., 192000.})
        for (auto id : allSdnPresets()) {
            const auto &preset = sdnPresetDefinition(id);
            SdnNetwork network;
            std::string error;
            auto settings = sdnPresetSettings(id, rate);
            settings.decayFit.refinementIterations = 0; // energy model only
            check(prepareSdnPreset(id, settings, network, error), preset.name + ": " + error);
            checkGroupFit(network,
                          preset.name + ": RT60 independent of the sample rate (" +
                              std::to_string(rate) + " Hz)",
                          false);
            check(std::isfinite(network.tailSeconds()) && network.tailSeconds() > settings.decayFit.rt60[3],
                  preset.name + ": tail");
            // Same physical length in seconds at every rate.
            const int line = 0;
            const double seconds =
                (network.lineTraversal(line)) / rate;
            const double expected = network.linePhysicalLength(line) / rate;
            check(std::abs(seconds - expected) <= .5 / rate + 1e-12, "delay scales with rate");
        }
}

void testOutputStage() {
    const int expectedStages[] = {1, 2, 2, 3, 3, 3, 4, 4}; // per family
    for (auto id : allSdnPresets()) {
        SdnNetwork network;
        std::string error;
        check(prepareSdnPreset(id, sdnPresetSettings(id, 48000), network, error), error);
        check(network.outputDiffuserStages() == expectedStages[int(sdnFamilyOf(id))],
              "diffuser stages");
        for (int stage = 0; stage < network.outputDiffuserStages(); ++stage)
            check(network.outputDiffuserDelay(0, stage) != network.outputDiffuserDelay(1, stage),
                  "left and right diffuser delays differ");
    }
    // Diffusers are all-pass: over the complete response they keep the energy.
    const auto id = SdnPreset::ChapelNeutral;
    auto on = sdnPresetSettings(id, 48000), off = on;
    off.outputDiffusion.enabled = false;
    SdnNetwork withDiffusers, without;
    std::string error;
    check(prepareSdnPreset(id, on, withDiffusers, error) &&
              prepareSdnPreset(id, off, without, error),
          error);
    check(without.outputDiffuserStages() == 0, "diffusers can be disabled completely");
    auto energyOf = [](SdnNetwork &network) {
        const int frames = int(6 * network.sampleRate());
        std::vector<double> sources(frames, 0.), left(frames), right(frames);
        sources[0] = 1;
        network.processBlock(sources.data(), frames, left.data(), right.data());
        double energy[2]{};
        for (int i = 0; i < frames; ++i) {
            energy[0] += left[i] * left[i];
            energy[1] += right[i] * right[i];
        }
        return std::array<double, 2>{energy[0], energy[1]};
    };
    const auto a = energyOf(withDiffusers), b = energyOf(without);
    for (int ear = 0; ear < 2; ++ear)
        check(std::abs(a[ear] / b[ear] - 1) < .005, "output diffusers keep the energy");

    // Output band gains: outside the loop, they shape the spectrum, not the decay.
    auto shaped = on;
    shaped.outputBandGains = {1, 1, 1, 1, 1, 1, .5, .25};
    SdnNetwork equalised;
    check(prepareSdnPreset(id, shaped, equalised, error), error);
    check(equalised.outputEqualised() && !withDiffusers.outputEqualised(), "band gains active");
    for (int band = 0; band < sdnBandCount; ++band)
        check(std::abs(dbOf(bandFilterMagnitude(equalised.outputDesign(),
                                                2 * pi * sdnBandCentres[band] / 48000)) -
                       dbOf(shaped.outputBandGains[band])) < .05,
              "output band gain at band " + std::to_string(band));
    const auto p1 = withDiffusers.predictedRt60(), p2 = equalised.predictedRt60();
    check(p1 == p2, "output band gains do not change the decay");
}

void testFractionalDelays() {
    const auto id = SdnPreset::ChapelNeutral;
    auto settings = sdnPresetSettings(id, 44100);
    settings.fractionalLineDelays = true;
    settings.decayFit.refinementIterations = 0; // energy model only
    SdnNetwork network;
    std::string error;
    check(prepareSdnPreset(id, settings, network, error), error);
    int interpolated = 0;
    for (int line = 0; line < network.topology().lineCount(); ++line) {
        const double f = network.lineFraction(line);
        interpolated += network.lineInterpolated(line);
        check(f == 0 || (f >= .01 && f <= .99), "interpolation only where needed");
        check(std::abs(network.lineTraversal(line) - network.linePhysicalLength(line)) < 1e-9 ||
                  (f == 0 && std::abs(network.lineTraversal(line) -
                                      network.linePhysicalLength(line)) <= .01 + 1e-9),
              "fractional delay follows the physical length");
        for (double frequency : {1000., 8000., 20000.})
            check(network.lineLoopMagnitude(line, frequency) <=
                      network.lineMagnitude(line, frequency) + 1e-15,
                  "interpolation only loses energy");
    }
    check(interpolated > 0, "some lines use interpolation");
    // The interpolation loss is part of the fit: the predicted decay still matches.
    checkGroupFit(network, "fit includes the interpolation loss", false);
}
} // namespace

// Directivity reshapes the unit-energy gains toward the axis; absolute delays
// keep the propagation time; all sources share one delay reference.
void testDirectivityAndDelays() {
    const auto &chapel = sdnPresetDefinition(SdnPreset::ChapelNeutral);
    SdnTopology topology = buildOrFail(chapel.nodeCount, chapel.edges, "chapel");
    SdnGeometry geometry = chapel.geometry;
    geometry.sources = {geometry.nodes[0].position, geometry.nodes[5].position};
    const auto omni = planPropagation(geometry, topology, 48000);
    // Point the left microphone (cardioid) at node 3.
    const Vec3 ear = geometry.listenerLeft, target = geometry.nodes[3].position;
    geometry.listenerDirectivity[0] = {std::atan2(target.y - ear.y, target.x - ear.x) * 180 /
                                           3.14159265358979323846,
                                       .5, .5};
    const auto shaped = planPropagation(geometry, topology, 48000);
    double energy = 0;
    for (double g : shaped.outputGains[0])
        energy += g * g;
    check(std::abs(energy - 1) < 1e-12, "directional output gains keep unit energy");
    check(shaped.outputGains[0][3] / omni.outputGains[0][3] >
              shaped.outputGains[0][0] / omni.outputGains[0][0] - 1e-12,
          "cardioid favours the node on its axis");
    check(shaped.outputGains[1] == omni.outputGains[1], "right ear unchanged");
    double nearest = 1e300;
    for (const auto &row : omni.injectionDelaySamples)
        for (double d : row)
            nearest = std::min(nearest, d);
    check(std::abs(nearest) < 1e-9, "sources share one delay reference");
    check(omni.injectionDelaySamples[0][0] < 1e-9 && omni.injectionDelaySamples[1][0] > 1,
          "second source keeps its extra distance");
    geometry.absoluteDelays = true;
    const auto absolute = planPropagation(geometry, topology, 48000);
    const double expected = distance(geometry.sources[1], geometry.nodes[0].position) * 48000 /
                            geometry.speedOfSound;
    check(std::abs(absolute.injectionDelaySamples[1][0] - expected) < 1e-9,
          "absolute injection delay is the propagation time");
    geometry.listenerDirectivity[1] = {0, 1.5, 0};
    std::string error;
    check(!validateGeometry(geometry, topology, error), "invalid directivity is rejected");
    geometry.listenerDirectivity[1] = {};
    geometry.sourceDirectivity = {SdnDirectivity{}};
    check(!validateGeometry(geometry, topology, error),
          "source directivity count must match the sources");
    geometry.sources.assign(maximumSdnSources + 1, Vec3{1, 1, 1});
    geometry.sourceDirectivity.clear();
    check(!validateGeometry(geometry, topology, error), "too many sources are rejected");
}

// Every preset fits rooms from 2 m to 80 m: scaling keeps volumes, openings and
// visibility, and the network prepares with sixteen sources (eight zones).
void testRoomPlacement() {
    const Vec3 sizes[] = {{2, 2, 2}, {80, 80, 35}, {6, 40, 12}, {40, 6, 3}, {12, 16, 5}};
    for (auto preset : allSdnPresets()) {
        for (const auto &size : sizes) {
            SdnRoomPlacement placement;
            placement.size = size;
            for (int s = 0; s < maximumSdnSources; ++s)
                placement.sources.push_back(
                    {size.x * (.1 + .05 * s), size.y * .1, std::min(3., size.z * .5)});
            placement.listener[0] = {size.x * .45, size.y * .6, std::min(1.6, size.z * .5)};
            placement.listener[1] = {size.x * .55, size.y * .6, std::min(1.6, size.z * .5)};
            placement.microphone[0] = {110, .5, .5};
            placement.microphone[1] = {70, .5, .5};
            auto settings = sdnPresetSettings(preset, 48000);
            settings.decayFit.enabled = false;
            settings.excludeFirstOrder = true;
            SdnNetwork network;
            std::string error;
            const std::string label = sdnPresetDefinition(preset).name + " in " +
                                      std::to_string(int(size.x)) + "x" +
                                      std::to_string(int(size.y)) + "x" +
                                      std::to_string(int(size.z));
            const bool ok = prepareSdnInRoom(preset, placement, settings, network, error);
            check(ok, label + ": " + error);
            if (!ok)
                continue;
            const auto geometry = sdnRoomGeometry(preset, placement, settings.atmosphere);
            for (const auto &volume : geometry.volumes)
                for (int axis = 0; axis < 3; ++axis)
                    check(volume.minimum[axis] >= -1e-9 && volume.maximum[axis] <= size[axis] + 1e-9,
                          label + ": volume inside the room box");
            // First order excluded: an impulse needs at least one line to reach the output.
            std::vector<double> sources(maximumSdnSources);
            sources[0] = 1;
            double left = 0, right = 0;
            network.process(sources.data(), left, right);
            std::fill(sources.begin(), sources.end(), 0.);
            std::size_t first = 0, shortestPath = ~std::size_t(0);
            for (int line = 0; line < network.topology().lineCount(); ++line)
                shortestPath = std::min(shortestPath, network.lineDelay(line));
            for (std::size_t n = 1; n < 20000 && !first; ++n) {
                double l = 0, r = 0;
                network.process(sources.data(), l, r);
                if (l != 0 || r != 0)
                    first = n;
            }
            check(left == 0 && right == 0 && first >= shortestPath,
                  label + ": no first-order output");
        }
    }
}

int main() {
    testTopology();
    testScattering();
    testPresets();
    testGeometryRejection();
    testSettingsRejection();
    testEnergyConservation(false);
    testEnergyConservation(true);
    testCoupledVolumes();
    testProcessAndReset();
    testAirAbsorption();
    testBandFilters();
    testAbsorptionConversion();
    testDecayFit();
    testRecursiveStability(false);
    testRecursiveStability(true);
    testCorrelatedSignals();
    testBlockContinuity();
    testSampleRates();
    testOutputStage();
    testFractionalDelays();
    testDirectivityAndDelays();
    testRoomPlacement();
    if (failures) {
        std::cerr << failures << " SDN check(s) failed\n";
        return 1;
    }
    std::cout << "SDN tests passed\n";
    return 0;
}
