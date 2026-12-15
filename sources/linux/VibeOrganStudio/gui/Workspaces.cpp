// The Voices, Stops, Organ and MIDI Offline workspaces, and the voice parameter editor
// (studio.tcl and the voice procedures of editors.tcl).
#include "StudioWindow.h"

#include <QCheckBox>
#include <QCollator>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QTabWidget>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <regex>

namespace studio::gui {
namespace {
QLabel* sectionTitle(const QString& text) {
    auto* label = new QLabel(text);
    label->setProperty("section", true);
    return label;
}

QHBoxLayout* bar(QVBoxLayout* layout) {
    auto* row = new QHBoxLayout;
    row->setSpacing(4);
    layout->addLayout(row);
    return row;
}

Entry* field(QHBoxLayout* row, const QString& label, const QString& value, int width) {
    row->addWidget(new QLabel(label));
    auto* entry = new Entry(value, width);
    row->addWidget(entry);
    return entry;
}

void primary(QPushButton* button) {
    button->setProperty("primary", true);
}

// Display order of python/parameter_layout.py. The bank's parameter array stays in schema
// order and edits are addressed by name.
std::vector<std::pair<std::string, std::vector<std::string>>> voiceParameterGroups(
    const std::string& kind) {
    const std::vector<std::string> harmonics = {"harmonic2Gain", "harmonic3Gain",
                                                "harmonic4Gain", "harmonic5Gain",
                                                "harmonic6Gain", "harmonic7Gain",
                                                "harmonic8Gain"};
    if (kind == "flue")
        return {{"Main voicing",
                 {"outputLevel", "pressure", "boreDiameter", "boreTaper", "jetRatio", "driveAmt",
                  "loopBoost", "lossRatio", "jetBias", "radiationCutoff", "closed"}},
                {"Radiation harmonic voicing (dB)", harmonics},
                {"Pitch and acoustic delays", {"lengthRatio", "lengthOffset", "jetOffset"}},
                {"Attack, release and breath",
                 {"windAttack", "windRelease", "windSustain", "windDecay", "noiseAttack",
                  "noiseSustain", "chiffAttack", "chiffDecay", "chiffRelease"}},
                {"Advanced filters and coupling",
                 {"lossMaxCutoff", "excCutoff", "feedbackHighpassRatio", "feedbackScale",
                  "excitationScale", "outputHighpass"}}};
    return {{"Main voicing",
             {"outputLevel", "pressure", "boreDiameter", "boreTaper", "reedGap", "reedCurvature",
              "reedDamping", "aeroGain", "coupling", "radiationCutoff", "directMix"}},
            {"Radiation harmonic voicing (dB)", harmonics},
            {"Pitch and acoustic delays", {"reedRatio", "reedOffset", "lengthRatio", "lengthOffset"}},
            {"Attack, release and breath", {"windAttack", "windRelease", "noiseLevel", "flowGain"}},
            {"Advanced mechanics and losses",
             {"reedStiffness", "contactStiffness", "contactDamping", "reflection", "lossRatio"}}};
}

// "outputLevel" reads "Output level", as Tcl's string totitle prints it.
std::string parameterLabel(const std::string& name) {
    if (name == "closed")
        return "Closed pipe (0 or 1)";
    std::string text = std::regex_replace(name, std::regex("([a-z0-9])([A-Z])"), "$1 $2");
    for (auto& c : text)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    if (!text.empty())
        text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text;
}

// Voice-wide pipe character (docs/PIPE_CHARACTER.md), the same for every note. Bounds and
// the field list come from the engine schema; the air jet fields have their own sections.
const std::map<std::string, std::string> characterLabels = {
    {"formant_hz", "Formant at 139 Hz (Hz, 0 = off)"},
    {"formant_slope", "Formant pitch slope"},
    {"formant_gain_db", "Formant gain (dB)"},
    {"formant_q", "Formant Q"},
    {"wander_depth", "Wind wander depth (fraction)"},
    {"wander_rate_hz", "Wind wander rate (Hz)"},
    {"wind_sensitivity", "Tremulant and wind response"},
    {"wind_pitch_cents", "Wind pitch (cents per 1 %)"},
    {"chiff_db", "Chiff (attack noise, dB)"},
    {"chiff_periods", "Chiff length (periods, 0 = voice)"},
    {"chiff_spread_db", "Chiff spread per pipe (dB)"},
    {"fundamental_lock", "Fundamental lock (0 = overblow)"},
    {"jet_drive", "Jet drive model (0 = original loop)"},
    {"mouth_width", "Mouth width (of circumference)"},
    {"cut_up", "Cut-up (x voiced jet length)"},
    {"cut_up_slope", "Treble cut-up fall (per octave)"},
    {"node_hole", "Mid-length hole (0 to 0.5)"},
    {"jet_height", "Jet thickness (h / cut-up)"},
    {"speaking_mode", "Speaking mode (1 = fundamental)"},
    {"labium_offset", "Labium offset (y0 / h)"},
    {"jet_convection", "Convection speed (cp / Uj)"},
    {"jet_growth", "Jet growth (alpha_i h)"},
    {"foot_pressure_rise", "Foot pressure rise (ms)"},
    {"mouth_loss", "Mouth loss (1 / alpha_vc^2)"},
    {"turbulence", "Jet turbulence (0 to 1)"}};

const std::vector<std::pair<std::string, std::vector<std::string>>> characterSections = {
    {"Pipe character (whole voice)",
     {"formant_hz", "formant_slope", "formant_gain_db", "formant_q", "wander_depth",
      "wander_rate_hz", "wind_sensitivity", "wind_pitch_cents", "chiff_db", "chiff_periods",
      "chiff_spread_db", "fundamental_lock"}},
    {"Air jet (jet drive, whole voice)",
     {"jet_drive", "mouth_width", "cut_up", "cut_up_slope", "jet_height", "speaking_mode",
      "node_hole"}},
    {"Air jet, advanced",
     {"labium_offset", "jet_convection", "jet_growth", "foot_pressure_rise", "mouth_loss",
      "turbulence"}}};

// Whole-number fields: the slider moves in steps of one.
bool characterInteger(const std::string& name) {
    return name == "jet_drive" || name == "speaking_mode";
}

std::string characterTip(const std::string& name) {
    const std::string jetOnly = " Acts only when the jet drive model is on.";
    static const std::map<std::string, std::string> tips = {
        {"fundamental_lock",
         "Original flue loop only: 1 keeps the fundamental peak of the loop filter, 0 lets the "
         "pipe overblow. The jet drive model selects its regime from the jet instead."},
        {"jet_drive",
         "Physical air-jet model: the jet crossing the mouth, deflected by the sound of the pipe, "
         "drives the resonator, so the speech, the competition of the pipe's resonances and the "
         "response to the wind come from the physics. 0 keeps the original flue loop; the air "
         "jet fields act only when it is 1."},
        {"mouth_width",
         "Mouth width divided by the pipe circumference. Principals about 1/4 (0.25), flutes 2/9 "
         "(0.22), strings 1/5 (0.2), wooden stopped pipes up to 0.3. A narrower mouth couples the "
         "jet more strongly to the pipe and radiates less flow." + jetOnly},
        {"cut_up",
         "Mouth height (flue to upper lip) relative to the jet length voiced note by note (Jet "
         "ratio). A higher cut-up lengthens the jet's travel: rounder, more fundamental, slower "
         "speech (flutes 0.85). A low cut-up gives a keener tone that overblows more easily "
         "(strings 0.5)." + jetOnly},
        {"cut_up_slope",
         "Voicers cut the treble lower, so that the jet keeps up with the losses of small pipes. "
         "Above C4 the cut-up is multiplied by (f / 261.6 Hz) to the power -slope: 0.1 lowers it "
         "by 7 % per octave. Below C4 the cut-up is unchanged." + jetOnly},
        {"jet_height",
         "Flue (windway) thickness relative to the cut-up, typically 0.15 to 0.5. A relatively "
         "thick jet follows only slow deflections, which steadies narrow pipes (strings 0.7); a "
         "thin jet amplifies more and speaks faster." + jetOnly},
        {"node_hole",
         "A small hole bored half way up a double-length pipe (harmonic flutes). It drains the "
         "resonances with a pressure maximum there (the fundamental and the odd ones) and leaves "
         "the even ones: 0.5 suppresses the odd resonances, so the pipe speaks its octave. Use "
         "it with speaking mode 2." + jetOnly},
        {"speaking_mode",
         "Resonance the pipe is voiced to speak on. 2 is the overblown treble of a harmonic "
         "flute: a double-length pipe sounding its octave, tuned on that regime (the note "
         "frequency is that of the long pipe). 1 for every other pipe." + jetOnly},
        {"labium_offset",
         "Offset of the upper lip from the jet axis, in jet thicknesses. 0 centres the jet (odd "
         "partials, the steadiest speech); 0.1 to 0.3 adds even partials but slows the attack." +
             jetOnly},
        {"jet_convection",
         "Speed of the disturbances along the jet relative to the jet speed: 0.3 to 0.6 in "
         "measurements. It sets the delay of the jet across the mouth, and so which resonance "
         "the jet favours: lower values push the pipe towards higher regimes." + jetOnly},
        {"jet_growth",
         "Spatial growth rate of the jet's sinuous instability times its thickness, about 0.3 to "
         "0.5. More growth means more gain: a faster speech, and a pipe more ready to overblow." +
             jetOnly},
        {"foot_pressure_rise",
         "Time constant of the pipe foot filling through the toe hole when the pallet opens: a "
         "few ms with an open toe, tens of ms with a closed-in toe (gentler, slower speech). The "
         "release follows the voice's wind envelope (Wind release)." + jetOnly},
        {"mouth_loss",
         "Nonlinear loss of the flow through the mouth (vena contracta), 1 / alpha_vc^2 with the "
         "discharge coefficient alpha_vc: about 0.6 for sharp edges (2.8), towards 1 for rounded "
         "ones. It limits the amplitude and softens the tone." + jetOnly},
        {"turbulence",
         "Random fluctuation of the jet, heard only through the jet and the pipe. It can seed "
         "the oscillation and colours the attack, but adds no noise to the output." + jetOnly}};
    const auto found = tips.find(name);
    return found == tips.end() ? std::string() : found->second;
}

std::string unquote(std::string text) {
    text.erase(std::remove(text.begin(), text.end(), '"'), text.end());
    return text;
}
}

// --- Voices ---------------------------------------------------------------------------------

void StudioWindow::buildVoice(QWidget* page) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* top = bar(layout);
    button(top, "New", [this] {
        if (confirmReplace("voice")) {
            safe({"new", "voice"});
            checkoutVoice_.clear();
            invalidate();
            refreshVoice();
        }
    });
    button(top, "Open", [this] { openDoc("voice", ".voice.organ"); });
    button(top, "Catalogue", [this] { voiceCatalogue(); });
    button(top, "Save", [this] { saveDoc("voice", ".voice.organ"); });
    button(top, "Add to stop", [this] { sendVoice(); });
    button(top, "Update library", [this] { replaceVoice(); });
    top->addStretch(1);
    button(top, "Edit JSON", [this] { jsonEditor("voice", "all"); });

    auto* preset = bar(layout);
    preset->addWidget(new QLabel("Pipe preset"));
    voicePreset_ = new QComboBox;
    voicePreset_->setMinimumContentsLength(26);
    preset->addWidget(voicePreset_);
    preset->addStretch(1);
    preset->addWidget(new QLabel("Drag a dial or press Enter in a value field."));
    initializeVoicePresets();

    voiceSummary_ = sectionTitle("");
    layout->addWidget(voiceSummary_);
    voiceScroll_ = new QScrollArea;
    voiceScroll_->setWidgetResizable(true);
    voiceScroll_->setFrameShape(QFrame::NoFrame);
    voiceScroll_->setMinimumHeight(160);
    layout->addWidget(voiceScroll_, 1);

    auto* edit = bar(layout);
    voiceNote_ = field(edit, "MIDI note", "69", 5);
    voiceNote_->enter = [this] { guard([this] { refreshVoice(); }); };
    button(edit, "Show", [this] { refreshVoice(); });
    button(edit, "Measure / scope", [this] { analyze(); });
    button(edit, "Tune", [this] {
        safe({"voice_tune", s(voiceNote_->text())});
        invalidate();
        refreshVoice();
    });
    edit->addStretch(1);
    auto* more = bar(layout);
    decay_ = field(more, "Decay dB/oct", "0", 5);
    button(more, "Propagate note", [this] { propagate(); });
    button(more, "Tune bank", [this] { tuneBank(); });
    button(more, "References", [this] { voiceReferences(); });
    button(more, "More tools", [this] { voiceMore(); });
    button(more, "Waveform", [this] { scopeDialog(); });
    more->addStretch(1);
    voiceScope_ = new Sketch;
    voiceScope_->setFixedHeight(80);
    voiceScope_->paint = [this](QPainter& p) { paintVoiceScope(p); };
    layout->addWidget(voiceScope_);
}

void StudioWindow::initializeVoicePresets() {
    // Installed factory voices, then the examples' voices.
    std::vector<QString> folders = {
        QCoreApplication::applicationDirPath() + "/factory-voices",
        QCoreApplication::applicationDirPath() + "/../share/vibeorgan-studio/factory-voices"};
    const auto examples = initialDirectory({"voices"});
    if (!examples.empty())
        folders.push_back(q(examples[0]));
    voicePresets_.clear();
    for (const auto& folder : folders) {
        if (!QDir(folder).exists())
            continue;
        try {
            voicePresets_ = rows(call({"voice_catalogue", s(QDir(folder).absolutePath())}));
        } catch (const std::exception&) {
            voicePresets_.clear();
        }
        break;
    }
    QCollator collator;
    collator.setNumericMode(true);
    collator.setCaseSensitivity(Qt::CaseInsensitive);
    std::stable_sort(voicePresets_.begin(), voicePresets_.end(), [&](const Row& a, const Row& b) {
        return collator.compare(q(a.at(1)), q(b.at(1))) < 0;
    });
    for (const auto& row : voicePresets_)
        voicePreset_->addItem(q(row.at(1)));
    voicePreset_->setCurrentIndex(-1);
    voicePreset_->setEnabled(!voicePresets_.empty());
    connect(voicePreset_, qOverload<int>(&QComboBox::activated), this,
            [this](int index) { guard([this, index] { chooseVoicePreset(index); }); });
}

void StudioWindow::refreshVoicePreset() {
    const auto kind = fieldLookup("voice", "/type");
    const auto registerName = fieldLookup("voice", "/register");
    const double ratio = toNumber(fieldLookup("voice", "/frequency_multiplier"), -1);
    const QSignalBlocker blocker(voicePreset_);
    for (std::size_t i = 0; i < voicePresets_.size(); ++i) {
        const auto& row = voicePresets_[i];
        if (kind == row.at(0) && registerName == row.at(1) && ratio == toNumber(row.at(2), -2)) {
            voicePreset_->setCurrentIndex(static_cast<int>(i));
            return;
        }
    }
    voicePreset_->setCurrentIndex(-1);
}

void StudioWindow::chooseVoicePreset(int index) {
    if (index < 0 || index >= static_cast<int>(voicePresets_.size()))
        return;
    const auto path = voicePresets_[index].at(3);
    if (!confirmReplace("voice")) {
        refreshVoicePreset();
        return;
    }
    safe({"new", "voice", path});
    checkoutVoice_.clear();
    invalidate();
    refreshVoice();
}

void StudioWindow::refreshVoice() {
    bool valid = false;
    const int n = voiceNote_->text().trimmed().toInt(&valid);
    if (!valid || n < 0 || n > 127)
        return;
    voiceSummary_->setText(q(call({"voice_name"})));
    refreshVoiceParameters(std::to_string(n));
    refreshVoicePreset();
    if (existing("monitor"))
        refreshScopeDiagnostics();
}

void StudioWindow::refreshVoiceParameters(const std::string& note) {
    std::map<std::string, std::string> values;
    for (const auto& row : rows(call({"voice_rows", note})))
        values[row.at(0)] = row.at(1);
    const auto kind = unquote(call({"json", "voice", "type"}));
    voiceParameterNote_ = note;
    voiceDrag_ = {};
    if (kind != voiceKind_ || !voiceForm_) {
        voiceRows_.clear();
        characterRows_.clear();
        voiceKind_ = kind;
        voiceForm_ = new QWidget;
        voiceGrid_ = new QGridLayout(voiceForm_);
        voiceGrid_->setColumnStretch(0, 1);
        voiceGrid_->setVerticalSpacing(2);
        int row = 0;
        for (const auto& [heading, names] : voiceParameterGroups(kind)) {
            voiceGrid_->addWidget(sectionTitle(q(heading)), row, 0, 1, 3);
            for (const auto& name : names)
                addVoiceParameter(name, ++row);
            ++row;
        }
        addVoiceCharacterRows(row);
        voiceScroll_->setWidget(voiceForm_);
        voiceScroll_->verticalScrollBar()->setValue(0);
    }
    voiceValues_ = values;
    for (const auto& [name, value] : values)
        restoreVoiceParameter(name);
    refreshVoiceCharacter();
}

void StudioWindow::addVoiceParameter(const std::string& name, int row) {
    VoiceRow entry;
    auto* label = new QLabel(q(parameterLabel(name)));
    entry.entry = new Entry({}, 18);
    entry.entry->enter = [this, name] { guard([this, name] { commitVoiceParameter(name); }); };
    entry.entry->escape = [this, name] { guard([this, name] { restoreVoiceParameter(name); }); };
    voiceGrid_->addWidget(label, row, 0);
    voiceGrid_->addWidget(entry.entry, row, 2);
    voiceGrid_->setColumnMinimumWidth(2, entry.entry->width() + 12);
    try {
        const auto bounds = items(call({"voice_bounds", name}));
        entry.lo = toNumber(bounds.at(0));
        entry.hi = toNumber(bounds.at(1));
    } catch (const std::exception&) {
    }
    if (name == "closed") {
        entry.closed = new QCheckBox;
        connect(entry.closed, &QCheckBox::clicked, this,
                [this, name] { guard([this, name] { commitVoiceDial(name); }); });
        voiceGrid_->addWidget(entry.closed, row, 1, Qt::AlignCenter);
    } else {
        auto* knob = new Sketch;
        knob->background = QColor("#f3f3f3");
        knob->setFixedSize(36, 36);
        knob->setFocusPolicy(Qt::StrongFocus);
        knob->paint = [this, name, knob](QPainter& p) {
            const auto& r = voiceRows_[name];
            const double angle = ((r.dialValue - r.lo) / (r.hi - r.lo) - .5) * 1.5 * M_PI;
            if (knob->hasFocus()) {
                p.setPen(QColor("#262626"));
                p.drawRect(0, 0, 35, 35);
            }
            p.setPen(QColor("#737373"));
            p.setBrush(QColor("#e4e4e4"));
            p.drawEllipse(QRectF(5, 5, 26, 26));
            p.setPen(QPen(QColor("#1c1c1c"), 2));
            p.drawLine(QPointF(18, 18),
                       QPointF(18 + 10 * std::sin(angle), 18 - 10 * std::cos(angle)));
        };
        knob->press = [this, name, knob](QMouseEvent* event) {
            knob->setFocus();
            voiceDrag_ = {name, event->globalPosition().y(), voiceRows_[name].dialValue};
        };
        knob->move = [this, name](QMouseEvent* event) {
            if (voiceDrag_.name != name)
                return;
            const auto& r = voiceRows_[name];
            previewVoiceDial(name, voiceDrag_.value + (voiceDrag_.y - event->globalPosition().y()) *
                                                          (r.hi - r.lo) / 160.);
        };
        knob->release = [this, name](QMouseEvent*) {
            if (voiceDrag_.name != name)
                return;
            voiceDrag_ = {};
            guard([this, name] { commitVoiceDial(name); });
        };
        knob->key = [this, name](QKeyEvent* event, bool down) {
            int direction = 0;
            if (event->key() == Qt::Key_Left || event->key() == Qt::Key_Down)
                direction = -1;
            if (event->key() == Qt::Key_Right || event->key() == Qt::Key_Up)
                direction = 1;
            if (!down || !direction)
                return;
            const auto& r = voiceRows_[name];
            previewVoiceDial(name, r.dialValue + direction * (r.hi - r.lo) / 100.);
            guard([this, name] { commitVoiceDial(name); });
        };
        entry.dial = knob;
        voiceGrid_->addWidget(knob, row, 1);
    }
    voiceRows_[name] = entry;
}

void StudioWindow::addVoiceCharacterRows(int row) {
    // Fields that apply to this pipe type (reeds have no air jet), in schema order.
    std::map<std::string, std::pair<double, double>> fields;
    for (const auto& entry : rows(call({"voice_character"})))
        fields[entry.at(0)] = {toNumber(entry.at(2)), toNumber(entry.at(3))};
    for (const auto& [heading, names] : characterSections) {
        std::vector<std::string> shown;
        for (const auto& name : names)
            if (fields.count(name))
                shown.push_back(name);
        if (shown.empty())
            continue;
        voiceGrid_->addWidget(sectionTitle(q(heading)), row, 0, 1, 3);
        for (const auto& name : shown) {
            ++row;
            const auto [lo, hi] = fields[name];
            CharacterRow entry;
            entry.integer = characterInteger(name);
            auto* label = new QLabel(q(characterLabels.at(name)));
            label->setWordWrap(true);
            entry.slider = new ValueSlider;
            entry.slider->setBounds(lo, hi, entry.integer);
            entry.slider->setFixedWidth(110);
            entry.entry = new Entry({}, 18);
            auto* slider = entry.slider;
            auto* text = entry.entry;
            const bool integer = entry.integer;
            slider->moved = [this, name, slider, text, integer](double value) {
                if (integer)
                    value = std::round(value);
                text->setText(q(format("%.6g", value)));
                // A click or a key moves the slider in one step: keep it, as a release does.
                if (!slider->isSliderDown())
                    guard([this, name] { commitVoiceCharacter(name); });
            };
            slider->finished = [this, name, text, integer](double value) {
                if (integer)
                    value = std::round(value);
                text->setText(q(format("%.6g", value)));
                guard([this, name] { commitVoiceCharacter(name); });
            };
            text->enter = [this, name] { guard([this, name] { commitVoiceCharacter(name); }); };
            text->escape = [this] { guard([this] { refreshVoiceCharacter(); }); };
            const auto tip = characterTip(name);
            if (!tip.empty())
                for (QWidget* widget : {static_cast<QWidget*>(label),
                                        static_cast<QWidget*>(slider),
                                        static_cast<QWidget*>(text)})
                    widget->setToolTip(q(tip));
            voiceGrid_->addWidget(label, row, 0);
            voiceGrid_->addWidget(slider, row, 1);
            voiceGrid_->addWidget(text, row, 2);
            characterRows_[name] = entry;
        }
        ++row;
    }
    auto* buttons = new QHBoxLayout;
    characterFactory_ = button(buttons, "Loaded character", [this] {
        voiceCharacterReset("factory");
    });
    characterNone_ = button(buttons, "No character", [this] { voiceCharacterReset("none"); });
    buttons->addStretch(1);
    voiceGrid_->addLayout(buttons, row, 0, 1, 3);
    voiceGrid_->setRowStretch(row + 1, 1);
}

void StudioWindow::refreshVoiceCharacter() {
    for (const auto& entry : rows(call({"voice_character"}))) {
        const auto found = characterRows_.find(entry.at(0));
        if (found == characterRows_.end())
            continue;
        found->second.entry->setText(q(entry.at(1)));
        found->second.slider->setNumber(toNumber(entry.at(1)));
    }
}

void StudioWindow::commitVoiceCharacter(const std::string& name) {
    const auto text = s(characterRows_.at(name).entry->text().trimmed());
    try {
        safe({"voice_character_set", name, text});
    } catch (const Aborted&) {
        refreshVoiceCharacter();
        return;
    }
    invalidate();
    refreshVoiceCharacter();
}

void StudioWindow::voiceCharacterReset(const std::string& mode) {
    safe({"voice_character_reset", mode});
    invalidate();
    refreshVoiceCharacter();
}

void StudioWindow::restoreVoiceParameter(const std::string& name) {
    const auto value = voiceValues_[name];
    voiceRows_[name].entry->setText(q(value));
    setVoiceDial(name, toNumber(value));
}

void StudioWindow::setVoiceDial(const std::string& name, double value) {
    auto& row = voiceRows_[name];
    if (row.closed) {
        row.closed->setChecked(static_cast<int>(value) != 0);
        return;
    }
    row.dialValue = value;
    if (row.dial)
        row.dial->update();
}

void StudioWindow::previewVoiceDial(const std::string& name, double value) {
    const auto& row = voiceRows_[name];
    value = std::clamp(value, row.lo, row.hi);
    setVoiceDial(name, value);
    voiceRows_[name].entry->setText(q(shortest(value)));
}

void StudioWindow::commitVoiceDial(const std::string& name) {
    const auto& row = voiceRows_[name];
    row.entry->setText(row.closed ? (row.closed->isChecked() ? "1" : "0")
                                  : q(shortest(row.dialValue)));
    commitVoiceParameter(name);
}

void StudioWindow::commitVoiceParameter(const std::string& name) {
    if (s(voiceNote_->text()) != voiceParameterNote_) {
        restoreVoiceParameter(name);
        refreshVoice();
        return;
    }
    const auto text = s(voiceRows_[name].entry->text().trimmed());
    if (text == voiceValues_[name])
        return;
    try {
        safe({"voice_edit", voiceParameterNote_, name, text});
    } catch (const Aborted&) {
        restoreVoiceParameter(name);
        return;
    }
    invalidate();
    refreshVoice();
}

void StudioWindow::analyze() {
    const auto a = items(safe({"voice_analyze", s(voiceNote_->text())}));
    analysisWave_.clear();
    analysisHarmonics_.clear();
    for (const auto& x : items(a.at(3)))
        analysisWave_.push_back(toNumber(x));
    for (const auto& x : items(a.at(4)))
        analysisHarmonics_.push_back(toNumber(x));
    char text[160];
    std::snprintf(text, sizeof(text),
                  "Target %.4f Hz | measured %.4f Hz | %.3f cents (indicative) | %zu harmonics",
                  toNumber(a.at(0)), toNumber(a.at(1)), toNumber(a.at(2)),
                  analysisHarmonics_.size());
    setStatus(text);
    scopeView_ = ScopeView::Analysis;
    voiceScope_->update();
}

void StudioWindow::paintVoiceScope(QPainter& p) {
    const double w = voiceScope_->width(), h = voiceScope_->height();
    if (scopeView_ == ScopeView::Analysis) {
        const double aw = std::max(300., w), ah = std::max(80., h);
        p.setPen(QColor("#575757"));
        p.drawLine(QPointF(0, ah / 2), QPointF(aw, ah / 2));
        QPainterPath path;
        for (std::size_t i = 0; i < analysisWave_.size(); ++i) {
            const QPointF point(i * aw * .63 / 499., ah / 2 - analysisWave_[i] * ah * .42);
            if (i == 0)
                path.moveTo(point);
            else
                path.lineTo(point);
        }
        p.setPen(QPen(QColor("#ededed"), 1.5));
        p.drawPath(path);
        const double bw = aw * .34 / std::max<std::size_t>(1, analysisHarmonics_.size());
        for (std::size_t i = 0; i < analysisHarmonics_.size(); ++i) {
            const double x = aw * .65 + i * bw;
            const double y =
                ah - 5 - (ah - 13) * std::clamp((analysisHarmonics_[i] + 60) / 60., 0., 1.);
            p.fillRect(QRectF(x, y, bw * .8, ah - 5 - y), QColor("#a6a6a6"));
        }
    } else if (scopeView_ == ScopeView::Live && liveFrame_.size() >= 11) {
        const auto dry = items(liveFrame_[3]);
        const auto positions = items(liveFrame_[4]);
        const double span = toNumber(liveFrame_[5]);
        const bool locked = liveFrame_[6] == "1";
        const double measured = toNumber(liveFrame_[7]), target = toNumber(liveFrame_[8]);
        double peak = 0;
        for (const auto& y : dry)
            peak = std::max(peak, std::abs(toNumber(y)));
        const double scale = std::max(1e-12, peak);
        p.setPen(QColor("#575757"));
        p.drawLine(QPointF(0, h * .55), QPointF(w, h * .55));
        QPainterPath path;
        for (std::size_t i = 0; i < positions.size() && i < dry.size(); ++i) {
            const QPointF point(5 + toNumber(positions[i]) * (w - 10),
                                h * .55 - h * .36 * toNumber(dry[i]) / scale);
            if (i == 0)
                path.moveTo(point);
            else
                path.lineTo(point);
        }
        p.setPen(QColor("#ededed"));
        p.drawPath(path);
        std::string label = "Dry | " + format("%.2f", span) + " ms";
        if (locked && target > 0 && measured > 0)
            label += format(" | %.2f Hz", measured) +
                     format(" | %+.2f cents", 1200 * std::log2(measured / target));
        p.setPen(Qt::white);
        p.drawText(QRectF(5, 5, w - 10, 20), Qt::AlignLeft | Qt::AlignTop, q(label));
    }
}

void StudioWindow::propagate() {
    if (!confirm("Copy the selected note to all 128 notes? Individual tuning offsets will be "
                 "overwritten."))
        return;
    safe({"voice_propagate", s(voiceNote_->text()), s(decay_->text())});
    invalidate();
    refreshVoice();
}

void StudioWindow::loadTemplate() {
    const auto path = openFile("Voice bank", {"voices"}, "Voice bank (*.voice.organ)");
    if (!path.isEmpty() && confirmReplace("voice")) {
        safe({"new", "voice", s(path)});
        checkoutVoice_.clear();
        invalidate();
        refreshVoice();
    }
}

void StudioWindow::sendVoice() {
    safe({"send_voice"});
    invalidate();
    refreshStop();
    selectWorkspace("stop");
}

void StudioWindow::editLibraryVoice() {
    if (!confirmReplace("voice"))
        return;
    checkoutVoice_ = voiceId();
    safe({"edit_library_voice", checkoutVoice_});
    invalidate();
    refreshVoice();
    selectWorkspace("voice");
}

void StudioWindow::replaceVoice() {
    if (checkoutVoice_.empty())
        throw std::runtime_error("Open a library voice first");
    safe({"replace_library_voice", checkoutVoice_});
    invalidate();
    refreshStop();
    selectWorkspace("stop");
}

// --- Stops ----------------------------------------------------------------------------------

void StudioWindow::buildStop(QWidget* page) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* top = bar(layout);
    button(top, "New", [this] {
        if (confirmReplace("stop")) {
            safe({"new", "stop"});
            checkoutVoice_.clear();
            checkoutStop_.clear();
            invalidate();
            refreshStop();
        }
    });
    button(top, "Open", [this] { openDoc("stop", ".stop.json"); });
    button(top, "Save", [this] { saveDoc("stop", ".stop.json"); });
    button(top, "Add to organ", [this] { sendStop(); });
    button(top, "Update organ stop", [this] { replaceStop(); });
    top->addStretch(1);
    button(top, "Edit JSON", [this] { jsonEditor("stop", "all"); });

    auto* split = new QHBoxLayout;
    layout->addLayout(split, 1);
    auto* left = new QVBoxLayout;
    auto* right = new QVBoxLayout;
    split->addLayout(left, 1);
    split->addLayout(right, 1);

    left->addWidget(sectionTitle("Voice library"));
    voices_ = table({"ID", "Register", "Ratio"}, {40, 180, 65});
    left->addWidget(voices_, 3);
    auto* tools = bar(left);
    button(tools, "Import", [this] { importVoice(); });
    button(tools, "Edit voice", [this] { editLibraryVoice(); });
    tools->addStretch(1);
    left->addWidget(sectionTitle("Section breaks"));
    sections_ = table({"Start", "Gain", "Ranks"}, {70, 70, 70});
    left->addWidget(sections_, 2);
    auto* breaks = bar(left);
    breakNote_ = field(breaks, "Start MIDI", "72", 5);
    button(breaks, "Add empty break", [this] {
        stopOp({"empty_break", s(breakNote_->text())});
    });
    button(breaks, "Remove", [this] {
        safe({"remove_section", std::to_string(selectedSection())});
        invalidate();
        refreshStop();
    });
    breaks->addStretch(1);

    right->addWidget(sectionTitle("Ranks in selected section"));
    ranks_ = table({"Voice", "Gain", "Cents"}, {65, 100, 100});
    right->addWidget(ranks_, 1);
    auto* fields = bar(right);
    rankGain_ = field(fields, "Gain", "1", 7);
    rankDetune_ = field(fields, "Cents", "0", 7);
    fields->addStretch(1);
    auto* rankButtons = bar(right);
    primary(button(rankButtons, "Add rank", [this] {
        safe({"add_rank", std::to_string(selectedSection()), voiceId(), s(rankGain_->text()),
              s(rankDetune_->text())});
        invalidate();
        refreshStop();
    }));
    button(rankButtons, "Update", [this] {
        safe({"rank_edit", std::to_string(selectedSection()), std::to_string(selected(ranks_)),
              s(rankGain_->text()), s(rankDetune_->text())});
        invalidate();
        refreshStop();
    });
    button(rankButtons, "Remove", [this] {
        safe({"remove_rank", std::to_string(selectedSection()), std::to_string(selected(ranks_))});
        invalidate();
        refreshStop();
    });
    button(rankButtons, "Tools", [this] { rankTools(); });
    rankButtons->addStretch(1);
    auto* quick = bar(right);
    for (auto [label, action] : {std::pair{"-3 dB", "-3"}, {"+3 dB", "3"}, {"Mute", "mute"},
                                 {"Reset rank", "0"}}) {
        const std::string value = action;
        button(quick, label, [this, value] { quickRankGain(value); });
    }
    button(quick, "Reset key", [this] {
        stopOp({"key_gain", std::to_string(selectedSection()), std::to_string(selected(ranks_)),
                std::to_string(selectedNote_), "0"});
    });
    quick->addStretch(1);

    connect(ranks_, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (!hasSelection(ranks_))
            return;
        const auto row = values(ranks_, selected(ranks_));
        rankGain_->setText(q(row.at(1)));
        rankDetune_->setText(q(row.at(2)));
    });
    connect(sections_, &QTreeWidget::itemSelectionChanged, this,
            [this] { guard([this] { refreshRanks(); }); });
}

int StudioWindow::selectedSection() {
    return hasSelection(sections_) ? selected(sections_) : 0;
}

std::string StudioWindow::voiceId() {
    return values(voices_, selected(voices_)).at(0);
}

void StudioWindow::refreshRanks() {
    fill(ranks_, rows(call({"stop_ranks", std::to_string(selectedSection())})));
}

void StudioWindow::refreshStop() {
    fill(voices_, rows(call({"stop_voices"})));
    {
        const QSignalBlocker blocker(sections_);
        fill(sections_, rows(call({"stop_sections"})));
        if (!hasSelection(sections_))
            select(sections_, 0);
    }
    refreshRanks();
}

void StudioWindow::importVoice() {
    const auto paths = openFiles("Voice bank", {"voices"}, "Voice bank (*.voice.organ)");
    if (paths.isEmpty())
        return;
    std::vector<std::string> args = {"import_voices"};
    for (const auto& path : paths)
        args.push_back(s(path));
    safe(args);
    invalidate();
    refreshStop();
}

void StudioWindow::stopOp(const std::vector<std::string>& args) {
    std::vector<std::string> command = {"stop_operation"};
    command.insert(command.end(), args.begin(), args.end());
    safe(command);
    invalidate();
    refreshStop();
}

void StudioWindow::quickRankGain(const std::string& action) {
    stopOp({"quick_rank_gain", std::to_string(selectedSection()), std::to_string(selected(ranks_)),
            action});
}

void StudioWindow::stopKeySelected(int n) {
    selectedNote_ = n;
    const auto mapping = items(call({"stop_mapping", std::to_string(n)}));
    const int section = std::stoi(mapping.at(0));
    {
        const QSignalBlocker blocker(sections_);
        select(sections_, section);
    }
    refreshRanks();
    setStatus("MIDI " + std::to_string(n) + " | " + std::to_string(items(mapping.at(1)).size()) +
              " ranks | section " + std::to_string(section + 1));
}

void StudioWindow::sendStop() {
    safe({"send_stop", divisionValue()});
    invalidate();
    refreshOrgan();
    selectWorkspace("organ");
}

void StudioWindow::editStop() {
    if (!confirmReplace("stop"))
        return;
    checkoutStop_ = std::to_string(selected(registration_));
    safe({"edit_stop", checkoutStop_});
    invalidate();
    refreshStop();
    selectWorkspace("stop");
}

void StudioWindow::replaceStop() {
    if (checkoutStop_.empty())
        throw std::runtime_error("Open an organ stop first");
    safe({"replace_stop", checkoutStop_});
    invalidate();
    refreshOrgan();
    selectWorkspace("organ");
}

// --- Organ ----------------------------------------------------------------------------------

void StudioWindow::buildOrgan(QWidget* page) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* top = bar(layout);
    button(top, "New", [this] {
        if (confirmReplace("organ")) {
            safe({"new", "organ"});
            checkoutStop_.clear();
            invalidate();
            refreshOrgan();
        }
    });
    button(top, "Template", [this] { newOrganTemplate(); });
    button(top, "Open", [this] { openDoc("organ", ".organ.json"); });
    button(top, "Save", [this] { saveDoc("organ", ".organ.json"); });
    button(top, "Acoustics", [this] { organTools(); });
    button(top, "Couplers", [this] { couplerDialog("organ"); });
    button(top, "Compasses", [this] { fieldsDialog("organ", "/compasses", "Compasses"); });
    top->addStretch(1);
    button(top, "Edit JSON", [this] { jsonEditor("organ", "all"); });
    layout->addWidget(sectionTitle("Registration"));
    registration_ = table({"State", "Stop", "Division"}, {60, 330, 150});
    layout->addWidget(registration_, 1);
    connect(registration_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        guard([this, item] {
            select(registration_, registration_->indexOfTopLevelItem(item));
            toggleRegistration();
        });
    });
    auto* actions = bar(layout);
    actions->addWidget(new QLabel("Division"));
    division_ = new QComboBox;
    division_->setMinimumContentsLength(12);
    actions->addWidget(division_);
    connect(division_, qOverload<int>(&QComboBox::activated), this, [this] {
        guard([this] {
            releaseMidi();
            releaseKeys();
            if (audioReady_ &&
                std::find(audioDivisions_.begin(), audioDivisions_.end(), divisionValue()) !=
                    audioDivisions_.end())
                setAudioDivisions(audioDivisions_, divisionValue());
            keyboard_->update();
        });
    });
    button(actions, "Import stop", [this] { importStop(); });
    primary(button(actions, "Toggle stop", [this] { toggleRegistration(); }));
    button(actions, "Edit stop", [this] { editStop(); });
    button(actions, "Assign division", [this] {
        safe({"assign_stop", std::to_string(selected(registration_)), divisionValue()});
        invalidate();
        refreshOrgan();
    });
    button(actions, "Remove", [this] {
        safe({"remove_stop", std::to_string(selected(registration_))});
        checkoutStop_.clear();
        invalidate();
        refreshOrgan();
    });
    button(actions, "Wind", [this] { windDialog(); });
    actions->addStretch(1);
}

std::string StudioWindow::divisionValue() const {
    return s(division_->currentText());
}

void StudioWindow::refreshOrgan() {
    fill(registration_, rows(call({"organ_rows"})));
    const auto divisions = items(call({"organ_divisions"}));
    auto current = divisionValue();
    if (std::find(divisions.begin(), divisions.end(), current) == divisions.end())
        current = divisions.empty() ? std::string() : divisions[0];
    const QSignalBlocker blocker(division_);
    division_->clear();
    for (const auto& d : divisions)
        division_->addItem(q(d));
    division_->setCurrentIndex(division_->findText(q(current)));
}

void StudioWindow::newOrganTemplate() {
    const auto path = openFile("Organ template", {"organs", "compositions"},
                               "Organ template (*.organ.json)");
    if (!path.isEmpty() && confirmReplace("organ")) {
        safe({"organ_template", s(path)});
        checkoutStop_.clear();
        invalidate();
        refreshOrgan();
    }
}

void StudioWindow::importStop() {
    const auto paths = openFiles("Stop", {"stops"}, "Stop (*.stop.json)");
    if (paths.isEmpty())
        return;
    std::vector<std::string> args = {"import_stops", divisionValue()};
    for (const auto& path : paths)
        args.push_back(s(path));
    safe(args);
    invalidate();
    refreshOrgan();
}

void StudioWindow::toggleRegistration() {
    safe({"toggle_stop", std::to_string(selected(registration_))});
    refreshOrgan();
}

void StudioWindow::organOp(const std::vector<std::string>& args) {
    std::vector<std::string> command = {"organ_operation"};
    command.insert(command.end(), args.begin(), args.end());
    safe(command);
    invalidate();
    refreshOrgan();
}

// --- MIDI Offline ---------------------------------------------------------------------------

void StudioWindow::buildMidi(QWidget* page) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* top = bar(layout);
    button(top, "Load MIDI", [this] { midiLoad(); });
    button(top, "Open project", [this] { openDoc("midi", ".midi.json"); });
    button(top, "Save project", [this] { saveDoc("midi", ".midi.json"); });
    button(top, "Use current organ", [this] {
        if (!confirm("Replace MIDI instrument and clear automation and routes?"))
            return;
        safe({"midi_organ"});
        resetMidiKeyboardAudio();
        refreshMidi();
        refreshMidiRegistration();
    });
    button(top, "Routes", [this] { routeDialog(); });
    button(top, "Piano roll", [this] { pianoEditor(); });
    top->addStretch(1);
    midiInfo_ = sectionTitle("No MIDI loaded");
    layout->addWidget(midiInfo_);
    midiRoll_ = new Sketch;
    midiRoll_->setMinimumHeight(120);
    midiRoll_->paint = [this](QPainter& p) {
        const double w = midiRoll_->width(), h = midiRoll_->height();
        if (midiNotes_.empty()) {
            p.setPen(QColor("#cccccc"));
            p.drawText(QRectF(0, 0, w, h), Qt::AlignCenter, "Load a MIDI file or open a project");
            return;
        }
        double last = 1;
        for (const auto& n : midiNotes_)
            last = std::max(last, toNumber(n.at(2)));
        p.setRenderHint(QPainter::Antialiasing, false);
        p.setPen(QColor("#484848"));
        for (int pitch = 0; pitch < 128; pitch += 12) {
            const double y = h - (pitch + 1) * h / 128.;
            p.drawLine(QPointF(0, y), QPointF(w, y));
        }
        static const QColor colors[] = {QColor("#f0f0f0"), QColor("#a9a9a9"), QColor("#d0d0d0"),
                                        QColor("#909090"), QColor("#bdbdbd")};
        for (const auto& n : midiNotes_) {
            const double pitch = toNumber(n.at(0)), a = toNumber(n.at(1)), b = toNumber(n.at(2));
            const int track = static_cast<int>(toNumber(n.at(3)));
            const double y = h - (pitch + 1) * h / 128.;
            const double x = a * (w - 8) / last + 4;
            const double end = std::max(x + 1, b * (w - 8) / last + 4);
            p.fillRect(QRectF(x, y, end - x, std::max(2., h / 128.)), colors[((track % 5) + 5) % 5]);
        }
    };
    layout->addWidget(midiRoll_, 1);
    auto* actions = bar(layout);
    button(actions, "Render settings", [this] { settingsDialog(); });
    midiPlay_ = button(actions, "Play", [this] { toggleMidiPlayback(); });
    midiPause_ = button(actions, "Pause", [this] { toggleMidiPause(); });
    midiPause_->setMinimumWidth(80);
    midiPause_->setEnabled(false);
    primary(button(actions, "Export WAV", [this] { exportMidi(); }));
    button(actions, "Cancel", [this] {
        safe({"cancel"});
        halt();
    });
    button(actions, "Registration...", [this] { midiRegistration(); });
    button(actions, "Events", [this] { midiEvents(); });
    actions->addStretch(1);
    midiProgress_ = new QProgressBar;
    midiProgress_->setRange(0, 100);
    midiProgress_->setTextVisible(false);
    midiProgress_->setMaximumHeight(12);
    layout->addWidget(midiProgress_);
}

void StudioWindow::refreshMidi() {
    midiInfo_->setText(q(call({"midi_info"})));
    if (currentWorkspace() == "midi") {
        refreshMidiKeyboard();
        syncMidiWet();
    }
    drawMidiPreview();
}

void StudioWindow::drawMidiPreview() {
    midiNotes_ = rows(call({"midi_notes"}));
    midiRoll_->update();
}

void StudioWindow::midiLoad() {
    const auto path = QFileDialog::getOpenFileName(this, "MIDI file", QString(),
                                                   "MIDI files (*.mid *.midi)");
    if (path.isEmpty() || !confirmReplace("midi"))
        return;
    safe({"midi_load", s(path)});
    resetMidiKeyboardAudio();
    refreshMidi();
    refreshMidiRegistration();
}

void StudioWindow::exportMidi() {
    const auto path = saveFile("Export WAV", ".wav", "WAV audio (*.wav)");
    if (path.isEmpty())
        return;
    resetMidiKeyboardAudio();
    safe({"export", s(path)});
}

void StudioWindow::syncMidiTransport() {
    if (!midiPlay_)
        return;
    std::string playing = "0", paused = "0";
    try {
        playing = call({"midi_playing"});
        paused = call({"midi_paused"});
    } catch (const std::exception&) {
    }
    midiPlay_->setText(playing == "1" ? "Stop" : "Play");
    midiPause_->setText(paused == "1" ? "Resume" : "Pause");
    midiPause_->setEnabled(playing == "1");
}

// Manual keys and the sequencer share one audio stream.
void StudioWindow::resetMidiKeyboardAudio() {
    if (audioReady_ && preparedWorkspace_ == "midi")
        halt();
}

void StudioWindow::toggleMidiPlayback() {
    resetMidiKeyboardAudio();
    try {
        safe({"midi_play_stop", shortest(volumeDb_["midi"])});
    } catch (...) {
        syncMidiTransport();
        throw;
    }
    syncMidiTransport();
}

void StudioWindow::toggleMidiPause() {
    try {
        safe({"midi_pause_resume"});
    } catch (...) {
        syncMidiTransport();
        throw;
    }
    syncMidiTransport();
}

// --- Documents ------------------------------------------------------------------------------

void StudioWindow::openDoc(const std::string& kind, const std::string& extension) {
    const auto path = openFile("Open", {},
                               q("VibeOrgan document (*" + extension + ");;All files (*)"));
    if (path.isEmpty() || !confirmReplace(kind))
        return;
    safe({"open", kind, s(path)});
    checkoutVoice_.clear();
    checkoutStop_.clear();
    invalidate();
    refreshAll();
}

void StudioWindow::saveDoc(const std::string& kind, const std::string& extension) {
    const auto path = saveFile("Save", q(extension), q("VibeOrgan document (*" + extension + ")"));
    if (!path.isEmpty())
        safe({"save", kind, s(path)});
}
}
