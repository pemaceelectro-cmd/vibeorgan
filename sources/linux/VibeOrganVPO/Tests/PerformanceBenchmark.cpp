// Offline render benchmark for VibeOrgan VPO. It drives the real engine bridge with console
// commands, as the control thread does, and times every render call of a given block size.
// It measures rendering only: no audio device, driver or operating-system audio scheduling.
//
// Usage: vibeorgan_vpo_benchmark [--quick] [--threads N] <instrument.organ.json>...
// [--buffer FRAMES] [--seconds MEASURED]. N = 0 uses the application's automatic choice; the default is 1.

#include "Engine/VpoEngineBridge.h"
#include "Configuration/SessionSerializer.h"
#include "MIDI/MidiInput.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <functional>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
#include <vector>

#include <cstdio>
#include <cstring>

namespace {
using namespace vpo;
using Clock = std::chrono::steady_clock;
constexpr int rate = 48000;

struct Memory {
    double privateMb = 0;
    double peakWorkingSetMb = 0;
};

Memory memory() {
    Memory result;
    // RssAnon: private resident memory; VmHWM: peak resident set.
    if (std::FILE *status = std::fopen("/proc/self/status", "r")) {
        char line[256];
        while (std::fgets(line, sizeof line, status)) {
            unsigned long kb = 0;
            if (std::strncmp(line, "RssAnon:", 8) == 0 && std::sscanf(line + 8, "%lu", &kb) == 1)
                result.privateMb = kb / 1024.;
            else if (std::strncmp(line, "VmHWM:", 6) == 0 && std::sscanf(line + 6, "%lu", &kb) == 1)
                result.peakWorkingSetMb = kb / 1024.;
        }
        std::fclose(status);
    }
    return result;
}

struct Scenario {
    const char *name;
    // Selects the stops to draw, by index in the console definition.
    std::function<bool(const ConsoleDefinition &, std::size_t)> stop;
    bool couplers;
    bool allManuals;
    int chordSize;
    double chordSeconds; // Chords alternate between two voicings at this interval.
    bool dry;
};

std::vector<Scenario> scenarios() {
    const auto firstManual = [](const ConsoleDefinition &definition, std::size_t i) {
        return definition.stops[i].divisionId == definition.manuals.front().division.name;
    };
    return {
        {"Single stop", [=](const ConsoleDefinition &d, std::size_t i) {
             return firstManual(d, i) &&
                    std::find_if(d.stops.begin(), d.stops.end(), [&](const auto &s) {
                        return s.divisionId == d.manuals.front().division.name;
                    }) - d.stops.begin() == static_cast<std::ptrdiff_t>(i);
         }, false, false, 4, .5, false},
        {"Several stops", firstManual, false, false, 4, .5, false},
        {"Several keyboards", [](const ConsoleDefinition &, std::size_t i) { return i % 2 == 0; },
         false, true, 4, .5, false},
        {"Multiple couplers", [](const ConsoleDefinition &, std::size_t i) { return i % 2 == 0; },
         true, true, 4, .5, false},
        {"Large registration", [](const ConsoleDefinition &, std::size_t) { return true; }, false,
         true, 6, .5, false},
        {"Tutti", [](const ConsoleDefinition &, std::size_t) { return true; }, true, true, 6, .5,
         false},
        {"High polyphony", [](const ConsoleDefinition &, std::size_t) { return true; }, true, true,
         10, .25, false},
        {"Tutti, wet -80 dB", [](const ConsoleDefinition &, std::size_t) { return true; }, true,
         true, 6, .5, true},
    };
}

struct Result {
    double mean = 0, p50 = 0, p95 = 0, p99 = 0, max = 0, deadline = 0;
    unsigned overDeadline = 0;
    double meanPipes = 0;
    unsigned maxPipes = 0, maxReleasing = 0, maxNotes = 0;
    std::uint64_t overflows = 0;
};

void check(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

// Presses or releases a chord on every selected manual, starting at a voicing offset.
void chord(OrganConsole &console, const Scenario &scenario, int voicing, bool down) {
    const auto &definition = console.definition();
    for (std::size_t m = 0; m < definition.manuals.size(); ++m) {
        if (m > 0 && !scenario.allManuals)
            break;
        const auto &division = definition.manuals[m].division;
        const bool pedal = definition.manuals[m].pedalboard;
        const int size = pedal ? std::max(1, scenario.chordSize / 4) : scenario.chordSize;
        const int base = std::clamp(pedal ? 36 : 60, division.low, std::max(division.low, division.high - 24));
        for (int k = 0; k < size; ++k) {
            const int note = base + voicing + (k * (pedal ? 7 : 3)) % 24;
            if (note >= division.low && note <= division.high)
                console.apply(SetKey{division.name, note, down});
        }
    }
}

Result run(VpoEngineBridge &bridge, const Scenario &scenario, int frames, double seconds) {
    auto &console = bridge.console();
    const auto &definition = console.definition();
    console.apply(ReleaseKeys{});
    console.apply(GeneralCancel{});
    for (std::size_t i = 0; i < definition.stops.size(); ++i)
        if (scenario.stop(definition, i))
            console.apply(SetStop{definition.stops[i].id, true});
    if (scenario.couplers)
        for (const auto &coupler : definition.couplers)
            console.apply(SetCoupler{coupler.id, true});
    if (scenario.dry)
        bridge.setWetDb(-80);
    else
        bridge.resetWetDb(); // The instrument's authored wet level.

    std::vector<float> output(static_cast<std::size_t>(frames) * 2);
    const int chordBlocks = std::max(1, static_cast<int>(scenario.chordSeconds * rate / frames));
    const int warmup = std::max(1, rate / frames);
    const int measured = std::max(16, static_cast<int>(seconds * rate / frames));
    const auto overflowsBefore = bridge.playbackStats().overflows;
    std::vector<double> times;
    times.reserve(measured);
    Result result;
    result.deadline = 1000. * frames / rate;
    int voicing = 0;
    chord(console, scenario, voicing, true);
    double pipeTotal = 0;
    for (int block = 0; block < warmup + measured; ++block) {
        if (block > 0 && block % chordBlocks == 0) {
            chord(console, scenario, voicing, false);
            voicing = voicing ? 0 : 2;
            chord(console, scenario, voicing, true);
        }
        const auto start = Clock::now();
        bridge.render(output.data(), static_cast<std::size_t>(frames));
        const double elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        bridge.poll();
        if (block < warmup)
            continue;
        times.push_back(elapsed);
        const auto stats = bridge.playbackStats();
        pipeTotal += stats.pipes;
        result.maxPipes = std::max(result.maxPipes, stats.pipes);
        result.maxReleasing = std::max(result.maxReleasing, stats.releasing);
        result.maxNotes = std::max(result.maxNotes, stats.notes);
        result.overDeadline += elapsed > result.deadline;
    }
    console.apply(ReleaseKeys{});
    result.overflows = bridge.playbackStats().overflows - overflowsBefore;
    result.meanPipes = pipeTotal / times.size();
    result.mean = std::accumulate(times.begin(), times.end(), 0.) / times.size();
    std::sort(times.begin(), times.end());
    const auto at = [&](double q) {
        return times[std::min(times.size() - 1, static_cast<std::size_t>(q * times.size()))];
    };
    result.p50 = at(.5);
    result.p95 = at(.95);
    result.p99 = at(.99);
    result.max = times.back();
    return result;
}
}

int main(int argc, char **argv) {
    try {
        bool quick = false;
        int threads = 1, buffer = 0;
        double measuredSeconds = 0;
        std::vector<std::string> organs;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--quick")
                quick = true;
            else if (argument == "--threads" && i + 1 < argc)
                threads = std::stoi(argv[++i]);
            else if (argument == "--buffer" && i + 1 < argc)
                buffer = std::stoi(argv[++i]);
            else if (argument == "--seconds" && i + 1 < argc)
                measuredSeconds = std::stod(argv[++i]);
            else
                organs.push_back(argument);
        }
        check(!organs.empty(), "Usage: vibeorgan_vpo_benchmark [--quick] <instrument.organ.json>...");
        const std::vector<int> buffers = buffer ? std::vector<int>{buffer}
                                         : quick ? std::vector<int>{256}
                                                 : std::vector<int>{64, 128, 256, 512, 1024};
        const double seconds = measuredSeconds > 0 ? measuredSeconds : quick ? .25 : 4.;
        SimulatedMidiBackend midi;
        for (const auto &path : organs) {
            const auto before = memory();
            VpoEngineBridge bridge(midi, {rate, 256, 0, 1, threads});
            bridge.load(path);
            bridge.poll();
            const auto loaded = memory();
            const auto &definition = bridge.console().definition();
            std::printf("\n### %s, %d render thread(s)\n\n%zu divisions, %zu stops, %zu couplers. Process private memory "
                        "%.1f MB after loading (+%.1f MB for this organ), peak working set %.1f MB.\n\n",
                        bridge.organName().c_str(), resolvedRenderThreads(threads),
                        definition.manuals.size(),
                        definition.stops.size(), definition.couplers.size(), loaded.privateMb,
                        loaded.privateMb - before.privateMb, loaded.peakWorkingSetMb);
            std::printf("| Scenario | Buffer | Deadline ms | Mean ms | p50 | p95 | p99 | Max ms | "
                        "Mean CPU %% | Over deadline | Notes | Pipes mean/max | Releasing max | "
                        "Queue overflows |\n|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|"
                        "---:|---:|---:|\n");
            for (const auto &scenario : scenarios()) {
                for (const int frames : buffers) {
                    const auto r = run(bridge, scenario, frames, seconds);
                    std::printf("| %s | %d | %.2f | %.3f | %.3f | %.3f | %.3f | %.3f | %.1f | %u | "
                                "%u | %.0f/%u | %u | %llu |\n",
                                scenario.name, frames, r.deadline, r.mean, r.p50, r.p95, r.p99,
                                r.max, 100. * r.mean / r.deadline, r.overDeadline, r.maxNotes,
                                r.meanPipes, r.maxPipes, r.maxReleasing,
                                static_cast<unsigned long long>(r.overflows));
                    std::fflush(stdout);
                    check(r.maxPipes > 0, "The benchmark scenario did not sound");
                }
            }
            std::printf("\nPeak working set after the runs: %.1f MB.\n", memory().peakWorkingSetMb);

            // Control thread: the once-per-second autosave check with an unchanged session.
            VpoSettings settings;
            settings.organ = path;
            SessionBindings bindings(settings, bridge.console(), bridge.midi(), midi);
            const auto file = std::filesystem::temp_directory_path() / "vpo-benchmark.vpo.json";
            SessionAutosave autosave(file);
            bindings.capture(settings, bridge.console(), bridge.midi());
            autosave.saveIfChanged(settings);
            std::vector<double> checks;
            for (int i = 0; i < (quick ? 5 : 200); ++i) {
                const auto start = Clock::now();
                bindings.capture(settings, bridge.console(), bridge.midi());
                check(!autosave.saveIfChanged(settings), "The unchanged session was saved again");
                checks.push_back(std::chrono::duration<double, std::milli>(Clock::now() - start).count());
            }
            std::filesystem::remove(file);
            bindings.detach(bridge.midi());
            std::sort(checks.begin(), checks.end());
            std::printf("Autosave check with an unchanged session (control thread): median %.3f ms, "
                        "max %.3f ms.\n",
                        checks[checks.size() / 2], checks.back());
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
