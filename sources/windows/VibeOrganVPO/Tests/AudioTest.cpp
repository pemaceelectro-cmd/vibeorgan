#include "Application/SleepInhibitor.h"
#include "Engine/VpoEngineBridge.h"
#include "MIDI/MidiControls.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <future>
#include <iostream>
#include <new>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
thread_local bool inCallback = false;
thread_local unsigned memoryOperations = 0;

void observeMemoryOperation() noexcept {
    if (inCallback)
        ++memoryOperations;
}
}

void *operator new(std::size_t size) {
    observeMemoryOperation();
    if (auto *pointer = std::malloc(size ? size : 1))
        return pointer;
    throw std::bad_alloc();
}

void *operator new[](std::size_t size) {
    return ::operator new(size);
}

void operator delete(void *pointer) noexcept {
    if (pointer)
        observeMemoryOperation();
    std::free(pointer);
}

void operator delete[](void *pointer) noexcept {
    ::operator delete(pointer);
}

void operator delete(void *pointer, std::size_t) noexcept {
    ::operator delete(pointer);
}

void operator delete[](void *pointer, std::size_t) noexcept {
    ::operator delete(pointer);
}

namespace {
using namespace vpo;
using Clock = std::chrono::steady_clock;
constexpr int frames = 256;
constexpr int channels = 4;
constexpr int rate = 44100;
using Block = std::array<float, frames * channels>;

void check(bool condition, const char *description) {
    if (!condition)
        throw std::runtime_error(description);
}

void render(VpoEngineBridge &bridge, Block &block) {
    memoryOperations = 0;
    inCallback = true;
    bridge.render(block.data(), frames);
    inCallback = false;
    check(memoryOperations == 0, "Audio render allocated or freed memory");
}

MidiPacket note(int pitch, int velocity) {
    MidiPacket packet;
    packet.bytes[0] = 0x90; // Velocity-zero Note On is a release.
    packet.bytes[1] = static_cast<std::uint8_t>(pitch);
    packet.bytes[2] = static_cast<std::uint8_t>(velocity);
    packet.size = 3;
    return packet;
}

float peak(const Block &block) {
    float maximum = 0;
    for (std::size_t i = 0; i < block.size(); i += channels) {
        check(block[i] == 0 && block[i + 2] == 0, "Inactive output channels must be silent");
        check(std::isfinite(block[i + 1]) && std::isfinite(block[i + 3]), "Nonfinite audio");
        maximum = std::max({maximum, std::abs(block[i + 1]), std::abs(block[i + 3])});
    }
    return maximum;
}

int soundingPitch(VpoEngineBridge &bridge) {
    auto &console = bridge.console();
    const auto &definition = console.definition();
    const auto &manual = definition.manuals.at(0).division;
    const auto stop = std::find_if(definition.stops.begin(), definition.stops.end(),
                                   [&](const auto &s) { return s.divisionId == manual.name; });
    check(stop != definition.stops.end(), "Missing playable stop for the test manual");
    check(console.apply(SetStop{stop->id, true}), "Enable stop");
    return std::clamp(60, manual.low, manual.high - 11);
}

void send(SimulatedMidiBackend &midi, VpoEngineBridge &bridge, int pitch, int velocity) {
    check(midi.send("keys", note(pitch, velocity)), "Send simulated MIDI");
    bridge.poll();
}

float sound(VpoEngineBridge &bridge, Block &block, int blocks) {
    float maximum = 0;
    for (int i = 0; i < blocks; ++i) {
        render(bridge, block);
        maximum = std::max(maximum, peak(block));
    }
    return maximum;
}

void testPlayback(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    midi.connect("keys");
    bool momentaryHeld = false;
    VpoEngineBridge bridge(midi, {rate, frames, 3, 1});
    Block block;
    bridge.setWetDb(-80);
    bridge.load(path);
    const auto pitch = soundingPitch(bridge);
    bridge.poll();
    check(sound(bridge, block, 2) == 0, "An idle organ should be silent");

    send(midi, bridge, pitch, 1);
    const auto initialPeak = sound(bridge, block, 50);
    check(initialPeak > 1e-6f, "Simulated Note On must produce real audio");
    const auto playing = bridge.playbackStats();
    check(playing.notes > 0 && playing.pipes > 0, "Playback statistics report sounding audio");
    send(midi, bridge, pitch, 0);
    sound(bridge, block, 8);
    const auto releasing = bridge.playbackStats();
    check(releasing.notes == 0 && releasing.releasing > 0, "Release statistics distinguish tails");
    sound(bridge, block, 600);
    check(sound(bridge, block, 8) < initialPeak * 0.001f, "Release must not leave a stuck note");

    bridge.load(path);
    bridge.poll();
    soundingPitch(bridge);
    sound(bridge, block, 2);
    send(midi, bridge, pitch, 127);
    const auto loudVelocity = sound(bridge, block, 50);
    check(std::abs(loudVelocity - initialPeak) < initialPeak * 1e-5f,
          "MIDI velocity must not change pipe volume");

    bridge.setGainDb(-24);
    sound(bridge, block, 45);
    check(sound(bridge, block, 8) < initialPeak * 0.2f, "Master gain must affect output");
    bridge.setGainDb(0);
    check(sound(bridge, block, 60) > initialPeak * 0.5f, "Master gain can be restored");

    // Compiling an invalid replacement must preserve the live organ and its inputs.
    bool failed = false;
    try {
        bridge.load(path / "missing.organ.json");
    } catch (const std::exception &) {
        failed = true;
    }
    check(failed && sound(bridge, block, 4) > initialPeak * 0.2f,
          "Failed load interrupts playback");

    // Panic also releases any momentary control latched by a MIDI source.
    MidiMapping momentary;
    momentary.device = "keys";
    momentary.type = MidiType::ControlChange;
    momentary.number = 20;
    momentary.write = [&](double value) { momentaryHeld = value > 0; };
    bridge.midi().router().addMapping(std::move(momentary));
    auto cc = note(20, 127);
    cc.bytes[0] = 0xb0;
    check(midi.send("keys", cc), "Send momentary switch");
    bridge.poll();
    check(momentaryHeld, "Momentary switch must be active before Panic");

    // Unpolled input and queued control updates must not reassert old notes after Panic.
    const auto &division = bridge.console().definition().manuals.at(0).division.name;
    check(midi.send("keys", note(pitch + 2, 100)), "Queue pre-panic Note On");
    bridge.panic();
    bridge.poll();
    check(!bridge.console().state().heldKeys.at(division).any(),
          "Panic did not clear console keys");
    check(!momentaryHeld, "Panic did not release a momentary activation");
    check(!bridge.midi().router().state().active("keys", 0, pitch),
          "Panic did not clear MIDI state");
    check(sound(bridge, block, 3) == 0, "Panic must clear active pipes and acoustic tails");
    send(midi, bridge, pitch, 100);
    check(sound(bridge, block, 30) > 1e-6f, "MIDI can restart after Panic");

    // Saturate the control-to-audio queue while holding the first note.
    for (int i = 0; i < 180; ++i)
        send(midi, bridge, pitch + 1, i % 2 ? 0 : 100);
    send(midi, bridge, pitch, 0);
    sound(bridge, block, 600);
    check(sound(bridge, block, 8) < initialPeak * 0.001f, "Overflow lost a release");
    check(bridge.playbackStats().overflows > 0, "State queue overflows are counted");

    send(midi, bridge, pitch, 100);
    check(sound(bridge, block, 30) > 1e-6f, "MIDI can restart after overflow");
    midi.disconnect("keys");
    bridge.poll();
    sound(bridge, block, 600);
    check(sound(bridge, block, 8) < initialPeak * 0.001f, "Disconnect left a stuck note");

    // Prepare and exchange another organ while the previous registration is sounding.
    midi.connect("keys");
    bridge.poll();
    send(midi, bridge, pitch, 100);
    check(sound(bridge, block, 30) > 1e-6f, "Previous organ must sound before exchange");
    std::atomic<bool> stop{false};
    std::atomic<bool> failedRender{false};
    std::thread consumer([&] {
        Block audio;
        try {
            while (!stop.load(std::memory_order_relaxed)) {
                render(bridge, audio);
                std::this_thread::yield();
            }
        } catch (...) {
            failedRender.store(true);
        }
    });
    try {
        auto loader =
            std::async(std::launch::async, [&] { return bridge.prepare(path, VpoTuning{415, 2}); });
        while (loader.wait_for(std::chrono::milliseconds(1)) != std::future_status::ready)
            bridge.poll();
        bridge.install(loader.get());
        bridge.poll();
    } catch (...) {
        stop.store(true);
        consumer.join();
        throw;
    }
    stop.store(true);
    consumer.join();
    check(!failedRender.load(), "Concurrent organ switch failed");
    check(sound(bridge, block, 3) == 0, "Replacement inherited held notes or tails");

    check(midi.send("keys", note(pitch, 100)) && midi.send("keys", note(pitch, 0)),
          "Queue a complete short MIDI note before polling");
    bridge.poll();
    // 24 blocks (128 ms): the fixture cathedral delays the direct sound by 88 ms.
    check(sound(bridge, block, 24) > 0, "A short MIDI note vanished between control polls");
    for (int i = 0; i < 12; ++i)
        send(midi, bridge, pitch + i, 100);
    check(sound(bridge, block, 40) > 1e-6f, "Tuned replacement does not sound");
    // Restore the example room response for the timing run.
    bridge.setWetDb(-4);
    constexpr int measurements = 400;
    std::array<double, measurements> times{};
    double total = 0;
    for (auto &elapsed : times) {
        const auto start = Clock::now();
        render(bridge, block);
        elapsed = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        total += elapsed;
    }
    std::sort(times.begin(), times.end());
    std::cout << "44.1 kHz, 256 frames, 12 MIDI keys, 400 blocks: mean " << total / measurements
              << " ms, p95 " << times[379] << " ms, max " << times.back() << " ms, deadline "
              << frames * 1000.0 / rate << " ms\n";
    bridge.panic();
    check(sound(bridge, block, 3) == 0, "Panic did not clear the tuned wet organ");
}
}

namespace {
std::string singleStop(OrganConsole &console, const std::string &division) {
    std::string result;
    for (const auto &stop : console.definition().stops) {
        check(console.apply(SetStop{stop.id, false}), "Close test stop");
        if (result.empty() && stop.divisionId == division)
            result = stop.id;
    }
    check(!result.empty(), "Missing test division stop");
    return result;
}

void testCouplers(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    midi.connect("first");
    midi.connect("second");
    VpoEngineBridge bridge(midi, {rate, frames, 3, 1});
    bridge.setWetDb(-80);
    bridge.load(path);
    bridge.poll();
    auto &console = bridge.console();
    const auto &definition = console.definition();
    const auto division = [&](const std::string &id) {
        const auto found = std::find_if(definition.manuals.begin(), definition.manuals.end(),
                                        [&](const auto &m) { return m.division.name == id; });
        check(found != definition.manuals.end(), "Missing test division");
        return static_cast<std::size_t>(found - definition.manuals.begin());
    };
    const auto great = division("great"), swell = division("swell"), pedal = division("pedal");
    const auto stop = singleStop(console, "swell");
    const auto activate = [&](const std::string &origin, const std::string &target, int shift) {
        const auto found = std::find_if(
            definition.couplers.begin(), definition.couplers.end(), [&](const auto &control) {
                return control.playedDivisionId == origin && control.soundingDivisionId == target &&
                       control.semitones == shift;
            });
        check(found != definition.couplers.end(), "Missing test coupler");
        check(console.apply(SetCoupler{found->id, true}), "Enable test coupler");
        return found->id;
    };
    const auto unison = activate("great", "swell", 0);
    const auto up = activate("great", "swell", 12);
    const auto down = activate("pedal", "swell", -12);
    const auto reverse = activate("swell", "great", 0);
    const auto self = activate("great", "great", 12);
    const auto cycles = console.cyclicCouplers();
    const auto contains = [&](const std::string &id) {
        return std::find(cycles.begin(), cycles.end(), id) != cycles.end();
    };
    check(cycles.size() == 3 && contains(unison) && contains(up) && contains(reverse) &&
              !contains(down) && !contains(self),
          "Detect cross-division cycles and preserve valid intra-manual octaves");

    const auto key = [&](const char *id, std::size_t channel, int pitch, int velocity) {
        auto packet = note(pitch, velocity);
        packet.bytes[0] |= static_cast<std::uint8_t>(channel);
        check(midi.send(id, packet), "Send test key");
        bridge.poll();
    };
    constexpr int target = 50;
    key("first", great, target - 12, 100);
    auto active = console.keyActivations(console.effectiveRegistration());
    check(active.hasSource(swell, target, great, target - 12) &&
              !active.sourceCount(great, target - 12 + 24),
          "Upper coupler transposes once and cycles do not cascade");
    key("first", great, target, 100);
    key("second", pedal, target + 12, 100);
    key("second", swell, target, 100);
    key("second", swell, target + 7, 100);

    active = console.keyActivations(console.effectiveRegistration());
    check(active.sourceCount(swell, target) == 4 &&
              active.hasSource(swell, target, great, target) &&
              active.hasSource(swell, target, pedal, target + 12) &&
              active.hasSource(swell, target, swell, target),
          "Distinct input keys must converge on one sounding key");
    const auto limit = definition.manuals[great].division.high;
    key("first", great, limit, 100);
    check(!console.keyActivations(console.effectiveRegistration())
               .hasSource(swell, limit + 12, great, limit),
          "Octave must stay within the target compass");
    key("first", great, limit, 0);

    Block block;
    check(sound(bridge, block, 8) == 0, "Closed stops must stay silent on held chords");
    check(console.apply(SetStop{stop, true}), "Open a stop during the chord");
    const auto level = sound(bridge, block, 50);
    check(level > 1e-6f, "Opening a stop must start pipes for held keys");
    check(console.apply(SetStop{stop, false}), "Close a stop during the chord");
    check(sound(bridge, block, 3) > 0, "A stop switch cut the native release tail");
    sound(bridge, block, 600);
    check(sound(bridge, block, 6) < level * 0.001f, "Closed stop leaked a held note");
    check(console.apply(SetStop{stop, true}), "Reopen the stop");
    check(sound(bridge, block, 50) > 1e-6f, "Reopened stop failed on the held chord");

    check(console.apply(SetCoupler{up, false}), "Change an octave while held");
    check(console.keyActivations(console.effectiveRegistration()).sourceCount(swell, target) == 3,
          "Removing an octave removed the wrong activation sources");
    midi.disconnect("first");
    bridge.poll();
    check(console.keyActivations(console.effectiveRegistration()).sourceCount(swell, target) == 2 &&
              sound(bridge, block, 30) > 1e-6f,
          "Disconnect released keys still held by another manual");
    key("second", swell, target + 7, 0);
    key("second", swell, target, 0);
    check(console.keyActivations(console.effectiveRegistration()).sourceCount(swell, target) == 1,
          "Last lower-octave source must still hold the pipe");
    check(console.apply(SetCoupler{down, false}), "Remove the final outgoing connection");
    check(!console.keyActivations(console.effectiveRegistration()).sourceCount(swell, target),
          "Final source must release the pipe");
    sound(bridge, block, 600);
    check(sound(bridge, block, 6) < level * 0.001f, "Coupled pipe stuck after last source ended");

    // A console key and a MIDI key on the same manual have independent lifetimes.
    key("second", swell, target, 100);
    check(console.apply(SetKey{"swell", target, true}), "Hold the same console key");
    key("second", swell, target, 0);
    check(console.state().heldKeys.at("swell").test(target), "MIDI released a held console key");
    check(console.apply(SetKey{"swell", target, false}), "Release the console key");
    check(!console.state().heldKeys.at("swell").test(target), "Console key stuck after release");
}

void testCombinationRecall(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    midi.connect("keys");
    VpoEngineBridge bridge(midi, {rate, frames, 3, 1});
    bridge.setWetDb(-80);
    bridge.load(path);
    bridge.poll();
    auto &console = bridge.console();
    const auto stop = singleStop(console, "great");

    check(console.apply(SetStop{stop, true}) && console.apply(CapturePiston{"piston/1"}),
          "Capture the speaking registration");
    check(console.apply(SelectCombinationBank{1}) && console.apply(SetStop{stop, false}) &&
              console.apply(CapturePiston{"piston/1"}) && console.apply(SelectCombinationBank{0}),
          "Capture a silent registration in another bank");

    Block block;
    send(midi, bridge, 52, 100);
    send(midi, bridge, 59, 100);
    check(sound(bridge, block, 8) == 0, "Held chord must start silently with closed stops");
    check(console.apply(PressPiston{"piston/1"}), "Recall the speaking registration");
    const auto peak = sound(bridge, block, 70);
    check(peak > 1e-6f, "Recall must speak the pipes for the held chord");
    check(console.apply(SelectCombinationBank{1}) && sound(bridge, block, 15) > 1e-6f,
          "Selecting a bank must leave the sounding registration intact");
    check(console.apply(PressPiston{"piston/1"}) && sound(bridge, block, 4) > 0,
          "Recall must let the old pipes release");
    sound(bridge, block, 600);
    check(sound(bridge, block, 6) < peak * 0.001f, "Closed registration left a sounding pipe");

    const auto &pedal = console.definition().crescendo.id;
    check(console.apply(ConfigureCrescendo{{{{stop}, {}}, {{}, {}, {stop}, {}}}}) &&
              console.apply(SetCrescendo{pedal, 0.5}) && sound(bridge, block, 50) > 1e-6f,
          "Crescendo must speak a stop on the held chord");
    check(console.apply(SetCrescendo{pedal, 1}) && sound(bridge, block, 4) > 0,
          "Removing a stop at a later level must release its pipes");
    sound(bridge, block, 600);
    check(console.apply(SetCrescendo{pedal, 0}) && sound(bridge, block, 6) < peak * 0.001f &&
              console.state().heldKeys.at("great").count() == 2,
          "Returning to the manual registration must preserve held keys");
}

void testNoRetrigger(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    VpoEngineBridge reference(midi, {rate, frames, 3, 1});
    VpoEngineBridge coupled(midi, {rate, frames, 3, 1});
    for (auto *bridge : {&reference, &coupled}) {
        bridge->setWetDb(-80);
        bridge->load(path);
        auto &console = bridge->console();
        check(console.apply(SetStop{singleStop(console, "swell"), true}), "Open one test stop");
        const auto &routes = console.definition().couplers;
        const auto unison = std::find_if(routes.begin(), routes.end(), [](const auto &route) {
            return route.playedDivisionId == "great" && route.soundingDivisionId == "swell" &&
                   route.semitones == 0;
        });
        check(unison != routes.end(), "Missing unison");
        check(console.apply(SetCoupler{unison->id, true}), "Enable the unison");
        check(console.apply(SetKey{"swell", 52, true}), "Sound the pipe directly");
    }
    Block baseline, actual;
    for (int block = 0; block < 100; ++block) {
        if (block == 25)
            check(coupled.console().apply(SetKey{"great", 52, true}), "Add a coupled source");
        if (block == 50)
            check(coupled.console().apply(SetKey{"swell", 52, false}), "Release the direct source");
        if (block == 75) {
            check(coupled.console().apply(SetKey{"great", 52, false}),
                  "Release the coupled source");
            check(reference.console().apply(SetKey{"swell", 52, false}), "Release the reference");
        }
        render(reference, baseline);
        render(coupled, actual);
        check(std::equal(
                  actual.begin(), actual.end(), baseline.begin(),
                  [](float sample, float expected) { return std::abs(sample - expected) < 1e-8f; }),
              "Adding or removing a redundant source changed the pipe waveform");
    }
}

double rms(const Block &block) {
    double sum = 0;
    for (const auto sample : block)
        sum += static_cast<double>(sample) * sample;
    return std::sqrt(sum / block.size());
}

void testExpressionAndTremulant(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    VpoEngineBridge bridge(midi, {rate, frames, 3, 1});
    bridge.setWetDb(-80);
    Block block;
    const auto setup = [&] {
        bridge.load(path);
        auto &console = bridge.console();
        check(console.apply(SetStop{singleStop(console, "swell"), true}), "Open the swell stop");
        check(console.apply(SetKey{"swell", 52, true}), "Sound the swell");
        check(sound(bridge, block, 90) > 1e-6f, "Swell note must sound");
    };
    setup();
    auto &console = bridge.console();
    const auto &pedal = console.definition().expressionPedals.at(0);
    check(pedal.divisionId == "swell", "Expected an expression pedal on the swell");
    const auto open = rms(block);
    check(console.apply(SetExpression{pedal.id, 0}), "Close the expression pedal");
    render(bridge, block);
    check(rms(block) > open * 0.6, "Expression gain changed abruptly");
    sound(bridge, block, 70);
    check(rms(block) < open * 0.15 && rms(block) > 0, "Closed swell must attenuate its division");
    check(console.apply(SetExpression{pedal.id, 1}), "Reopen the expression pedal");
    sound(bridge, block, 70);
    check(rms(block) > open * 0.75, "Expression failed to reopen on a held note");

    const auto tremTrace = [&](const std::string &division) {
        setup();
        auto &active = bridge.console();
        const auto &items = active.definition().tremulants;
        const auto trem = std::find_if(items.begin(), items.end(), [&](const auto &item) {
            return item.divisionId == division;
        });
        if (trem != items.end())
            check(active.apply(SetTremulant{trem->id, {6, 0.3}}), "Change division tremulant");
        std::array<double, 60> trace{};
        for (auto &value : trace) {
            render(bridge, block);
            value = rms(block);
        }
        check(active.state().heldKeys.at("swell").test(52), "Tremulant released a key");
        return trace;
    };
    const auto plain = tremTrace("");
    const auto other = tremTrace("great");
    const auto modulated = tremTrace("swell");
    double leakage = 0, modulation = 0, energy = 0;
    for (std::size_t i = 0; i < plain.size(); ++i) {
        leakage += std::abs(other[i] - plain[i]);
        modulation += std::abs(modulated[i] - plain[i]);
        energy += plain[i];
    }
    check(leakage < energy * 0.001, "Tremulant changed a different division");
    check(modulation > energy * 0.015, "Tremulant must modulate its own held pipes");
}
}

// Notes queued together must start in the same render quantum, not one quantum apart.
void testChordOnset(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    midi.connect("keys");
    VpoEngineBridge bridge(midi, {rate, frames, 3, 1});
    bridge.setWetDb(-80);
    bridge.load(path);
    const auto pitch = soundingPitch(bridge);
    for (const auto &coupler : bridge.console().definition().couplers)
        check(bridge.console().apply(SetCoupler{coupler.id, false}), "Close test coupler");
    bridge.poll();
    constexpr int chord = 12;
    constexpr int smallBlock = 8;
    std::array<float, smallBlock * channels> output{};
    // Activity statistics are refreshed once every eight callbacks, so after eight
    // 8-frame callbacks they show the state of one of them. Applying one state per
    // callback would show at most eight keys.
    const auto onset = [&](const char *description) {
        for (int i = 0; i < 8; ++i)
            bridge.render(output.data(), smallBlock);
        check(bridge.playbackStats().notes == chord, description);
    };
    for (int i = 0; i < chord; ++i)
        check(midi.send("keys", note(pitch + i, 100)), "Queue a chord note");
    bridge.poll();
    onset("A chord received in one MIDI poll must start together");

    for (int i = 0; i < chord; ++i)
        check(midi.send("keys", note(pitch + i, 0)), "Queue a chord release");
    bridge.poll();
    Block block;
    sound(bridge, block, 4);
    check(bridge.playbackStats().notes == 0, "Chord release");
    // Console commands outside a MIDI poll publish one state each.
    auto &console = bridge.console();
    const auto &division = console.definition().manuals.at(0).division.name;
    for (int i = 0; i < chord; ++i)
        check(console.apply(SetKey{division, pitch + i, true}), "Press a console key");
    onset("Queued console states must be applied in the same quantum");
}

// Installing another organ fades the sounding one instead of cutting it.
void testOrganChangeFade(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    midi.connect("keys");
    VpoEngineBridge bridge(midi, {rate, frames, 3, 1});
    bridge.setWetDb(-80);
    bridge.load(path);
    const auto pitch = soundingPitch(bridge);
    bridge.poll();
    for (int i = 0; i < 4; ++i)
        send(midi, bridge, pitch + i, 100);
    Block block;
    const auto steady = sound(bridge, block, 60);
    check(steady > 1e-4f, "Organ change test chord sounds");

    static constexpr int window = 64;
    std::vector<float> peaks;
    peaks.reserve(100000);
    std::atomic<bool> stop{false};
    std::thread consumer([&] {
        std::array<float, window * channels> output{};
        while (!stop.load() && peaks.size() < peaks.capacity()) {
            bridge.render(output.data(), window);
            float maximum = 0;
            for (std::size_t i = 0; i < output.size(); i += channels)
                maximum = std::max({maximum, std::abs(output[i + 1]), std::abs(output[i + 3])});
            peaks.push_back(maximum);
        }
    });
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    try {
        bridge.load(path);
    } catch (...) {
        stop.store(true);
        consumer.join();
        throw;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    stop.store(true);
    consumer.join();
    const auto silent = std::find_if(peaks.begin(), peaks.end(),
                                     [&](float peak) { return peak <= steady * 1e-6f; });
    check(silent != peaks.end() && silent != peaks.begin(), "The outgoing organ never stopped");
    check(*(silent - 1) < steady * 0.25f, "The outgoing organ was cut without a fade");
}

// The cooperative render pool only regroups the pipe summation; the sound must not change.
void testRenderThreads(const std::filesystem::path &path) {
    SimulatedMidiBackend midi;
    VpoEngineBridge serial(midi, {rate, frames, 3, 1, 1});
    VpoEngineBridge pooled(midi, {rate, frames, 3, 1, 4});
    for (auto *bridge : {&serial, &pooled}) {
        bridge->load(path);
        auto &console = bridge->console();
        for (const auto &stop : console.definition().stops)
            check(console.apply(SetStop{stop.id, true}), "Draw the tutti");
        for (const auto &coupler : console.definition().couplers)
            check(console.apply(SetCoupler{coupler.id, true}), "Couple the tutti");
        for (const auto &manual : console.definition().manuals)
            for (int key = 0; key < 6; ++key)
                console.apply(SetKey{manual.division.name, manual.division.low + 12 + key * 3, true});
    }
    Block expected, actual;
    double peak = 0, difference = 0;
    for (int block = 0; block < 40; ++block) {
        render(serial, expected);
        render(pooled, actual);
        for (std::size_t i = 0; i < expected.size(); ++i) {
            peak = std::max(peak, static_cast<double>(std::abs(expected[i])));
            difference = std::max(difference, static_cast<double>(std::abs(expected[i] - actual[i])));
        }
    }
    check(serial.playbackStats().pipes > 48, "The tutti did not use the render pool");
    check(peak > 1e-3, "The tutti was silent");
    // Float summation order only: far below 16-bit resolution.
    check(difference <= 1e-5 * std::max(1., peak), "Parallel rendering changed the output");
}

void testSleepInhibitor() {
    SleepInhibitor inhibitor;
    check(!inhibitor.active(), "A new sleep inhibitor is idle");
    inhibitor.release();
    inhibitor.acquire();
#ifdef _WIN32
    check(inhibitor.active(), "The sleep inhibitor holds a Windows power request");
#endif
    inhibitor.acquire();
    inhibitor.release();
    check(!inhibitor.active(), "Releasing the sleep inhibitor clears the power request");
    inhibitor.release();
}

int main(int argc, char **argv) {
    try {
        testSleepInhibitor();
        check(argc == 2, "Expected the organ fixture path");
        testPlayback(argv[1]);
        testCouplers(argv[1]);
        testCombinationRecall(argv[1]);
        testNoRetrigger(argv[1]);
        testExpressionAndTremulant(argv[1]);
        testChordOnset(argv[1]);
        testOrganChangeFade(argv[1]);
        testRenderThreads(argv[1]);
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
