#include "Audio/WavRecorder.h"
#include "Configuration/SessionSerializer.h"
#include "Engine/VpoEngineBridge.h"
#include "MIDI/MidiControls.h"
#include "MIDI/MidiInput.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <iterator>
#include <new>
#include <stdexcept>
#include <thread>
#include <vector>

namespace {
thread_local bool inCallback = false;
thread_local unsigned memoryOperations = 0;
}

void *operator new(std::size_t size) {
    if (inCallback)
        ++memoryOperations;
    if (auto *pointer = std::malloc(size ? size : 1))
        return pointer;
    throw std::bad_alloc();
}
void *operator new[](std::size_t size) {
    return ::operator new(size);
}
void operator delete(void *pointer) noexcept {
    if (pointer && inCallback)
        ++memoryOperations;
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
namespace fs = std::filesystem;
using namespace std::chrono_literals;
constexpr int rate = 48000;
constexpr int frames = 256;

void check(bool condition, const std::string &description) {
    if (!condition)
        throw std::runtime_error(description);
}

struct WavFile {
    std::uint16_t format = 0, channels = 0, bits = 0, align = 0;
    std::uint32_t rate = 0, riff = 0, dataBytes = 0;
    std::vector<std::int32_t> samples; // Interleaved, sign-extended 24-bit.
};

std::uint32_t read32(const unsigned char *p) {
    return p[0] | p[1] << 8 | p[2] << 16 | static_cast<std::uint32_t>(p[3]) << 24;
}
std::uint16_t read16(const unsigned char *p) {
    return static_cast<std::uint16_t>(p[0] | p[1] << 8);
}

WavFile readWav(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    check(static_cast<bool>(in), "Recording file missing: " + path.u8string());
    const std::vector<unsigned char> bytes{std::istreambuf_iterator<char>(in), {}};
    check(bytes.size() >= 44, "WAV shorter than its header");
    check(std::memcmp(bytes.data(), "RIFF", 4) == 0 && std::memcmp(&bytes[8], "WAVEfmt ", 8) == 0 &&
              std::memcmp(&bytes[36], "data", 4) == 0,
          "WAV chunk identifiers");
    WavFile wav;
    wav.riff = read32(&bytes[4]);
    wav.format = read16(&bytes[20]);
    wav.channels = read16(&bytes[22]);
    wav.rate = read32(&bytes[24]);
    wav.align = read16(&bytes[32]);
    wav.bits = read16(&bytes[34]);
    wav.dataBytes = read32(&bytes[40]);
    check(wav.dataBytes == bytes.size() - 44, "WAV data size matches the file");
    check(wav.riff == bytes.size() - 8, "RIFF size matches the file");
    for (std::size_t i = 44; i + 2 < bytes.size(); i += 3) {
        std::int32_t value = bytes[i] | bytes[i + 1] << 8 | bytes[i + 2] << 16;
        if (value & 0x800000)
            value -= 0x1000000;
        wav.samples.push_back(value);
    }
    return wav;
}

void waitFinished(WavRecorder &recorder) {
    for (int i = 0; i < 500 && !recorder.update(); ++i)
        std::this_thread::sleep_for(10ms);
    check(!recorder.active(), "Recording did not finish");
}

void feed(WavRecorder &recorder, float level, int blocks, bool sounding = true,
          float frequency = 440) {
    static std::uint64_t position = 0;
    std::array<float, frames> left{}, right{};
    for (int b = 0; b < blocks; ++b) {
        for (int i = 0; i < frames; ++i, ++position) {
            left[i] = level * static_cast<float>(std::sin(6.283185307 * frequency * position / rate));
            right[i] = -left[i];
        }
        inCallback = true;
        memoryOperations = 0;
        recorder.process(left.data(), right.data(), frames, sounding);
        inCallback = false;
        check(memoryOperations == 0, "Recorder allocated on the audio thread");
    }
}

void testFormatAndTail(const fs::path &folder) {
    WavRecorder recorder;
    const auto file = folder / "tail.wav";
    recorder.start(file, rate, false);
    feed(recorder, 0.5f, 100);
    recorder.stop();
    check(recorder.status().phase == RecordingStatus::Phase::Finishing, "Stop lets the tail ring");
    feed(recorder, 0.01f, 20); // Above -60 dBFS: still recording.
    check(recorder.active(), "Audible tail is recorded");
    feed(recorder, 0.f, 200); // 1 s of silence ends it after 0.5 s.
    waitFinished(recorder);
    const auto status = recorder.status();
    check(status.error.empty(), "Unexpected error: " + status.error);
    const auto wav = readWav(file);
    check(wav.format == 1 && wav.channels == 2 && wav.bits == 24 && wav.align == 6 &&
              wav.rate == rate,
          "24-bit stereo PCM at the stream rate");
    const auto expected = (100 + 20) * frames + static_cast<int>(0.5 * rate);
    const auto recorded = static_cast<int>(wav.samples.size() / 2);
    check(recorded >= expected && recorded <= expected + frames,
          "Tail ends after half a second of silence (" + std::to_string(recorded) + " frames)");
    int maximum = 0;
    for (std::size_t i = 0; i < 100 * frames * 2; i += 2) {
        maximum = std::max(maximum, std::abs(wav.samples[i]));
        check(wav.samples[i] == -wav.samples[i + 1], "Left and right channels kept apart");
    }
    check(std::abs(maximum - 4194304) < 2000, "Level written at 24-bit scale");
    check(std::abs(status.seconds - recorded / double(rate)) < 1e-9, "Reported duration");
}

void testFirstNote(const fs::path &folder) {
    WavRecorder recorder;
    const auto file = folder / "first-note.wav";
    recorder.start(file, rate, true);
    feed(recorder, 0.2f, 40, false);
    check(recorder.status().phase == RecordingStatus::Phase::Waiting, "Armed until a note");
    check(recorder.status().seconds == 0, "Nothing recorded before the first note");
    feed(recorder, 0.2f, 10, true);
    feed(recorder, 0.2f, 10, false); // The tail of the note keeps being recorded.
    recorder.stop();
    recorder.stop(); // A second stop ends at once.
    feed(recorder, 0.2f, 4);
    waitFinished(recorder);
    const auto wav = readWav(file);
    check(wav.samples.size() / 2 == 20 * frames, "Recording starts on the first note");
}

void testNothingRecorded(const fs::path &folder) {
    WavRecorder recorder;
    const auto file = folder / "empty.wav";
    recorder.start(file, rate, true);
    feed(recorder, 0.2f, 10, false);
    recorder.stop();
    feed(recorder, 0.2f, 1, false);
    waitFinished(recorder);
    check(!fs::exists(file), "An empty recording leaves no file");
    check(recorder.status().error == "Nothing was recorded", "Empty recording reported");

    // Without audio callbacks (stream stopped), finishNow still closes the file.
    recorder.start(folder / "stalled.wav", rate, false);
    recorder.finishNow();
    waitFinished(recorder);
}

void testClipping(const fs::path &folder) {
    WavRecorder recorder;
    const auto file = folder / "clip.wav";
    recorder.start(file, rate, false);
    feed(recorder, 1.5f, 10);
    recorder.finishNow();
    feed(recorder, 0.f, 1);
    waitFinished(recorder);
    check(recorder.status().clipped > 0, "Clipping is counted");
    const auto wav = readWav(file);
    for (const auto sample : wav.samples)
        check(sample >= -8388607 && sample <= 8388607, "Clipped samples stay in range");
}

void testNames() {
    std::tm when{};
    when.tm_year = 126;
    when.tm_mon = 11;
    when.tm_mday = 19;
    when.tm_hour = 17;
    when.tm_min = 5;
    when.tm_sec = 32;
    when.tm_isdst = -1;
    const auto time = std::mktime(&when);
    check(recordingFileName("St. Ouen: 1890 / Cavaillé-Coll?", time) ==
              "St. Ouen_ 1890 _ Cavaillé-Coll__2026-12-19_17-05-32.wav",
          "File name: " + recordingFileName("St. Ouen: 1890 / Cavaillé-Coll?", time));
    check(recordingFileName(" . ", time) == "VibeOrgan_2026-12-19_17-05-32.wav", "Empty name");
    check(defaultRecordingFolder().filename() == "Recordings", "Default folder");
}

void testSession(const fs::path &folder) {
    VpoSettings settings;
    settings.recordOnFirstNote = true;
    settings.recordingFolder = folder / "takes";
    const auto path = folder / "recording.vpo.json";
    SessionSerializer::saveSession(path, settings);
    const auto restored = SessionSerializer::loadSession(path);
    check(restored.recordOnFirstNote && restored.recordingFolder == settings.recordingFolder,
          "Recording options persist in the session");
}

void testBridge(const fs::path &organ, const fs::path &folder) {
    SimulatedMidiBackend midi;
    midi.connect("keys");
    VpoEngineBridge bridge(midi, {rate, frames, 0, 1});
    WavRecorder recorder;
    bridge.setRecorder(&recorder);
    bridge.load(organ);
    auto &console = bridge.console();
    const auto &definition = console.definition();
    const auto &manual = definition.manuals.at(0).division;
    const auto stop = std::find_if(definition.stops.begin(), definition.stops.end(),
                                   [&](const auto &s) { return s.divisionId == manual.name; });
    check(console.apply(SetStop{stop->id, true}), "Enable stop");
    bridge.poll();
    std::array<float, frames * 2> block{};
    std::vector<float> heard;
    const auto render = [&](int blocks) {
        for (int i = 0; i < blocks; ++i) {
            inCallback = true;
            memoryOperations = 0;
            bridge.render(block.data(), frames);
            inCallback = false;
            check(memoryOperations == 0, "Render with a recorder allocated memory");
            if (recorder.status().phase != RecordingStatus::Phase::Waiting)
                heard.insert(heard.end(), block.begin(), block.end());
        }
    };
    const auto file = folder / "organ.wav";
    recorder.start(file, rate, true);
    render(20);
    check(recorder.status().seconds == 0, "Silent organ does not start the recording");
    MidiPacket on;
    on.bytes = {0x90, 60, 100};
    on.size = 3;
    check(midi.send("keys", on), "Send note");
    bridge.poll();
    render(100);
    check(recorder.status().seconds > 0, "First note starts the recording");
    recorder.finishNow();
    render(2);
    waitFinished(recorder);
    const auto wav = readWav(file);
    check(!wav.samples.empty(), "Organ recording has samples");
    float peak = 0;
    for (const auto sample : wav.samples)
        peak = std::max(peak, std::abs(sample / 8388607.f));
    check(peak > 1e-4f, "Organ recording is not silent");
    // The file holds what was played, at 24-bit resolution.
    check(wav.samples.size() <= heard.size(), "Recording no longer than the output");
    for (std::size_t i = 0; i < wav.samples.size(); ++i)
        check(std::abs(wav.samples[i] / 8388607.f - std::clamp(heard[i], -1.f, 1.f)) < 2e-7f,
              "Recorded samples match the output");
}
}

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected the organ fixture path");
        const auto folder = fs::temp_directory_path() / "vibeorgan-recording-test";
        fs::remove_all(folder);
        fs::create_directories(folder);
        testNames();
        testSession(folder);
        testFormatAndTail(folder);
        testFirstNote(folder);
        testNothingRecorded(folder);
        testClipping(folder);
        testBridge(argv[1], folder);
        fs::remove_all(folder);
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
