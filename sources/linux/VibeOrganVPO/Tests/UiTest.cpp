// Console tab model, responsive geometry and control-thread communication.
// The Win32 view uses these platform-independent parts.
#include "Application/SleepInhibitor.h"
#include "Application/VpoSession.h"
#include "MIDI/MidiInput.h"
#include "UI/ConsoleController.h"
#include "UI/ConsoleGeometry.h"
#include "UI/JsonForm.h"

#include <algorithm>
#include <chrono>
#ifdef _MSC_VER
#include <crtdbg.h>
#endif
#include <exception>
#include <cstdlib>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <thread>

namespace {
using namespace vpo;
using namespace vpo::ui;

void check(bool condition, const std::string &description) {
    if (!condition)
        throw std::runtime_error(description);
}

// The example organs and their compositions.
std::vector<std::filesystem::path> organs(const std::filesystem::path &examples) {
    std::vector<std::filesystem::path> result;
    for (const auto &folder : {examples, examples / "compositions"}) {
        for (const auto &entry : std::filesystem::directory_iterator(folder)) {
            const auto name = entry.path().filename().u8string();
            if (name.size() > 11 && name.substr(name.size() - 11) == ".organ.json")
                result.push_back(entry.path());
        }
    }
    std::sort(result.begin(), result.end());
    return result;
}

void testLayoutModel(const VpoSession &session, const ConsoleLayoutModel &model,
                     const std::string &name) {
    const auto &definition = session.console().definition();
    check(!model.organName.empty(), name + ": organ name");
    check(model.stops.size() == definition.stops.size(), name + ": stop count");
    check(model.couplers.size() == definition.couplers.size(), name + ": coupler count");
    std::multiset<int> stops, couplers, jambs(model.jambs.begin(), model.jambs.end());
    std::multiset<int> keyboards(model.manuals.begin(), model.manuals.end());
    keyboards.insert(model.pedalboards.begin(), model.pedalboards.end());
    for (int d = 0; d < static_cast<int>(model.divisions.size()); ++d) {
        const auto &division = model.divisions[d];
        check(!division.label.empty() && !division.tremulantId.empty(), name + ": division");
        check(jambs.count(d) == 1 && keyboards.count(d) == 1, name + ": division placement");
        for (const int stop : division.stops) {
            check(model.stops.at(stop).division == d, name + ": stop grouping");
            stops.insert(stop);
        }
        for (const int coupler : division.couplers) {
            check(model.couplers.at(coupler).played == d, name + ": coupler grouping");
            check(!model.couplers[coupler].label.empty(), name + ": coupler label");
            couplers.insert(coupler);
        }
        check(division.pistons.size() == 4, name + ": divisional pistons");
    }
    check(stops.size() == model.stops.size() &&
              std::set<int>(stops.begin(), stops.end()).size() == stops.size(),
          name + ": every stop belongs to one jamb");
    check(couplers.size() == model.couplers.size(), name + ": every coupler belongs to one jamb");
    check(model.generalPistons.size() == 4 && model.banks == 4, name + ": combination pistons");
    check(!model.crescendoId.empty(), name + ": crescendo");
}

void testDefaultCrescendo(VpoSession &session, const std::string &name) {
    const auto &definition = session.console().definition();
    const auto steps = defaultCrescendo(definition);
    check(steps.size() == 12, name + ": crescendo levels");
    std::set<std::string> added;
    for (const auto &step : steps) {
        check(step.removeStopIds.empty() && step.removeCouplerIds.empty(),
              name + ": the default crescendo only adds controls");
        for (const auto &id : step.stopIds)
            check(added.insert(id).second, name + ": a stop enters the crescendo once");
    }
    check(added.size() * 10 >= definition.stops.size() * 7,
          name + ": the full crescendo draws most stops");
    check(session.apply(ConfigureCrescendo{steps}), name + ": default crescendo is accepted");
    check(session.apply(GeneralCancel{}), name + ": cancel");
    check(session.apply(SetCrescendo{"crescendo", 1.0}), name + ": crescendo full");
    const auto full = session.console().effectiveRegistration();
    std::size_t enabled = 0;
    for (const auto &[id, on] : full.stops)
        enabled += on;
    check(enabled == added.size(), name + ": full crescendo enables its stops");
    check(session.apply(SetCrescendo{"crescendo", 0.0}), name + ": crescendo closed");
}

// Interactive areas must stay separate, inside the window, and large enough to touch.
void testGeometry(const ConsoleLayoutModel *model, float w, float h, const std::string &name) {
    const auto input = geometryInput(model, w, h);
    const auto g = computeConsoleGeometry(input);
    const auto label = name + " at " + std::to_string(int(w)) + "x" + std::to_string(int(h));
    const auto touch = [&](const Rect &r, float minimum, const std::string &what) {
        check(width(r) >= minimum && height(r) >= 26.f, label + ": " + what + " is too small");
        check(inside(r, g.bounds), label + ": " + what + " leaves the window");
    };
    const auto separate = [&](const std::vector<Rect> &rects, const std::string &what) {
        for (std::size_t i = 0; i < rects.size(); ++i)
            for (std::size_t j = i + 1; j < rects.size(); ++j)
                check(!overlaps(rects[i], rects[j]), label + ": overlapping " + what);
    };
    check(g.fontSize >= g.minimumFont && g.minimumFont >= 11, label + ": text size");

    for (const auto *r : {&g.load, &g.panic, &g.tab, &g.record, &g.recordMode})
        touch(*r, 60, "header button");
    check(width(g.title) >= 150, label + ": organ name area");
    separate({g.brand, g.tab, g.title, g.record, g.recordMode, g.load, g.panic}, "header items");

    std::vector<Rect> keyslip{g.bankPrevious, g.bank, g.bankNext, g.set, g.cancel, g.previous,
                              g.next};
    keyslip.insert(keyslip.end(), g.generals.begin(), g.generals.end());
    for (const auto &r : keyslip) {
        touch(r, 28, "keyslip control");
        check(inside(r, g.keyslip), label + ": keyslip control outside the keyslip");
    }
    separate(keyslip, "keyslip controls");
    separate({g.header, g.jambs, g.keyslip, g.keyboardArea}, "console areas");

    std::vector<Rect> frames;
    for (std::size_t c = 0; c < g.columns.size(); ++c) {
        const auto &column = g.columns[c];
        frames.push_back(column.frame);
        check(inside(column.frame, g.jambs), label + ": jamb outside its area");
        std::vector<Rect> controls(column.pistons);
        controls.insert(controls.end(), column.slots.begin(), column.slots.end());
        controls.push_back(column.title);
        for (const auto &slot : column.slots)
            touch(slot, 80, "stop or coupler");
        for (const auto &piston : column.pistons)
            touch(piston, 28, "divisional piston");
        if (column.pages > 1) {
            touch(column.previous, 28, "page button");
            touch(column.next, 28, "page button");
            controls.push_back(column.previous);
            controls.push_back(column.next);
            check(width(column.title) >= 40, label + ": jamb title");
        }
        for (const auto &r : controls)
            check(inside(r, column.frame), label + ": control outside its jamb");
        separate(controls, "jamb controls");
        check(column.pages * column.slots.size() >= input.columns[c].items,
              label + ": pagination misses items");
    }
    separate(frames, "jambs");

    std::vector<Rect> bottom(g.sliders);
    for (const auto *rows : {&g.manuals, &g.pedals})
        for (const auto &row : *rows) {
            check(inside(row.keys, g.keyboardArea), label + ": keyboard outside its area");
            check(height(row.keys) >= 22, label + ": keyboard too short");
            bottom.push_back(row.keys);
            bottom.push_back(row.label);
        }
    separate(bottom, "keyboards, labels and pedals");
    for (const auto &slider : g.sliders)
        touch(slider, 44, "expression or crescendo pedal");

    // Natural keys stay wide enough to aim at, and pedals wider than manual keys.
    const auto naturals = [](const Rect &keys, int low, int high) {
        int count = 0;
        for (int n = low; n <= high; ++n)
            count += !organ::ui::isBlack(n);
        return width(keys) / count;
    };
    float manualKey = 0;
    for (std::size_t i = 0; i < g.manuals.size(); ++i) {
        manualKey = naturals(g.manuals[i].keys, input.manuals[i].low, input.manuals[i].high);
        check(manualKey >= 11.f, label + ": manual keys too narrow");
    }
    for (std::size_t i = 0; i < g.pedals.size(); ++i)
        check(naturals(g.pedals[i].keys, input.pedals[i].low, input.pedals[i].high) >=
                  std::max(14.f, manualKey),
              label + ": pedal keys too narrow");
}

// Sanitizer and Debug builds run many times slower: VPO_TEST_TIMEOUT_SCALE stretches waits.
std::chrono::steady_clock::duration timeout(int seconds) {
    double scale = 1;
    if (const char *text = std::getenv("VPO_TEST_TIMEOUT_SCALE"))
        scale = std::max(1., std::atof(text));
    return std::chrono::duration_cast<std::chrono::steady_clock::duration>(
        std::chrono::duration<double>(seconds * scale));
}

// VPO_TEST_TRACE prints each wait and phase, to locate a failure in slow builds.
void trace(const std::string &what) {
    if (std::getenv("VPO_TEST_TRACE"))
        std::cerr << what << std::endl;
}

[[noreturn]] void timedOut(const std::string &what) {
    // Report first: unwinding through live controller threads may end the process.
    std::cerr << "Timed out waiting for " << what << std::endl;
    throw std::runtime_error("Timed out waiting for " + what);
}

template <typename Predicate>
std::shared_ptr<const ConsoleSnapshot> waitFor(const ConsoleController &controller,
                                               Predicate predicate, const std::string &what) {
    trace("Waiting for " + what);
    const auto deadline = std::chrono::steady_clock::now() + timeout(30);
    while (std::chrono::steady_clock::now() < deadline) {
        auto snapshot = controller.snapshot();
        if (snapshot && predicate(*snapshot))
            return snapshot;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    timedOut(what);
}

int indexOf(const std::vector<std::string> &items, const std::string &id) {
    const auto found = std::find(items.begin(), items.end(), id);
    check(found != items.end(), "Missing control " + id);
    return static_cast<int>(found - items.begin());
}

MidiPacket note(int pitch, bool down) {
    MidiPacket packet;
    packet.bytes = {static_cast<std::uint8_t>(down ? 0x90 : 0x80), static_cast<std::uint8_t>(pitch),
                    static_cast<std::uint8_t>(down ? 100 : 0)};
    packet.size = 3;
    return packet;
}

template <class Predicate>
std::shared_ptr<const SettingsSnapshot> waitSettings(ConsoleController &controller,
                                                      Predicate ready, const char *description) {
    trace(std::string("Waiting for ") + description);
    const auto deadline = std::chrono::steady_clock::now() + timeout(10);
    do {
        auto snapshot = controller.settingsSnapshot();
        if (snapshot && ready(*snapshot))
            return snapshot;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    } while (std::chrono::steady_clock::now() < deadline);
    timedOut(description);
}

void testController(const std::filesystem::path &organ, const std::filesystem::path &other) {
    auto backend = std::make_unique<SimulatedMidiBackend>();
    auto &midi = *backend;
    midi.connect("keys", "Test keyboard");
    ControllerOptions options;
    options.liveAudio = false;
    options.organ = organ;
    ConsoleController controller(std::move(backend), options);

    auto snapshot = waitFor(controller, [](const auto &s) { return s.layout && !s.loading; },
                            "the organ to load");
    const auto layout = snapshot->layout;
    check(snapshot->error.empty(), "Load error: " + snapshot->error);
    check(snapshot->status.find("stops") != std::string::npos, "Status describes the organ");
    check(layout->crescendoLevels == 12, "Default crescendo installed");

    // Stops follow commands from the view.
    const int stop = layout->divisions[layout->manuals.back()].stops.front();
    const bool initial = snapshot->stops[stop];
    controller.post(ConsoleCommand{SetStop{layout->stops[stop].id, !initial}});
    snapshot = waitFor(controller, [&](const auto &s) { return s.stops[stop] != initial; },
                       "a stop change");

    // MIDI channel 1 plays the first division; the view sees the held key.
    const int first = 0;
    const int pitch = std::clamp(60, layout->divisions[first].low, layout->divisions[first].high);
    check(midi.send("keys", note(pitch, true)), "Send MIDI Note On");
    waitFor(controller, [&](const auto &s) { return s.held[first].test(pitch); }, "a MIDI key");
    check(midi.send("keys", note(pitch, false)), "Send MIDI Note Off");
    waitFor(controller, [&](const auto &s) { return !s.held[first].test(pitch); },
            "a MIDI release");

    // Screen keys use the console source and Panic releases them.
    const auto &division = layout->divisions[layout->manuals.front()];
    const int manual = layout->manuals.front();
    controller.post(ConsoleCommand{SetKey{division.id, division.low, true}});
    waitFor(controller, [&](const auto &s) { return s.held[manual].test(division.low); },
            "a screen key");
    controller.post(Panic{});
    waitFor(controller, [&](const auto &s) { return s.held[manual].none(); }, "Panic");

    // Couplers make keys sound on another division.
    const auto coupler = std::find_if(layout->couplers.begin(), layout->couplers.end(),
                                      [](const auto &c) { return c.semitones == 0; });
    if (coupler != layout->couplers.end()) {
        const int index = static_cast<int>(coupler - layout->couplers.begin());
        const auto &played = layout->divisions[coupler->played];
        const auto &sounding = layout->divisions[coupler->sounding];
        const int key = std::max(played.low, sounding.low);
        controller.post(ConsoleCommand{SetCoupler{coupler->id, true}});
        controller.post(ConsoleCommand{SetKey{played.id, key, true}});
        waitFor(controller,
                [&](const auto &s) {
                    return s.couplers[index] && s.sounding[coupler->sounding].test(key) &&
                           !s.held[coupler->sounding].test(key);
                },
                "a coupled key");
        controller.post(ConsoleCommand{SetKey{played.id, key, false}});
    }

    // Tremulants, expression and crescendo.
    controller.post(SetTremulantEnabled{division.tremulantId, true});
    waitFor(controller, [&](const auto &s) { return s.tremulants[manual]; }, "a tremulant");
    controller.post(SetTremulantEnabled{division.tremulantId, false});
    waitFor(controller, [&](const auto &s) { return !s.tremulants[manual]; }, "tremulant off");
    if (!layout->expressions.empty()) {
        controller.post(ConsoleCommand{SetExpression{layout->expressions[0].id, 0.25}});
        waitFor(controller, [](const auto &s) { return s.expression[0] == 0.25; }, "expression");
    }
    controller.post(ConsoleCommand{GeneralCancel{}});
    waitFor(controller, [](const auto &s) { return s.cancelled; }, "General Cancel");
    controller.post(ConsoleCommand{SetCrescendo{layout->crescendoId, 1.0}});
    snapshot = waitFor(controller, [](const auto &s) { return s.crescendoLevel == 12; },
                       "the full crescendo");
    check(std::count(snapshot->effectiveStops.begin(), snapshot->effectiveStops.end(), true) > 0 &&
              std::count(snapshot->stops.begin(), snapshot->stops.end(), true) == 0,
          "The crescendo sounds stops without drawing them");
    controller.post(ConsoleCommand{SetCrescendo{layout->crescendoId, 0.0}});

    // Set, general pistons, sequencer and banks.
    const auto &general = layout->generalPistons;
    controller.post(ConsoleCommand{SetStop{layout->stops[stop].id, true}});
    controller.post(ConsoleCommand{ArmCombinationSet{true}});
    waitFor(controller, [](const auto &s) { return s.setArmed; }, "Set");
    controller.post(ConsoleCommand{PressPiston{general[1]}});
    waitFor(controller, [](const auto &s) { return !s.setArmed && s.generalStored[1]; },
            "a stored piston");
    controller.post(ConsoleCommand{GeneralCancel{}});
    controller.post(ConsoleCommand{PressPiston{general[1]}});
    waitFor(controller, [&](const auto &s) { return s.generalActive[1] && s.stops[stop]; },
            "a recalled piston");
    controller.post(ConsoleCommand{NavigateRegistration{true}});
    waitFor(controller, [](const auto &s) { return s.canNavigate && s.generalActive[1]; },
            "the sequencer with one combination");
    controller.post(ConsoleCommand{SelectCombinationBank{1}});
    waitFor(controller,
            [](const auto &s) { return s.bank == 1 && !s.generalStored[1] && !s.canNavigate; },
            "another bank");

    const int divisional = indexOf(layout->divisionalPistons, layout->divisionalPistons.front());
    controller.post(ConsoleCommand{ArmCombinationSet{true}});
    controller.post(ConsoleCommand{PressPiston{layout->divisionalPistons[divisional]}});
    waitFor(controller, [&](const auto &s) { return s.divisionalStored[divisional]; },
            "a divisional piston");

    controller.post(ViewSettings{SettingsPage::Midi});
    auto settings = waitSettings(controller, [](const auto &s) {
        return s.page == SettingsPage::Midi && s.inputs.size() == 1 && !s.document.empty();
    }, "the MIDI settings");
    controller.post(SelectMidiPorts{"keys", std::nullopt});
    waitSettings(controller, [](const auto &s) { return s.midiInput == "keys"; },
                 "the selected MIDI port");
    controller.post(MidiLearnRequest{{MidiControlKind::Manual, division.id}, MidiLearnMode::Keyboard});
    waitSettings(controller, [](const auto &s) { return s.learnArmed; }, "MIDI Learn");
    check(midi.send("keys", note(pitch, true)), "Send a note to MIDI Learn");
    waitSettings(controller, [](const auto &s) { return s.learnReady && !s.conflicts.empty(); },
                 "a learned binding with a conflict");
    controller.post(MidiLearnDecision::Replace);
    settings = waitSettings(controller, [](const auto &s) {
        return s.status == "MIDI binding saved" && s.learned.size() == 1;
    }, "replacement binding");
    check(settings->learned.front().find("keys, channel") != std::string::npos,
          "The learned assignment names its source");
    controller.post(RemoveLearnedBinding{0});
    waitSettings(controller, [](const auto &s) { return s.learned.empty(); },
                 "removal of the learned assignment");
    controller.post(MidiLearnRequest{{MidiControlKind::Manual, division.id}, MidiLearnMode::Keyboard});
    waitSettings(controller, [](const auto &s) { return s.learnArmed; }, "MIDI Learn again");
    check(midi.send("keys", note(pitch, false)) && midi.send("keys", note(pitch, true)),
          "Send a note to MIDI Learn again");
    waitSettings(controller, [](const auto &s) { return s.learnReady; }, "a second proposal");
    controller.post(MidiLearnDecision::Replace);
    waitSettings(controller, [](const auto &s) { return s.learned.size() == 1; },
                 "the restored binding");
    check(midi.send("keys", note(pitch, false)), "Release the learning note");

    // The console faders set the master volume and the wet/dry balance in dB.
    controller.post(SetLevel{SetLevel::Kind::Gain, -7.5});
    controller.post(SetLevel{SetLevel::Kind::Wet, -12});
    waitFor(controller, [](const auto &s) { return s.gainDb == -7.5 && s.wetDb == -12; },
            "the console output levels");
    controller.post(SetLevel{SetLevel::Kind::Gain, 0});
    waitFor(controller, [](const auto &s) { return s.gainDb == 0; }, "the restored volume");

    // Right-click MIDI Learn on the console assigns the first input at once; Unlearn removes it.
    const MidiControlTarget stopTarget{MidiControlKind::Stop, layout->stops[stop].id};
    const auto stopLearned = [&](const ConsoleSnapshot &s) {
        return std::find(s.learnedTargets.begin(), s.learnedTargets.end(), stopTarget) !=
               s.learnedTargets.end();
    };
    MidiPacket control;
    control.bytes = {0xBF, 20, 127};
    control.size = 3;
    controller.post(ConsoleMidiLearn{{stopTarget, MidiLearnMode::Toggle}, "Test stop"});
    waitFor(controller, [&](const auto &s) { return s.learnTarget == stopTarget; },
            "console MIDI Learn");
    check(midi.send("keys", control), "Send a control change to console MIDI Learn");
    snapshot = waitFor(controller, [&](const auto &s) { return !s.learnTarget && stopLearned(s); },
                       "the console learned assignment");
    check(snapshot->status.find("MIDI assigned") != std::string::npos,
          "The status reports the console assignment");
    const bool beforeLearned = snapshot->stops[stop];
    check(midi.send("keys", control), "Send the learned control change");
    waitFor(controller, [&](const auto &s) { return s.stops[stop] != beforeLearned; },
            "the learned control change toggling the stop");
    controller.post(ConsoleMidiUnlearn{stopTarget, "Test stop"});
    snapshot = waitFor(controller, [&](const auto &s) { return !stopLearned(s); },
                       "console MIDI Unlearn");
    check(snapshot->status.find("MIDI assignment removed") != std::string::npos,
          "The status reports the console removal");
    controller.post(ConsoleMidiLearn{{stopTarget, MidiLearnMode::Activation}, "Test stop"});
    waitFor(controller, [&](const auto &s) { return s.learnTarget.has_value(); },
            "console MIDI Learn before cancel");
    controller.post(MidiLearnDecision::Cancel);
    waitFor(controller, [&](const auto &s) { return !s.learnTarget && !stopLearned(s); },
            "cancelled console MIDI Learn");

    controller.post(ViewSettings{SettingsPage::Registrations});
    settings = waitSettings(controller, [](const auto &s) {
        return s.page == SettingsPage::Registrations && !s.document.empty();
    }, "registration settings");
    check(settings->bank == 1 && !settings->pistons.empty(), "Registration state in settings");

    controller.post(ViewSettings{SettingsPage::Audio});
    waitSettings(controller, [](const auto &s) { return s.page == SettingsPage::Audio; },
                 "audio settings");
    controller.post(ApplyAudioSettings{R"({"stream":{"sample_rate":44100,"buffer_frames":128},
                                          "gain_db":-10,"wet_db":-8,"keep_awake":true})",
                                        {}, {}});
    // Without administrator rights the controller refuses the option and allows sleep.
    const bool elevated = SleepInhibitor::permitted();
    waitSettings(controller, [elevated](const auto &s) {
        const std::string expected =
            elevated ? "Audio settings applied" : SleepInhibitor::deniedMessage;
        return s.status == expected && s.audioFormat.sampleRate == 44100 && s.gainDb == -10 &&
               s.wetDb == -8 && s.keepAwake == elevated;
    }, "applied audio settings");
    // Without live audio, the ASIO driver window is refused and the stream format is kept.
    controller.post(ShowAudioControlPanel{0, nullptr});
    waitSettings(controller, [](const auto &s) {
        return s.status.find("Live audio is not available") != std::string::npos &&
               s.audioFormat.sampleRate == 44100;
    }, "refused driver settings window");

    controller.post(ViewSettings{SettingsPage::Organ});
    waitSettings(controller, [](const auto &s) { return s.page == SettingsPage::Organ; },
                 "organ settings");
    controller.post(ApplyOrganSettings{R"({"a4_hz":415,"transpose":2})", 2});
    waitSettings(controller, [](const auto &s) {
        return s.status == "Organ settings applied" && s.a4 == 415 &&
               s.temperament == 2 && s.transpose == 2;
    }, "applied organ settings");
    controller.post(ConsoleCommand{SetKey{division.id, division.low, true}});
    waitFor(controller, [&](const auto &s) {
        return s.held[manual].test(division.low) && s.sounding[manual].test(division.low + 2);
    }, "a transposed screen key");
    controller.post(ConsoleCommand{SetKey{division.id, division.low, false}});
    controller.post(ViewSettings{SettingsPage::Performance});
    waitSettings(controller, [](const auto &s) {
        return s.page == SettingsPage::Performance && !s.audioRunning;
    }, "performance snapshot with audio disabled");
    controller.post(ViewSettings{SettingsPage::Console});
    const auto configuredLayout = controller.snapshot()->layout;

    // A failed load keeps the current organ; a valid one replaces the layout.
    controller.post(LoadOrgan{organ.parent_path() / "missing.organ.json"});
    snapshot = waitFor(controller, [](const auto &s) { return !s.error.empty() && !s.loading; },
                       "a load error");
    check(snapshot->layout == configuredLayout, "The current organ remains after a load error");
    controller.post(LoadOrgan{other});
    snapshot = waitFor(
        controller, [&](const auto &s) { return s.layout && s.layout != configuredLayout && !s.loading; },
        "another organ");
    check(snapshot->error.empty(), "Second organ loads cleanly");
}

void testIdleController() {
    ControllerOptions options;
    options.liveAudio = false;
    ConsoleController controller(std::make_unique<SimulatedMidiBackend>(), options);
    const auto snapshot = waitFor(controller, [](const auto &s) { return s.revision > 0; },
                                  "the initial state");
    check(!snapshot->layout && snapshot->status.find("No organ") != std::string::npos,
          "Idle status without an organ");
    controller.post(Panic{});
    controller.post(ConsoleCommand{SetStop{"missing", true}});
}
}

void testJsonForm() {
    const std::string room = R"({"width": 14, "wet": 0.45, "mic_l": "Wide cardioid",
        "rt60_bands": [4.0, 3.8], "nested": {"kept": true}})";
    auto entries = formEntries(room);
    // The four fields, then the late network and its five options with their defaults.
    check(entries.size() == 10, "Form lists numbers, text and number lists only");
    for (auto &entry : entries) {
        if (entry.key == "width")
            entry.text = "20";
        else if (entry.key == "rt60_bands")
            entry.text = "2.5, 2";
    }
    const auto edited = formEntries(applyForm(room, entries));
    const auto value = [&](const char *key) {
        return std::find_if(edited.begin(), edited.end(),
                            [&](const auto &entry) { return entry.key == key; })->text;
    };
    check(value("width") == "20" && value("rt60_bands") == "2.5, 2.0" && value("wet") == "0.45",
          "Form values are applied and integers stay integers");
    check(applyForm(room, entries).find("\"kept\"") != std::string::npos,
          "Members without a field are preserved");
    for (auto &entry : entries)
        if (entry.key == "wet")
            entry.text = "wide";
    bool rejected = false;
    try {
        applyForm(room, entries);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    check(rejected, "A non-numeric value is rejected");
    // The late network and the microphone patterns are drop-down choices; only listed
    // values apply. A room hides the parameters of the reference path, and the settings
    // of the retired late engine become RT60 bands.
    const std::string late =
        R"({"late_engine": "sdn", "rt60_bands": [2, 2, 2, 2, 2, 2, 2, 2], "size": 1.1,)"
        R"( "spin": 0.6, "sdn_space": "chapel", "sdn_decay": "space", "mic_l": "Cardioid",)"
        R"( "width": 10, "depth": 20, "height": 8})";
    auto choices = formEntries(late);
    const auto choice = [&](const std::string &key) {
        return std::find_if(choices.begin(), choices.end(),
                            [&](const auto &e) { return e.key == key; });
    };
    check(choice("size") == choices.end() && choice("spin") == choices.end() &&
              choice("sdn_space") == choices.end() && choice("late_engine") == choices.end(),
          "Reference parameters and retired settings are hidden in a room");
    check(choice("rt60_bands")->text.rfind("4.15, 3.5, ", 0) == 0,
          "The decay of a retired space becomes RT60 bands");
    check(choice("late_network")->kind == FormEntry::Kind::Choice &&
              choice("late_network")->text == "single" &&
              choice("late_network")->choices.size() == 2 &&
              choice("mic_l")->kind == FormEntry::Kind::Choice &&
              choice("coupled_decay_ratio") != choices.end(),
          "Late network and microphone pattern are choices, with default values");
    choice("late_network")->text = "coupled";
    const auto appliedLate = applyForm(late, choices);
    check(appliedLate.find("\"coupled\"") != std::string::npos &&
              appliedLate.find("\"size\"") != std::string::npos &&
              appliedLate.find("sdn_") == std::string::npos,
          "Selecting the coupled volumes applies; hidden keys are kept");
    choice("late_network")->text = "barn";
    rejected = false;
    try {
        applyForm(late, choices);
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    check(rejected, "An unlisted choice is rejected");
    const std::string zones = R"([{"id": "a", "name": "Great", "gain_db": 0}, {"id": "b", "gain_db": -3}])";
    check(formElementNames(zones) == std::vector<std::string>{"Great", "b"}, "Zone names");
    const auto gain = [](auto &&items) {
        return std::find_if(items.begin(), items.end(),
                            [](const auto &entry) { return entry.key == "gain_db"; });
    };
    auto zone = formEntries(zones, 1);
    gain(zone)->text = "-6";
    const auto applied = applyForm(zones, zone, 1);
    const auto first = formEntries(applied, 0), second = formEntries(applied, 1);
    check(gain(second)->text == "-6" && gain(first)->text == "0",
          "Editing one zone leaves the others unchanged");
}

int main(int argc, char **argv) {
    // Report aborts instead of exiting silently (Debug CRT checks and std::terminate).
#ifdef _MSC_VER
    for (const int kind : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(kind, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(kind, _CRTDBG_FILE_STDERR);
    }
#endif
    std::set_terminate([] {
        std::cerr << "VPO console tab test: std::terminate called" << std::endl;
        std::abort();
    });
    try {
        testJsonForm();
        check(argc == 2, "Usage: vibeorgan_vpo_ui_test <examples/organs>");
        const std::filesystem::path examples = argv[1];
        const auto paths = organs(examples);
        check(paths.size() >= 11, "The example organs were not found");
        const std::vector<std::pair<float, float>> sizes{
            {720.f, 480.f},   {784.f, 521.f},   {800.f, 552.f},  {1024.f, 700.f},
            {1280.f, 800.f},  {1366.f, 728.f},  {1920.f, 1050.f}, {2560.f, 1400.f},
            {720.f, 1000.f},  {1920.f, 480.f},  {3840.f, 2100.f}};
        for (const auto &[w, h] : sizes)
            testGeometry(nullptr, w, h, "empty console");
        for (const auto &path : paths) {
            VpoSession session(path);
            const auto name = path.filename().u8string();
            const auto model = buildLayoutModel(session.console().definition(),
                                                session.engine().name(), path);
            testLayoutModel(session, *model, name);
            testDefaultCrescendo(session, name);
            for (const auto &[w, h] : sizes)
                testGeometry(model.get(), w, h, name);
        }
        trace("Layouts checked"); // Progress marker for slow builds.
        testIdleController();
        trace("Idle controller checked"); // Progress marker for slow builds.
        testController(examples / "02 French Symphonic - 1880 - Three manuals.organ.json",
                       examples / "03 French Classical - 1750 - Four manuals.organ.json");
        std::cout << "VPO console tab: " << paths.size() << " organs at " << sizes.size()
                  << " window sizes, controller round trips passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << "VPO console tab test failed: " << error.what() << '\n';
        return 1;
    }
}
