// The Studio commands without an interface: the list format, the fixture documents, edits,
// validation errors and the dirty state. Opens no audio device.
#include "CommandList.h"
#include "StudioSession.h"

#include <iostream>
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
    if (!condition)
        throw std::runtime_error(message);
}

void listFormat() {
    using studio::joinList;
    using studio::splitList;
    const std::vector<std::string> samples = {
        "plain", "", "two words", "{braced}", "unbalanced {", "back\\slash", "quote\"d",
        "line\nbreak", "#hash", "$dollar", "[bracket]", "tab\there", "— dash ±"};
    require(splitList(joinList(samples)) == samples, "List elements did not round-trip");
    const auto nested = joinList({joinList({"a", "b c"}), joinList({}), "d"});
    const auto outer = splitList(nested);
    require(outer.size() == 3 && splitList(outer[0]) == std::vector<std::string>{"a", "b c"} &&
                splitList(outer[1]).empty() && outer[2] == "d",
            "Nested lists did not round-trip");
    require(splitList("  a {b {c d}} \"e f\" g\\ h ") ==
                std::vector<std::string>{"a", "b {c d}", "e f", "g h"},
            "Tcl list notation not read");
    bool rejected = false;
    try {
        splitList("{open");
    } catch (const std::runtime_error&) {
        rejected = true;
    }
    require(rejected, "Unmatched brace accepted");
}

std::vector<std::vector<std::string>> rows(const std::string& reply) {
    std::vector<std::vector<std::string>> out;
    for (const auto& item : studio::splitList(reply))
        out.push_back(studio::splitList(item));
    return out;
}
}

int main(int argc, char** argv) {
    try {
        if (argc != 2) {
            std::cerr << "Usage: studio_session_test <examples>\n";
            return 2;
        }
        listFormat();
        studio::Session session(studio::fs::u8path(argv[1]));
        auto run = [&](std::vector<std::string> args) { return session.command(args); };
        for (const char* kind : {"voice", "stop", "organ", "midi"})
            require(run({"dirty", kind}) == "0", "Fixture document starts dirty");
        require(rows(run({"voice_rows", "69"})).size() >= 20, "Missing voice parameters");
        require(!rows(run({"stop_sections"})).empty(), "Missing stop sections");
        const auto organ = rows(run({"organ_rows"}));
        require(!organ.empty(), "Missing organ stops");
        run({"toggle_stop", "0"});
        require(rows(run({"organ_rows"}))[0].at(0) != organ[0].at(0), "Stop did not toggle");
        require(run({"dirty", "organ"}) == "1", "Toggled organ is not dirty");

        run({"voice_edit", "69", "pressure", "0.75"});
        bool found = false;
        for (const auto& row : rows(run({"voice_rows", "69"})))
            found |= row.at(0) == "pressure" && std::stod(row.at(1)) == .75;
        require(found, "Voice edit not applied");
        bool rejected = false;
        try {
            run({"voice_character_set", "wander_depth", "0.5"});
        } catch (const std::exception&) {
            rejected = true;
        }
        require(rejected, "Out-of-range character accepted");
        rejected = false;
        try {
            run({"no_such_command"});
        } catch (const std::exception& error) {
            rejected = std::string(error.what()) == "Unknown command: no_such_command";
        }
        require(rejected, "Unknown command not reported");

        run({"fields_apply", "voice", "/register", "Test Principal"});
        require(rows(run({"fields", "voice", "/register"}))[0].at(2) == "Test Principal",
                "Structured field not applied");
        require(run({"midi_info"}) == "No MIDI loaded", "Unexpected MIDI project");
        require(run({"midi_wet"}).empty(), "MIDI wet without a project");
        require(run({"poll"}).empty(), "Unexpected job result");
        std::cout << "Studio session commands and list format passed\n";
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
