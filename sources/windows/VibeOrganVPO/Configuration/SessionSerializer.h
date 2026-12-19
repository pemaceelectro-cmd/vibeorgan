#pragma once

#include "Audio/VpoAudioHost.h"
#include "Engine/VpoEngineBridge.h"
#include "MIDI/MidiControls.h"

#include <filesystem>

namespace vpo {
struct AudioSettings {
    VpoAudioFormat format;
    std::optional<std::string> device;
    std::optional<std::string> driver;
};

// A profile describes wire messages and hardware positions, independent of an organ.
struct ConsoleProfile {
    struct Port {
        std::optional<std::string> input;
        std::optional<std::string> output;
    };
    struct Keyboard {
        std::optional<std::string> port;
        std::optional<int> channel;
        int low = 0;
        int high = 127;
        int transpose = 0;
    };
    struct Feedback {
        std::string port;
        std::optional<std::string> echoPort;
        MidiBytes on;
        MidiBytes off;
        std::optional<std::size_t> valueByte;
    };

    std::string name = "Default console";
    std::map<std::string, Port> ports;
    std::map<std::string, Keyboard> keyboards;
    std::map<std::string, MidiRule> controls; // The rule's device field names a profile port.
    std::map<std::string, Feedback> feedback;
};

struct OrganMidiMapping {
    bool defaultKeyboards = true;
    std::set<int> disabledDefaultChannels;
    std::map<std::string, std::string> keyboards;
    std::map<std::string, MidiControlTarget> controls;
    std::map<std::string, MidiControlTarget> feedback;
    std::vector<LearnedMidiBinding> learned;
};

struct VpoSettings {
    std::filesystem::path organ;
    AudioSettings audio;
    std::optional<std::string> midiInput;
    double gainDb = 0;
    std::optional<double> wetDb;
    // Prevent system sleep and keep the display on while the audio stream runs.
    bool keepAwake = false;
    // WAV recordings: their folder (empty: defaultRecordingFolder()) and whether a recording
    // waits for the first note.
    std::filesystem::path recordingFolder;
    bool recordOnFirstNote = false;
    std::optional<VpoTuning> tuning;
    organ::AcousticOverrides acoustics;
    ConsoleProfile profile;
    OrganMidiMapping mapping;
    ConsoleOptions console;
    RegistrationSnapshot registrations;
};

class SessionSerializer {
public:
    static ConsoleProfile loadProfile(const std::filesystem::path &path);
    static void saveProfile(const std::filesystem::path &path, const ConsoleProfile &profile);
    static RegistrationSnapshot loadRegistrations(const std::filesystem::path &path);
    static void saveRegistrations(const std::filesystem::path &path,
                                  const RegistrationSnapshot &registrations);
    static VpoSettings loadSession(const std::filesystem::path &path);
    static void saveSession(const std::filesystem::path &path, const VpoSettings &settings);
    static std::filesystem::path lastSessionPath();
};

// Own one instance per open session on the serialized control thread.
class SessionAutosave {
public:
    explicit SessionAutosave(std::filesystem::path path) : path_(std::move(path)) {}
    bool saveIfChanged(const VpoSettings &settings);

private:
    std::filesystem::path path_;
    std::string saved_;
};

struct ResolvedAudioSettings {
    VpoAudioFormat format;
    VpoAudioSelection selection;
    bool fallback = false;
};

ResolvedAudioSettings resolveAudioSettings(const AudioSettings &settings,
                                           const std::vector<VpoAudioDevice> &devices);

// Assigns the profile's keyboard roles to the organ's manuals when the mapping names none.
void assignProfileKeyboards(VpoSettings &settings, const ConsoleDefinition &definition);

// Applies the persisted MIDI configuration and records bindings removed by MIDI Learn.
class SessionBindings {
public:
    SessionBindings(const VpoSettings &settings, OrganConsole &console, MidiControls &midi,
                    MidiBackend &backend);
    void detach(MidiControls &midi) const;
    void capture(VpoSettings &settings, const OrganConsole &console, MidiControls &midi) const;
    const std::vector<std::string> &warnings() const {
        return warnings_;
    }

private:
    std::map<int, MidiRouter::BindingId> defaults_;
    std::map<std::string, MidiRouter::BindingId> keyboards_;
    std::map<std::string, MidiRouter::BindingId> controls_;
    std::map<std::string, MidiFeedback::MappingId> feedback_;
    std::vector<LearnedMidiBinding> unappliedLearned_;
    std::vector<std::string> warnings_;
};
}
