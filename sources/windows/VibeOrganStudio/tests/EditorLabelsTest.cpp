// The labels, units and display text shared by the Tcl/Tk and Qt editors match the
// Python Studio (python/parameter_layout.py, python/voice_editor.py, python/stop_editor.py).
#include "EditorLabels.h"
#include "EditorOperations.h"
#include <cmath>
#include <iostream>
#include <set>
using namespace studio;
static void check(bool value, const std::string& message) {
    if (!value) throw std::runtime_error(message);
}
int main(int argc, char** argv) {
    try {
        if (argc != 2) return 1;
        fs::path base = argv[1];
        for (const char* kind : {"flue", "reed"}) {
            auto voice = read(base / (std::string(kind) == "flue" ? "voices/01 Principal.voice.organ"
                                                                    : "voices/07 Trumpet.voice.organ"));
            check(voice.at("type") == kind, "Voice type");
            std::set<std::string> listed;
            for (const auto& name : voice.at("parameters")) listed.insert(name.get<std::string>());
            std::set<std::string> names;
            for (const auto& group : voiceParameterGroups(kind)) {
                check(!group.parameters.empty(), "Empty group");
                for (const auto& p : group.parameters) {
                    check(names.insert(p.name).second, "Duplicate parameter " + p.name);
                    check(p.step > 0, "Step of " + p.name);
                    check(listed.count(p.name), std::string(kind) + " voice lacks " + p.name);
                }
            }
            check(!names.count("closed"), "Termination listed as a slider");
            check(voiceParameterGroups(kind)[0].parameters[0].label == "Output level (dB)",
                  "Output level first, in dB");
        }
        check(noteName(60) == "C4" && noteName(0) == "C-1" && noteName(127) == "G9", "Note names");
        check(footageText(.5) == "16' / \xC3\x97" "0.5" && footageText(1.25) == "\xC3\x97" "1.25",
              "Footage text");
        check(footages().front().first == "32'" && footages().size() == 19, "Footages");
        check(dbText(0) == "-inf" && dbText(1) == "0" && dbText(std::pow(10., -.3)) == "-6", "dB text");
        check(dbValue(" -6,5 ") == -6.5 && dbValue("-inf") == -160 && dbValue("-400") == -160,
              "dB values");
        bool rejected = false;
        try {
            dbValue("loud");
        } catch (const std::exception&) {
            rejected = true;
        }
        check(rejected, "Invalid dB accepted");
        auto stop = newStop("Labels");
        auto id = importVoice(stop, read(base / "voices/01 Principal.voice.organ"), "01 Principal.voice.organ");
        addRank(stop, 0, id, 1., 0.);
        check(stop.at("voices").at(0).at("id") == id && libraryVoiceName(stop.at("voices").at(0)) == "01 Principal", "Library voice name");
        addSection(stop, 60);
        stop["sections"][1]["pipes"] = Json::array();
        auto labels = sectionLabels(stop);
        check(labels.size() == 2 && labels[0] == "0 \xE2\x80\x94 C-1 to B3 (1 pipes)" &&
                  labels[1] == "60 \xE2\x80\x94 C4 to G9 (0 pipes)",
              "Section labels: " + labels[0]);
        check(sectionEnd(stop, 0) == 59 && sectionEnd(stop, 60) == 127, "Section ends");
        std::cout << "Editor labels: Python groups, dB, footages and sections passed\n";
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
        return 1;
    }
}
