// Church acoustics, as in the Python Studio (organ_editor.py) and the Windows interface
// (acousticsDialog in editors.tcl): source zones and listener, decay and room, advanced
// microphone controls and the late engine. Zone edits apply at once; the room fields and
// the late engine apply together with "Apply layout".
#include "StudioWindow.h"

#include <QComboBox>
#include <QDir>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPushButton>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace studio::gui {
namespace {
// Room fields: key, label and kind (number, db, wet or pattern).
struct RoomField {
    const char* key;
    const char* label;
    const char* kind;
};
const std::vector<RoomField> roomFields = {
    {"width", "Width", "number"},
    {"depth", "Depth", "number"},
    {"height", "Height", "number"},
    {"wet", "Wet amplitude (dB)", "wet"},
    {"output_db", "Output (dB)", "number"},
    {"early_gain", "Early level (dB)", "db"},
    {"late_gain", "Late level (dB)", "db"},
    {"wall_absorption", "Wall absorption", "number"},
    {"floor_absorption", "Floor absorption", "number"},
    {"ceiling_absorption", "Ceiling absorption", "number"},
    {"predelay", "Extra predelay (ms)", "number"},
    {"mx", "X (0\xE2\x80\x93" "1)", "number"},
    {"my", "Y (0\xE2\x80\x93" "1)", "number"},
    {"mz", "Height (m)", "number"},
    {"spacing", "Mic spacing (m)", "number"},
    {"stereo", "Late field stereo width", "number"},
    {"dry_delay_scale", "Dry distance scale", "number"},
    {"dry_delay_ms", "Extra dry delay (ms)", "number"},
    {"pair_angle", "Pair rotation (\xC2\xB0)", "number"},
    {"angle_l", "Left direction (\xC2\xB0)", "number"},
    {"angle_r", "Right direction (\xC2\xB0)", "number"},
    {"mic_l", "Left pattern", "pattern"},
    {"mic_r", "Right pattern", "pattern"}};

const RoomField& roomField(const std::string& key) {
    for (const auto& field : roomFields)
        if (key == field.key)
            return field;
    throw std::runtime_error("Unknown room field " + key);
}

std::string dbText(double gain) {
    return gain > 0 ? format("%.12g", 20 * std::log10(gain)) : "-inf";
}

double dbGain(const std::string& entered) {
    const auto text = s(q(entered).trimmed().replace(',', '.'));
    if (text == "-inf")
        return 0;
    if (!isNumber(text))
        throw std::runtime_error("Enter a level in dB");
    return std::pow(10., toNumber(text) / 20.);
}

std::string displayed(const std::string& kind, const std::string& value) {
    if (kind == "db")
        return dbText(toNumber(value));
    if (kind == "wet")
        return dbText(std::sin(toNumber(value) * M_PI / 2));
    return value;
}

std::string stored(const std::string& kind, const std::string& text) {
    if (kind == "db")
        return shortest(dbGain(text));
    if (kind == "wet") {
        const double gain = dbGain(text);
        if (gain > 1)
            throw std::runtime_error("Wet amplitude: 0 dB at most");
        return shortest(2 * std::asin(gain) / M_PI);
    }
    if (kind == "pattern")
        return text;
    const auto number = s(q(text).trimmed().replace(',', '.'));
    if (!isNumber(number))
        throw std::runtime_error("Enter a number");
    return number;
}
}

struct StudioWindow::Acoustics {
    Dialog* dialog = nullptr;
    std::map<std::string, std::string> room;     // the room fields as loaded
    std::map<std::string, QWidget*> fields;      // room field (or stereo_width) -> editor
    std::map<std::string, std::string> loaded;   // its displayed text when loaded
    std::map<std::string, std::map<std::string, std::string>> zones; // index -> fields
    std::vector<std::string> zoneOrder;
    QTreeWidget* zoneTable = nullptr;
    std::map<std::string, QWidget*> zone;        // selected zone editors
    Sketch* plan = nullptr;
    std::function<void()> applyLate;
    std::map<QString, std::string> presets;
};

namespace {
QString editorText(QWidget* widget) {
    if (auto* combo = qobject_cast<QComboBox*>(widget))
        return combo->currentText();
    return static_cast<Entry*>(widget)->text();
}

void setEditorText(QWidget* widget, const QString& text) {
    if (auto* combo = qobject_cast<QComboBox*>(widget))
        combo->setCurrentText(text);
    else
        static_cast<Entry*>(widget)->setText(text);
}
}

void StudioWindow::acousticsDialog() {
    auto a = std::make_shared<Acoustics>();
    acoustics_ = a;
    for (const auto& r : rows(safe({"fields", "organ", "/acoustics/room"})))
        a->room[r.at(0).substr(std::string("/acoustics/room/").size())] = r.at(2);
    auto* d = dialog("acoustics", QString::fromUtf8("VibeVerb — Church and source zones"), 950,
                     700, true);
    a->dialog = d;
    auto* layout = new QVBoxLayout(d);
    auto* top = new QHBoxLayout;
    layout->addLayout(top);
    auto* title = new QLabel("Church acoustics");
    title->setProperty("section", true);
    top->addWidget(title);
    auto* preset = new QComboBox;
    preset->setObjectName("acousticsPreset");
    const auto folder = initialDirectory({"presets", "reverb"});
    if (!folder.empty())
        for (const auto& entry :
             QDir(q(folder[0])).entryInfoList({"*.organ.json"}, QDir::Files, QDir::Name)) {
            const auto name = entry.fileName().chopped(QString(".organ.json").size());
            a->presets[name] = s(entry.absoluteFilePath());
            preset->addItem(name);
        }
    try {
        preset->setCurrentText(q(fieldLookup("organ", "/acoustics/preset")));
    } catch (const std::exception&) {
    }
    top->addWidget(preset, 1);
    button(top, "Load preset", [this, preset] {
        const auto found = acoustics_->presets.find(preset->currentText());
        if (found == acoustics_->presets.end())
            return;
        const auto name = preset->currentText();
        organOp({"preset", found->second});
        acousticsDialog();
        setStatus("Room preset loaded: " + s(name));
    });

    auto* tabs = new QTabWidget;
    tabs->setObjectName("acousticsTabs");
    layout->addWidget(tabs, 1);
    auto field = [this, a](QGridLayout* grid, int row, int column, const std::string& key) {
        const auto& f = roomField(key);
        const auto text = q(displayed(f.kind, a->room[key]));
        QWidget* editor;
        if (std::string(f.kind) == "pattern") {
            auto* combo = new QComboBox;
            combo->addItems({"Omni", "Cardioid", "Wide cardioid", "Supercardioid",
                             "Hypercardioid", "Figure 8"});
            combo->setCurrentText(text);
            editor = combo;
        } else {
            editor = new Entry(text, 14);
        }
        editor->setObjectName(q("room_" + key));
        a->fields[key] = editor;
        a->loaded[key] = s(text);
        grid->addWidget(new QLabel(QString::fromUtf8(f.label)), row, column);
        grid->addWidget(editor, row, column + 1);
    };

    // Source zones & listener.
    auto* space = new QWidget;
    auto* spaceLayout = new QHBoxLayout(space);
    auto* left = new QVBoxLayout;
    spaceLayout->addLayout(left, 3);
    a->plan = new Sketch;
    a->plan->background = QColor("#ffffff");
    a->plan->setMinimumSize(320, 240);
    left->addWidget(a->plan, 1);
    auto* hint = new QLabel("C and C-sharp alternate by key. Y increases away from the main-case "
                            "wall. Select a zone, then click the plan to move it.");
    hint->setWordWrap(true);
    left->addWidget(hint);
    auto* listener = new QGroupBox("Common stereo listener");
    auto* listenerGrid = new QGridLayout(listener);
    int i = 0;
    for (const char* key : {"mx", "my", "mz", "spacing"}) {
        field(listenerGrid, i / 2, 2 * (i % 2), key);
        ++i;
    }
    left->addWidget(listener);
    auto* width = new QHBoxLayout;
    left->addLayout(width);
    width->addWidget(new QLabel("Global stereo width (%)"));
    const auto stereo = fieldLookup("organ", "/acoustics/stereo_width");
    auto* stereoEntry = new Entry(q(stereo), 8);
    stereoEntry->setObjectName("stereo_width");
    a->fields["stereo_width"] = stereoEntry;
    a->loaded["stereo_width"] = stereo;
    width->addWidget(stereoEntry);
    width->addStretch(1);
    auto* right = new QVBoxLayout;
    spaceLayout->addLayout(right, 2);
    a->zoneTable = table({"Zone", "X / Y / Z (m)", "dB"}, {155, 115, 50});
    right->addWidget(a->zoneTable, 1);
    connect(a->zoneTable, &QTreeWidget::itemSelectionChanged, d,
            [this] { guard([this] { loadAcousticsZone(); }); });
    auto* edit = new QGroupBox("Selected source");
    auto* editGrid = new QGridLayout(edit);
    int row = 0;
    for (auto [key, label] :
         {std::pair{"id", "Zone ID"}, {"name", "Name"}, {"x", "X (m)"}, {"y", "Y (m)"},
          {"z", "Height (m)"}, {"gain_db", "Gain (dB)"}, {"stereo_width", "Zone stereo width (%)"},
          {"source_width", "Chest width (m, empty = auto)"}}) {
        auto* entry = new Entry({}, 20);
        entry->setObjectName(q(std::string("zone_") + key));
        if (std::string(key) == "id")
            entry->setReadOnly(true);
        a->zone[key] = entry;
        editGrid->addWidget(new QLabel(label), row, 0);
        editGrid->addWidget(entry, row++, 1);
    }
    auto* layoutChoice = new QComboBox;
    layoutChoice->setObjectName("zone_pipe_layout");
    layoutChoice->addItems({"Centered", "Chromatic", "Reverse chromatic", "C / C-sharp sides",
                            "Symmetrical", "Custom"});
    a->zone["pipe_layout"] = layoutChoice;
    editGrid->addWidget(new QLabel("Pipe layout"), row, 0);
    editGrid->addWidget(layoutChoice, row++, 1);
    auto* positions = new QPushButton("Edit pipe positions and ranks");
    positions->setAutoDefault(false);
    connect(positions, &QPushButton::clicked, d, [this] {
        guard([this] {
            const auto index = std::to_string(selected(acoustics_->zoneTable));
            organOp({"custom_positions", index});
            fieldsDialog("organ", "/acoustics/zones/" + index + "/pipe_positions",
                         "Individual pipe positions");
        });
    });
    editGrid->addWidget(positions, row, 0, 1, 2);
    right->addWidget(edit);
    auto* zoneButtons = new QHBoxLayout;
    right->addLayout(zoneButtons);
    button(zoneButtons, "Apply source", [this] { applyAcousticsZone(); });
    button(zoneButtons, QString::fromUtf8("Add pair…"), [this] {
        askValue("Add division", "Division identifier (a C / C-sharp pair of zones)", "solo",
                 [this](const std::string& division) {
                     organOp({"add_division", division});
                     refreshAcousticsZones();
                 });
    });
    button(zoneButtons, "Remove pair", [this] {
        auto id = s(editorText(acoustics_->zone.at("id")));
        for (const char* suffix : {"_cs", "_c"})
            if (id.size() > std::string(suffix).size() &&
                id.compare(id.size() - std::string(suffix).size(), std::string::npos, suffix) == 0) {
                id.resize(id.size() - std::string(suffix).size());
                break;
            }
        if (!confirm(q("Remove the division " + id + " and its two zones?")))
            return;
        organOp({"remove_division", id});
        refreshAcousticsZones();
    });
    zoneButtons->addStretch(1);
    tabs->addTab(space, "Source zones & listener");

    // Room geometry for the plan, in metres; the listener is placed in fractions of the room.
    struct Plan {
        double margin = 14, scale = 1, width = 1, depth = 1;
    };
    auto plan = [this, a] {
        Plan g;
        g.width = std::max(.1, toNumber(a->room["width"], 1));
        g.depth = std::max(.1, toNumber(a->room["depth"], 1));
        g.scale = std::min((a->plan->width() - 2 * g.margin) / g.width,
                           (a->plan->height() - 2 * g.margin) / g.depth);
        g.scale = std::max(.01, g.scale);
        return g;
    };
    a->plan->paint = [this, a, plan](QPainter& p) {
        const auto g = plan();
        p.setPen(QColor("#cfcfcf"));
        p.drawRect(QRectF(g.margin, g.margin, g.width * g.scale, g.depth * g.scale));
        const int current = hasSelection(a->zoneTable) ? selected(a->zoneTable) : -1;
        for (std::size_t i = 0; i < a->zoneOrder.size(); ++i) {
            auto& zone = a->zones[a->zoneOrder[i]];
            const double x = g.margin + toNumber(zone["x"]) * g.scale;
            const double y = g.margin + toNumber(zone["y"]) * g.scale;
            const bool on = int(i) == current;
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(on ? "#262626" : "#a6a6a6"));
            p.drawEllipse(QPointF(x, y), 5, 5);
            p.setPen(QColor(on ? "#1c1c1c" : "#6a6a6a"));
            const double ty = i % 2 ? y + 6 : y - 22;
            p.drawText(QRectF(x - 80, ty, 160, 16), Qt::AlignCenter, q(zone["name"]));
        }
        const double mx = g.margin + toNumber(a->room["mx"]) * g.width * g.scale;
        const double my = g.margin + toNumber(a->room["my"]) * g.depth * g.scale;
        p.setPen(QColor("#1c1c1c"));
        p.setBrush(Qt::NoBrush);
        p.drawRect(QRectF(mx - 4, my - 4, 8, 8));
        p.drawText(QRectF(mx - 40, my + 5, 80, 16), Qt::AlignCenter, "Listener");
    };
    a->plan->press = [this, a, plan](QMouseEvent* event) {
        guard([&] {
            if (!hasSelection(a->zoneTable))
                return;
            const auto g = plan();
            const int index = selected(a->zoneTable);
            const double x = std::clamp((event->position().x() - g.margin) / g.scale, .05,
                                        g.width - .05);
            const double y = std::clamp((event->position().y() - g.margin) / g.scale, .05,
                                        g.depth - .05);
            const auto prefix = "/acoustics/zones/" + std::to_string(index);
            safe({"fields_apply", "organ", prefix + "/x", format("%.2f", x), prefix + "/y",
                  format("%.2f", y)});
            invalidate();
            refreshAcousticsZones();
        });
    };

    // Decay & room.
    auto* decay = new QWidget;
    auto* decayLayout = new QVBoxLayout(decay);
    auto* box = new QGroupBox("Rectangular room (metres)");
    auto* boxGrid = new QGridLayout(box);
    i = 0;
    for (const char* key : {"width", "depth", "height"})
        field(boxGrid, 0, 2 * i++, key);
    decayLayout->addWidget(box);
    auto* bands = new QGroupBox("Octave-band late field targets");
    auto* bandGrid = new QGridLayout(bands);
    bandGrid->addWidget(new QLabel("RT60 (s)"), 1, 0);
    bandGrid->addWidget(new QLabel("Gain (dB)"), 2, 0);
    const int hz[] = {63, 125, 250, 500, 1000, 2000, 4000, 8000};
    for (int band = 0; band < 8; ++band) {
        bandGrid->addWidget(new QLabel(q(std::to_string(hz[band]) + " Hz")), 0, band + 1,
                            Qt::AlignCenter);
        int r = 1;
        for (const char* key : {"rt60_bands", "band_gain_db"}) {
            const auto name = std::string(key) + "/" + std::to_string(band);
            auto* entry = new Entry(q(a->room[name]), 7);
            entry->setObjectName(q("room_" + name));
            a->fields[name] = entry;
            a->loaded[name] = a->room[name];
            bandGrid->addWidget(entry, r++, band + 1);
        }
    }
    decayLayout->addWidget(bands);
    auto* mix = new QGroupBox("Mix & reflections");
    auto* mixGrid = new QGridLayout(mix);
    i = 0;
    for (const char* key : {"wet", "output_db", "early_gain", "late_gain", "wall_absorption",
                            "floor_absorption", "ceiling_absorption", "predelay"}) {
        field(mixGrid, i / 2, 2 * (i % 2), key);
        ++i;
    }
    decayLayout->addWidget(mix);
    auto* note = new QLabel("RT60 targets are the T30 of the late field, with one volume or with "
                            "coupled volumes.");
    note->setWordWrap(true);
    decayLayout->addWidget(note);
    decayLayout->addStretch(1);
    tabs->addTab(decay, "Decay & room");

    // Advanced.
    auto* advanced = new QWidget;
    auto* advancedLayout = new QVBoxLayout(advanced);
    auto* mic = new QGroupBox("Stereo and microphone controls");
    auto* micGrid = new QGridLayout(mic);
    i = 0;
    for (const char* key : {"stereo", "dry_delay_scale", "dry_delay_ms", "pair_angle", "angle_l",
                            "angle_r", "mic_l", "mic_r"}) {
        field(micGrid, i / 2, 2 * (i % 2), key);
        ++i;
    }
    advancedLayout->addWidget(mic);
    advancedLayout->addStretch(1);
    tabs->addTab(advanced, "Advanced");

    // Late reverberation.
    auto* lateTab = new QWidget;
    auto* lateLayout = new QVBoxLayout(lateTab);
    a->applyLate = buildLateEngine(d, lateLayout);
    lateLayout->addStretch(1);
    tabs->addTab(lateTab, "Late reverberation");

    auto* bottom = new QHBoxLayout;
    layout->addLayout(bottom);
    auto* shared = new QLabel(QString::fromUtf8("Shared room • one common late network"));
    shared->setProperty("section", true);
    bottom->addWidget(shared);
    bottom->addStretch(1);
    auto* apply = button(bottom, "Apply layout", [this] { applyAcoustics(); });
    apply->setObjectName("acousticsApply");
    apply->setProperty("primary", true);
    button(bottom, "Cancel", [this] { destroyDialog("acoustics"); });
    refreshAcousticsZones();
    d->show();
}

void StudioWindow::refreshAcousticsZones() {
    auto a = acoustics_;
    if (!a || !existing("acoustics"))
        return;
    a->zones.clear();
    a->zoneOrder.clear();
    for (const auto& r : rows(call({"fields", "organ", "/acoustics/zones"}))) {
        const auto parts = QString::fromStdString(r.at(0)).split('/');
        if (parts.size() != 5)
            continue;
        const auto index = s(parts[3]);
        if (!a->zones.count(index))
            a->zoneOrder.push_back(index);
        a->zones[index][s(parts[4])] = r.at(2);
    }
    for (const auto& r : rows(call({"fields", "organ", "/acoustics/room"})))
        a->room[r.at(0).substr(std::string("/acoustics/room/").size())] = r.at(2);
    const int keep = hasSelection(a->zoneTable) ? selected(a->zoneTable) : 0;
    Rows shown;
    for (const auto& index : a->zoneOrder) {
        auto& zone = a->zones[index];
        shown.push_back({zone["name"],
                         format("%.1f", toNumber(zone["x"])) + " / " +
                             format("%.1f", toNumber(zone["y"])) + " / " +
                             format("%.1f", toNumber(zone["z"])),
                         format("%.1f", toNumber(zone["gain_db"]))});
    }
    {
        const QSignalBlocker blocker(a->zoneTable);
        fill(a->zoneTable, shown);
        if (!shown.empty())
            select(a->zoneTable, keep < int(shown.size()) ? keep : 0);
    }
    loadAcousticsZone();
}

void StudioWindow::loadAcousticsZone() {
    auto a = acoustics_;
    if (!a)
        return;
    if (hasSelection(a->zoneTable)) {
        auto& zone = a->zones[a->zoneOrder.at(selected(a->zoneTable))];
        for (auto& [key, editor] : a->zone)
            setEditorText(editor, q(key == "pipe_layout" && !zone.count(key) ? std::string("Centered")
                                                                             : zone[key]));
    }
    a->plan->update();
}

void StudioWindow::applyAcousticsZone() {
    auto a = acoustics_;
    const auto index = std::to_string(selected(a->zoneTable));
    std::vector<std::string> args = {"fields_apply", "organ"};
    for (const char* key : {"name", "x", "y", "z", "gain_db", "stereo_width", "pipe_layout"}) {
        auto text = editorText(a->zone.at(key)).trimmed();
        if (std::string(key) != "name" && std::string(key) != "pipe_layout")
            text.replace(',', '.');
        args.insert(args.end(), {"/acoustics/zones/" + index + "/" + key, s(text)});
    }
    safe(args);
    safe({"zone_source_width", index,
          s(editorText(a->zone.at("source_width")).trimmed().replace(',', '.'))});
    invalidate();
    refreshOrgan();
    refreshAcousticsZones();
}

void StudioWindow::applyAcoustics() {
    auto a = acoustics_;
    std::vector<std::string> args = {"fields_apply", "organ"};
    for (const auto& [name, editor] : a->fields) {
        const auto text = s(editorText(editor).trimmed());
        if (text == a->loaded[name])
            continue;
        if (name == "stereo_width") {
            args.insert(args.end(), {"/acoustics/stereo_width", stored("number", text)});
            continue;
        }
        const auto slash = name.find('/');
        const auto kind = slash == std::string::npos ? std::string(roomField(name).kind)
                                                     : std::string("number");
        args.insert(args.end(), {"/acoustics/room/" + name, stored(kind, text)});
    }
    if (args.size() > 2)
        safe(args);
    a->applyLate();
    destroyDialog("acoustics");
    refreshOrgan();
    setStatus("Acoustics updated");
}
}
