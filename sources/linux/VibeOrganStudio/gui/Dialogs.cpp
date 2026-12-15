// Structured editors and tool dialogs (editors.tcl): JSON, fields, values, references, voice
// tools, rank tools, couplers, acoustics, zones, wind, late reverberation and MIDI routing.
#include "StudioWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFileDialog>
#include <QFontDatabase>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <memory>
#include <regex>

namespace studio::gui {
namespace {
QLabel* wrapped(const QString& text) {
    auto* label = new QLabel(text);
    label->setWordWrap(true);
    return label;
}

QHBoxLayout* row(QVBoxLayout* layout) {
    auto* r = new QHBoxLayout;
    layout->addLayout(r);
    return r;
}

Entry* field(QHBoxLayout* row, const QString& label, const QString& value, int width) {
    row->addWidget(new QLabel(label));
    auto* entry = new Entry(value, width);
    row->addWidget(entry);
    return entry;
}

std::string title(std::string text) {
    for (auto& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (!text.empty())
        text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text;
}
}

// --- JSON, fields and values ----------------------------------------------------------------

void StudioWindow::jsonEditor(const std::string& kind, const std::string& key) {
    const auto value = key == "all" ? safe({"json", kind}) : safe({"json", kind, key});
    auto* d = dialog("edit", q("Edit " + kind + " / " + key), 760, 520);
    auto* layout = new QVBoxLayout(d);
    layout->addWidget(
        wrapped("Edit JSON values. Apply validates the document; Cancel leaves it unchanged."));
    auto* text = new QPlainTextEdit(q(value));
    text->setObjectName("jsonText");
    text->setLineWrapMode(QPlainTextEdit::NoWrap);
    text->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    layout->addWidget(text, 1);
    auto* actions = row(layout);
    button(actions, "Apply", [this, kind, key, text] {
        safe({"apply", kind, key, s(text->toPlainText())});
        if (kind == "organ" || kind == "stop") {
            checkoutVoice_.clear();
            checkoutStop_.clear();
        }
        invalidate();
        destroyDialog("edit");
        refreshAll();
    });
    button(actions, "Cancel", [this] { destroyDialog("edit"); });
    actions->addStretch(1);
    d->show();
}

void StudioWindow::fieldsDialog(const std::string& kind, const std::string& path,
                                const QString& title) {
    const auto data = rows(safe({"fields", kind, path}));
    auto* d = dialog("fields", title, 670, 440, true);
    auto* layout = new QVBoxLayout(d);
    fieldChanges_.clear();
    fieldTable_ = table({"Parameter", "Type", "Value"}, {315, 80, 160});
    fill(fieldTable_, data);
    layout->addWidget(fieldTable_, 1);
    auto* edit = row(layout);
    auto* value = field(edit, "Value", "", 26);
    value->setObjectName("fieldValue");
    connect(fieldTable_, &QTreeWidget::itemSelectionChanged, this, [this, value] {
        if (hasSelection(fieldTable_))
            value->setText(q(values(fieldTable_, selected(fieldTable_)).at(2)));
    });
    auto stage = [this, value] {
        const int id = selected(fieldTable_);
        const auto r = values(fieldTable_, id);
        const auto text = s(value->text());
        auto found = std::find_if(fieldChanges_.begin(), fieldChanges_.end(),
                                  [&](const auto& change) { return change.first == r.at(0); });
        if (found == fieldChanges_.end())
            fieldChanges_.emplace_back(r.at(0), text);
        else
            found->second = text;
        fieldTable_->topLevelItem(id)->setText(2, q(text));
    };
    button(edit, "Set value", stage)->setObjectName("fieldStage");
    button(edit, "Apply changes", [this, kind] {
        if (!fieldChanges_.empty()) {
            std::vector<std::string> args = {"fields_apply", kind};
            for (const auto& [p, v] : fieldChanges_) {
                args.push_back(p);
                args.push_back(v);
            }
            safe(args);
            invalidate();
            refreshAll();
        }
        destroyDialog("fields");
    })->setObjectName("fieldApply");
    button(edit, "Cancel", [this] { destroyDialog("fields"); });
    layout->addWidget(
        new QLabel("Set one or more values, then Apply changes. Boolean values: true / false."));
    d->show();
}

void StudioWindow::askValue(const QString& title, const QString& label, const QString& initial,
                            std::function<void(const std::string&)> callback) {
    auto* d = dialog("ask", title, 440, 135, true);
    auto* layout = new QVBoxLayout(d);
    layout->addWidget(wrapped(label));
    auto* value = new Entry(initial);
    value->setObjectName("askValue");
    layout->addWidget(value);
    auto* buttons = row(layout);
    auto answer = [this, value, callback] {
        callback(s(value->text()));
        destroyDialog("ask");
    };
    value->enter = [this, answer] { guard(answer); };
    button(buttons, "Apply", answer)->setObjectName("askApply");
    button(buttons, "Cancel", [this] { destroyDialog("ask"); });
    buttons->addStretch(1);
    d->show();
    value->setFocus();
}

// --- Voice tools ----------------------------------------------------------------------------

void StudioWindow::voiceReferences() {
    const auto refs = items(call({"voice_refs"}));
    auto* d = dialog("references", "Reference notes", 690, 380, true);
    auto* grid = new QGridLayout(d);
    auto checks = std::make_shared<std::vector<QCheckBox*>>();
    for (int n = 0; n < 128; ++n) {
        auto* check = new QCheckBox(QString::number(n));
        check->setChecked(std::find(refs.begin(), refs.end(), std::to_string(n)) != refs.end());
        grid->addWidget(check, n / 12, n % 12);
        checks->push_back(check);
    }
    auto* apply = new QPushButton("Apply");
    apply->setObjectName("referencesApply");
    connect(apply, &QPushButton::clicked, this, [this, checks] {
        guard([this, checks] {
            std::vector<std::string> args = {"voice_refs_set"};
            for (int n = 0; n < 128; ++n)
                if ((*checks)[n]->isChecked())
                    args.push_back(std::to_string(n));
            safe(args);
            destroyDialog("references");
        });
    });
    auto* cancel = new QPushButton("Cancel");
    connect(cancel, &QPushButton::clicked, this, [this] { destroyDialog("references"); });
    grid->addWidget(apply, 11, 0, 1, 6);
    grid->addWidget(cancel, 11, 6, 1, 6);
    d->show();
}

void StudioWindow::voiceMore() {
    auto* d = dialog("voiceMore", "Voice tools", 500, 300);
    auto* layout = new QVBoxLayout(d);
    button(layout, "Restore selected note", [this] {
        safe({"voice_reset", s(voiceNote_->text())});
        invalidate();
        refreshVoice();
    });
    button(layout, "Fast reference calibration", [this] {
        destroyDialog("voiceMore");
        tuneBank("fast");
    });
    button(layout, "Tune lowest and highest notes", [this] {
        destroyDialog("voiceMore");
        tuneBank("extremes");
    });
    button(layout, "Choose reference notes", [this] { voiceReferences(); });
    button(layout, "Register name and footage",
           [this] { fieldsDialog("voice", "/register", "Register name"); });
    button(layout, "Set frequency multiplier", [this] { footageDialog(); });
    button(layout, "Apply open / closed to entire bank", [this] {
        if (!confirm("Apply the selected pipe termination to all notes? Retune afterwards."))
            return;
        safe({"voice_termination", s(voiceNote_->text())});
        invalidate();
        refreshVoice();
    });
    layout->addStretch(1);
    d->show();
}

void StudioWindow::voiceCatalogue() {
    std::string folder;
    const auto initial = initialDirectory({"voices"});
    if (!initial.empty()) {
        folder = initial[0];
    } else {
        folder = s(QFileDialog::getExistingDirectory(this, "Choose a folder of voice banks"));
        if (folder.empty())
            return;
    }
    const auto catalogue = rows(safe({"voice_catalogue", folder}));
    if (catalogue.empty()) {
        showInfo("No voice banks found in the selected folder.");
        return;
    }
    auto* d = dialog("catalogue", "Voice catalogue", 650, 430);
    auto* layout = new QVBoxLayout(d);
    auto* list = table({"Model", "Register", "Multiplier"}, {90, 260, 100});
    layout->addWidget(list, 1);
    auto* actions = row(layout);
    auto* model = new QComboBox;
    model->addItems({"All", "flue", "reed"});
    actions->addWidget(model);
    auto filtered = std::make_shared<Rows>();
    auto filter = [list, model, catalogue, filtered] {
        filtered->clear();
        Rows shown;
        for (const auto& r : catalogue) {
            if (model->currentText() == "All" || q(r.at(0)) == model->currentText()) {
                filtered->push_back(r);
                shown.push_back({r.at(0), r.at(1), r.at(2)});
            }
        }
        fill(list, shown);
    };
    auto load = [this, list, filtered] {
        const int i = selected(list);
        if (!confirmReplace("voice"))
            return;
        safe({"new", "voice", filtered->at(i).at(3)});
        checkoutVoice_.clear();
        invalidate();
        refreshVoice();
        destroyDialog("catalogue");
    };
    button(actions, "Load", load);
    button(actions, "Close", [this] { destroyDialog("catalogue"); });
    actions->addStretch(1);
    connect(model, qOverload<int>(&QComboBox::activated), this, filter);
    connect(list, &QTreeWidget::itemDoubleClicked, this, [this, load] { guard(load); });
    filter();
    d->show();
}

void StudioWindow::footageDialog() {
    auto* d = dialog("footage", "Footage and multiplier", 440, 180, true);
    auto* layout = new QVBoxLayout(d);
    layout->addWidget(
        wrapped("Footage (feet), a fraction or a multiplier. Retune after changing."));
    auto* value = new QComboBox;
    value->setEditable(true);
    value->addItems({"32'", "16'", "10 2/3'", "8'", "5 1/3'", "4'", "3 1/5'", "2 2/3'", "2'",
                     "1 3/5'", "1 1/3'", "1'", "2/3'", "1/2'", "1/3'"});
    value->setCurrentText(q(fieldLookup("voice", "/frequency_multiplier")));
    layout->addWidget(value);
    auto* actions = row(layout);
    button(actions, "Apply", [this, value] {
        auto text = s(value->currentText().trimmed());
        const bool feet = !text.empty() && text.back() == '\'';
        while (!text.empty() && text.back() == '\'')
            text.pop_back();
        std::smatch match;
        double number;
        if (std::regex_match(text, match, std::regex("^([0-9]+) ([0-9]+)/([0-9]+)$")))
            number = std::stod(match[1]) + std::stod(match[2]) / std::stod(match[3]);
        else if (std::regex_match(text, match, std::regex("^([0-9]+)/([0-9]+)$")))
            number = std::stod(match[1]) / std::stod(match[2]);
        else if (isNumber(text))
            number = toNumber(text);
        else
            throw std::runtime_error("Expected a footage, a fraction or a number");
        if (feet)
            number = 8. / number;
        safe({"fields_apply", "voice", "/frequency_multiplier", shortest(number)});
        invalidate();
        refreshVoice();
        destroyDialog("footage");
        setStatus("Multiplier changed — retuning recommended");
    });
    actions->addStretch(1);
    d->show();
}

// --- Stop tools -----------------------------------------------------------------------------

void StudioWindow::rankTools() {
    auto* d = dialog("rankTools", "Stop / rank tools", 610, 365);
    auto* layout = new QVBoxLayout(d);
    auto section = [this] { return std::to_string(selectedSection()); };
    auto rank = [this] { return std::to_string(selected(ranks_)); };

    auto* noteRow = row(layout);
    auto* keyMidi = field(noteRow, "MIDI", voiceNote_->text(), 5);
    keyMidi->setObjectName("keyMidi");
    auto* keyDb = field(noteRow, "Gain dB", "0", 9);
    keyDb->setObjectName("keyDb");
    button(noteRow, "Read", [this, section, rank, keyMidi, keyDb] {
        keyDb->setText(q(safe({"stop_key_gain", section(), rank(), s(keyMidi->text())})));
    });
    button(noteRow, "Apply", [this, section, rank, keyMidi, keyDb] {
        stopOp({"key_gain", section(), rank(), s(keyMidi->text()), s(keyDb->text())});
    })->setObjectName("keyApply");
    button(noteRow, "Reset", [this, section, rank, keyMidi] {
        stopOp({"key_gain", section(), rank(), s(keyMidi->text()), "0"});
    });
    noteRow->addStretch(1);

    auto* decayRow = row(layout);
    auto* decayDb = field(decayRow, "Decay dB/oct", "6", 6);
    auto* span = new QComboBox;
    span->addItems({"6", "12"});
    span->setCurrentText("12");
    decayRow->addWidget(span);
    button(decayRow, "Apply decay", [this, section, rank, keyMidi, decayDb, span] {
        stopOp({"decay", section(), rank(), s(keyMidi->text()), s(decayDb->text()),
                s(span->currentText())});
    });
    decayRow->addStretch(1);

    auto* spreadRow = row(layout);
    auto* spacing = field(spreadRow, "Spacing cents", "4", 7);
    button(spreadRow, "Spread unisons", [this, section, rank, spacing] {
        stopOp({"spread", section(), rank(), s(spacing->text())});
    });
    spreadRow->addStretch(1);

    auto* order = row(layout);
    button(order, "Move rank up", [this, section] {
        const int i = selected(ranks_);
        stopOp({"move", section(), std::to_string(i), "-1"});
        select(ranks_, i - 1);
    });
    button(order, "Move rank down", [this, section] {
        const int i = selected(ranks_);
        stopOp({"move", section(), std::to_string(i), "1"});
        select(ranks_, i + 1);
    });
    button(order, "Remove unused voice", [this] {
        stopOp({"remove_voice", voiceId()});
        checkoutVoice_.clear();
    });
    order->addStretch(1);

    auto* breaks = row(layout);
    button(breaks, "Clear section", [this, section] {
        if (confirm("Clear all ranks in this section?"))
            stopOp({"clear", section()});
    });
    button(breaks, "Undo removed break", [this] { stopOp({"undo_break", "0"}); });
    breaks->addStretch(1);

    auto* gain = row(layout);
    button(gain, "Master gain dB", [this] {
        askValue("Master gain", "Gain in dB (-160 = mute)", "0",
                 [this](const std::string& v) { stopOp({"master_gain", "0", v}); });
    });
    button(gain, "Section gain dB", [this, section] {
        const auto sec = section();
        askValue("Section gain", "Gain in dB (-160 = mute)", "0",
                 [this, sec](const std::string& v) { stopOp({"section_gain", sec, v}); });
    });
    button(gain, "Stop name", [this] { fieldsDialog("stop", "/name", "Stop name"); });
    gain->addStretch(1);

    auto* more = row(layout);
    button(more, "Rank gain dB", [this, section, rank] {
        const auto sec = section(), r = rank();
        askValue("Rank gain", "Gain in dB (-160 = mute)", "0",
                 [this, sec, r](const std::string& v) { stopOp({"rank_gain", sec, r, v}); });
    });
    button(more, "Sounding ranks", [this] { mappingDialog(); });
    button(more, "Stop division",
           [this] { fieldsDialog("stop", "/division_id", "Stop division"); });
    more->addStretch(1);
    layout->addWidget(wrapped("Select a rank or section in the Stops tab before applying a tool. "
                              "Decay spans 6 or 12 semitones."));
    layout->addStretch(1);
    d->show();
}

void StudioWindow::mappingDialog() {
    const auto mapping = items(safe({"stop_mapping", std::to_string(selectedNote_)}));
    auto* d = dialog("mapping", q("Sounding ranks — MIDI " + std::to_string(selectedNote_)),
                     620, 370);
    auto* layout = new QVBoxLayout(d);
    auto* list = table({"Register", "TargetHz", "dB", "Status"}, {190, 125, 90, 125});
    fill(list, rows(mapping.at(1)));
    layout->addWidget(list, 1);
    layout->addWidget(new QLabel(q("Section " + std::to_string(std::stoi(mapping.at(0)) + 1) +
                                   " — nominal A440 with rank detuning")));
    d->show();
}

// --- Organ tools ----------------------------------------------------------------------------

void StudioWindow::couplerDialog(const std::string& kind) {
    const auto data = rows(safe({"coupler_rows", kind}));
    auto* d = dialog("couplers", "Unison couplers", 440, 440, true);
    auto* layout = new QVBoxLayout(d);
    auto checks = std::make_shared<std::vector<QCheckBox*>>();
    for (const auto& r : data) {
        auto* check = new QCheckBox(q(r.at(0) + " plays " + r.at(1)));
        check->setChecked(r.at(2) == "1");
        layout->addWidget(check);
        checks->push_back(check);
    }
    layout->addStretch(1);
    auto* apply = new QPushButton("Apply");
    layout->addWidget(apply, 0, Qt::AlignHCenter);
    connect(apply, &QPushButton::clicked, this, [this, kind, data, checks] {
        guard([&] {
            std::vector<std::string> pairs;
            for (std::size_t i = 0; i < data.size(); ++i)
                if ((*checks)[i]->isChecked()) {
                    pairs.push_back(data[i].at(0));
                    pairs.push_back(data[i].at(1));
                }
            if (kind == "organ") {
                std::vector<std::string> args = {"couplers"};
                args.insert(args.end(), pairs.begin(), pairs.end());
                organOp(args);
            } else {
                std::vector<std::string> args = {"midi_edit", "couplers"};
                args.insert(args.end(), pairs.begin(), pairs.end());
                safe(args);
                resetMidiKeyboardAudio();
            }
            destroyDialog("couplers");
        });
    });
    d->show();
}

void StudioWindow::organTools() {
    auto* d = dialog("organTools", "Organ and acoustics", 510, 350);
    auto* layout = new QVBoxLayout(d);
    button(layout, "Room, microphones, 8-band decay and absorption",
           [this] { fieldsDialog("organ", "/acoustics/room", "Room settings"); });
    button(layout, "Late reverberation (Architectural SDN)", [this] { lateEngineDialog(); });
    button(layout, "Load room preset", [this] { loadRoomPreset(); });
    button(layout, "Zone placement / pipe stereo", [this] { zoneDialog(); });
    button(layout, "Global stereo width",
           [this] { fieldsDialog("organ", "/acoustics/stereo_width", "Stereo width"); });
    button(layout, "Add division (C / C-sharp zones)", [this] {
        askValue("Add division", "Division identifier", "solo",
                 [this](const std::string& v) { organOp({"add_division", v}); });
    });
    button(layout, "Remove selected division", [this] {
        const auto division = divisionValue();
        if (confirm(q("Remove " + division + "?")))
            organOp({"remove_division", division});
    });
    button(layout, "Organ master gain (dB)", [this] {
        askValue("Master gain", "Gain in dB", "0",
                 [this](const std::string& v) { organOp({"gain", v}); });
    });
    button(layout, "Organ name", [this] { fieldsDialog("organ", "/name", "Organ name"); });
    layout->addStretch(1);
    d->show();
}

void StudioWindow::windDialog() {
    safe({"wind_init"});
    auto* d = dialog("wind", "Wind supply", 480, 170);
    auto* layout = new QVBoxLayout(d);
    button(layout, "Reservoir and division settings",
           [this] { fieldsDialog("organ", "/wind_supply", "Wind supply"); });
    button(layout, "Add independent reservoir", [this] { organOp({"reservoir_add"}); });
    layout->addWidget(wrapped(
        "Assign reservoir indices to divisions and set pressure, capacity, droop and recovery."));
    d->show();
}

void StudioWindow::loadRoomPreset() {
    const auto path = openFile("Room preset", {"presets", "reverb"}, "Room presets (*.organ.json)");
    if (!path.isEmpty())
        organOp({"preset", s(path)});
}

// The bridge returns flat JSON-pointer rows. Keep document order: the selected table row
// identifies the zone index used by fields_apply.
Rows StudioWindow::zoneRows() {
    std::vector<std::pair<std::string, std::map<std::string, std::string>>> zones;
    for (const auto& r : rows(call({"fields", "organ", "/acoustics/zones"}))) {
        std::vector<std::string> parts;
        std::string part;
        for (char c : r.at(0) + "/") {
            if (c == '/') {
                parts.push_back(part);
                part.clear();
            } else {
                part += c;
            }
        }
        if (parts.size() != 5)
            continue;
        auto found = std::find_if(zones.begin(), zones.end(),
                                  [&](const auto& zone) { return zone.first == parts[3]; });
        if (found == zones.end()) {
            zones.push_back({parts[3], {}});
            found = zones.end() - 1;
        }
        found->second[parts[4]] = r.at(2);
    }
    Rows out;
    for (auto& [index, zone] : zones)
        out.push_back({zone["id"], zone["x"], zone["y"], zone["z"],
                       zone.count("pipe_layout") ? zone["pipe_layout"] : "Centered"});
    return out;
}

void StudioWindow::zoneDialog() {
    auto* d = dialog("zones", "Acoustic zones", 650, 460);
    auto* layout = new QVBoxLayout(d);
    zoneTable_ = table({"Zone", "X", "Y", "Z", "Layout"}, {170, 75, 75, 75, 140});
    fill(zoneTable_, zoneRows());
    layout->addWidget(zoneTable_, 1);
    auto* map = new Sketch;
    map->background = QColor("#242424");
    map->setMinimumHeight(160);
    layout->addWidget(map, 1);
    // Room and zone coordinates are in metres, microphone coordinates in fractions.
    struct Geometry {
        double margin = 10, width = 1, height = 1, roomWidth = 1, roomDepth = 1;
    };
    auto geometry = [this, map] {
        Geometry g;
        g.width = std::max(1., map->width() - 2 * g.margin);
        g.height = std::max(1., map->height() - 2 * g.margin);
        g.roomWidth = toNumber(fieldLookup("organ", "/acoustics/room/width"), 1);
        g.roomDepth = toNumber(fieldLookup("organ", "/acoustics/room/depth"), 1);
        return g;
    };
    map->paint = [this, geometry](QPainter& p) {
        Geometry g;
        try {
            g = geometry();
        } catch (const std::exception&) {
            return;
        }
        p.setPen(Qt::white);
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(g.margin, g.margin, g.width, g.height));
        Rows zones;
        try {
            zones = zoneRows();
        } catch (const std::exception&) {
        }
        for (const auto& zone : zones) {
            const double x = g.margin + toNumber(zone.at(1)) / g.roomWidth * g.width;
            const double y = g.margin + toNumber(zone.at(2)) / g.roomDepth * g.height;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor("#a6a6a6"));
            p.drawEllipse(QPointF(x, y), 4, 4);
            p.setPen(Qt::white);
            p.drawText(QRectF(x - 80, y + 4, 160, 16), Qt::AlignCenter, q(zone.at(0)));
        }
        const double mx = toNumber(fieldLookup("organ", "/acoustics/room/mx"));
        const double my = toNumber(fieldLookup("organ", "/acoustics/room/my"));
        p.setPen(QColor("#f5f5f5"));
        p.drawText(QRectF(g.margin + mx * g.width - 40, g.margin + my * g.height - 8, 80, 16),
                   Qt::AlignCenter, "Mic");
    };
    map->press = [this, map, geometry](QMouseEvent* event) {
        guard([&] {
            if (!hasSelection(zoneTable_))
                return;
            const int index = selected(zoneTable_);
            const auto g = geometry();
            double x = (event->position().x() - g.margin) / g.width * g.roomWidth;
            double y = (event->position().y() - g.margin) / g.height * g.roomDepth;
            // Keep the source at least five centimetres from the acoustic boundary.
            x = std::max(.05, std::min(g.roomWidth - .05, x));
            y = std::max(.05, std::min(g.roomDepth - .05, y));
            const auto prefix = "/acoustics/zones/" + std::to_string(index);
            safe({"fields_apply", "organ", prefix + "/x", shortest(x), prefix + "/y", shortest(y)});
            invalidate();
            fill(zoneTable_, zoneRows());
            map->update();
        });
    };
    auto* buttons = row(layout);
    button(buttons, "Zone settings", [this] {
        fieldsDialog("organ", "/acoustics/zones/" + std::to_string(selected(zoneTable_)),
                     "Zone settings");
    });
    button(buttons, "Custom positions", [this] {
        const auto i = std::to_string(selected(zoneTable_));
        organOp({"custom_positions", i});
        fieldsDialog("organ", "/acoustics/zones/" + i + "/pipe_positions",
                     "Individual pipe positions");
    });
    button(buttons, "Refresh", [this, map] {
        fill(zoneTable_, zoneRows());
        map->update();
    });
    buttons->addStretch(1);
    d->show();
}

// Late reverberation (the Architectural SDN, the only engine): space and decay source, direct
// level, all-pass diffusion and air. Each continuous value has a slider and an entry kept in
// step. Diffusion values of -1 follow the selected space; the spaces and their defaults come
// from the C++ preset library (sdn_spaces).
void StudioWindow::lateEngineDialog() {
    struct Late {
        struct Control {
            ValueSlider* slider = nullptr;
            Entry* entry = nullptr;
            double lo = 0, hi = 1;
            bool integer = false;
        };
        std::vector<std::string> spaceOrder;
        std::map<std::string, std::string> spaceNames;
        std::map<std::string, std::vector<double>> spaceDiffusion;
        std::map<std::string, std::string> option;
        std::map<std::string, Control> controls;
        QComboBox* space = nullptr;
        QComboBox* decay = nullptr;
        QCheckBox* defaults = nullptr;
    };
    static const std::vector<std::string> diffusionKeys = {
        "sdn_line_allpass", "sdn_output_allpass_stages", "sdn_output_allpass_gain",
        "sdn_output_allpass_scale"};
    static const std::map<std::string, std::string> decayNames = {
        {"space", "Space (calibrated decay and size)"}, {"room", "Room (RT60 bands, scaled space)"}};

    auto late = std::make_shared<Late>();
    for (const auto& r : rows(call({"sdn_spaces"}))) {
        late->spaceNames[r.at(0)] = r.at(1);
        late->spaceDiffusion[r.at(0)] = {toNumber(r.at(2)), toNumber(r.at(3)), toNumber(r.at(4)),
                                         toNumber(r.at(5))};
        late->spaceOrder.push_back(r.at(0));
    }
    std::map<std::string, std::tuple<double, double, bool>> bounds;
    for (const auto& r : rows(call({"room_options"}))) {
        late->option[r.at(0)] = r.at(1);
        bounds[r.at(0)] = {toNumber(r.at(2)), toNumber(r.at(3)), r.at(4) == "1"};
    }
    auto* d = dialog("late", "Late reverberation: Architectural SDN", 600, 500, true);
    auto* outer = new QVBoxLayout(d);
    auto* grid = new QGridLayout;
    outer->addLayout(grid);
    late->space = new QComboBox;
    late->space->setObjectName("lateSpace");
    for (const auto& key : late->spaceOrder)
        late->space->addItem(q(late->spaceNames[key]), q(key));
    late->space->setCurrentIndex(late->space->findData(q(late->option["sdn_space"])));
    late->decay = new QComboBox;
    late->decay->addItem(q(decayNames.at("space")), "space");
    late->decay->addItem(q(decayNames.at("room")), "room");
    late->decay->setCurrentIndex(late->decay->findData(q(late->option["sdn_decay"])));
    grid->addWidget(new QLabel("SDN space"), 1, 0);
    grid->addWidget(late->space, 1, 1, Qt::AlignLeft);
    grid->addWidget(new QLabel("SDN decay"), 2, 0);
    grid->addWidget(late->decay, 2, 1, 1, 2, Qt::AlignLeft);

    auto format = [late](const std::string& name, double value) {
        const auto& c = late->controls[name];
        return c.integer ? std::to_string(static_cast<long>(std::lround(value)))
                         : gui::format("%.3g", value);
    };
    auto entered = [late, format](const std::string& name) {
        auto& c = late->controls[name];
        const auto text = s(c.entry->text().trimmed());
        if (!isNumber(text)) {
            c.entry->setText(q(format(name, c.slider->number())));
            return;
        }
        const double value = std::clamp(toNumber(text), c.lo, c.hi);
        c.slider->setNumber(value);
        c.entry->setText(q(format(name, value)));
    };
    int line = 3;
    auto slider = [&](const std::string& name, const QString& label, double lo, double hi,
                      bool integer, double value) {
        auto& c = late->controls[name];
        c.lo = lo;
        c.hi = hi;
        c.integer = integer;
        c.slider = new ValueSlider;
        c.slider->setBounds(lo, hi, integer);
        c.slider->setMinimumWidth(260);
        c.slider->setNumber(std::clamp(value, lo, hi));
        c.entry = new Entry({}, 9);
        c.entry->setText(q(format(name, value)));
        c.slider->moved = [late, name, format](double v) {
            late->controls[name].entry->setText(q(format(name, v)));
        };
        c.entry->enter = [entered, name] { entered(name); };
        connect(c.entry, &QLineEdit::editingFinished, d, [entered, name] { entered(name); });
        ++line;
        grid->addWidget(new QLabel(label), line, 0);
        grid->addWidget(c.slider, line, 1);
        grid->addWidget(c.entry, line, 2);
    };
    const double direct = toNumber(late->option["direct_gain"], 1);
    slider("direct_gain", "Direct level (dB)", -24, 12, false,
           direct > 0 ? 20 * std::log10(direct) : -80);
    bool allSet = true;
    for (const auto& key : diffusionKeys)
        allSet = allSet && toNumber(late->option[key], -1) >= 0;
    late->defaults = new QCheckBox("Use the all-pass defaults of the selected space");
    late->defaults->setChecked(!allSet);
    grid->addWidget(late->defaults, ++line, 0, 1, 3);
    const std::vector<std::tuple<std::string, QString>> sliders = {
        {"sdn_line_allpass", "Line all-pass gain (0 = off)"},
        {"sdn_output_allpass_stages", "Output all-pass stages"},
        {"sdn_output_allpass_gain", "Output all-pass gain"},
        {"sdn_output_allpass_scale", "Output delay scale"},
        {"air_temperature", "Air temperature (°C)"},
        {"air_humidity", "Relative humidity (%)"}};
    for (const auto& [name, label] : sliders) {
        auto [lo, hi, integer] = bounds.count(name) ? bounds[name]
                                                    : std::tuple<double, double, bool>{0, 1, false};
        if (name == "sdn_line_allpass" || name == "sdn_output_allpass_gain")
            std::tie(lo, hi, integer) = std::tuple{0., .9, false};
        if (name == "sdn_output_allpass_stages")
            std::tie(lo, hi, integer) = std::tuple{0., 6., true};
        if (name == "sdn_output_allpass_scale")
            std::tie(lo, hi, integer) = std::tuple{.25, 3., false};
        slider(name, label, lo, hi, integer, toNumber(late->option[name]));
    }
    auto spaceKey = [late] {
        const auto key = s(late->space->currentData().toString());
        return key.empty() ? std::string("church_neutral") : key;
    };
    auto defaultsChanged = [late, spaceKey, format] {
        const bool on = late->defaults->isChecked();
        const auto& diffusion = late->spaceDiffusion[spaceKey()];
        for (std::size_t i = 0; i < diffusionKeys.size(); ++i) {
            auto& c = late->controls[diffusionKeys[i]];
            c.slider->setEnabled(!on);
            c.entry->setEnabled(!on);
            if ((on || toNumber(late->option[diffusionKeys[i]], -1) < 0) && i < diffusion.size()) {
                c.slider->setNumber(diffusion[i]);
                c.entry->setText(q(format(diffusionKeys[i], diffusion[i])));
            }
        }
    };
    connect(late->defaults, &QCheckBox::toggled, d, defaultsChanged);
    connect(late->space, qOverload<int>(&QComboBox::activated), d, defaultsChanged);
    defaultsChanged();
    grid->addWidget(
        wrapped("Space: the calibrated decay and size of the space, zones and microphones placed "
                "proportionally in it. Room: the room's RT60 bands, the space scaled to the room "
                "box. Chapels, churches and cathedrals couple their volumes through their arches; "
                "the listener's volume follows the decay. Gain bands apply at the output. Wet at "
                "100 % removes the direct sound."),
        ++line, 0, 1, 3);
    grid->setColumnStretch(1, 1);
    outer->addStretch(1);
    auto* buttons = row(outer);
    button(buttons, "Apply", [this, late, entered, spaceKey] {
        for (auto& [name, control] : late->controls)
            entered(name);
        std::vector<std::string> args = {"room_options_set", "sdn_space", spaceKey(), "sdn_decay",
                                         s(late->decay->currentData().toString())};
        const double db = late->controls["direct_gain"].slider->number();
        args.insert(args.end(), {"direct_gain", shortest(std::min(4., std::pow(10., db / 20.)))});
        for (const auto& key : diffusionKeys)
            args.insert(args.end(), {key, late->defaults->isChecked()
                                              ? std::string("-1")
                                              : shortest(late->controls[key].slider->number())});
        for (const char* key : {"air_temperature", "air_humidity"})
            args.insert(args.end(), {key, shortest(late->controls[key].slider->number())});
        safe(args);
        invalidate();
        refreshAll();
        destroyDialog("late");
    })->setObjectName("lateApply");
    button(buttons, "Cancel", [this] { destroyDialog("late"); });
    buttons->addStretch(1);
    d->show();
}

// --- MIDI project tools ---------------------------------------------------------------------

void StudioWindow::routeDialog() {
    const auto routes = rows(safe({"midi_routes"}));
    const auto choices = items(safe({"midi_divisions"}));
    auto* d = dialog("routes", "MIDI division routing", 560, 400);
    auto* layout = new QVBoxLayout(d);
    auto* list = table({"Track", "Channel", "Division"}, {100, 100, 200});
    fill(list, routes);
    layout->addWidget(list, 1);
    auto* actions = row(layout);
    auto* division = new QComboBox;
    for (const auto& choice : choices)
        division->addItem(q(choice));
    actions->addWidget(division);
    auto refresh = [this, list] { fill(list, rows(call({"midi_routes"}))); };
    button(actions, "Assign", [this, list, division, refresh] {
        safe({"midi_route", std::to_string(selected(list)), s(division->currentText())});
        refresh();
    });
    button(actions, "Assign track", [this, list, division, refresh] {
        safe({"midi_route_group", "track", std::to_string(selected(list)),
              s(division->currentText())});
        refresh();
    });
    button(actions, "Assign channel", [this, list, division, refresh] {
        safe({"midi_route_group", "channel", std::to_string(selected(list)),
              s(division->currentText())});
        refresh();
    });
    button(actions, "Close", [this] { destroyDialog("routes"); });
    actions->addStretch(1);
    connect(list, &QTreeWidget::itemSelectionChanged, d, [list, division] {
        if (!hasSelection(list))
            return;
        auto value = values(list, selected(list)).at(2);
        division->setCurrentText(value == "null" ? "Muted" : q(value));
    });
    d->show();
}

void StudioWindow::settingsDialog() {
    const auto settings = rows(safe({"midi_settings"}));
    auto* d = dialog("settings", "Offline rendering settings", 470, 420);
    auto* layout = new QVBoxLayout(d);
    auto* list = table({"Setting", "Value"}, {180, 180});
    fill(list, settings);
    layout->addWidget(list, 1);
    auto* actions = row(layout);
    auto* value = field(actions, "Value", "", 22);
    button(actions, "Update", [this, list, value] {
        const auto key = values(list, selected(list)).at(0);
        safe({"midi_setting", key, s(value->text())});
        fill(list, rows(call({"midi_settings"})));
    });
    button(actions, "Close", [this] { destroyDialog("settings"); });
    actions->addStretch(1);
    connect(list, &QTreeWidget::itemSelectionChanged, d, [list, value] {
        if (hasSelection(list))
            value->setText(q(values(list, selected(list)).at(1)));
    });
    d->show();
}

void StudioWindow::midiEvents() {
    const auto events = rows(safe({"midi_events"}));
    auto* d = dialog("events", "Tempo, meter and automation map", 570, 370);
    auto* layout = new QVBoxLayout(d);
    auto* list = table({"Tick", "Event"}, {100, 400});
    fill(list, events);
    layout->addWidget(list);
    d->show();
}

void StudioWindow::midiRegistration() {
    if (call({"midi_wet"}).empty()) {
        showInfo("Load a MIDI file or open a MIDI project first.");
        return;
    }
    if (auto* open = existing("mreg")) {
        open->raise();
        return;
    }
    auto* d = dialog("mreg", "MIDI initial registration", 740, 460);
    d->setMinimumSize(530, 300);
    auto* layout = new QVBoxLayout(d);
    auto* tabs = new QTabWidget;
    tabs->setObjectName("divisions");
    layout->addWidget(tabs, 1);
    auto* actions = row(layout);
    button(actions, "Couplers", [this] { couplerDialog("midi"); });
    button(actions, "Audition this division", [this] { auditionMidiRegistrationDivision(); });
    button(actions, "Close", [this] { destroyDialog("mreg"); });
    actions->addStretch(1);
    refreshMidiRegistration();
    d->show();
}

void StudioWindow::refreshMidiRegistration() {
    auto* d = existing("mreg");
    if (!d)
        return;
    if (call({"midi_wet"}).empty()) {
        destroyDialog("mreg");
        return;
    }
    auto* tabs = d->findChild<QTabWidget*>("divisions");
    const auto previous = tabs->currentWidget() ? s(tabs->currentWidget()->objectName()) : "";
    while (tabs->count()) {
        auto* page = tabs->widget(0);
        tabs->removeTab(0);
        page->deleteLater();
    }
    // Group the display by division while keeping the stop index.
    std::map<std::string, std::vector<std::tuple<int, bool, std::string>>> byDivision;
    int index = 0;
    for (const auto& stop : rows(call({"midi_registration"})))
        byDivision[stop.at(1)].emplace_back(index++, stop.at(0) == "On", stop.at(2));
    for (const auto& division : items(call({"midi_keyboard_divisions"}))) {
        const auto& stops = byDivision[division];
        auto* page = new QWidget;
        page->setObjectName(q(division));
        auto* pageLayout = new QVBoxLayout(page);
        tabs->addTab(page, q(title(division) + " (" + std::to_string(stops.size()) + ")"));
        if (stops.empty()) {
            pageLayout->addWidget(new QLabel("No stops assigned to this division."));
            pageLayout->addStretch(1);
            continue;
        }
        auto* scroll = new QScrollArea;
        scroll->setWidgetResizable(true);
        auto* cards = new QWidget;
        auto* grid = new QGridLayout(cards);
        grid->setColumnStretch(0, 1);
        grid->setColumnStretch(1, 1);
        int position = 0;
        for (const auto& [stopIndex, on, name] : stops) {
            auto* card = new QCheckBox(q(name));
            card->setChecked(on);
            card->setMinimumHeight(32);
            const int i = stopIndex;
            connect(card, &QCheckBox::clicked, this, [this, card, i] {
                try {
                    safe({"midi_edit", "registration", std::to_string(i)});
                } catch (const Aborted&) {
                    card->setChecked(!card->isChecked());
                }
            });
            grid->addWidget(card, position / 2, position % 2);
            ++position;
        }
        grid->setRowStretch(position / 2 + 1, 1);
        scroll->setWidget(cards);
        pageLayout->addWidget(scroll);
    }
    for (int i = 0; i < tabs->count(); ++i)
        if (s(tabs->widget(i)->objectName()) == previous)
            tabs->setCurrentIndex(i);
    if (previous.empty())
        for (int i = 0; i < tabs->count(); ++i)
            if (s(tabs->widget(i)->objectName()) == midiKeyboardDivision_)
                tabs->setCurrentIndex(i);
}

void StudioWindow::auditionMidiRegistrationDivision() {
    auto* d = existing("mreg");
    auto* tabs = d ? d->findChild<QTabWidget*>("divisions") : nullptr;
    if (!tabs || !tabs->currentWidget())
        return;
    const auto division = s(tabs->currentWidget()->objectName());
    selectWorkspace("midi");
    audioDivision_->setCurrentIndex(audioDivision_->findText(q(division)));
    keyboardDivisionChanged();
    raise();
    activateWindow();
    keyboard_->setFocus();
}
}
