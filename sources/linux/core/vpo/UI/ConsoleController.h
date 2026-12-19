#pragma once

#include "UI/ConsoleModel.h"
#include "Configuration/SessionSerializer.h"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <memory>
#include <mutex>
#include <optional>
#include <thread>
#include <variant>

namespace vpo {
class MidiBackend;
}

namespace vpo::ui {
struct LoadOrgan {
    std::filesystem::path path;
};
struct Panic {};
// Switches a tremulant on with its last depth, or off.
struct SetTremulantEnabled {
    std::string id;
    bool enabled;
};
enum class SettingsPage { Console, Midi, Registrations, Audio, Organ, Performance };
struct ViewSettings { SettingsPage page; };
struct ApplyMidiSettings { std::string document; };
struct SelectMidiPorts {
    std::optional<std::string> input, output;
};
struct MidiFile { std::filesystem::path path; bool save; };
struct MonitorCommand { bool synchronize; };
struct ApplyRegistrations { std::string document; };
// Removes an entry of SettingsSnapshot::learned.
struct RemoveLearnedBinding { std::size_t index; };
// Right-click MIDI Learn on a console control. The first captured input is assigned at once
// and replaces conflicting assignments; the label names the control in the status line.
struct ConsoleMidiLearn {
    MidiLearnRequest request;
    std::string label;
};
// Removes every learned assignment of a console control.
struct ConsoleMidiUnlearn {
    MidiControlTarget target;
    std::string label;
};
// Console faders: the master volume or the wet/dry balance, in dB (-80 to +24).
struct SetLevel {
    enum class Kind { Gain, Wet } kind;
    double db;
};
struct RegistrationFile { std::filesystem::path path; bool save; };
struct ApplyAudioSettings {
    std::string document;
    std::optional<std::string> driver, device;
};
// Opens the ASIO driver's settings window for a PortAudio device index. The control thread
// stops the stream, shows the window (owned by `window`, an HWND on Windows), then reopens
// PortAudio and restarts the stream with the saved output.
struct ShowAudioControlPanel {
    int device;
    void *window = nullptr;
};
// Starts a WAV recording of the final mix, or stops the current one: the reverberation
// tail rings out first, and a second stop ends it at once.
struct ToggleRecording {};
// Whether the next recordings wait for the first note.
struct SetRecordOnFirstNote {
    bool enabled;
};
struct ApplyOrganSettings {
    std::string document;
    int temperament;
};
struct SettingsSnapshot {
    VpoAudioFormat audioFormat;
    double gainDb = 0;
    std::optional<double> wetDb;
    bool keepAwake = false;
    double a4 = 440;
    int transpose = 0;
    AudioPerformance performance;
    PlaybackStats playback;
    bool audioRunning = false;
    std::filesystem::path organPath;
    std::string organInfo;
    int temperament = 0;
    std::vector<VpoAudioDevice> devices;
    std::optional<std::string> driver, device;
    SettingsPage page = SettingsPage::Console;
    unsigned bank = 0, banks = 0;
    bool canNavigate = false;
    std::vector<std::string> pistons, reversibles;
    std::string document;
    std::string status;
    std::vector<MidiEndpoint> inputs, outputs;
    std::optional<std::string> midiInput, midiOutput;
    std::vector<std::pair<std::string, MidiControlTarget>> targets;
    std::vector<std::string> monitor;
    // Learned MIDI assignments as "target: source", marked when they overlap another one.
    std::vector<std::string> learned;
    std::uint64_t midiInputLosses = 0;
    double memoryMb = 0;
    std::size_t crescendoLevels = 0;
    std::vector<MidiRouter::BindingId> conflicts;
    bool learnArmed = false;
    bool learnReady = false;
    bool loaded = false;
    std::uint64_t documentRevision = 0;
};
using UiCommand = std::variant<ConsoleCommand, LoadOrgan, Panic, SetTremulantEnabled, ViewSettings, ApplyMidiSettings, MidiFile,
                               MonitorCommand, SelectMidiPorts, MidiLearnRequest, MidiLearnDecision,
                               ApplyRegistrations, RegistrationFile, ApplyAudioSettings, ApplyOrganSettings,
                               RemoveLearnedBinding, ConsoleMidiLearn, ConsoleMidiUnlearn, SetLevel,
                               ShowAudioControlPanel, ToggleRecording, SetRecordOnFirstNote>;

struct ControllerOptions {
    std::filesystem::path sessionPath; // Empty: no persistence.
    bool liveAudio = true;
    std::optional<std::filesystem::path> organ; // Otherwise the session's organ.
};

// Owns the engine bridge, audio host and MIDI services on one control thread.
// The view posts commands and reads immutable snapshots; it never touches console
// structures that the control or audio threads modify.
class ConsoleController {
public:
    ConsoleController(std::unique_ptr<MidiBackend> backend, ControllerOptions options);
    ~ConsoleController();
    ConsoleController(const ConsoleController &) = delete;
    ConsoleController &operator=(const ConsoleController &) = delete;

    // Thread-safe. Commands run in order on the control thread.
    void post(UiCommand command);
    // Thread-safe. Cheap to poll from the display timer.
    std::uint64_t revision() const noexcept {
        return revision_.load(std::memory_order_acquire);
    }
    std::shared_ptr<const ConsoleSnapshot> snapshot() const;
    std::shared_ptr<const SettingsSnapshot> settingsSnapshot() const;

private:
    struct Runtime;
    void run();

    std::unique_ptr<MidiBackend> backend_;
    const ControllerOptions options_;

    mutable std::mutex commandMutex_;
    std::condition_variable wake_;
    std::deque<UiCommand> commands_;
    bool stopping_ = false;

    mutable std::mutex snapshotMutex_;
    std::shared_ptr<const ConsoleSnapshot> snapshot_;
    std::shared_ptr<const SettingsSnapshot> settingsSnapshot_;
    std::atomic<std::uint64_t> revision_{0};

    std::thread thread_;
};
}
