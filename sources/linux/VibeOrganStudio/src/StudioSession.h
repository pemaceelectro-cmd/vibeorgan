#pragma once
// The Studio workspaces (voice, stop, organ, MIDI project), the preview playback, the live MIDI
// input and the background jobs, driven by text commands. The commands and their replies are
// the ones the Windows Tcl/Tk Studio sends to its "studio" command, so both interfaces share
// the same document operations. Replies are lists in the CommandList format.
#include "Documents.h"

#include <memory>
#include <string>
#include <vector>

namespace studio {
class Session {
public:
    // With a folder of examples, the workspaces start from its fixtures (used by the tests).
    explicit Session(const fs::path& smokeFixtures = {});
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Runs one command; throws std::exception with a message for the user on failure.
    std::string command(const std::vector<std::string>& args);

private:
    struct State;
    std::unique_ptr<State> state_;
};
}
