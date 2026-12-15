// Jet-drive benchmark (docs/jet_drive/BENCHMARK_RESULTS.md, 07_GEOMETRY.md): the original
// flue loop (jet_drive = 0) and the jet drive (jet_drive = 1) with its legacy ("jet") and
// impedance ("impedance") mouth coupling in the same Release binary, so the hardware,
// compiler and engine around the pipes are identical.
//
//   organ_jet_benchmark engine organ.json out.csv [rates] [buffers] [pipes] [repeats]
//       Full engine, flue stops only, room reverberation bypassed, one render thread.
//       Per block: wall time of Engine::render. Scenarios on one timeline: simultaneous
//       attacks, steady state, tremulant, wind pressure changes (reservoir pumping),
//       fast reattacks, releases.
//   organ_jet_benchmark pipe voice.voice.organ... > out.csv
//       Single pipe, per native frame: full tick and physical core of both models,
//       compile time, delay memory.
//   organ_jet_benchmark memory organ.json
//       Working set after loading the organ, both models.
#include "OrganDocument.h"
#include "OrganEngine.h"
#include "OrganSchema.h"
#include "ScopedDenormals.h"
#include "dsp/PipeModel.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <numeric>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <psapi.h>
#pragma comment(lib, "psapi.lib")
#endif

using Clock = std::chrono::steady_clock;
using Json = nlohmann::json;
namespace fs = std::filesystem;

namespace {
std::size_t workingSet() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters)))
        return counters.WorkingSetSize;
#endif
    return 0;
}

void raisePriority() {
#ifdef _WIN32
    SetPriorityClass(GetCurrentProcess(), HIGH_PRIORITY_CLASS);
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_HIGHEST);
#endif
}

Json readJson(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    if (!in)
        throw std::runtime_error("Cannot open " + path.string());
    std::string text((std::istreambuf_iterator<char>(in)), {});
    if (text.size() >= 3 && text.compare(0, 3, "\xEF\xBB\xBF") == 0)
        text.erase(0, 3);
    return Json::parse(text);
}

// Every flue voice of the organ on one model (0: original loop, 1: jet drive).
// The example organs have no wind supply: one shared reservoir with the defaults of
// python/wind_supply.py (default_wind, enabled), so key changes move the pressure.
fs::path withModel(const Json &organ, int jet, const std::string &tag) {
    Json doc = organ;
    if (!doc.contains("wind_supply") || doc["wind_supply"].is_null()) {
        Json mapping = Json::object();
        for (auto it = doc.at("compasses").begin(); it != doc.at("compasses").end(); ++it)
            mapping[it.key()] = 0;
        doc["wind_supply"] = {{"enabled", true},
                              {"division_reservoirs", mapping},
                              {"reservoirs", Json::array({{{"nominal_pa", 750.},
                                                           {"capacity_cm2", 40.},
                                                           {"droop", .04},
                                                           {"recovery_seconds", .18}}})}};
    }
    for (auto &entry : doc.at("stops"))
        for (auto &v : entry.at("stop").at("voices")) {
            auto &voice = v.at("voice");
            if (voice.at("type") != "flue")
                continue;
            if (jet)
                voice["character"]["jet_drive"] = 1;
            else if (voice.contains("character")) {
                voice["character"].erase("jet_drive");
                if (voice["character"].empty())
                    voice.erase("character");
            }
        }
    const auto path = fs::temp_directory_path() / ("vo_jet_bench_" + tag + ".organ.json");
    std::ofstream(path, std::ios::binary) << doc.dump();
    return path;
}

struct Stats {
    double mean = 0, p95 = 0, p99 = 0, p999 = 0, max = 0;
    int blocks = 0, overruns = 0;
};

Stats stats(std::vector<double> t, double budget) {
    Stats s;
    if (t.empty())
        return s;
    std::sort(t.begin(), t.end());
    auto q = [&](double p) { return t[std::min(t.size() - 1, std::size_t(p * (t.size() - 1) + .5))]; };
    s.mean = std::accumulate(t.begin(), t.end(), 0.) / t.size();
    s.p95 = q(.95), s.p99 = q(.99), s.p999 = q(.999), s.max = t.back();
    s.blocks = int(t.size());
    s.overruns = int(std::count_if(t.begin(), t.end(), [&](double x) { return x > budget; }));
    return s;
}

// Keys and stops giving about `target` sounding pipes: single-rank flue stops, keys added
// round-robin over the divisions from C3 upwards. One stop below 64 pipes.
struct Layout {
    std::vector<int> stops;
    std::vector<std::pair<int, int>> keys;
    int pipes = 0;
};

Layout layout(organ::Engine &engine, const Json &organ, int target) {
    std::vector<int> single;
    const auto &stops = organ.at("stops");
    for (int i = 0; i < int(stops.size()) && i < int(engine.stops().size()); ++i) {
        const auto &s = stops[i].at("stop");
        bool flue = true;
        for (const auto &v : s.at("voices"))
            flue &= v.at("voice").at("type") == "flue";
        std::size_t ranks = 0;
        for (const auto &section : s.at("sections"))
            ranks = std::max(ranks, section.at("pipes").size());
        if (flue && ranks == 1)
            single.push_back(i);
    }
    Layout l;
    if (target < 64) {
        // The first single-rank flue stop of the first division (a Principal 8' in the
        // example organs), keys from C3.
        for (int i : single)
            if (engine.stops()[i].division == 0) {
                l.stops = {i};
                break;
            }
    } else
        l.stops = single;
    engine.reset();
    for (int i = 0; i < int(engine.stops().size()); ++i)
        engine.setStop(i, std::find(l.stops.begin(), l.stops.end(), i) != l.stops.end());
    const int divisions = int(engine.divisions().size());
    std::vector<int> next(divisions);
    for (int d = 0; d < divisions; ++d)
        next[d] = std::max(48, engine.divisions()[d].low);
    bool added = true;
    while (added && engine.activePipes() < target) {
        added = false;
        for (int d = 0; d < divisions && engine.activePipes() < target; ++d) {
            if (next[d] > engine.divisions()[d].high)
                continue;
            const int before = engine.activePipes();
            engine.noteOnDivision(d, next[d]);
            if (engine.activePipes() > target) {
                engine.noteOffDivision(d, next[d]);
                engine.reset();
                for (auto [dd, n] : l.keys)
                    engine.noteOnDivision(dd, n);
                next[d] = 999;
                continue;
            }
            if (engine.activePipes() > before)
                l.keys.emplace_back(d, next[d]), added = true;
            ++next[d];
            added = true;
        }
    }
    l.pipes = engine.activePipes();
    engine.reset();
    return l;
}

// Full registration: every stop drawn, a six-note chord on each manual (C3 E3 G3 C4 E4 G4)
// and two notes on the pedal (the last division), within the compasses.
Layout fullLayout(organ::Engine &engine) {
    Layout l;
    engine.reset();
    for (int i = 0; i < int(engine.stops().size()); ++i) {
        engine.setStop(i, true);
        l.stops.push_back(i);
    }
    const int divisions = int(engine.divisions().size());
    for (int d = 0; d < divisions; ++d) {
        const auto chord = d + 1 == divisions ? std::vector<int>{36, 43}
                                              : std::vector<int>{48, 52, 55, 60, 64, 67};
        for (int n : chord)
            if (n >= engine.divisions()[d].low && n <= engine.divisions()[d].high) {
                engine.noteOnDivision(d, n);
                l.keys.emplace_back(d, n);
            }
    }
    l.pipes = engine.activePipes();
    engine.reset();
    return l;
}

struct Recorder {
    std::map<std::string, std::vector<double>> times;
    double windMin = 1e9, windMax = -1e9;
    int maxActive = 0, maxReleasing = 0;
    bool finite = true;
};

void render(organ::Engine &e, Recorder &rec, const char *scenario, std::vector<float> &l,
            std::vector<float> &r, int frames, double seconds) {
    const int blocks = std::max(1, int(std::lround(seconds * e.sampleRate() / frames)));
    for (int b = 0; b < blocks; ++b) {
        const auto start = Clock::now();
        e.render(l.data(), r.data(), frames);
        const double us = std::chrono::duration<double, std::micro>(Clock::now() - start).count();
        if (scenario)
            rec.times[scenario].push_back(us);
        for (int i = 0; i < frames; ++i)
            rec.finite &= std::isfinite(l[i]) && std::isfinite(r[i]);
        rec.maxActive = std::max(rec.maxActive, e.activePipes());
        rec.maxReleasing = std::max(rec.maxReleasing, e.releasingPipes());
        for (int d = 0; d < int(e.divisions().size()); ++d) {
            rec.windMin = std::min(rec.windMin, e.windPressure(d));
            rec.windMax = std::max(rec.windMax, e.windPressure(d));
        }
    }
}

void keys(organ::Engine &e, const Layout &l, bool on, std::size_t from = 0, std::size_t step = 1) {
    for (std::size_t i = from; i < l.keys.size(); i += step)
        on ? e.noteOnDivision(l.keys[i].first, l.keys[i].second)
           : e.noteOffDivision(l.keys[i].first, l.keys[i].second);
}

void timeline(organ::Engine &e, const Layout &l, Recorder &rec, int frames) {
    std::vector<float> left(frames), right(frames);
    const int divisions = int(e.divisions().size());
    e.reset();
    for (int d = 0; d < divisions; ++d)
        e.setTremulant(d, 0, 0);
    render(e, rec, nullptr, left, right, frames, .05);
    keys(e, l, true);
    render(e, rec, "attack", left, right, frames, .3);
    render(e, rec, nullptr, left, right, frames, .7);
    render(e, rec, "steady", left, right, frames, 1.);
    for (int d = 0; d < divisions; ++d)
        e.setTremulant(d, 5.5, .5);
    render(e, rec, "tremulant", left, right, frames, 1.);
    for (int d = 0; d < divisions; ++d)
        e.setTremulant(d, 0, 0);
    render(e, rec, nullptr, left, right, frames, .3);
    // Wind pressure changes: half of the keys held, the other half repeated every
    // 150 ms (75 ms on, 75 ms off), so the reservoir load swings.
    for (int i = 0; i < 7; ++i) {
        keys(e, l, false, 1, 2);
        render(e, rec, "pressure", left, right, frames, .075);
        keys(e, l, true, 1, 2);
        render(e, rec, "pressure", left, right, frames, .075);
    }
    render(e, rec, nullptr, left, right, frames, .3);
    // Fast reattacks: every key released for 25 ms every 100 ms.
    for (int i = 0; i < 10; ++i) {
        keys(e, l, false);
        render(e, rec, "reattack", left, right, frames, .025);
        keys(e, l, true);
        render(e, rec, "reattack", left, right, frames, .075);
    }
    render(e, rec, nullptr, left, right, frames, .3);
    keys(e, l, false);
    render(e, rec, "release", left, right, frames, .8);
}

std::vector<int> listArg(const char *text, std::vector<int> fallback) {
    if (!text)
        return fallback;
    std::vector<int> out;
    std::stringstream ss(text);
    for (std::string item; std::getline(ss, item, ',');)
        out.push_back(std::stoi(item));
    return out;
}

// Models: the original loop, and the jet drive with the legacy and the impedance mouth
// coupling (docs/jet_drive/06_IMPEDANCE_COUPLING.md), compiled by the same binary.
struct Model {
    const char *name;
    int jet;
    organ::JetCoupling coupling;
};
constexpr Model models[] = {{"loop", 0, organ::JetCoupling::Impedance},
                            {"jet", 1, organ::JetCoupling::Legacy},
                            {"impedance", 1, organ::JetCoupling::Impedance}};

int engineMode(int argc, char **argv) {
    const fs::path organPath = fs::u8path(argv[2]);
    std::ofstream out(fs::u8path(argv[3]));
    const auto rates = listArg(argc > 4 ? argv[4] : nullptr, {44100, 48000, 96000});
    const auto buffers = listArg(argc > 5 ? argv[5] : nullptr, {64, 128, 256, 512});
    // A target of 0 is the full registration (fullLayout).
    const auto targets = listArg(argc > 6 ? argv[6] : nullptr, {1, 16, 64, 128, 256, 512});
    const int repeats = argc > 7 ? std::stoi(argv[7]) : 2;
    const Json organ = readJson(organPath);
    out << "model,rate,requested,pipes,buffer,scenario,blocks,mean_us,p95_us,p99_us,p999_us,"
           "max_us,budget_us,mean_pct,p99_pct,max_pct,overruns,max_active,max_releasing,"
           "wind_min,wind_max,finite,compile_ms,load_ms,working_set_mb\n"
        << std::setprecision(6);
    raisePriority();
    for (int rate : rates) {
        // Every model is loaded first, then measured in turn for each case, so that clock and
        // thermal drift affect them alike.
        struct Loaded {
            const Model *model;
            std::unique_ptr<organ::Engine> engine;
            double compileMs, loadMs, mb;
        };
        std::vector<Loaded> loaded;
        for (const auto &model : models) {
            const auto path = withModel(organ, model.jet, model.name);
            organ::setJetCoupling(model.coupling);
            const auto t0 = Clock::now();
            const auto bank = organ::compileDocument(path, rate);
            const double compileMs =
                std::chrono::duration<double, std::milli>(Clock::now() - t0).count();
            const auto ws0 = workingSet();
            const auto t1 = Clock::now();
            std::istringstream input(bank);
            auto engine = organ::Engine::load(input);
            const double loadMs = std::chrono::duration<double, std::milli>(Clock::now() - t1).count();
            const double mb = (double(workingSet()) - double(ws0)) / 1048576.;
            engine->prepareWorkers(1);
            engine->setReverbBypass(true);
            loaded.push_back({&model, std::move(engine), compileMs, loadMs, mb});
            fs::remove(path);
        }
        organ::setJetCoupling(organ::JetCoupling::Impedance);
        for (int target : targets)
            for (int frames : buffers)
                for (auto &l : loaded) {
                    auto &engine = *l.engine;
                    const auto lay = target ? layout(engine, organ, target) : fullLayout(engine);
                    Recorder rec;
                    for (int k = 0; k < repeats; ++k)
                        timeline(engine, lay, rec, frames);
                    const double budget = 1e6 * frames / rate;
                    for (const auto &[scenario, t] : rec.times) {
                        const auto s = stats(t, budget);
                        out << l.model->name << ',' << rate << ',' << target << ',' << lay.pipes
                            << ',' << frames << ',' << scenario << ',' << s.blocks << ','
                            << s.mean << ',' << s.p95 << ',' << s.p99 << ',' << s.p999 << ','
                            << s.max << ',' << budget << ',' << 100 * s.mean / budget << ','
                            << 100 * s.p99 / budget << ',' << 100 * s.max / budget << ','
                            << s.overruns << ',' << rec.maxActive << ',' << rec.maxReleasing
                            << ',' << rec.windMin << ',' << rec.windMax << ',' << rec.finite
                            << ',' << l.compileMs << ',' << l.loadMs << ',' << l.mb << '\n';
                    }
                    out.flush();
                    std::cerr << l.model->name << ' ' << rate << ' ' << lay.pipes << " pipes "
                              << frames << " frames\n";
                }
    }
    return 0;
}

// Single pipe: ns per native frame (full tick, physical core), both models.
int pipeMode(int argc, char **argv) {
    organ::ScopedDenormals denormals;
    raisePriority();
    std::cout << "voice,midi,frequency,factor,model,stage,ns_per_frame,compile_us,delay_bytes,"
                 "pipe_bytes,checksum\n"
              << std::setprecision(8);
    for (int a = 2; a < argc; ++a) {
        const Json j = readJson(fs::u8path(argv[a]));
        const auto kind = j.at("type").get<std::string>();
        if (kind != "flue")
            continue;
        const auto label = j.at("register").get<std::string>();
        std::vector<double> character(std::size(organ::schema::character));
        for (std::size_t i = 0; i < character.size(); ++i)
            character[i] = organ::schema::character[i].fallback;
        if (j.contains("character"))
            for (std::size_t i = 0; i < character.size(); ++i)
                character[i] = j["character"].value(organ::schema::character[i].name, character[i]);
        for (int midi : {36, 48, 60, 72, 84, 96, 108}) {
            const auto row = j.at("values").at(midi).get<std::vector<double>>();
            const double f = 440 * std::exp2((midi - 69) / 12.) * j.at("frequency_multiplier").get<double>();
            if (f < 20 || f > 21600)
                continue;
            for (const auto &model : models) {
                const int jet = model.jet;
                organ::setJetCoupling(model.coupling);
                auto c = character;
                for (std::size_t i = 0; i < c.size(); ++i)
                    if (std::string(organ::schema::character[i].name) == "jet_drive")
                        c[i] = jet;
                const auto t0 = Clock::now();
                std::string bytes;
                constexpr int compiles = 20;
                for (int k = 0; k < compiles; ++k)
                    bytes = organ::compilePipe(kind, row.data(), int(row.size()), f, c.data(), int(c.size()));
                const double compileUs =
                    std::chrono::duration<double, std::micro>(Clock::now() - t0).count() / compiles;
                auto prepare = [&]() {
                    std::istringstream stream(bytes);
                    organ::detail::Reader r{stream};
                    organ::detail::Pipe p;
                    p.read(r, 48000, 1, true, false, true, true);
                    p.gate = true;
                    p.rng = 12345;
                    p.seedWander();
                    return p;
                };
                auto p0 = prepare();
                const std::size_t delayBytes =
                    8 * (p0.bore.buf.size() + p0.jet.buf.size() + 2 * p0.jd.slots.size());
                constexpr int n = 48000;
                for (int stage = 0; stage < 2; ++stage) {
                    double best = 1e30, sum = 0;
                    for (int rep = 0; rep < 3; ++rep) {
                        auto p = prepare();
                        for (int i = 0; i < 4800; ++i)
                            p.tick(1., 48000);
                        sum = 0;
                        const auto start = Clock::now();
                        for (int i = 0; i < n; ++i) {
                            double y = 0;
                            if (stage == 0)
                                y = p.tick(1., 48000);
                            else
                                for (int k = 0; k < p.factor; ++k) {
                                    const double noise = p.noise();
                                    const bool closed = p.parameters[organ::detail::FlueParam::Closed] > .5;
                                    y = p.jd.on ? (closed ? p.jetFlue<true>(noise, 1.) : p.jetFlue<false>(noise, 1.))
                                                : (closed ? p.flue<true>(noise, 1.) : p.flue<false>(noise, 1.));
                                }
                            sum += y;
                        }
                        best = std::min(best, std::chrono::duration<double, std::nano>(Clock::now() - start).count() / n);
                    }
                    std::cout << label << ',' << midi << ',' << f << ',' << p0.factor << ','
                              << model.name << ',' << (stage ? "physical_core" : "full")
                              << ',' << best << ',' << compileUs << ',' << delayBytes << ','
                              << sizeof(organ::detail::Pipe) << ',' << sum << '\n';
                }
            }
        }
    }
    return 0;
}

// Release tails: samples from the key release until the engine would free the voice
// (Pipe::tick tail logic), and when the output falls 60, 90 and 120 dB below its held
// level (peak over the last 100 ms held).
int releaseMode(int argc, char **argv) {
    organ::ScopedDenormals denormals;
    std::cout << "voice,midi,model,release_min_ms,release_max_ms,tail_ms,minus60_ms,minus90_ms,"
                 "minus120_ms\n"
              << std::setprecision(6);
    for (int a = 2; a < argc; ++a) {
        const Json j = readJson(fs::u8path(argv[a]));
        if (j.at("type").get<std::string>() != "flue")
            continue;
        std::vector<double> character(std::size(organ::schema::character));
        for (std::size_t i = 0; i < character.size(); ++i)
            character[i] = organ::schema::character[i].fallback;
        if (j.contains("character"))
            for (std::size_t i = 0; i < character.size(); ++i)
                character[i] = j["character"].value(organ::schema::character[i].name, character[i]);
        for (int midi : {36, 48, 60, 72, 84, 96}) {
            const auto row = j.at("values").at(midi).get<std::vector<double>>();
            const double f = 440 * std::exp2((midi - 69) / 12.) * j.at("frequency_multiplier").get<double>();
            if (f < 20 || f > 21600)
                continue;
            for (int jet : {0, 1}) {
                auto c = character;
                for (std::size_t i = 0; i < c.size(); ++i)
                    if (std::string(organ::schema::character[i].name) == "jet_drive")
                        c[i] = jet;
                const auto bytes = organ::compilePipe("flue", row.data(), int(row.size()), f, c.data(), int(c.size()));
                std::istringstream stream(bytes);
                organ::detail::Reader r{stream};
                organ::detail::Pipe p;
                p.read(r, 48000, 1, true, false, true, true);
                p.gate = true;
                p.rng = 12345;
                p.seedWander();
                double held = 0;
                for (int i = 0; i < 48000; ++i) {
                    const double y = p.tick(1., 48000);
                    if (i >= 43200)
                        held = std::max(held, std::abs(y));
                }
                p.beginRelease();
                int n = 0;
                std::array<int, 3> below{-1, -1, -1};
                std::array<int, 3> last{0, 0, 0};
                while (p.tail > 0 && n < 10 * 48000) {
                    const double y = std::abs(p.tick(1., 48000));
                    for (int k = 0; k < 3; ++k)
                        if (y > held * std::pow(10., -(60 + 30 * k) / 20.))
                            last[k] = n + 1;
                    ++n;
                }
                std::cout << j.at("register").get<std::string>() << ',' << midi << ','
                          << (jet ? "jet" : "loop") << ',' << p.releaseMin / 48. << ','
                          << p.releaseMax / 48. << ',' << n / 48.;
                for (int k = 0; k < 3; ++k)
                    std::cout << ',' << last[k] / 48.;
                std::cout << '\n';
            }
        }
    }
    return 0;
}

int memoryMode(int, char **argv) {
    const Json organ = readJson(fs::u8path(argv[2]));
    for (const auto &model : models) {
        const auto path = withModel(organ, model.jet, std::string("m") + model.name);
        organ::setJetCoupling(model.coupling);
        const auto bank = organ::compileDocument(path, 48000);
        const auto ws0 = workingSet();
        std::istringstream input(bank);
        auto engine = organ::Engine::load(input);
        std::cout << model.name << ",bank_bytes," << bank.size()
                  << ",working_set_delta_mb," << (double(workingSet()) - double(ws0)) / 1048576. << '\n';
        fs::remove(path);
    }
    return 0;
}
} // namespace

int main(int argc, char **argv) {
    try {
        const std::string mode = argc > 1 ? argv[1] : "";
        if (mode == "engine" && argc >= 4)
            return engineMode(argc, argv);
        if (mode == "pipe" && argc >= 3)
            return pipeMode(argc, argv);
        if (mode == "release" && argc >= 3)
            return releaseMode(argc, argv);
        if (mode == "memory" && argc >= 3)
            return memoryMode(argc, argv);
        std::cerr << "Usage: organ_jet_benchmark engine organ.json out.csv [rates] [buffers] "
                     "[pipes] [repeats] | pipe voice.voice.organ... | memory organ.json\n";
        return 2;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
