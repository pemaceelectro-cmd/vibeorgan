#pragma once

#include "Console/OrganConsole.h"
#include "MIDI/MidiControls.h"

#include <filesystem>
#include <memory>

namespace vpo {
class VpoSession {
public:
    explicit VpoSession(const std::filesystem::path &path, ConsoleOptions options = {});

    const organ::Engine &engine() const noexcept {
        return *engine_;
    }
    const OrganConsole &console() const noexcept {
        return console_;
    }
    bool apply(const ConsoleCommand &command) {
        return console_.apply(command);
    }
    // Keep the session at a stable address for the lifetime of the router.
    MidiRouter makeMidiRouter();
    MidiControls makeMidiControls(MidiBackend &backend, MidiFeedbackOptions options = {},
                                  MidiFeedback::Clock clock = MidiClock::now) {
        return MidiControls(backend, makeMidiRouter(), console_, options, std::move(clock));
    }

private:
    friend class VpoEngineBridge;
    static MidiRouter makeConsoleRouter(OrganConsole &console);
    struct PreparedInstrument {
        std::unique_ptr<organ::Engine> engine;
        organ::StopRanks ranks;
    };

    static PreparedInstrument load(const std::filesystem::path &path,
                                   const organ::AcousticOverrides &acoustics = {});
    VpoSession(PreparedInstrument instrument, ConsoleOptions options);

    std::unique_ptr<organ::Engine> engine_;
    OrganConsole console_;
};
}
