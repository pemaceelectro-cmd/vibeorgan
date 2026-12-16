// Qt window test, run without a display (QT_QPA_PLATFORM=offscreen) and without an audio
// device: the workflows of the Windows Studio GUI smoke tests (studio.tcl --smoke and
// tests/EditorSmoke.tcl), driven through the Qt widgets.
//   studio_qt_test <examples>          fixture documents, then the editors
//   studio_qt_test --blank <examples>  fresh startup documents
// STUDIO_QT_SCREENSHOTS=<folder> saves the workspaces as studio-<name>.png for review.
#include "CommandList.h"
#include "PianoRoll.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollBar>
#include <QTabWidget>
#include <QTest>

#include <cmath>
#include <fstream>
#include <iostream>
#include <stdexcept>

namespace studio::gui {
namespace {
void check(bool condition, const std::string& message) {
    if (!condition)
        throw std::runtime_error(message);
}

void settle() {
    for (int i = 0; i < 5; ++i) {
        QApplication::processEvents();
        QTest::qWait(5);
    }
}

void screenshot(QWidget& window, const std::string& name) {
    if (const char* folder = std::getenv("STUDIO_QT_SCREENSHOTS"); folder && *folder) {
        settle();
        window.grab().save(QString::fromUtf8(folder) + "/studio-" + q(name) + ".png");
    }
}

QPushButton* buttonNamed(QWidget* parent, const QString& text) {
    for (auto* b : parent->findChildren<QPushButton*>())
        if (b->text() == text && b->isVisible())
            return b;
    throw std::runtime_error("Missing button " + s(text));
}

void mouse(QWidget* widget, QEvent::Type type, QPointF position, Qt::MouseButton button,
           Qt::MouseButtons buttons) {
    QMouseEvent event(type, position, widget->mapToGlobal(position), button, buttons,
                      Qt::NoModifier);
    QApplication::sendEvent(widget, &event);
}
}

struct StudioWindowTest {
    StudioWindow& w;
    std::vector<std::string> errors;

    std::string run(std::vector<std::string> args) { return w.call(args); }
    std::string json(const std::string& kind, const std::string& key) {
        return run({"json", kind, key});
    }
    double voiceValue(const std::string& name) {
        for (const auto& row : rows(run({"voice_rows", s(w.voiceNote_->text())})))
            if (row.at(0) == name)
                return toNumber(row.at(1));
        throw std::runtime_error("Missing voice parameter " + name);
    }
    double characterValue(const std::string& name) {
        for (const auto& row : rows(run({"voice_character"})))
            if (row.at(0) == name)
                return toNumber(row.at(1));
        throw std::runtime_error("Missing character field " + name);
    }
    void tab(const std::string& workspace) {
        w.selectWorkspace(workspace);
        settle();
    }
    void expectNoErrors(const char* step) {
        check(errors.empty(), std::string(step) + ": unexpected error " +
                                  (errors.empty() ? "" : errors.back()));
    }

    // studio.tcl --smoke: every workspace, a measure, the startup documents.
    void workflow(bool blank) {
        for (auto workspace : {"voice", "stop", "organ", "midi"}) {
            tab(workspace);
            screenshot(w, workspace);
        }
        tab("voice");
        w.analyze();
        check(w.scopeView_ == StudioWindow::ScopeView::Analysis, "Measure did not draw");
        check(w.voiceRows_.size() >= 20, "Missing voice parameter rows");
        tab("stop");
        check(!w.stopSectionStarts().empty() && w.stopSectionChoice_->count() >= 1,
              "Missing sections");
        tab("organ");
        const int stops = w.registration_->topLevelItemCount();
        if (blank) {
            bool principal = false, flute = false;
            for (int i = 0; i < w.voicePreset_->count(); ++i) {
                principal |= w.voicePreset_->itemText(i) == "Principal";
                flute |= w.voicePreset_->itemText(i) == "Open Flute";
            }
            check(principal && flute && w.voiceModel_->currentText() == "Flue",
                  "Bundled pipe presets are missing");
            check(stops == 0 && w.voices_->topLevelItemCount() == 0 &&
                      json("voice", "register") == "\"New voice\"",
                  "Expected fresh startup documents");
            for (auto kind : {"voice", "stop", "organ", "midi"})
                check(run({"dirty", kind}) == "0", std::string("Dirty startup document: ") + kind);
            expectNoErrors("blank startup");
            std::cout << "Studio started without examples\n";
            return;
        }
        check(stops >= 1, "Missing organ stops");
        expectNoErrors("workflow");
        std::cout << "Qt Studio GUI workflow passed\n";
    }

    // tests/EditorSmoke.tcl, through the Qt widgets.
    void editors(const std::string& examples) {
        tab("voice");
        w.voiceReferences();
        settle();
        buttonNamed(w.existing("references"), "Apply")->click();
        settle();
        check(!w.existing("references"), "Reference notes did not close");
        w.voiceMore();
        settle();
        w.destroyDialog("voiceMore");

        // Model filters the registers; a change of model loads a register of that model.
        w.voiceModel_->setCurrentIndex(1);
        Q_EMIT w.voiceModel_->activated(1);
        settle();
        check(w.fieldLookup("voice", "/type") == "reed" && w.voicePreset_->findText("Trompette") >= 0 &&
                  w.voicePreset_->findText("Principal") < 0,
              "Model did not switch to reed registers");
        for (auto [model, registerName, parameter] :
             {std::tuple{0, "Open Flute", "jetRatio"}, {1, "Trompette", "reedGap"},
              {0, "Principal", "pressure"}}) {
            if (w.voiceModel_->currentIndex() != model) {
                w.voiceModel_->setCurrentIndex(model);
                Q_EMIT w.voiceModel_->activated(model);
                settle();
            }
            const int index = w.voicePreset_->findText(registerName);
            check(index >= 0, std::string("Missing preset ") + registerName);
            w.voicePreset_->setCurrentIndex(index);
            Q_EMIT w.voicePreset_->activated(index);
            settle();
            check(json("voice", "register") == "\"" + std::string(registerName) + "\"" &&
                      w.voiceRows_.count(parameter),
                  std::string("Preset ") + registerName + " did not populate its parameter controls");
        }
        auto rowOf = [&](QWidget* widget) {
            int row, column, rowSpan, columnSpan;
            w.voiceGrid_->getItemPosition(w.voiceGrid_->indexOf(widget), &row, &column, &rowSpan,
                                          &columnSpan);
            return row;
        };
        check(rowOf(w.voiceRows_["outputLevel"].entry) == 1 &&
                  rowOf(w.voiceRows_["pressure"].entry) == 2,
              "Main voicing controls are out of order");

        auto* pressure = w.voiceRows_["pressure"].entry;
        pressure->setText("0.75");
        QTest::keyClick(pressure, Qt::Key_Return);
        settle();
        check(voiceValue("pressure") == .75, "Text parameter did not apply");

        // The slider previews while held and applies on release, snapped to its step.
        auto& row = w.voiceRows_["pressure"];
        row.slider->setSliderDown(true);
        row.slider->moved(1.004);
        check(voiceValue("pressure") == .75, "Slider drag committed before release");
        row.slider->setSliderDown(false);
        row.slider->finished(1.004);
        settle();
        check(voiceValue("pressure") == 1. && w.voiceRows_["pressure"].entry->text() == "1",
              "Slider did not snap, apply or synchronize the text");
        // The output level is edited in dB and stored as a linear gain.
        auto* level = w.voiceRows_["outputLevel"].entry;
        level->setText("-6");
        QTest::keyClick(level, Qt::Key_Return);
        settle();
        check(std::abs(voiceValue("outputLevel") - std::pow(10., -6 / 20.)) < 1e-9,
              "Output level in dB did not apply");
        check(w.voiceTermination_->isVisibleTo(&w), "Flue termination row hidden");
        w.voiceFootage_->setCurrentIndex(1);
        Q_EMIT w.voiceFootage_->activated(1);
        settle();
        check(toNumber(w.fieldLookup("voice", "/frequency_multiplier")) == .5,
              "Footage did not apply");
        check(w.voiceTarget_->text() == q(run({"voice_target_text", s(w.voiceNote_->text())})),
              "Target text not refreshed");

        // Voice-wide character: typed value, bounds, removal and the loaded character.
        check(w.characterRows_.count("wind_pitch_cents"), "Flue character controls missing");
        auto* wander = w.characterRows_.at("wander_depth").entry;
        wander->setText("0.01");
        QTest::keyClick(wander, Qt::Key_Return);
        settle();
        check(characterValue("wander_depth") == .01, "Character value did not apply");
        wander->setText("0.5");
        QTest::keyClick(wander, Qt::Key_Return);
        settle();
        check(characterValue("wander_depth") == .01, "Out-of-range character accepted");
        check(!errors.empty(), "Out-of-range character not reported");
        errors.clear();
        w.characterNone_->click();
        settle();
        bool removed = false;
        try {
            json("voice", "character");
        } catch (const std::exception&) {
            removed = true;
        }
        check(removed, "No character did not remove the object");
        w.characterFactory_->click();
        settle();

        w.fieldsDialog("voice", "/register", "Register name");
        settle();
        select(w.fieldTable_, 0);
        w.existing("fields")->findChild<Entry*>("fieldValue")->setText("Test Principal");
        w.existing("fields")->findChild<QPushButton*>("fieldStage")->click();
        w.existing("fields")->findChild<QPushButton*>("fieldApply")->click();
        settle();
        check(w.fieldLookup("voice", "/register") == "Test Principal",
              "Structured voice field not applied");

        tab("stop");
        w.stopSection_ = 0;
        w.refreshStop();
        select(w.ranks_, 0);
        w.stopQuickGain("mute");
        check(toNumber(rows(run({"stop_ranks", "0"}))[0].at(1), -1) == 0, "Quick rank mute failed");
        w.stopQuickGain("0");
        check(toNumber(rows(run({"stop_ranks", "0"}))[0].at(1), -1) == 1, "Quick rank reset failed");
        // Typed volumes in dB: the key trim applies to the selected key and pipe.
        w.selectedNote_ = 69;
        w.refreshRanks();
        w.stopKeyDb_->setText("-6");
        QTest::keyClick(w.stopKeyDb_, Qt::Key_Return);
        settle();
        check(std::abs(toNumber(run({"stop_key_gain", "0", "0", "69"})) + 6) < 1e-4, "Key trim in dB");
        w.stopPipeDb_->setText("-3");
        w.commitStopLevels();
        check(std::abs(toNumber(rows(run({"stop_ranks", "0"}))[0].at(1)) - std::pow(10., -.15)) < 1e-9,
              "Pipe gain in dB");
        w.stopQuickGain("0");
        // Breaks: add an empty section, navigate, remove it and restore it with Undo.
        const auto sections = w.stopSectionStarts().size();
        w.toggleBreakTools();
        check(w.stopOverview_->isVisibleTo(&w), "Break tools hidden");
        w.stopBreakChoice_->setCurrentIndex(w.stopBreakChoice_->findText(q("72 \xE2\x80\x94 C4")));
        if (w.stopBreakChoice_->currentIndex() < 0)
            w.stopBreakChoice_->setCurrentIndex(w.stopBreakChoice_->findText("72", Qt::MatchStartsWith));
        w.addStopBreak();
        check(w.stopSectionStarts().size() == sections + 1 && w.stopSection_ == 1,
              "Empty break not added");
        check(w.ranks_->topLevelItemCount() == 0, "New section is not empty");
        w.stopPrevious_->click();
        check(w.stopSection_ == 0, "Previous section");
        w.stopNext_->click();
        w.removeStopBreak();
        check(w.stopSectionStarts().size() == sections, "Break not removed");
        check(w.stopUndoBreak_->isEnabled(), "Undo not offered");
        w.undoStopBreak();
        check(w.stopSectionStarts().size() == sections + 1, "Break not restored");
        w.switchStopSection(1);
        w.removeStopBreak();
        w.toggleBreakTools();
        // Library: add a duplicate pipe, fine-tune it, then remove it.
        select(w.voices_, 0);
        w.stopAddVoice();
        const int count = int(rows(run({"stop_ranks", "0"})).size());
        select(w.ranks_, count - 1);
        w.fineTuningDialog();
        settle();
        auto* cents = w.existing("fine")->findChild<Entry*>("fineCents");
        cents->setText("3.5");
        QTest::keyClick(cents, Qt::Key_Return);
        settle();
        check(rows(run({"stop_rank_rows", "0", "69"})).back().at(2) == "+3.50", "Fine tuning");
        select(w.ranks_, count - 1);
        w.stopRemoveRank();
        check(int(rows(run({"stop_ranks", "0"})).size()) == count - 1, "Pipe removal");
        w.rankTools();
        settle();
        auto* tools = w.existing("rankTools");
        tools->findChild<Entry*>("keyMidi")->setText("69");
        tools->findChild<Entry*>("keyDb")->setText("-6");
        tools->findChild<QPushButton*>("keyApply")->click();
        settle();
        check(std::abs(toNumber(run({"stop_key_gain", "0", "0", "69"})) + 6) < 1e-4,
              "Key gain control");
        w.destroyDialog("rankTools");
        expectNoErrors("stops");

        tab("organ");
        const auto compass = items(run({"organ_compass", w.divisionValue()}));
        const auto keys = w.keyboardCompass();
        check(compass.size() == 2 && std::to_string(keys.first) == compass[0] &&
                  std::to_string(keys.second) == compass[1],
              "Organ keyboard ignored its compass");
        const auto original = run({"organ_rows"});
        auto* item = w.registration_->topLevelItem(0);
        Q_EMIT w.registration_->itemDoubleClicked(item, 0);
        settle();
        check(rows(run({"organ_rows"}))[0].at(0) != rows(original)[0].at(0),
              "Organ double-click did not toggle the stop");
        Q_EMIT w.registration_->itemDoubleClicked(w.registration_->topLevelItem(0), 0);
        settle();
        check(run({"organ_rows"}) == original, "Second toggle did not restore the registration");
        w.organTools();
        settle();
        w.destroyDialog("organTools");
        w.zoneDialog();
        settle();
        select(w.zoneTable_, 0);
        const auto zoneBefore = w.zoneRows().at(0);
        auto* map = w.existing("zones")->findChildren<Sketch*>().at(0);
        mouse(map, QEvent::MouseButtonPress, {90, 60}, Qt::LeftButton, Qt::LeftButton);
        settle();
        check(w.zoneRows().at(0) != zoneBefore, "Zone placement did not move the zone");
        w.destroyDialog("zones");
        w.lateEngineDialog();
        settle();
        w.existing("late")->findChild<QPushButton*>("lateApply")->click();
        settle();
        expectNoErrors("late reverberation");

        // Organ name, master level, compass and the Church acoustics dialog.
        w.organName_->setText("Smoke organ");
        w.commitOrganName();
        check(w.fieldLookup("organ", "/name") == "Smoke organ" &&
                  w.organSummary_->text().contains("stops"),
              "Organ name");
        const auto master = run({"organ_master"});
        w.organMaster_->setText("-2");
        w.commitOrganMaster();
        check(run({"organ_master"}) == "-2", "Organ master in dB");
        w.organMaster_->setText(q(master));
        w.commitOrganMaster();
        w.compassDialog();
        settle();
        w.destroyDialog("compass");
        w.acousticsDialog();
        settle();
        auto* acoustics = w.existing("acoustics");
        auto* acousticsTabs = acoustics->findChild<QTabWidget*>("acousticsTabs");
        check(acousticsTabs && acousticsTabs->count() == 4, "Acoustics tabs");
        for (int i : {1, 2, 3, 0}) {
            acousticsTabs->setCurrentIndex(i);
            settle();
        }
        select(acoustics->findChild<QTreeWidget*>(), 0);
        acoustics->findChild<Entry*>("zone_gain_db")->setText("-1.5");
        w.applyAcousticsZone();
        check(toNumber(w.fieldLookup("organ", "/acoustics/zones/0/gain_db")) == -1.5, "Zone gain");
        acoustics->findChild<Entry*>("zone_gain_db")->setText("0");
        w.applyAcousticsZone();
        acoustics->findChild<Entry*>("room_rt60_bands/3")->setText("4.5");
        acoustics->findChild<Entry*>("room_early_gain")->setText("-3");
        acoustics->findChild<QPushButton*>("acousticsApply")->click();
        settle();
        check(toNumber(w.fieldLookup("organ", "/acoustics/room/rt60_bands/3")) == 4.5, "RT60 band");
        check(std::abs(toNumber(w.fieldLookup("organ", "/acoustics/room/early_gain")) -
                       std::pow(10., -3 / 20.)) < 1e-9,
              "Early level in dB");
        check(!w.existing("acoustics"), "Acoustics dialog stayed open");
        expectNoErrors("acoustics");

        run({"organ_operation", "add_division", "solo"});
        w.refreshOrgan();
        w.couplerDialog("organ");
        settle();
        w.existing("couplers")->findChildren<QCheckBox*>().at(0)->setChecked(true);
        buttonNamed(w.existing("couplers"), "Apply")->click();
        settle();
        run({"organ_operation", "remove_division", "solo"});
        w.refreshOrgan();
        w.windDialog();
        settle();
        w.destroyDialog("wind");
        expectNoErrors("organ tools");

        // A one-note MIDI file played on a two-division organ.
        const auto midi = fs::temp_directory_path() / "vibeorgan-qt-smoke.mid";
        {
            const unsigned char bytes[] = {
                0x4d, 0x54, 0x68, 0x64, 0, 0, 0, 6, 0, 0, 0, 1, 1, 0xe0, 0x4d, 0x54, 0x72, 0x6b,
                0, 0, 0, 0x0c, 0, 0x90, 0x45, 0x64, 0x83, 0x60, 0x45, 0, 0, 0xff, 0x2f, 0};
            std::ofstream out(midi, std::ios::binary);
            out.write(reinterpret_cast<const char*>(bytes), sizeof(bytes));
        }
        run({"organ_operation", "add_division", "solo"});
        run({"midi_load", midi.u8string()});
        run({"organ_operation", "remove_division", "solo"});
        fs::remove(midi);
        w.refreshMidi();
        tab("midi");
        check(w.audioDivision_->count() == 2 && w.audioDivision_->itemText(0) == "great" &&
                  w.audioDivision_->itemText(1) == "solo",
              "Keyboard divisions did not come from the MIDI project");
        check(rows(run({"midi_inputs"})).at(0).at(0) == "-1", "Missing disabled MIDI input");
        w.midiInputDialog();
        settle();
        check(w.midiInputTable_->topLevelItemCount() > 0, "MIDI device list empty");
        w.destroyDialog("midiInput");
        w.wet_->setNumber(-23);
        w.wet_->moved(-23);
        check(std::abs(toNumber(run({"midi_wet"})) + 23) < .01,
              "MIDI Wet/Dry slider did not update render settings");
        for (auto [workspace, level] : {std::pair{"voice", -31.}, {"stop", -22.}, {"organ", -13.}}) {
            tab(workspace);
            check(w.wet_->isVisible() && w.wet_->isEnabled(),
                  std::string("Wet/Dry hidden on ") + workspace + " (visible " +
                      std::to_string(w.wet_->isVisible()) + ", enabled " +
                      std::to_string(w.wet_->isEnabled()) + ", workspace " +
                      w.currentWorkspace() + ", window " + std::to_string(w.isVisible()) +
                      ", parent " + std::to_string(w.wet_->parentWidget()->isVisible()) +
                      ", hidden " + std::to_string(w.wet_->isHidden()) + ")");
            w.wet_->setNumber(level);
            w.wet_->moved(level);
        }
        tab("voice");
        check(std::abs(w.wet_->number() + 31) < .2, "Wet/Dry was not retained per workspace");

        // Short messages through the window's dispatch without an audio device.
        std::vector<std::string> notes;
        w.intercept = [&](const std::vector<std::string>& args) -> std::optional<std::string> {
            if (args.at(0) == "note") {
                notes.push_back(args.at(1) + " " + args.at(2) + " " + args.at(3));
                return std::string();
            }
            if (args.at(0) == "prepare") {
                check(args.at(1) == "midi", "Expected MIDI keyboard preview");
                return joinList({"solo", "great"});
            }
            return std::nullopt;
        };
        w.audioReady_ = true;
        w.audioDivisions_ = {"great"};
        w.setAudioDivisions({"great"}, "great");
        w.toggleNote(60);
        check(w.pressed_ == std::vector<int>{60} && notes == std::vector<std::string>{"0 60 1"},
              "First press did not latch the note");
        w.toggleNote(60);
        check(w.pressed_.empty() && notes == std::vector<std::string>{"0 60 1", "0 60 0"},
              "Second press did not stop the note");
        notes.clear();
        auto key = [&](bool down, bool repeat = false) {
            QKeyEvent event(down ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_A,
                            Qt::NoModifier, "a", repeat);
            w.keyboardKey(&event, down);
        };
        key(true);
        key(true, true);
        key(false);
        check(w.pressed_ == std::vector<int>{60} && notes == std::vector<std::string>{"0 60 1"},
              "Key repeat or release changed the latched note");
        key(true);
        key(false);
        check(w.pressed_.empty() && notes == std::vector<std::string>{"0 60 1", "0 60 0"},
              "Second physical key press did not stop the note");
        notes.clear();
        w.midiInputEvent(0x90 | (60 << 8) | (100 << 16));
        w.midiInputEvent(0xb0 | (64 << 8) | (127 << 16));
        w.midiInputEvent(0x90 | (60 << 8));
        check(notes == std::vector<std::string>{"0 60 1"}, "Sustain did not hold the note");
        w.midiInputEvent(0xb0 | (64 << 8));
        check(notes == std::vector<std::string>{"0 60 1", "0 60 0"},
              "Sustain release did not release the note");
        w.midiInputEvent(0x91 | (61 << 8) | (100 << 16));
        w.midiInputEvent(-1);
        check(w.midiHeld_.empty() && notes.back() == "0 61 0", "MIDI panic left a note held");

        tab("midi");
        notes.clear();
        w.toggleNote(60);
        w.audioDivision_->setCurrentIndex(w.audioDivision_->findText("solo"));
        Q_EMIT w.audioDivision_->activated(w.audioDivision_->currentIndex());
        w.toggleNote(60);
        w.toggleNote(60);
        w.midiInputEvent(0x90 | (60 << 8) | (100 << 16));
        w.midiInputEvent(0x80 | (60 << 8));
        check(notes == std::vector<std::string>{"1 60 1", "1 60 0", "0 60 1", "0 60 0", "0 60 1",
                                                "0 60 0"},
              "MIDI keyboard did not follow the chosen division");
        tab("voice");
        tab("midi");
        const auto soloCompass = items(run({"organ_compass", "solo", "midi"}));
        check(w.audioDivisionValue() == "solo" &&
                  std::to_string(w.keyboardCompass().first) == soloCompass.at(0),
              "MIDI keyboard division or compass was lost");
        w.intercept = nullptr;

        tab("voice");
        w.audioReady_ = false;
        w.scopeData_ = items("1 {} {} {0 1 0} {0 .5 1} 12 1 440 440 1 1");
        w.scopeView_ = StudioWindow::ScopeView::Live;
        w.voiceScope_->repaint();
        w.clearScope();
        check(w.scopeView_ == StudioWindow::ScopeView::None, "Embedded voice monitor not cleared");
        tab("midi");
        check(std::abs(w.wet_->number() + 23) < .2, "MIDI Wet/Dry slider lost project setting");
        w.roomDefault_->click();
        check(run({"midi_wet"}) == "auto", "Room default did not restore MIDI auto wet");

        w.pianoEditor();
        settle();
        auto& roll = *w.roll_;
        check(roll.horizontal->isVisible() && roll.vertical->isVisible(),
              "Piano roll scrollbars are missing");
        const double oldZoom = roll.zoom;
        const double point = 420;
        const double oldTick = (point + roll.horizontal->value() - 65) * roll.ppq / oldZoom;
        QWheelEvent wheel({point, 150}, roll.canvas->mapToGlobal(QPointF(point, 150)), {},
                          {0, 120}, Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
        QApplication::sendEvent(roll.canvas, &wheel);
        const double newTick = (point + roll.horizontal->value() - 65) * roll.ppq / roll.zoom;
        check(roll.zoom > oldZoom && std::abs(newTick - oldTick) <= roll.ppq / roll.zoom * 2,
              "Mouse wheel did not zoom around the pointer");
        roll.horizontal->setValue(roll.horizontal->maximum() / 2);
        const int oldX = roll.horizontal->value(), oldY = roll.vertical->value();
        mouse(roll.canvas, QEvent::MouseButtonPress, {400, 170}, Qt::LeftButton, Qt::LeftButton);
        mouse(roll.canvas, QEvent::MouseMove, {340, 110}, Qt::NoButton, Qt::LeftButton);
        mouse(roll.canvas, QEvent::MouseButtonRelease, {340, 110}, Qt::LeftButton, Qt::NoButton);
        check(roll.horizontal->value() > oldX && roll.vertical->value() > oldY,
              "Dragging empty space did not pan both axes");
        screenshot(*w.existing("piano"), "piano");
        w.destroyDialog("piano");

        // Transport: play, pause and volume through a stand-in sequencer.
        bool playing = false, paused = false;
        std::string playbackDb;
        std::vector<std::string> volumeArgs;
        w.intercept = [&](const std::vector<std::string>& args) -> std::optional<std::string> {
            const auto& c = args.at(0);
            if (c == "midi_playing")
                return std::string(playing ? "1" : "0");
            if (c == "midi_paused")
                return std::string(paused ? "1" : "0");
            if (c == "midi_pause_resume") {
                paused = !paused;
                return std::string("Playback");
            }
            if (c == "midi_play_stop") {
                playing = !playing;
                paused = false;
                playbackDb = args.at(1);
                return std::string("Playback");
            }
            if (c == "audio_gain") {
                volumeArgs = {args.at(1), args.at(2)};
                return std::string();
            }
            if (c == "stop_audio") {
                playing = paused = false;
                return std::string("Stopped");
            }
            return std::nullopt;
        };
        w.syncMidiTransport();
        for (auto [workspace, db] : {std::pair{"voice", -10.5}, {"stop", -11.5}, {"organ", -13.5},
                                    {"midi", -12.5}}) {
            tab(workspace);
            w.volume_->setNumber(db);
            w.volume_->moved(db);
            check(w.volumeValue_->text() == q(format("%.1f", db) + " dB") &&
                      volumeArgs.at(0) == workspace && toNumber(volumeArgs.at(1)) == db,
                  std::string("Volume did not update for ") + workspace);
            check(w.volume_->mapTo(&w, QPoint()).x() < w.wet_->mapTo(&w, QPoint()).x(),
                  "Volume is not left of Wet/Dry");
        }
        tab("voice");
        check(std::abs(w.volume_->number() + 10.5) < .2, "Voice volume was not restored");
        tab("midi");
        check(!w.midiPause_->isEnabled(), "Pause enabled while stopped");
        w.midiPlay_->click();
        check(toNumber(playbackDb) == -12.5, "MIDI did not start at the tab volume");
        check(w.midiPlay_->text() == "Stop", "Play button did not switch to Stop");
        w.midiPause_->click();
        check(paused && w.midiPause_->text() == "Resume", "Pause did not switch to Resume");
        w.midiPause_->click();
        check(!paused && w.midiPause_->text() == "Pause", "Resume did not switch to Pause");
        w.midiPlay_->click();
        check(w.midiPlay_->text() == "Play", "Stop button did not switch to Play");
        w.midiPlay_->click();
        w.halt();
        check(w.midiPlay_->text() == "Play", "Shared Stop did not restore Play");
        w.intercept = nullptr;

        w.pianoEditor();
        settle();
        w.roll_->tick->setText("240");
        w.askValue("Tempo", "", "100", [this](const std::string& bpm) {
            w.safe({"midi_edit", "tempo", std::to_string(w.roll_->cursor()), bpm});
            w.rollRefresh();
        });
        w.existing("ask")->findChild<QPushButton*>("askApply")->click();
        settle();
        w.automationDialog();
        settle();
        auto* automation = w.existing("automation");
        auto entries = automation->findChildren<Entry*>();
        check(entries.size() >= 2, "Missing tremulant entries");
        entries.at(1)->setText(".03");
        buttonNamed(automation, "Apply at cursor")->click();
        settle();
        expectNoErrors("tempo and automation");
        run({"midi_edit", "note", "-1", "0", "0", "72", "480", "960", "100"});
        w.rollRefresh();
        run({"midi_edit", "note", "1", "0", "0", "73", "480", "960", "100"});
        w.rollRefresh();
        check(rows(run({"midi_note_rows"})).at(1).at(2) == "73", "Note edit failed");
        const auto routes = run({"midi_routes"});
        run({"midi_route", "0", "Muted"});
        run({"midi_edit", "undo"});
        check(run({"midi_routes"}) == routes && rows(run({"midi_note_rows"})).at(1).at(2) == "73",
              "Route undo also changed notes");
        run({"midi_edit", "undo"});
        w.rollRefresh();
        check(rows(run({"midi_note_rows"})).at(1).at(2) == "72", "Undo failed");
        w.roll_->selection = 1;
        QTest::keyClick(w.roll_->canvas, Qt::Key_Delete);
        settle();
        check(rows(run({"midi_note_rows"})).size() == 1, "Note delete failed");
        w.destroyDialog("piano");

        w.midiRegistration();
        settle();
        auto* tabs = w.existing("mreg")->findChild<QTabWidget*>("divisions");
        check(tabs->count() == 2, "MIDI registration did not show both divisions");
        tabs->setCurrentIndex(0);
        auto* card = tabs->widget(0)->findChildren<QCheckBox*>().at(0);
        const auto initial = run({"midi_registration"});
        card->click();
        check(rows(run({"midi_registration"})).at(0).at(0) != rows(initial).at(0).at(0),
              "MIDI registration card did not toggle its stop");
        card->click();
        check(run({"midi_registration"}) == initial, "MIDI stop state was not restored");
        tabs->setCurrentIndex(1);
        buttonNamed(w.existing("mreg"), "Audition this division")->click();
        check(w.midiKeyboardDivision_ == "solo",
              "Registration did not select the audition division");
        const auto couplers = run({"coupler_rows", "midi"});
        w.couplerDialog("midi");
        settle();
        w.existing("couplers")->findChildren<QCheckBox*>().at(0)->click();
        buttonNamed(w.existing("couplers"), "Apply")->click();
        settle();
        check(run({"coupler_rows", "midi"}) != couplers, "MIDI couplers did not apply");
        w.couplerDialog("midi");
        settle();
        w.existing("couplers")->findChildren<QCheckBox*>().at(0)->click();
        buttonNamed(w.existing("couplers"), "Apply")->click();
        settle();
        check(run({"coupler_rows", "midi"}) == couplers, "MIDI coupler was not restored");
        w.destroyDialog("mreg");
        w.midiEvents();
        w.routeDialog();
        settle();
        auto* routeTable = w.existing("routes")->findChild<QTreeWidget*>();
        select(routeTable, 0);
        buttonNamed(w.existing("routes"), "Assign track")->click();
        w.destroyDialog("events");
        w.destroyDialog("routes");
        w.scopeDialog();
        settle();
        screenshot(*w.existing("monitor"), "monitor");
        w.destroyDialog("monitor");
        expectNoErrors("MIDI tools");
        (void)examples;
        std::cout << "Extended editor GUI test: voice presets and sliders, dB levels, breaks and "
                     "fine tuning, organ name and master, church acoustics, structured fields, "
                     "reference notes, rank gains, zone placement, late reverberation, couplers, "
                     "wind, keyboard and MIDI input, MIDI registration, note editing, undo, tempo, "
                     "automation and routes passed\n";
    }
};
}

int main(int argc, char** argv) {
    QApplication application(argc, argv);
    studio::gui::applyTheme(application);
    const bool blank = argc == 3 && std::string(argv[1]) == "--blank";
    if (argc != 2 && !blank) {
        std::cerr << "Usage: studio_qt_test [--blank] <examples>\n";
        return 2;
    }
    const std::string examples = argv[argc - 1];
    try {
        studio::Session session(blank ? studio::fs::path() : studio::fs::u8path(examples));
        studio::gui::StudioWindow window(session, examples);
        studio::gui::StudioWindowTest test{window, {}};
        window.confirm = [](const QString&) { return true; };
        window.showError = [&](const QString& message) {
            test.errors.push_back(message.toStdString());
        };
        window.showInfo = [&](const QString& message) {
            test.errors.push_back("info: " + message.toStdString());
        };
        window.resize(1080, 760);
        window.show();
        if (!QTest::qWaitForWindowExposed(&window))
            throw std::runtime_error("The window is not shown");
        studio::gui::settle();
        test.workflow(blank);
        if (!blank)
            test.editors(examples);
        window.confirm = [](const QString&) { return true; };
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "FAILED: " << error.what() << '\n';
        return 1;
    }
}
