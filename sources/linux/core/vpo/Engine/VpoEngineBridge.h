#pragma once

#include "Console/OrganConsole.h"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace vpo {
class MidiBackend;
class MidiControls;
class WavRecorder;
struct PlaybackStats {
    unsigned notes = 0;
    unsigned pipes = 0;
    unsigned releasing = 0;
    std::uint64_t overflows = 0;
};
struct VpoAudioFormat {
    int sampleRate = 48000;
    unsigned long bufferFrames = 256; // Zero lets the driver pick the size.
    int left = 0;
    int right = 1;
    // Threads sharing the pipe rendering, including the audio thread. Zero chooses
    // automatically (see resolvedRenderThreads).
    int renderThreads = 0;
    int channels() const noexcept {
        return (left > right ? left : right) + 1;
    }
};

// The engine's cooperative pool takes 1 to 8 threads. Automatic: one per physical core on a
// typical two-way SMT processor, at most eight, leaving room for the OS and the UI.
int resolvedRenderThreads(int requested) noexcept;

struct VpoTuning {
    double a4 = 440;
    int temperament = 0;
};

// The control thread owns loading, console changes and MIDI polling.
// The stream must stop before destroying the bridge.
class VpoEngineBridge {
public:
    class PreparedOrgan {
    public:
        PreparedOrgan(PreparedOrgan &&) noexcept;
        ~PreparedOrgan();

    private:
        friend class VpoEngineBridge;
        struct Data;
        explicit PreparedOrgan(std::unique_ptr<Data> data);
        std::unique_ptr<Data> data_;
    };

    VpoEngineBridge(MidiBackend &backend, VpoAudioFormat format = {});
    ~VpoEngineBridge();
    VpoEngineBridge(const VpoEngineBridge &) = delete;
    VpoEngineBridge &operator=(const VpoEngineBridge &) = delete;

    const VpoAudioFormat &format() const noexcept {
        return format_;
    }
    // Prepare may run on a loader thread while control and audio continue.
    PreparedOrgan prepare(const std::filesystem::path &path,
                          const std::optional<VpoTuning> &tuning = {},
                          const organ::AcousticOverrides &acoustics = {}) const;
    void install(PreparedOrgan prepared, const std::optional<std::string> &midiInput = {},
                 ConsoleOptions options = {}, bool defaultMidiRoutes = true);
    void load(const std::filesystem::path &path, const std::optional<std::string> &midiInput = {},
              const std::optional<VpoTuning> &tuning = {});
    OrganConsole &console();
    MidiControls &midi();
    bool loaded() const noexcept {
        return control_ != nullptr;
    }
    const std::string &organName() const;
    // Increases after every applied console command, organ installation and Panic.
    std::uint64_t revision() const noexcept {
        return revision_;
    }
    void poll();
    void setGainDb(double gain);
    // The engine's wet/dry control, from -80 dB (fully dry) to +24 dB.
    void setWetDb(double wet);
    // Return to the instrument's authored wet/dry balance.
    void resetWetDb();
    // The loaded instrument's authored wet/dry balance, 0 without an instrument.
    double defaultWetDb() const noexcept;
    void panic();

    // The recorder receives the final stereo mix. Set it before the stream starts; it must
    // outlive the stream.
    void setRecorder(WavRecorder *recorder) noexcept {
        recorder_ = recorder;
    }

    // Single audio consumer, interleaved floats using format().channels().
    void render(float *output, std::size_t frames) noexcept;
    PlaybackStats playbackStats() const noexcept;

private:
    struct Playback;
    struct ControlInstrument;
    void publishState(bool urgent = false);
    void flushPending();

    // Length of the fade applied to the outgoing organ when another one is installed.
    static constexpr float fadeSeconds = 0.03f;

    MidiBackend &backend_;
    const VpoAudioFormat format_;
    std::unique_ptr<Playback> playback_;
    std::unique_ptr<ControlInstrument> control_;
    double gainDb_ = 0;
    std::optional<double> wetDb_;
    std::uint64_t panicCount_ = 0;
    std::uint64_t revision_ = 0;
    bool batching_ = false; // Inside a MIDI poll.
    WavRecorder *recorder_ = nullptr;
};
}
