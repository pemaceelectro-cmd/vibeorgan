#include "Configuration/SessionSerializer.h"

#include <algorithm>
#include <chrono>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using namespace vpo;

void check(bool value, const char *description) {
    if (!value)
        throw std::runtime_error(description);
}

template <class Action> void rejects(Action action, const char *description) {
    try {
        action();
    } catch (const std::exception &) {
        return;
    }
    throw std::runtime_error(description);
}

class TestFiles {
public:
    TestFiles() {
        const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
        path = fs::current_path() / ("vpo-session-test-" + std::to_string(id));
        check(fs::create_directory(path), "Create session test directory");
    }
    ~TestFiles() {
        std::error_code ignored;
        fs::remove_all(path, ignored);
    }
    fs::path path;
};

void raw(const fs::path &path, const std::string &text) {
    std::ofstream out(path, std::ios::binary);
    out << text;
    out.close();
    check(static_cast<bool>(out), "Write test fixture");
}

std::string read(const fs::path &path) {
    std::ifstream in(path, std::ios::binary);
    check(static_cast<bool>(in), "Read test fixture");
    return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}

void testExamples(const fs::path &examples) {
    int profiles = 0;
    for (const auto &file : fs::directory_iterator(examples)) {
        const auto name = file.path().filename().u8string();
        if (name.size() >= 13 && name.substr(name.size() - 13) == ".console.json") {
            check(!SessionSerializer::loadProfile(file.path()).name.empty(),
                  "Load example profile");
            ++profiles;
        }
    }
    check(profiles == 7, "Expected seven generic hardware profiles");
    const auto session = SessionSerializer::loadSession(examples / "french-symphonic.vpo.json");
    check(fs::is_regular_file(session.organ) && session.mapping.keyboards.at("manual1") == "great",
          "Resolve the portable session's relative organ path");
    const auto registrations =
        SessionSerializer::loadRegistrations(examples / "french-symphonic.registration.json");
    check(registrations.memory.find(0, "piston/1"), "Load example registration");
}

void testFiles(const fs::path &root, const fs::path &examples) {
    const auto profileFile = root / "desk.console.json";
    const auto registrationFile = root / "stops.registration.json";
    const auto sessionFile = root / "last.vpo.json";
    auto settings = SessionSerializer::loadSession(examples / "french-symphonic.vpo.json");
    settings.profile = SessionSerializer::loadProfile(examples / "feedback-console.console.json");
    settings.audio = {{44100, 128, 2, 3}, "Saved output", "Saved driver"};
    settings.midiInput = "selected-midi";
    settings.gainDb = -17;
    settings.wetDb = -12;
    settings.keepAwake = true;
    settings.tuning = VpoTuning{415, 2};
    settings.console.transpose = -2;
    settings.acoustics = organ::authoredAcoustics(settings.organ);
    settings.registrations.memory.select(1);
    settings.registrations.crescendo = 0.5;
    settings.registrations.expression["expression/5:swell"] = 0.75;
    MidiRule exact;
    exact.device = "learned-input";
    exact.type = MidiType::ProgramChange;
    exact.number = 5;
    exact.mode = MidiMode::PressOnly;
    settings.mapping.learned.push_back(
        {{MidiControlKind::Piston, "piston/1"}, MidiLearnMode::Activation, exact});

    SessionSerializer::saveProfile(profileFile, settings.profile);
    check(SessionSerializer::loadProfile(profileFile).feedback.at("position").valueByte == 2,
          "Round-trip the portable feedback frame");
    SessionSerializer::saveRegistrations(registrationFile, settings.registrations);
    check(SessionSerializer::loadRegistrations(registrationFile).memory.activeBank() == 1,
          "Round-trip the active combination bank");

    SessionAutosave autosave(sessionFile);
    check(autosave.saveIfChanged(settings) && !autosave.saveIfChanged(settings),
          "Autosave publishes each distinct state once");
    const auto prior = read(sessionFile);
    settings.audio.format.left = settings.audio.format.right;
    rejects([&] { autosave.saveIfChanged(settings); }, "Reject an invalid audio route");
    check(read(sessionFile) == prior, "Invalid autosave replaced the previous valid session");
    settings.audio.format.left = 2;
    settings.gainDb = -18;
    check(autosave.saveIfChanged(settings) && read(sessionFile) != prior,
          "Atomically replace session");
    const auto restored = SessionSerializer::loadSession(sessionFile);
    check(restored.organ == settings.organ && restored.audio.device == "Saved output" &&
              restored.audio.driver == "Saved driver" &&
              restored.audio.format.sampleRate == 44100 &&
              restored.audio.format.bufferFrames == 128 && restored.midiInput == "selected-midi" &&
              restored.gainDb == -18 && restored.wetDb == -12 && restored.keepAwake &&
              restored.tuning->a4 == 415 &&
              restored.tuning->temperament == 2 && restored.console.transpose == -2 &&
              restored.acoustics.room == settings.acoustics.room &&
              restored.acoustics.zones == settings.acoustics.zones &&
              restored.registrations.crescendo == 0.5 &&
              restored.registrations.expression.at("expression/5:swell") == 0.75 &&
              std::get<MidiRule>(restored.mapping.learned.at(0).input).device == "learned-input",
          "Round-trip all session preferences and declarative mappings");

    const auto directoryTarget = root / "blocked.vpo.json";
    fs::create_directory(directoryTarget);
    rejects([&] { SessionSerializer::saveSession(directoryTarget, settings); },
            "Replacing a directory must fail");
    check(fs::is_directory(directoryTarget), "Atomic replacement removed the existing directory");
    for (const auto &file : fs::directory_iterator(root))
        check(file.path().filename().u8string().rfind(".vpo-save-", 0) != 0,
              "Leaked staging directory");

    const auto invalid = root / "invalid.json";
    for (const auto *contents :
         {"{", R"({"format":"vpo-session","version":2})",
          R"({"format":"vpo-session","version":1,"version":19})",
          R"({"format":"vpo-session","version":1,"audio":{"sample_rate":44100.5}})",
          R"({"format":"vpo-session","version":1,"organ":"sample.voice.json"})",
          R"({"format":"vpo-session","version":1,"audio":{"buffer_frames":-1}})",
          R"({"format":"vpo-session","version":1,"console":{"banks":0}})"}) {
        raw(invalid, contents);
        rejects([&] { SessionSerializer::loadSession(invalid); }, "Accept invalid session");
    }
    raw(invalid, R"({"format":"vpo-session","version":1,"console":{"banks":3}})");
    const auto incomplete = SessionSerializer::loadSession(invalid);
    check(incomplete.organ.empty() && incomplete.audio.format.sampleRate == 48000 &&
              !incomplete.keepAwake &&
              incomplete.registrations.memory.bankCount() == 3,
          "Incomplete session should receive safe defaults");
    raw(invalid,
        R"({"format":"vpo-console","version":1,"name":"bad","keyboards":{"k":{"port":"absent"}}})");
    rejects([&] { SessionSerializer::loadProfile(invalid); }, "Accept unknown profile port");
    raw(invalid,
        R"({"format":"vpo-console","version":1,"name":"bad","controls":{"k":{"type":"control_change","number":200}}})");
    rejects([&] { SessionSerializer::loadProfile(invalid); }, "Accept invalid control number");
    raw(invalid,
        R"({"format":"vpo-console","version":1,"name":"bad","ports":{"p":{}},"feedback":{"f":{"port":"p","on":[240,247],"value_byte":1}}})");
    rejects([&] { SessionSerializer::loadProfile(invalid); }, "Accept variable SysEx terminator");
    raw(invalid,
        R"({"format":"vpo-registration","version":1,"banks":1,"slots":[{"bank":1,"piston":"piston/1","registration":{}}]})");
    rejects([&] { SessionSerializer::loadRegistrations(invalid); }, "Accept out-of-range slot");

    auto output =
        resolveAudioSettings(restored.audio, {{42, 3, 4, 44100, "Saved output", "Saved driver"}});
    check(output.selection.device == 42 && output.format.right == 3 && !output.fallback,
          "Resolve saved output with current device index");
    output = resolveAudioSettings(restored.audio, {});
    check(output.fallback && output.selection.device == -1 && output.format.right == 1,
          "Fall back to stereo when saved output is absent");
}

void testRestore(const fs::path &root, const fs::path &examples) {
    using namespace std::chrono_literals;
    auto settings = SessionSerializer::loadSession(examples / "french-symphonic.vpo.json");
    settings.profile = SessionSerializer::loadProfile(examples / "feedback-console.console.json");
    settings.profile.ports.at("console") = {"keys", "out"};
    organ::StopRanks ranks;
    std::istringstream input(organ::compileDocument(settings.organ, 48000, ranks),
                             std::ios::binary);
    auto engine = organ::Engine::load(input);
    OrganConsole console(*engine, ranks, settings.console);
    const auto stop = console.definition().stops.front().id;
    const auto &division = console.definition().manuals.front().division;
    settings.registrations.manual.stops = {{stop, false}, {"absent-stop", true}};
    settings.registrations.memory.select(1);
    settings.registrations.memory.store(1, "piston/1",
                                        {{{stop, true}, {"absent-stop", true}}, {}, {}});
    settings.mapping.controls["drawstop1"] = {MidiControlKind::Stop, stop};
    settings.mapping.controls["missing-control"] = {MidiControlKind::Stop, "absent-stop"};
    settings.mapping.feedback["drawstopLamp"] = {MidiControlKind::Stop, stop};
    const auto path = root / "restored.vpo.json";
    SessionSerializer::saveSession(path, settings);
    settings = SessionSerializer::loadSession(path);
    console.restoreRegistration(settings.registrations);
    check(console.state().combinations.activeBank() == 1 &&
              !console.state().registration.stops.at(stop) &&
              !console.state().registration.stops.count("absent-stop"),
          "Restore known manual registration and bank");

    SimulatedMidiBackend backend;
    backend.connect("unrelated");
    MidiClock::time_point now{};
    MidiControls midi(backend, MidiRouter([&](const auto &id, int note, bool down) {
                          console.apply(SetKey{id, note, down, KeySource::Midi});
                      }),
                      console, {1ms, 20ms}, [&] { return now; });
    SessionBindings bindings(settings, console, midi, backend);
    check(bindings.warnings().size() == 3, "Report missing endpoints and mapping references");
    const auto send = [&](const char *id, MidiBytes bytes) {
        MidiPacket packet;
        packet.size = bytes.size();
        std::copy(bytes.begin(), bytes.end(), packet.bytes.begin());
        check(backend.send(id, packet), "Send simulated MIDI");
        midi.poll();
    };
    midi.poll();
    const auto pitch = static_cast<std::uint8_t>(division.low);
    send("unrelated", {0x90, pitch, 100});
    check(!console.state().heldKeys.at(division.name).any(), "Missing input became a wildcard");

    backend.connect("keys");
    backend.connectOutput("out");
    midi.poll();
    check(backend.takeOutput("out") == std::vector<MidiBytes>{{183, 20, 0}},
          "Restored feedback activates on reconnect");
    send("keys", {0x90, pitch, 100});
    check(console.state().heldKeys.at(division.name).test(pitch), "Restore keyboard mapping");
    now += 1ms;
    send("keys", {183, 20, 127});
    check(console.state().registration.stops.at(stop) &&
              backend.takeOutput("out") == std::vector<MidiBytes>{{183, 20, 127}},
          "Restore wire controls and MIDI feedback");
    now += 30ms;
    check(midi.learn().arm({{MidiControlKind::Stop, stop}, MidiLearnMode::Activation}),
          "Arm learning");
    send("keys", {183, 20, 127});
    check(midi.learn().resolve(MidiLearnDecision::Replace).has_value(), "Replace profile mapping");
    bindings.capture(settings, console, midi);
    SessionSerializer::saveSession(path, settings);
    const auto learned = SessionSerializer::loadSession(path);
    check(!learned.mapping.controls.count("drawstop1") &&
              learned.mapping.controls.count("missing-control") &&
              learned.mapping.learned.size() == 1,
          "Persist learning and preserve unresolved mappings for later repair");
    check(learned.registrations.memory.find(1, "piston/1") &&
              learned.registrations.manual.stops.at(stop),
          "Capture the live bank and stop state");
    check(console.apply(RecallPiston{"piston/1"}) &&
              !console.state().registration.stops.count("absent-stop"),
          "Ignore foreign stop references on recall");
}
}

int main(int argc, char **argv) {
    try {
        check(argc == 2, "Expected the VPO examples directory");
        const auto examples = fs::absolute(argv[1]);
        TestFiles files;
        testExamples(examples);
        testFiles(files.path, examples);
        testRestore(files.path, examples);
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
