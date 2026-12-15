// Offline comparison and block timing. Run without other benchmarks competing for CPU.
#include "OrganDocument.h"
#include "OrganEngine.h"
#include "ScopedDenormals.h"
#include "sdn/SdnPresets.h"
#include "sdn/SdnProfile.h"
#include "sdn/SdnRoomMetrics.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <random>
#include <sstream>
#include <stdexcept>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#endif

namespace {
using namespace organ;
using namespace organ::sdn;
using Clock = std::chrono::steady_clock;
using Json = nlohmann::json;
constexpr int internalRate = 48000;
constexpr int rates[] = {44100, 48000, 96000};
constexpr int blocks[] = {64, 128, 256, 512, 1024};
constexpr int loads[] = {32, 64, 128, 256, 512, 1024};
constexpr int nodeCounts[] = {6, 8, 10, 12, 16};
constexpr double pi = 3.14159265358979323846;

std::unique_ptr<Engine> load(const std::string &bank) {
    std::istringstream input(bank);
    return Engine::load(input);
}

// Every document loads with the SDN; the shared FDN reference is selected here.
std::unique_ptr<Engine> loadFdn(const std::string &bank) {
    auto engine = load(bank);
    if (!engine->selectLateReverb(LateReverbModel::SharedFdn))
        throw std::runtime_error("Could not select the FDN reference");
    return engine;
}

struct Instrument {
    explicit Instrument(const std::filesystem::path &path)
        : path(path), acoustics(authoredAcoustics(path)), room(Json::parse(acoustics.room)) {
        room["sdn_space"] = "chapel_neutral";
        room["sdn_decay"] = "room";
        room["diffusion"] = .75;
        room["rt60_bands"] = uniformBands(2);
        room["band_gain_db"] = uniformBands(0);
    }
    std::string bank(bool allpass) const {
        auto settings = room;
        settings["sdn_line_allpass"] = allpass ? -1 : 0;
        settings["sdn_output_allpass_stages"] = allpass ? -1 : 0;
        StopRanks ranks;
        return compileDocument(path, internalRate, ranks, {settings.dump(), acoustics.zones});
    }
    std::filesystem::path path;
    AcousticOverrides acoustics;
    Json room;
};

template<class Render, class Verify>
void timeBlocks(std::ostream &csv, int rate, int block, Render render, Verify verify) {
    constexpr int repetitions = 100;
    for (int i = 0; i < 4; ++i)
        render();
    std::array<double, repetitions> times{};
    const double budgetUs = 1e6 * block / rate;
    for (double &us : times) {
        const auto start = Clock::now();
        render();
        us = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        verify();
    }
    std::sort(times.begin(), times.end());
    const double mean = std::accumulate(times.begin(), times.end(), 0.) / repetitions;
    const auto percentile = [&](double p) { return times[int(std::ceil(repetitions * p)) - 1]; };
    csv << mean << ',' << times.back() << ',' << percentile(.95) << ',' << percentile(.99)
        << ',' << std::count_if(times.begin(), times.end(), [&](double us) { return us > budgetUs; })
        << ',' << budgetUs << ',' << 100 * mean / budgetUs << ',' << repetitions << '\n';
}

struct Key {
    int division, note, pipes;
};

struct Registration {
    Engine::KeyMasks keys{};
    Engine::StopMask stops{};
};

std::array<Registration, std::size(loads)> exactRegistrations(Engine &engine) {
    constexpr int maximum = loads[std::size(loads) - 1];
    std::array<Registration, std::size(loads)> registrations{};
    Engine::StopMask stops;
    for (std::size_t i = 0; i < engine.stops().size(); ++i)
        stops.set(i);
    // Prefer the full registration. Reduce it only when the mixture ranks
    // prevent an exact count with the full set of stops.
    for (int stopCount = int(engine.stops().size()); stopCount > 0; --stopCount) {
        engine.reset();
        engine.setDirectRegistration({}, stops);
        std::vector<Key> keys;
        int previous = 0;
        for (int offset = 0; offset < 128; ++offset) {
            const int note = (48 + offset) % 128;
            for (int d = 0; d < int(engine.divisions().size()); ++d) {
                engine.noteOnDivision(d, note);
                const int now = engine.activePipes();
                if (now > previous)
                    keys.push_back({d, note, now - previous});
                previous = now;
            }
        }
        // Subset sum on measured physical pipes, including the actual mixture ranks and compass.
        std::array<int, maximum + 1> lastKey;
        lastKey.fill(-1);
        lastKey[0] = -2;
        for (int k = 0; k < int(keys.size()); ++k)
            for (int total = maximum; total >= keys[k].pipes; --total)
                if (lastKey[total] == -1 && lastKey[total - keys[k].pipes] != -1)
                    lastKey[total] = k;
        for (std::size_t n = 0; n < std::size(loads); ++n) {
            auto &registration = registrations[n];
            if (registration.stops.any() || lastKey[loads[n]] < 0)
                continue;
            registration.stops = stops;
            for (int total = loads[n]; total > 0;) {
                const auto key = keys[lastKey[total]];
                registration.keys[key.division][key.note / 64] |= std::uint64_t(1) << (key.note % 64);
                total -= key.pipes;
            }
        }
        if (std::all_of(registrations.begin(), registrations.end(),
                        [](const auto &registration) { return registration.stops.any(); }))
            break;
        stops.reset(stopCount - 1);
    }
    engine.reset();
    for (std::size_t n = 0; n < std::size(loads); ++n)
        if (registrations[n].stops.none())
            throw std::runtime_error("Instrument cannot activate exactly " + std::to_string(loads[n]) +
                                     " pipes with the tested registrations");
    return registrations;
}

void disableCouplers(Engine &engine) {
    for (int i = 0; i < int(engine.divisions().size()); ++i)
        for (int j = 0; j < int(engine.divisions().size()); ++j)
            if (i != j)
                engine.setCoupler(i, j, false);
}

std::size_t processPrivateBytes() noexcept {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS_EX memory{};
    if (K32GetProcessMemoryInfo(GetCurrentProcess(),
                                reinterpret_cast<PROCESS_MEMORY_COUNTERS *>(&memory),
                                sizeof(memory)))
        return memory.PrivateUsage;
#endif
    return 0;
}

void engineBench(const Instrument &instrument, std::ostream &csv, int onlyRate, int onlyPipes) {
    const auto bank = instrument.bank(true);
    const auto drySdnBank = instrument.bank(false);
    auto fdn = load(bank);
    disableCouplers(*fdn);
    const auto registrations = exactRegistrations(*fdn);
    fdn.reset();
    csv << "mode,output_hz,frames,pipes,process_private_bytes,mean_us,max_us,p95_us,p99_us,misses,budget_us,"
           "one_core_budget_pct,blocks\n";
    for (const std::string mode : {"bypass", "fdn", "sdn_no_allpass", "sdn_allpass"}) {
        auto engine = mode.find("sdn_") == 0 ? load(mode == "sdn_no_allpass" ? drySdnBank : bank)
                                             : loadFdn(bank);
        disableCouplers(*engine);
        engine->setWetDb(-6);
        engine->setReverbBypass(mode == "bypass");
        if (mode.find("sdn_") == 0 &&
            !engine->selectLateReverb(LateReverbModel::ScatteringDelayNetwork))
            throw std::runtime_error("Could not prepare benchmark SDN");
        for (int rate : rates) {
            if (onlyRate && rate != onlyRate)
                continue;
            if (!engine->setOutputRate(rate))
                throw std::runtime_error("Could not configure output rate");
            for (std::size_t n = 0; n < std::size(loads); ++n) {
                if (onlyPipes && loads[n] != onlyPipes)
                    continue;
                engine->reset();
                engine->setDirectRegistration(registrations[n].keys, registrations[n].stops);
                if (engine->activePipes() != loads[n])
                    throw std::runtime_error("Physical pipe count differs from target");
                std::vector<float> left(rate / 10), right(rate / 10);
                engine->render(left.data(), right.data(), int(left.size()));
                const auto privateBytes = processPrivateBytes();
                for (int block : blocks) {
                    csv << mode << ',' << rate << ',' << block << ',' << loads[n] << ','
                        << privateBytes << ',';
                    timeBlocks(csv, rate, block,
                               [&] { engine->render(left.data(), right.data(), block); },
                               [&] {
                                   for (int i = 0; i < block; ++i)
                                       if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                                           throw std::runtime_error("Nonfinite organ output");
                               });
                    csv.flush();
                }
            }
        }
    }
}

#ifdef ORGAN_SDN_PROFILE
void stageProfile(const Instrument &instrument, std::ostream &csv) {
    constexpr const char *names[] = {"synthesis_and_mix", "early", "late", "injection",
                                     "delays_and_line_allpass", "absorption", "scattering",
                                     "reception", "output_allpass", "pipe_synthesis", "pipe_mix"};
    static_assert(std::size(names) == static_cast<int>(profile::Stage::Count));
    const auto bank = instrument.bank(true);
    for (const std::string mode : {"fdn", "sdn"}) {
        auto engine = mode == "fdn" ? loadFdn(bank) : load(bank);
        disableCouplers(*engine);
        const auto registrations = exactRegistrations(*engine);
        if (mode == "sdn" && !engine->selectLateReverb(LateReverbModel::ScatteringDelayNetwork))
            throw std::runtime_error("Could not prepare SDN for profiling");
        engine->setWetDb(-6);
        for (std::size_t n = 0; n < std::size(loads); ++n) {
            engine->reset();
            engine->setDirectRegistration(registrations[n].keys, registrations[n].stops);
            if (engine->activePipes() != loads[n])
                throw std::runtime_error("Physical pipe count differs from target");
            std::array<float, 256> left{}, right{};
            for (int block = 0; block < 50; ++block)
                engine->render(left.data(), right.data(), int(left.size()));
            profile::counters = {};
            profile::counters.enabled = true;
            for (int block = 0; block < 100; ++block)
                engine->render(left.data(), right.data(), int(left.size()));
            profile::counters.enabled = false;
            for (std::size_t stage = 0; stage < std::size(names); ++stage) {
                const auto &c = profile::counters.stage[stage];
                if (c.frames) {
                    const auto id = static_cast<profile::Stage>(stage);
                    const bool perEar = id == profile::Stage::Reception ||
                                        id == profile::Stage::OutputAllpass;
                    const bool perPipe = id == profile::Stage::PipeSynthesis ||
                                         id == profile::Stage::PipeMix;
                    csv << mode << ',' << loads[n] << ',' << names[stage] << ','
                        << (perEar ? 2 : 1) * c.nanoseconds / c.frames << ','
                        << (perPipe ? "pipe_frame" : "frame") << ',' << c.observations << '\n';
                }
            }
            csv.flush();
        }
    }
}
#endif

struct Layout {
    explicit Layout(int nodes) {
        std::vector<SdnEdge> edges;
        for (int i = 0; i < nodes; ++i) {
            const double angle = 2 * pi * i / nodes;
            geometry.nodes.push_back({{6 + 5.7 * std::cos(angle), 9 + 8.6 * std::sin(angle),
                                       .4 + .53 * ((7 * i) % 9)},
                                      -1, i % 3 == 0 ? materials::woodPanelling : materials::stone});
            edges.push_back({i, (i + 1) % nodes});
            edges.push_back({i, (i + 2) % nodes});
        }
        std::string error;
        if (!SdnTopology::build(nodes, edges, topology, error))
            throw std::runtime_error(error);
        geometry.absoluteDelays = true;
        geometry.sources = {{4.2, 2.8, 2.7}};
        geometry.listenerLeft = {5.7, 11.6, 1.65};
        geometry.listenerRight = {6.1, 11.6, 1.65};
    }
    SdnTopology topology;
    SdnGeometry geometry;
};

void prepare(SdnNetwork &network, const Layout &layout, int rate, bool line, bool output,
             const SdnBandArray &decay = uniformBands(2)) {
    SdnSettings settings;
    settings.sampleRate = rate;
    settings.diffusion.enabled = line;
    settings.outputDiffusion.enabled = output;
    settings.excludeFirstOrder = true;
    settings.decayFit.enabled = true;
    settings.decayFit.rt60 = decay;
    std::string error;
    if (!network.prepare(layout.topology, layout.geometry, settings, error))
        throw std::runtime_error(error);
}

void networkBench(std::ostream &csv) {
    csv << "nodes,lines,rate_hz,frames,sources,line_allpass,output_allpass,sdn_bytes,"
           "mean_us,max_us,p95_us,p99_us,misses,budget_us,one_core_budget_pct,blocks\n";
    for (int nodes : nodeCounts) {
        for (int rate : rates) {
            for (int sources : {1, 8, 16}) {
                Layout layout(nodes);
                for (int s = 1; s < sources; ++s)
                    layout.geometry.sources.push_back({2. + .53 * s, 2. + .15 * s, 2.5});
                for (int mode = 0; mode < 3; ++mode) {
                    const bool line = mode >= 1, output = mode == 2;
                    SdnNetwork network;
                    prepare(network, layout, rate, line, output);
                    for (int block : blocks) {
                        std::mt19937 generator(4312);
                        std::uniform_real_distribution<double> noise(-.1, .1);
                        std::vector<double> input(std::size_t(block) * sources), left(block), right(block);
                        std::generate(input.begin(), input.end(), [&] { return noise(generator); });
                        network.reset();
                        csv << nodes << ',' << layout.topology.lineCount() << ',' << rate << ','
                            << block << ',' << sources << ',' << line << ',' << output << ','
                            << network.allocatedBytes() << ',';
                        timeBlocks(csv, rate, block,
                                   [&] {
                                       std::fill(left.begin(), left.end(), 0.);
                                       std::fill(right.begin(), right.end(), 0.);
                                       network.processBlock(input.data(), block, left.data(), right.data());
                                   },
                                   [&] {
                                       for (int i = 0; i < block; ++i)
                                           if (!std::isfinite(left[i]) || !std::isfinite(right[i]))
                                               throw std::runtime_error("Nonfinite network output");
                                   });
                    }
                }
            }
        }
        csv.flush();
    }
}

struct Response {
    explicit Response(int frames) : left(frames), right(frames) {}
    std::vector<double> left, right;
};

void saveResponse(const std::filesystem::path &file, const Response &response, double gain) {
    std::ofstream out(file, std::ios::binary);
    for (std::size_t i = 0; i < response.left.size(); ++i) {
        const float samples[] = {float(gain * response.left[i]), float(gain * response.right[i])};
        out.write(reinterpret_cast<const char *>(samples), sizeof(samples));
    }
    if (!out)
        throw std::runtime_error("Could not write acoustic response");
}

SdnImpulseMetrics metrics(const Response &response) {
    for (std::size_t i = 0; i < response.left.size(); ++i)
        if (!std::isfinite(response.left[i]) || !std::isfinite(response.right[i]))
            throw std::runtime_error("Nonfinite impulse response");
    return analyseImpulseResponse(response.left, response.right, internalRate);
}

double printMetrics(std::ostream &csv, const std::string &label, const SdnImpulseMetrics &m,
                    double referenceEnergy) {
    if (!(m.energy > 0) || !(referenceEnergy > 0) ||
        std::any_of(m.bands.begin(), m.bands.end(), [](const auto &band) { return !band.t20.valid; }))
        throw std::runtime_error("Impulse lacks a valid octave decay range");
    const double gain = std::sqrt(referenceEnergy / m.energy);
    csv << label << ',' << gain << ',' << m.peak * gain << ',' << m.onset * 1e3 / internalRate
        << ',' << m.mixingTime * 1e3 << ',' << m.lateCorrelationMaximum << ','
        << m.broadband.c80 << ',' << m.broadband.edt.seconds;
    for (const auto &band : m.bands)
        csv << ',' << band.t20.seconds;
    csv << '\n';
    return gain;
}

void acousticBench(const Instrument &instrument, const std::filesystem::path &directory,
                   std::ostream &csv) {
    constexpr int frames = 5 * internalRate;
    csv << "model,match_gain,normalized_peak,onset_ms,mixing_ms,late_correlation,c80_db,edt_s,"
           "t20_63,t20_125,t20_250,t20_500,t20_1000,t20_2000,t20_4000,t20_8000\n";
    auto referenceInstrument = instrument;
    auto decayTarget = uniformBands(2);
    decayTarget.back() = 1.4; // Within the attainable limit of the SDN air model at 8 kHz.
    auto &room = referenceInstrument.room;
    room["rt60_bands"] = decayTarget;
    room["mic_l"] = room["mic_r"] = "Omni";
    room["stereo"] = 1.;
    room["predelay"] = 0.;
    auto engine = loadFdn(referenceInstrument.bank(true));
    engine->setAcousticBalanceDb(-80, -80, 0);
    engine->setMonitorWet(1);
    std::vector<double> input(std::size_t(frames) * 2 * engine->zoneCount());
    std::vector<double> interleaved(2 * frames);
    engine->renderMonitor(input.data(), internalRate, interleaved.data());
    input[0] = 1.;
    engine->renderMonitor(input.data(), frames, interleaved.data());
    Response reference(frames);
    for (int i = 0; i < frames; ++i) {
        reference.left[i] = interleaved[2 * i];
        reference.right[i] = interleaved[2 * i + 1];
    }
    const auto fdn = metrics(reference);
    printMetrics(csv, "fdn_allpass", fdn, fdn.energy);
    constexpr double listeningGain = .5;
    saveResponse(directory / "fdn_allpass.f32", reference, listeningGain);
    SdnBandArray decay{};
    for (int i = 0; i < sdnBandCount; ++i)
        decay[i] = fdn.bands[i].t20.seconds;
    for (int nodes : nodeCounts) {
        Layout layout(nodes);
        const double width = room.at("width"), depth = room.at("depth"), height = room.at("height");
        layout.geometry = scaleGeometry(layout.geometry, {width, depth, height});
        const auto zone = Json::parse(instrument.acoustics.zones).front();
        layout.geometry.sources = {{zone.at("x"), zone.at("y"), zone.at("z")}};
        const double angle = double(room.at("pair_angle")) * pi / 180.;
        const double spacing = double(room.at("spacing")) * .5;
        const double x = double(room.at("mx")) * width, y = double(room.at("my")) * depth;
        const double z = std::clamp(double(room.at("mz")), .05, height - .05);
        const double dx = std::cos(angle) * spacing, dy = std::sin(angle) * spacing;
        layout.geometry.listenerLeft = {std::clamp(x - dx, .05, width - .05),
                                        std::clamp(y - dy, .05, depth - .05), z};
        layout.geometry.listenerRight = {std::clamp(x + dx, .05, width - .05),
                                         std::clamp(y + dy, .05, depth - .05), z};
        for (bool allpass : {false, true}) {
            SdnNetwork network;
            prepare(network, layout, internalRate, allpass, allpass, decay);
            Response response(frames);
            std::vector<double> impulse(frames);
            impulse[0] = 1.;
            network.processBlock(impulse.data(), frames, response.left.data(), response.right.data());
            const std::string label = "sdn_" + std::to_string(nodes) + (allpass ? "_allpass" : "_bare");
            const double gain = printMetrics(csv, label, metrics(response), fdn.energy);
            saveResponse(directory / (label + ".f32"), response, listeningGain * gain);
        }
    }
}
} // namespace

int main(int argc, char **argv) {
    try {
        if (argc < 4 || argc > 6) {
            std::cerr << "Usage: sdn_audit instrument.organ.json output_directory "
                         "engine|network|acoustic|profile [engine_rate [pipes]]\n";
            return 2;
        }
        const auto directory = std::filesystem::u8path(argv[2]);
        const std::string mode = argv[3];
        const int onlyRate = argc >= 5 ? std::stoi(argv[4]) : 0;
        if (argc >= 5 && (mode != "engine" ||
                          std::find(std::begin(rates), std::end(rates), onlyRate) == std::end(rates)))
            throw std::runtime_error("Engine rate must be 44100, 48000 or 96000");
        const int onlyPipes = argc == 6 ? std::stoi(argv[5]) : 0;
        if (argc == 6 && std::find(std::begin(loads), std::end(loads), onlyPipes) == std::end(loads))
            throw std::runtime_error("Pipe count must be 32, 64, 128, 256, 512 or 1024");
        std::filesystem::create_directories(directory);
        std::string name = onlyRate ? mode + "_" + std::to_string(onlyRate) : mode;
        if (onlyPipes)
            name += "_" + std::to_string(onlyPipes);
        std::ofstream csv(directory / (name + ".csv"));
        csv << std::setprecision(9);
        if (mode == "engine")
            engineBench(Instrument(std::filesystem::u8path(argv[1])), csv, onlyRate, onlyPipes);
        else if (mode == "network")
            networkBench(csv);
        else if (mode == "acoustic")
            acousticBench(Instrument(std::filesystem::u8path(argv[1])), directory, csv);
#ifdef ORGAN_SDN_PROFILE
        else if (mode == "profile") {
            csv << "mode,pipes,stage,ns_per_unit,unit,observations\n";
            stageProfile(Instrument(std::filesystem::u8path(argv[1])), csv);
        }
#endif
        else
            throw std::runtime_error("Unknown audit mode or profiling build required");
        if (!csv)
            throw std::runtime_error("Could not write audit CSV");
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
