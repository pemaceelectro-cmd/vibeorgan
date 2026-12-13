// Offline calibration and measurement of the SDN presets.
//
// For every preset, every measurement source and every microphone pair, the
// tool renders the SDN impulse response with absolute propagation delays and
// adds the direct sound (10 / r relative to the direct sound at 10 m, with air
// absorption over r). The decay targets come from the preset (Eyring with air
// absorption) and are met by the network's own decay fit when it is prepared.
// The tool then fits two values per preset, shared by all positions:
//   - the output gain g of the SDN, and
//   - the first-order weight f (SdnSettings::firstOrderGain),
// so that the early (0-80 ms) and late energies in the 500 Hz and 1 kHz
// octaves match Barron's revised theory for the target T, the volume and each
// source-microphone distance (C80 and late level jointly). The response with
// weight f is exactly y0 + f (y1 - y0), from renders with f = 0 and f = 1.
// Finally it measures every response (ISO 3382-1 parameters, bass and treble
// ratios, echo density, mixing time, correlation, levels, multi-slope decay),
// checks the Clear / Neutral / Warm orderings of every family and writes a
// JSON report and, on request, the calibration table compiled into the
// library. Targets are never changed to fit the measurements.
//
// Usage: sdn_calibrate [--report file.json] [--table SdnPresetCalibration.inc]
//                      [--only key[,key...]] [--strict]
#include "sdn/SdnPresets.h"
#include "sdn/SdnRoomMetrics.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {
using namespace organ::sdn;
using Json = nlohmann::ordered_json;

constexpr double sampleRate = 48000;
constexpr int midBands[] = {3, 4}; // 500 Hz and 1 kHz
const char *characterNames[] = {"Clear", "Neutral", "Warm"};
const char *familyNames[] = {"Studio", "Small Room", "Chamber", "Concert Hall",
                             "Large Hall", "Chapel", "Church", "Cathedral"};

double round3(double x) {
    return std::isfinite(x) ? std::round(x * 1000) / 1000 : 0.;
}
Json bandsJson(const SdnBandArray &a) {
    Json j = Json::array();
    for (double x : a)
        j.push_back(round3(x));
    return j;
}

// One rendered source-microphone combination.
struct Response {
    int source = 0, pair = 0;
    double distance = 0; // mean of the two microphones
    long onset = 0;
    std::vector<double> direct[2], y0[2], y1[2];
};

// Sums for the energy of d + g (a + f b) in a window, per band.
struct WindowSums {
    double dd = 0, da = 0, db = 0, aa = 0, ab = 0, bb = 0;
    double energy(double g, double f) const {
        return dd + 2 * g * (da + f * db) + g * g * (aa + 2 * f * ab + f * f * bb);
    }
};
struct FitTerm {
    WindowSums early, late;
    double c80Target = 0, lateTarget = 0; // dB, late energy of both microphones
};

std::vector<double> airFiltered(double distance, std::size_t length, std::size_t delay,
                                double gain, const SdnAtmosphere &air) {
    SdnBandFilter filter;
    filter.load(designBandFilter(airAmplitudeGains(distance, air), sampleRate));
    std::vector<double> out(length);
    for (std::size_t i = delay; i < length; ++i)
        out[i] = filter.tick(i == delay ? gain : 0.);
    return out;
}

// Band-filtered direct sound, y0 and y1 - y0 for both microphones.
using BandSignals = std::vector<double>[3][2];

WindowSums sums(const BandSignals &cache, std::size_t from, std::size_t to) {
    WindowSums s;
    for (int ear = 0; ear < 2; ++ear) {
        const auto &x = cache[0][ear], &y = cache[1][ear], &z = cache[2][ear];
        for (std::size_t i = from; i < std::min(to, x.size()); ++i) {
            s.dd += x[i] * x[i];
            s.da += x[i] * y[i];
            s.db += x[i] * z[i];
            s.aa += y[i] * y[i];
            s.ab += y[i] * z[i];
            s.bb += z[i] * z[i];
        }
    }
    return s;
}

struct Fit {
    double gain = 1, firstOrder = 1, residualDb = 0;
};

double objective(const std::vector<FitTerm> &terms, double g, double f) {
    double error = 0;
    for (const auto &t : terms) {
        const double early = t.early.energy(g, f), late = t.late.energy(g, f);
        if (!(late > 0) || !(early > 0))
            return 1e300;
        const double c80 = 10 * std::log10(early / late);
        const double level = 10 * std::log10(late);
        error += (c80 - t.c80Target) * (c80 - t.c80Target) +
                 (level - t.lateTarget) * (level - t.lateTarget);
    }
    return error;
}

Fit fitGains(const std::vector<FitTerm> &terms) {
    Fit best;
    double bestError = 1e300;
    for (int fi = 0; fi <= 400; fi += 4)
        for (int gi = -600; gi <= 600; gi += 10) {
            const double f = fi / 100., g = std::pow(10., gi / 200.);
            const double e = objective(terms, g, f);
            if (e < bestError) {
                bestError = e;
                best.gain = g;
                best.firstOrder = f;
            }
        }
    // Local refinement.
    double stepF = .04, stepG = .05; // f, dB / 20 * 10
    for (int round = 0; round < 60; ++round) {
        bool moved = false;
        for (int df = -1; df <= 1; ++df)
            for (int dg = -1; dg <= 1; ++dg) {
                const double f = std::clamp(best.firstOrder + df * stepF, 0., 4.);
                const double g = best.gain * std::pow(10., dg * stepG / 20);
                const double e = objective(terms, g, f);
                if (e < bestError - 1e-12) {
                    bestError = e;
                    best.gain = g;
                    best.firstOrder = f;
                    moved = true;
                }
            }
        if (!moved) {
            stepF /= 2;
            stepG /= 2;
        }
    }
    best.residualDb = std::sqrt(bestError / (2 * terms.size()));
    return best;
}

Json fitJson(const SdnRegression &f) {
    return {{"valid", f.valid},          {"seconds", round3(f.seconds)},
            {"slopeDbPerSecond", round3(f.slope)}, {"interceptDb", round3(f.intercept)},
            {"r2", std::round(f.r2 * 1e5) / 1e5}, {"nonLinearityPerMille", round3(f.nonLinearity)}};
}

// Reverberation time of a band: T30, else T20, else none (invalid band).
double bandRt(const SdnBandMetrics &b, std::string &source) {
    if (b.t30.valid) {
        source = "T30";
        return b.t30.seconds;
    }
    if (b.t20.valid) {
        source = "T20";
        return b.t20.seconds;
    }
    source = "none";
    return 0;
}

struct PresetSummary {
    SdnBandArray rt60{};
    double bassRatio = 0, trebleRatio = 0, c80Mid = 0, c80MidTarget = 0;
    std::vector<double> c80PerCombination;
};

} // namespace

int run(int argc, char **argv) {
    std::string reportPath = "sdn_calibration_report.json", tablePath;
    std::vector<std::string> only;
    bool strict = false;
    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--report" && i + 1 < argc)
            reportPath = argv[++i];
        else if (arg == "--table" && i + 1 < argc)
            tablePath = argv[++i];
        else if (arg == "--only" && i + 1 < argc) {
            std::stringstream list(argv[++i]);
            for (std::string key; std::getline(list, key, ',');)
                only.push_back(key);
        } else if (arg == "--strict")
            strict = true;
        else {
            std::cerr << "Usage: sdn_calibrate [--report file.json] [--table file.inc] "
                         "[--only key,...] [--strict]\n";
            return 2;
        }
    }
    const SdnAtmosphere air; // 20 degrees C, 50 %, 101.325 kPa
    const double c = speedOfSound(air.temperatureCelsius);
    Json report;
    report["generator"] = "VibeOrganPlugins/tools/sdn_calibration/sdn_calibrate";
    report["sampleRate"] = sampleRate;
    report["atmosphere"] = {{"temperatureCelsius", air.temperatureCelsius},
                            {"relativeHumidityPercent", air.relativeHumidityPercent},
                            {"pressureHectopascal", air.pressureHectopascal}};
    report["conventions"] = {
        {"targets", "Eyring with air absorption (ISO 9613-1, 4mV) from the preset volume, node "
                    "surfaces and treated materials; with coupled volumes, per volume with its "
                    "openings closed, and the target is that of volume 0; C80 and late level "
                    "from Barron's revised theory at each source-microphone distance"},
        {"calibration", "per preset: decay fit input scaled per band until the measured "
                        "reverberation time (mean of all positions) meets the target (two "
                        "corrections); then output gain and first-order weight, least squares on "
                        "C80 and late level in the 500 Hz and 1 kHz octaves over all positions"},
        {"bands", "octaves 63 Hz to 8 kHz, two cascaded RBJ band-pass sections"},
        {"decayCurve", "Schroeder integration from the direct sound, truncation compensated "
                       "with the energy of the last 50 ms and the T20 slope"},
        {"validity", "EDT needs 20 dB of decay range, T20 35 dB, T30 45 dB; RT60 is T30, else "
                     "T20, else the band is invalid"},
        {"nonLinearity", "xi = 1000 (1 - r^2) per mille, as commonly quoted for ISO 3382-2 Annex B "
                         "(standard text not checked)"},
        {"echoDensity", "Abel and Huang normalised echo density, 20 ms Hann window, left "
                        "microphone; mixing time = first time it reaches 1"},
        {"correlation", "normalised cross-correlation of the two microphones, zero lag and "
                        "largest magnitude within +-1 ms, before and after 80 ms"},
        {"multiSlope", "two independent least-squares lines on the decay curve from -10 dB; "
                       "detected when the late slope is 15 % longer and the residual halves"},
        {"characters", "design conventions, not standard categories"}};
    report["presets"] = Json::array();
    std::vector<PresetSummary> summaries(sdnPresetCount);
    std::vector<char> measured(sdnPresetCount, 0);
    std::vector<SdnPresetCalibration> table(sdnPresetCount);
    for (int i = 0; i < sdnPresetCount; ++i)
        table[i] = sdnPresetDefinition(SdnPreset(i)).calibration;
    int failures = 0;

    for (auto id : allSdnPresets()) {
        const auto &def = sdnPresetDefinition(id);
        if (!only.empty() && std::find(only.begin(), only.end(), def.key) == only.end())
            continue;
        const auto started = std::chrono::steady_clock::now();
        SdnTopology topology;
        std::string error;
        if (!SdnTopology::build(def.nodeCount, def.edges, topology, error)) {
            std::cerr << def.name << ": " << error << '\n';
            return 1;
        }
        const double longest = *std::max_element(def.rt60.begin(), def.rt60.end());
        const std::size_t length = std::size_t((1.15 * longest + .6) * sampleRate);
        std::vector<Response> responses;
        Json network;
        // Render every source and microphone pair, with the decay fit input
        // def.rt60 x scale, and f = 1 and f = 0.
        auto render = [&](const SdnBandArray &scale) {
            responses.clear();
            network = Json::array();
            for (int p = 0; p < int(def.measurementPairs.size()); ++p) {
                auto geometry = def.geometry;
                geometry.sources = def.measurementSources;
                geometry.listenerLeft = def.measurementPairs[p].left;
                geometry.listenerRight = def.measurementPairs[p].right;
                geometry.absoluteDelays = true;
                geometry.speedOfSound = c;
                auto settings = sdnPresetSettings(id, sampleRate);
                settings.atmosphere = air;
                settings.firstOrderGain = 1;
                for (int b = 0; b < sdnBandCount; ++b)
                    settings.decayFit.rt60[b] = std::clamp(def.rt60[b] * scale[b], .05, 30.);
                SdnNetwork sdn;
                if (!sdn.prepare(topology, geometry, settings, error))
                    return false;
                Json fit = {{"pair", p}, {"bandAbsorptionScale", Json::array()},
                            {"bandFitLimited", Json::array()},
                            {"fitInput", bandsJson(settings.decayFit.rt60)},
                            {"refinedFitTargets", bandsJson(sdn.refinedFitTargets())},
                            {"predictedRt60", bandsJson(sdn.predictedRt60())}};
                for (int b = 0; b < sdnBandCount; ++b) {
                    fit["bandAbsorptionScale"].push_back(round3(sdn.bandAbsorptionScale(b)));
                    fit["bandFitLimited"].push_back(sdn.bandFitLimited(b));
                }
                network.push_back(fit);
                const int sources = sdn.sourceCount();
                std::vector<double> input(length * sources), left(length), right(length);
                for (int s = 0; s < sources; ++s) {
                    Response r;
                    r.source = s;
                    r.pair = p;
                    const Vec3 ears[2] = {geometry.listenerLeft, geometry.listenerRight};
                    double nearest = 1e300;
                    for (int ear = 0; ear < 2; ++ear) {
                        const double d = distance(def.measurementSources[s], ears[ear]);
                        nearest = std::min(nearest, d);
                        r.distance += d / 2;
                        r.direct[ear] = airFiltered(
                            d, length, std::size_t(std::lround(d / c * sampleRate)), 10 / d, air);
                    }
                    r.onset = std::lround(nearest / c * sampleRate);
                    for (double f : {1., 0.}) {
                        sdn.reset();
                        sdn.setFirstOrderGain(f);
                        std::fill(input.begin(), input.end(), 0.);
                        std::fill(left.begin(), left.end(), 0.);
                        std::fill(right.begin(), right.end(), 0.);
                        input[s] = 1;
                        sdn.processBlock(input.data(), int(length), left.data(), right.data());
                        (f == 1 ? r.y1 : r.y0)[0] = left;
                        (f == 1 ? r.y1 : r.y0)[1] = right;
                    }
                    responses.push_back(std::move(r));
                }
            }
            return true;
        };
        // Joint fit of the output gain and the first-order weight.
        std::vector<FitTerm> terms;
        auto fitResponses = [&] {
            terms.clear();
            for (const auto &r : responses)
                for (int band : midBands) {
                    BandSignals cache;
                    for (int ear = 0; ear < 2; ++ear) {
                        std::vector<double> difference(length);
                        for (std::size_t i = 0; i < length; ++i)
                            difference[i] = r.y1[ear][i] - r.y0[ear][i];
                        cache[0][ear] =
                            sdnOctaveBand(r.direct[ear], sampleRate, sdnBandCentres[band]);
                        cache[1][ear] = sdnOctaveBand(r.y0[ear], sampleRate, sdnBandCentres[band]);
                        cache[2][ear] = sdnOctaveBand(difference, sampleRate, sdnBandCentres[band]);
                    }
                    const std::size_t split =
                        std::size_t(r.onset) + std::size_t(.08 * sampleRate);
                    FitTerm term;
                    term.early = sums(cache, std::size_t(r.onset), split);
                    term.late = sums(cache, split, length);
                    const auto barron = barronEnergies(r.distance, def.rt60[band], def.volume);
                    term.c80Target = barron.c80();
                    // Two microphones: twice the energy of one.
                    term.lateTarget = 10 * std::log10(2 * barron.late);
                    terms.push_back(term);
                }
            return fitGains(terms);
        };
        auto combined = [&](const Response &r, const Fit &fit, int ear) {
            std::vector<double> out(length);
            for (std::size_t i = 0; i < length; ++i)
                out[i] = r.direct[ear][i] +
                         fit.gain * (r.y0[ear][i] + fit.firstOrder * (r.y1[ear][i] - r.y0[ear][i]));
            return out;
        };
        // Decay calibration: correct the fit input until the measured
        // reverberation time (T30, else T20, mean of all positions) meets the
        // target; two corrections, then the final render.
        SdnBandArray scale = uniformBands(1);
        Fit fit;
        Json decayPasses = Json::array();
        constexpr int passes = 3;
        for (int pass = 0; pass < passes; ++pass) {
            if (!render(scale)) {
                std::cerr << def.name << ": " << error << '\n';
                return 1;
            }
            fit = fitResponses();
            if (pass == passes - 1)
                break;
            SdnBandArray sum{}, count{};
            for (const auto &r : responses) {
                const auto m = analyseImpulseResponse(combined(r, fit, 0), combined(r, fit, 1),
                                                      sampleRate, r.onset);
                for (int b = 0; b < sdnBandCount; ++b) {
                    std::string source;
                    const double t = bandRt(m.bands[b], source);
                    if (t > 0) {
                        sum[b] += t;
                        count[b] += 1;
                    }
                }
            }
            Json measuredRt = Json::array();
            for (int b = 0; b < sdnBandCount; ++b) {
                const double mean = count[b] > 0 ? sum[b] / count[b] : 0;
                measuredRt.push_back(round3(mean));
                if (mean > 0)
                    // Within 0.8..1.25: beyond, the eight-band line filters no longer
                    // follow (steep treble contrasts in long spaces); the remaining
                    // error is reported, not hidden.
                    scale[b] = std::clamp(scale[b] * def.rt60[b] / mean, .8, 1.25);
            }
            decayPasses.push_back({{"pass", pass}, {"measuredRt60", measuredRt},
                                   {"nextScale", bandsJson(scale)}});
        }
        table[int(id)] = {20 * std::log10(fit.gain), fit.firstOrder, scale};

        // Measurements with the fitted values.
        Json measurements = Json::array();
        PresetSummary summary;
        std::array<std::vector<double>, sdnBandCount> rtValues;
        std::vector<std::string> invalid;
        int multiSlopes = 0, multiSlopeEvaluated = 0;
        double c80Sum = 0, c80TargetSum = 0, edtMid = 0, d50Mid = 0, mixing = 0, lateCorr = 0;
        int mixingCount = 0;
        for (const auto &r : responses) {
            std::vector<double> out[2], sdnOnly[2];
            for (int ear = 0; ear < 2; ++ear) {
                out[ear].resize(length);
                sdnOnly[ear].resize(length);
                for (std::size_t i = 0; i < length; ++i) {
                    sdnOnly[ear][i] =
                        fit.gain * (r.y0[ear][i] + fit.firstOrder * (r.y1[ear][i] - r.y0[ear][i]));
                    out[ear][i] = r.direct[ear][i] + sdnOnly[ear][i];
                }
            }
            const auto m = analyseImpulseResponse(out[0], out[1], sampleRate, r.onset);
            double sdnPeak = 0, sdnEnergy = 0;
            for (int ear = 0; ear < 2; ++ear)
                for (double x : sdnOnly[ear]) {
                    sdnPeak = std::max(sdnPeak, std::abs(x));
                    sdnEnergy += x * x;
                }
            Json bands = Json::array();
            SdnBandArray rt{}, edt{};
            for (int b = 0; b < sdnBandCount; ++b) {
                const auto &bm = m.bands[b];
                std::string source;
                rt[b] = bandRt(bm, source);
                edt[b] = bm.edt.valid ? bm.edt.seconds : 0;
                if (rt[b] > 0)
                    rtValues[b].push_back(rt[b]);
                else
                    invalid.push_back(std::to_string(int(sdnBandCentres[b])) + " Hz, source " +
                                      std::to_string(r.source) + ", pair " +
                                      std::to_string(r.pair));
                const auto barron = barronEnergies(r.distance, def.rt60[b], def.volume);
                Json band = {{"centreHz", sdnBandCentres[b]},
                             {"rt60", round3(rt[b])},
                             {"rt60From", source},
                             {"rt60Target", round3(def.rt60[b])},
                             {"rt60ErrorPercent",
                              rt[b] > 0 ? Json(round3(100 * (rt[b] / def.rt60[b] - 1))) : Json()},
                             {"edt", fitJson(bm.edt)},
                             {"t20", fitJson(bm.t20)},
                             {"t30", fitJson(bm.t30)},
                             {"dynamicRangeDb", round3(bm.dynamicRangeDb)},
                             {"c80", round3(bm.c80)},
                             {"c80Target", round3(barron.c80())},
                             {"c80Error", round3(bm.c80 - barron.c80())},
                             {"d50", round3(bm.d50)}};
                if (bm.multiSlope.evaluated)
                    band["multiSlope"] = {{"detected", bm.multiSlope.detected},
                                          {"earlySeconds", round3(bm.multiSlope.earlySeconds)},
                                          {"lateSeconds", round3(bm.multiSlope.lateSeconds)},
                                          {"breakDb", round3(bm.multiSlope.breakDb)},
                                          {"singleResidual", round3(bm.multiSlope.singleResidual)},
                                          {"doubleResidual", round3(bm.multiSlope.doubleResidual)}};
                bands.push_back(band);
            }
            for (int b : {2, 3, 4}) {
                const auto &ms = m.bands[b].multiSlope;
                multiSlopeEvaluated += ms.evaluated;
                multiSlopes += ms.detected;
            }
            const double c80 = (m.bands[3].c80 + m.bands[4].c80) / 2;
            const double c80Target = (barronEnergies(r.distance, def.rt60[3], def.volume).c80() +
                                      barronEnergies(r.distance, def.rt60[4], def.volume).c80()) /
                                     2;
            summary.c80PerCombination.push_back(c80);
            c80Sum += c80;
            c80TargetSum += c80Target;
            edtMid += (edt[3] + edt[4]) / 2;
            d50Mid += (m.bands[3].d50 + m.bands[4].d50) / 2;
            lateCorr += m.lateCorrelation;
            if (m.mixingTime >= 0) {
                mixing += m.mixingTime;
                ++mixingCount;
            }
            Json density = Json::array();
            for (std::size_t i = 0; i < m.echoDensity.size() && i <= 300; i += 10)
                density.push_back(round3(m.echoDensity[i]));
            measurements.push_back(
                {{"source", r.source},
                 {"pair", r.pair},
                 {"distance", round3(r.distance)},
                 {"bands", bands},
                 {"broadband",
                  {{"edt", fitJson(m.broadband.edt)},
                   {"t20", fitJson(m.broadband.t20)},
                   {"t30", fitJson(m.broadband.t30)},
                   {"c80", round3(m.broadband.c80)},
                   {"d50", round3(m.broadband.d50)}}},
                 {"bassRatio", rt[1] > 0 && rt[2] > 0 ? Json(round3(sdnBassRatio(rt))) : Json()},
                 {"trebleRatio", rt[5] > 0 && rt[6] > 0 ? Json(round3(sdnTrebleRatio(rt))) : Json()},
                 {"c80Mid", round3(c80)},
                 {"c80MidTarget", round3(c80Target)},
                 {"edtMid", round3((edt[3] + edt[4]) / 2)},
                 {"d50Mid", round3((m.bands[3].d50 + m.bands[4].d50) / 2)},
                 {"echoDensityEvery10ms", density},
                 {"echoDensityMaximum", round3(m.echoDensityMaximum)},
                 {"mixingTimeSeconds", m.mixingTime >= 0 ? Json(round3(m.mixingTime)) : Json()},
                 {"earlyCorrelation", round3(m.earlyCorrelation)},
                 {"earlyCorrelationMaximum", round3(m.earlyCorrelationMaximum)},
                 {"lateCorrelation", round3(m.lateCorrelation)},
                 {"lateCorrelationMaximum", round3(m.lateCorrelationMaximum)},
                 {"peakDb", round3(20 * std::log10(m.peak))},
                 {"energyDb", round3(10 * std::log10(m.energy))},
                 {"sdnPeakDb", round3(20 * std::log10(sdnPeak))},
                 {"sdnEnergyDb", round3(10 * std::log10(sdnEnergy))}});
        }
        const double n = double(responses.size());
        Json rtError = Json::array();
        for (int b = 0; b < sdnBandCount; ++b) {
            double sum = 0;
            for (double x : rtValues[b])
                sum += x;
            summary.rt60[b] = rtValues[b].empty() ? 0 : sum / rtValues[b].size();
            rtError.push_back(summary.rt60[b] > 0
                                  ? Json(round3(100 * (summary.rt60[b] / def.rt60[b] - 1)))
                                  : Json());
        }
        summary.bassRatio = sdnBassRatio(summary.rt60);
        summary.trebleRatio = sdnTrebleRatio(summary.rt60);
        summary.c80Mid = c80Sum / n;
        summary.c80MidTarget = c80TargetSum / n;
        summaries[int(id)] = summary;
        measured[int(id)] = 1;
        const double seconds =
            std::chrono::duration<double>(std::chrono::steady_clock::now() - started).count();
        report["presets"].push_back(
            {{"key", def.key},
             {"name", def.name},
             {"family", familyNames[int(def.family)]},
             {"character", characterNames[int(def.character)]},
             {"volumeM3", round3(def.volume)},
             {"surfaceM2", round3(def.surface)},
             {"nodes", def.nodeCount},
             {"connections", def.edges.size()},
             {"treatment",
              {{"lowFrequency", def.treatment.lowFrequency},
               {"broadband", def.treatment.broadband},
               {"treble", def.treatment.treble},
               {"mass", def.treatment.mass}}},
             {"targets",
              {{"rt60", bandsJson(def.rt60)},
               {"bassRatio", round3(sdnBassRatio(def.rt60))},
               {"trebleRatio", round3(sdnTrebleRatio(def.rt60))}}},
             {"calibration",
              {{"outputGainDb", round3(20 * std::log10(fit.gain))},
               {"firstOrderGain", round3(fit.firstOrder)},
               {"residualDb", round3(fit.residualDb)},
               {"terms", terms.size()},
               {"rt60Scale", bandsJson(scale)},
               {"decayPasses", decayPasses}}},
             {"network", network},
             {"summary",
              {{"rt60", bandsJson(summary.rt60)},
               {"rt60ErrorPercent", rtError},
               {"invalidBands", invalid},
               {"bassRatio", round3(summary.bassRatio)},
               {"trebleRatio", round3(summary.trebleRatio)},
               {"c80Mid", round3(summary.c80Mid)},
               {"c80MidTarget", round3(summary.c80MidTarget)},
               {"edtMid", round3(edtMid / n)},
               {"d50Mid", round3(d50Mid / n)},
               {"mixingTimeSeconds", mixingCount ? Json(round3(mixing / mixingCount)) : Json()},
               {"lateCorrelation", round3(lateCorr / n)},
               {"multiSlopeDetected", multiSlopes},
               {"multiSlopeEvaluated", multiSlopeEvaluated}}},
             {"measurements", measurements},
             {"seconds", round3(seconds)}});
        std::cout << std::fixed << std::setprecision(2) << std::left << std::setw(22) << def.name
                  << " g " << std::setw(7) << 20 * std::log10(fit.gain) << " dB  f "
                  << std::setw(5) << fit.firstOrder << " res " << std::setw(5) << fit.residualDb
                  << " | T mid " << (summary.rt60[3] + summary.rt60[4]) / 2 << " (target "
                  << (def.rt60[3] + def.rt60[4]) / 2 << ")  BR " << summary.bassRatio << " ("
                  << sdnBassRatio(def.rt60) << ")  TR " << summary.trebleRatio << " ("
                  << sdnTrebleRatio(def.rt60) << ")  C80 " << summary.c80Mid << " ("
                  << summary.c80MidTarget << ")  invalid " << invalid.size() << "  multi "
                  << multiSlopes << '/' << multiSlopeEvaluated << "  " << seconds << " s\n";
    }

    // Orderings within each family, on the measured values.
    report["orderChecks"] = Json::array();
    for (int family = 0; family < sdnFamilyCount; ++family) {
        const int base = family * sdnCharacterCount;
        if (!measured[base] || !measured[base + 1] || !measured[base + 2])
            continue;
        const auto &clear = summaries[base], &neutral = summaries[base + 1],
                   &warm = summaries[base + 2];
        const bool bass = warm.bassRatio > neutral.bassRatio && neutral.bassRatio > clear.bassRatio;
        const bool treble =
            clear.trebleRatio > neutral.trebleRatio && neutral.trebleRatio > warm.trebleRatio;
        const bool clarity = clear.c80Mid > neutral.c80Mid && neutral.c80Mid > warm.c80Mid;
        int positions = 0, ordered = 0;
        for (std::size_t k = 0; k < clear.c80PerCombination.size(); ++k) {
            ++positions;
            ordered += clear.c80PerCombination[k] > neutral.c80PerCombination[k] &&
                       neutral.c80PerCombination[k] > warm.c80PerCombination[k];
        }
        failures += !bass + !treble + !clarity;
        report["orderChecks"].push_back(
            {{"family", familyNames[family]},
             {"bassRatio",
              {{"clear", round3(clear.bassRatio)}, {"neutral", round3(neutral.bassRatio)},
               {"warm", round3(warm.bassRatio)}, {"warmAboveNeutralAboveClear", bass}}},
             {"trebleRatio",
              {{"clear", round3(clear.trebleRatio)}, {"neutral", round3(neutral.trebleRatio)},
               {"warm", round3(warm.trebleRatio)}, {"clearAboveNeutralAboveWarm", treble}}},
             {"c80Mid",
              {{"clear", round3(clear.c80Mid)}, {"neutral", round3(neutral.c80Mid)},
               {"warm", round3(warm.c80Mid)}, {"clearAboveNeutralAboveWarm", clarity},
               {"orderedPositions", ordered}, {"positions", positions}}}});
        std::cout << familyNames[family] << ": bass ratio " << (bass ? "ordered" : "NOT ordered")
                  << ", treble ratio " << (treble ? "ordered" : "NOT ordered") << ", C80 "
                  << (clarity ? "ordered" : "NOT ordered") << " (" << ordered << '/' << positions
                  << " positions)\n";
    }
    report["orderFailures"] = failures;

    std::ofstream(reportPath) << report.dump(1) << '\n';
    std::cout << "Report: " << reportPath << '\n';
    if (!tablePath.empty()) {
        std::ofstream out(tablePath, std::ios::binary);
        out << "// Generated by tools/sdn_calibration (sdn_calibrate --table). Do not edit by "
               "hand.\n// One entry per preset, in SdnPreset order: {output gain dB, first-order "
               "gain, RT60 fit scale per band}.\n";
        out << std::setprecision(6);
        for (int i = 0; i < sdnPresetCount; ++i) {
            out << '{' << table[i].outputGainDb << ", " << table[i].firstOrderGain << ", {";
            for (int b = 0; b < sdnBandCount; ++b)
                out << (b ? ", " : "") << table[i].rt60Scale[b];
            out << "}}, // " << sdnPresetKeys[i] << '\n';
        }
        std::cout << "Calibration table: " << tablePath << '\n';
    }
    return strict && failures ? 1 : 0;
}

int main(int argc, char **argv) {
    try {
        return run(argc, argv);
    } catch (const std::exception &e) {
        std::cout.flush();
        std::cerr << "sdn_calibrate: " << e.what() << '\n';
        return 1;
    }
}
