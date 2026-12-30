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
#include <QGroupBox>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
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
    {"jet_growth_slope", "Jet growth rise in the bass (per octave)"},
    {"foot_pressure_rise", "Foot pressure rise (ms)"},
    {"mouth_loss", "Mouth loss (1 / alpha_vc^2)"},
    {"turbulence", "Jet turbulence (0 to 1)"},
    {"mouth_tone_periods", "Mouth tone length (periods, 0 = off)"},
    {"mouth_tone_db", "Mouth tone strength at C4 (dB)"},
    {"mouth_tone_slope", "Mouth tone slope (dB per octave)"},
    {"mouth_tone_bass", "Mouth tone rise in the bass (dB)"},
    {"chiff_bass", "Chiff rise in the bass (dB per octave)"}};

const std::vector<std::pair<std::string, std::vector<std::string>>> characterSections = {
    {"Pipe character (whole voice)",
     {"formant_hz", "formant_slope", "formant_gain_db", "formant_q", "wander_depth",
      "wander_rate_hz", "wind_sensitivity", "wind_pitch_cents", "chiff_db", "chiff_periods",
      "chiff_spread_db", "chiff_bass", "fundamental_lock"}},
    {"Air jet (jet drive, whole voice)",
     {"jet_drive", "mouth_width", "cut_up", "cut_up_slope", "jet_height", "speaking_mode",
      "node_hole", "mouth_tone_periods", "mouth_tone_db", "mouth_tone_slope",
      "mouth_tone_bass"}},
    {"Air jet, advanced",
     {"labium_offset", "jet_convection", "jet_growth", "jet_growth_slope",
      "foot_pressure_rise", "mouth_loss", "turbulence"}}};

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
        {"mouth_tone_periods",
         "Chiff made by the jet itself: at the start of the note the flow at the upper lip "
         "pushes the jet back at the flue, and the jet whistles near the fifth partial until the "
         "pipe takes over. The length is in periods of the note, so a low pipe whistles longer "
         "than a high one: 20 periods sound for about 107 ms at C4, 27 ms at C6. 0 turns it "
         "off. The held note does not change." + jetOnly},
        {"mouth_tone_db",
         "Drive of the mouth tone, at C4. How loud the whistle comes out depends on the pipe; "
         "too strong a drive can delay the speech or throw the pipe into another regime. The "
         "examples aim at 20 dB below the held fundamental for Classical voices and 34 dB for "
         "Romantic ones." + jetOnly},
        {"mouth_tone_slope",
         "Change of the mouth tone strength per octave above C4. Bass pipes whistle more easily, "
         "so the examples use positive slopes (weaker in the bass)." + jetOnly},
        {"mouth_tone_bass",
         "Extra strength of the mouth tone in the bass: full from C3 down, a third of "
         "it at C4, none from C5 up. Low pipes of real organs whistle and hiss "
         "clearly, about 20 dB below the held note. Raise it until the chiff is "
         "heard, then try the note at a lower wind: too much delays the speech of "
         "narrow pipes." + jetOnly},
        {"chiff_bass",
         "Rise of the attack noise below C4, in dB per octave. The breath of the "
         "attack is broader than the whistle of the mouth tone and blends with it. "
         "The steady breath noise does not change."},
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
        {"jet_growth_slope",
         "Growth of the jet along the compass: below C4 it is multiplied by (261.6 Hz / f) to "
         "the power slope, up to a growth of 1. 0 keeps the same growth, and the bass then "
         "takes as many periods as the treble, so it is slow. 0.2 to 0.5 gives low pipes the "
         "speed of recorded ones; low principals need the least: above a growth of about 0.5 "
         "some leave their fundamental when the wind falls." + jetOnly},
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
// As in the Python Studio (voice_editor.py): the pipe preset, footage and playable range;
// the labelled parameters with sliders beside the tuner, waveform, VibeVerb and pipe details;
// the audition and tuning controls; the target of the displayed note.

namespace {
constexpr double voiceGainFloor = -160;
}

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
    preset->addWidget(new QLabel("Model"));
    voiceModel_ = new QComboBox;
    voiceModel_->addItems({"Flue", "Reed"});
    preset->addWidget(voiceModel_);
    connect(voiceModel_, qOverload<int>(&QComboBox::activated), this,
            [this] { guard([this] { chooseVoiceModel(); }); });
    preset->addWidget(new QLabel("Register"));
    voicePreset_ = new QComboBox;
    voicePreset_->setMinimumContentsLength(22);
    preset->addWidget(voicePreset_);
    preset->addSpacing(12);
    preset->addWidget(new QLabel("Footage / multiplier"));
    voiceFootage_ = new QComboBox;
    voiceFootage_->setEditable(true);
    voiceFootage_->setInsertPolicy(QComboBox::NoInsert);
    voiceFootage_->setMinimumContentsLength(7);
    for (const auto& row : rows(call({"voice_footages"})))
        voiceFootage_->addItem(q(row.at(0)));
    preset->addWidget(voiceFootage_);
    connect(voiceFootage_, qOverload<int>(&QComboBox::activated), this,
            [this] { guard([this] { applyVoiceFootage(); }); });
    connect(voiceFootage_->lineEdit(), &QLineEdit::returnPressed, this,
            [this] { guard([this] { applyVoiceFootage(); }); });
    button(preset, "Apply", [this] { applyVoiceFootage(); });
    voiceRange_ = new QLabel;
    preset->addWidget(voiceRange_);
    preset->addStretch(1);
    initializeVoicePresets();

    auto* body = new QSplitter(Qt::Horizontal);
    layout->addWidget(body, 1);
    voiceBox_ = new QGroupBox("Flue pipe parameters");
    auto* box = new QVBoxLayout(voiceBox_);
    voiceTermination_ = new QWidget;
    auto* termination = new QHBoxLayout(voiceTermination_);
    termination->setContentsMargins(0, 0, 0, 0);
    termination->addWidget(new QLabel("Pipe termination"));
    voiceTerminationChoice_ = new QComboBox;
    voiceTerminationChoice_->addItems({"Open", "Stopped"});
    termination->addWidget(voiceTerminationChoice_);
    connect(voiceTerminationChoice_, qOverload<int>(&QComboBox::activated), this,
            [this] { guard([this] { selectVoiceTermination(); }); });
    button(termination, "Apply to all", [this] { applyVoiceTerminationToAll(); });
    termination->addStretch(1);
    box->addWidget(voiceTermination_);
    voiceDelay_ = new QLabel;
    box->addWidget(voiceDelay_);
    voiceScroll_ = new QScrollArea;
    voiceScroll_->setWidgetResizable(true);
    voiceScroll_->setFrameShape(QFrame::NoFrame);
    voiceScroll_->setMinimumHeight(120);
    box->addWidget(voiceScroll_, 1);
    body->addWidget(voiceBox_);

    auto* monitor = new QWidget;
    auto* side = new QVBoxLayout(monitor);
    side->setContentsMargins(8, 0, 0, 0);
    voiceTuner_ = sectionTitle(q(scopeTuner_));
    voiceTuner_->setWordWrap(true);
    side->addWidget(voiceTuner_);
    voiceMonitor_ = new QTabWidget;
    side->addWidget(voiceMonitor_, 1);
    auto* wave = new QWidget;
    auto* waveLayout = new QVBoxLayout(wave);
    voiceDiagnostics_ = new QLabel;
    waveLayout->addWidget(voiceDiagnostics_);
    auto* source = new QHBoxLayout;
    waveLayout->addLayout(source);
    source->addWidget(new QLabel("Waveform source"));
    voiceScopeMode_ = new QComboBox;
    voiceScopeMode_->addItems({"Dry", "Wet / Left", "Wet / Right", "Wet / Stereo"});
    voiceScopeMode_->setCurrentText(q(scopeMode_));
    source->addWidget(voiceScopeMode_);
    voiceScopeNormalize_ = new QCheckBox("Normalize amplitude");
    voiceScopeNormalize_->setChecked(scopeNormalize_);
    source->addWidget(voiceScopeNormalize_);
    source->addStretch(1);
    voiceScope_ = new Sketch;
    voiceScope_->background = QColor("#181818");
    voiceScope_->setMinimumHeight(60);
    voiceScope_->paint = [this](QPainter& p) { paintVoiceScope(p); };
    waveLayout->addWidget(voiceScope_, 1);
    voiceScopeInfo_ = new QLabel(q(scopeInfo_));
    voiceScopeInfo_->setWordWrap(true);
    waveLayout->addWidget(voiceScopeInfo_);
    connect(voiceScopeMode_, &QComboBox::currentTextChanged, this, [this](const QString& text) {
        scopeMode_ = s(text);
        if (scopeView_ == ScopeView::Analysis)
            scopeView_ = ScopeView::None;
        updateScopeText();
        voiceScope_->update();
    });
    connect(voiceScopeNormalize_, &QCheckBox::toggled, this, [this](bool on) {
        scopeNormalize_ = on;
        updateScopeText();
        voiceScope_->update();
    });
    voiceMonitor_->addTab(wave, "Waveform");
    auto* reverb = new QWidget;
    auto* reverbLayout = new QVBoxLayout(reverb);
    auto* dry = new QCheckBox("Dry diagnostic");
    dry->setObjectName("voiceDry");
    reverbLayout->addWidget(dry);
    // Kept in step with the transport's Dry box, which is built after the workspaces.
    connect(dry, &QCheckBox::toggled, this, [this](bool on) {
        if (!dry_ || dry_->isChecked() == on)
            return;
        dry_->setChecked(on);
        guard([this] { wetChanged(); });
    });
    voiceRoom_ = new QLabel;
    voiceRoom_->setWordWrap(true);
    reverbLayout->addWidget(voiceRoom_);
    auto* note = new QLabel("Preview wet is local. Save room settings in Organ (.organ.json).");
    note->setWordWrap(true);
    reverbLayout->addWidget(note);
    reverbLayout->addStretch(1);
    voiceMonitor_->addTab(reverb, "VibeVerb");
    auto* details = new QWidget;
    auto* detailsLayout = new QVBoxLayout(details);
    voicePipeDetails_ = new QLabel;
    voicePipeDetails_->setWordWrap(true);
    voicePipeDetails_->setAlignment(Qt::AlignLeft | Qt::AlignTop);
    detailsLayout->addWidget(voicePipeDetails_);
    detailsLayout->addStretch(1);
    voiceMonitor_->addTab(details, "Pipe details");
    body->addWidget(monitor);
    body->setStretchFactor(0, 3);
    body->setStretchFactor(1, 2);

    auto* controls = bar(layout);
    voicePlay_ = button(controls, QString::fromUtf8("▶ Play"), [this] { toggleVoicePlay(); });
    primary(voicePlay_);
    controls->addSpacing(8);
    button(controls, "Reset note", [this] {
        safe({"voice_reset", s(voiceNote_->text())});
        voiceEdited();
    });
    button(controls, "Tune bank",
           [this] { tuneBank(voiceFullTune_->isChecked() ? "full" : "fast"); });
    button(controls, "Tune note", [this] { voiceTuneNote(); });
    voiceFullTune_ = new QCheckBox("All playable notes (full tuning)");
    voiceFullTune_->setChecked(true);
    controls->addWidget(voiceFullTune_);
    controls->addStretch(1);
    auto* more = bar(layout);
    button(more, QString::fromUtf8("Propagate to all notes…"), [this] { propagate(); });
    button(more, "Tune extremes", [this] { tuneBank("extremes"); });
    button(more, QString::fromUtf8("Reference notes…"), [this] { voiceReferences(); });
    button(more, "Measure / scope", [this] { analyze(); });
    button(more, QString::fromUtf8("More tools…"), [this] { voiceMore(); });
    more->addStretch(1);
    auto* target = bar(layout);
    voiceTarget_ = sectionTitle("");
    target->addWidget(voiceTarget_);
    target->addStretch(1);
    voiceNote_ = field(target, "MIDI note", "69", 5);
    voiceNote_->enter = [this] { guard([this] { refreshVoice(); }); };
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
    voicePreset_->setEnabled(!voicePresets_.empty());
    voiceModel_->setEnabled(!voicePresets_.empty());
    connect(voicePreset_, qOverload<int>(&QComboBox::activated), this,
            [this](int index) { guard([this, index] { chooseVoicePreset(index); }); });
}

// Model and Register, as in the Python Studio: the register list shows the factory voices of
// the selected model, and a change of model loads the last register used with it.
void StudioWindow::showVoiceRegisters(const std::string& kind) {
    voiceRegisters_.clear();
    for (const auto& row : voicePresets_)
        if (row.at(0) == kind)
            voiceRegisters_.push_back(row);
    const QSignalBlocker blocker(voicePreset_);
    voicePreset_->clear();
    for (const auto& row : voiceRegisters_)
        voicePreset_->addItem(q(row.at(1)));
}

void StudioWindow::refreshVoicePreset() {
    const auto kind = fieldLookup("voice", "/type");
    const auto registerName = fieldLookup("voice", "/register");
    const double ratio = toNumber(fieldLookup("voice", "/frequency_multiplier"), -1);
    {
        const QSignalBlocker blocker(voiceModel_);
        voiceModel_->setCurrentIndex(kind == "reed" ? 1 : 0);
    }
    showVoiceRegisters(kind);
    const QSignalBlocker blocker(voicePreset_);
    for (std::size_t i = 0; i < voiceRegisters_.size(); ++i) {
        const auto& row = voiceRegisters_[i];
        if (registerName == row.at(1) && ratio == toNumber(row.at(2), -2)) {
            voicePreset_->setCurrentIndex(static_cast<int>(i));
            voiceLastRegister_[kind] = row.at(3);
            return;
        }
    }
    voicePreset_->setCurrentIndex(-1);
}

void StudioWindow::chooseVoiceModel() {
    const std::string kind = voiceModel_->currentIndex() == 1 ? "reed" : "flue";
    if (kind == fieldLookup("voice", "/type"))
        return;
    std::string path;
    if (voiceLastRegister_.count(kind)) {
        path = voiceLastRegister_[kind];
    } else {
        for (const auto& row : voicePresets_)
            if (row.at(0) == kind) {
                path = row.at(3);
                break;
            }
    }
    if (path.empty() || !confirmReplace("voice")) {
        refreshVoicePreset();
        return;
    }
    safe({"new", "voice", path});
    checkoutVoice_.clear();
    invalidate();
    refreshVoice();
}

void StudioWindow::chooseVoicePreset(int index) {
    if (index < 0 || index >= static_cast<int>(voiceRegisters_.size()))
        return;
    const auto path = voiceRegisters_[index].at(3);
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
    refreshVoiceParameters(std::to_string(n));
    refreshVoiceHeader();
    syncVoicePlayButton();
    refreshVoicePreset();
    refreshScopeDiagnostics();
}

void StudioWindow::refreshVoiceHeader() {
    const double ratio = toNumber(fieldLookup("voice", "/frequency_multiplier"), 1);
    QString footage = q(format("%g", ratio));
    for (const auto& row : rows(call({"voice_footages"})))
        if (toNumber(row.at(1)) == ratio)
            footage = q(row.at(0));
    voiceFootage_->setCurrentText(footage);
    voiceRange_->setText(q(call({"voice_range"})));
    voiceTarget_->setText(q(call({"voice_target_text", s(voiceNote_->text())})));
    std::string details = call({"voice_name"});
    try {
        details += "\n\n" + call({"voice_diagnostics", s(voiceNote_->text())});
    } catch (const std::exception&) {
    }
    voicePipeDetails_->setText(q(details));
    std::string room = fieldLookup("organ", "/name"), preset;
    try {
        preset = fieldLookup("organ", "/acoustics/preset");
    } catch (const std::exception&) {
    }
    if (!preset.empty())
        room += " \xE2\x80\x94 " + preset;
    voiceRoom_->setText(q(room));
}

std::string StudioWindow::voiceValueText(const std::string& name, const std::string& value) const {
    const double v = toNumber(value);
    if (name == "outputLevel")
        return v > 0 ? format("%.12g", 20 * std::log10(v)) : "-inf";
    return format("%.12g", v);
}

std::string StudioWindow::voiceTextValue(const std::string& name, const std::string& entered) const {
    auto text = s(q(entered).trimmed().replace(',', '.'));
    if (name == "outputLevel") {
        if (text == "-inf")
            return "0";
        if (!isNumber(text))
            throw std::runtime_error("Enter the output level in dB");
        const double db = toNumber(text);
        return db <= voiceGainFloor ? "0" : shortest(std::pow(10., db / 20.));
    }
    if (!isNumber(text))
        throw std::runtime_error("Enter a number");
    return text;
}

double StudioWindow::voiceSliderValue(const std::string& name, const std::string& value) const {
    const double v = toNumber(value);
    if (name == "outputLevel")
        return v > 0 ? std::max(voiceGainFloor, 20 * std::log10(v)) : voiceGainFloor;
    return v;
}

void StudioWindow::refreshVoiceParameters(const std::string& note) {
    std::map<std::string, std::string> values;
    for (const auto& row : rows(call({"voice_rows", note})))
        values[row.at(0)] = row.at(1);
    const auto kind = unquote(call({"json", "voice", "type"}));
    voiceParameterNote_ = note;
    if (kind != voiceKind_ || !voiceForm_) {
        voiceRows_.clear();
        characterRows_.clear();
        voiceKind_ = kind;
        voiceForm_ = new QWidget;
        voiceGrid_ = new QGridLayout(voiceForm_);
        voiceGrid_->setColumnStretch(1, 1);
        voiceGrid_->setVerticalSpacing(2);
        int row = 0;
        for (const auto& group : rows(call({"voice_layout"}))) {
            voiceGrid_->addWidget(sectionTitle(q(group.at(0))), row, 0, 1, 3);
            for (const auto& entry : rows(group.at(1)))
                addVoiceParameter(entry, ++row);
            ++row;
        }
        addVoiceCharacterRows(row);
        voiceScroll_->setWidget(voiceForm_);
        voiceScroll_->verticalScrollBar()->setValue(0);
        voiceBox_->setTitle(kind == "flue" ? "Flue pipe parameters" : "Reed pipe parameters");
        voiceTermination_->setVisible(kind == "flue");
    }
    voiceValues_ = values;
    for (const auto& [name, value] : values)
        if (voiceRows_.count(name))
            restoreVoiceParameter(name);
    const double target = toNumber(call({"voice_target", note}));
    if (kind == "flue") {
        const bool closed = toNumber(values["closed"]) != 0;
        voiceTerminationChoice_->setCurrentIndex(closed ? 1 : 0);
        voiceDelay_->setText(
            q(format("Internal delay frequency: %.2f Hz", target * (closed ? 2 : 1))));
    } else {
        voiceDelay_->setText(q(format("Target frequency: %.2f Hz", target)));
    }
    refreshVoiceCharacter();
}

void StudioWindow::addVoiceParameter(const Row& layout, int row) {
    // layout: name, label, lower and upper bound, step (voice_layout).
    const auto& name = layout.at(0);
    VoiceRow entry;
    entry.lo = toNumber(layout.at(2));
    entry.hi = toNumber(layout.at(3));
    entry.step = std::max(1e-9, toNumber(layout.at(4), .01));
    if (name == "outputLevel") {
        entry.lo = voiceGainFloor;
        entry.hi = 20 * std::log10(std::max(1e-9, entry.hi));
    }
    auto* label = new QLabel(q(layout.at(1)));
    label->setWordWrap(true);
    label->setMinimumWidth(150);
    entry.slider = new ValueSlider;
    entry.slider->setBounds(entry.lo, entry.hi);
    entry.slider->setMinimumWidth(120);
    entry.entry = new Entry({}, 16);
    auto* slider = entry.slider;
    slider->moved = [this, name, slider](double value) {
        previewVoiceSlider(name, value);
        // A click or a key moves the slider in one step: keep it, as a release does.
        if (!slider->isSliderDown())
            guard([this, name] { commitVoiceParameter(name); });
    };
    slider->finished = [this, name](double value) {
        previewVoiceSlider(name, value);
        guard([this, name] { commitVoiceParameter(name); });
    };
    entry.entry->enter = [this, name] { guard([this, name] { commitVoiceParameter(name); }); };
    entry.entry->escape = [this, name] { guard([this, name] { restoreVoiceParameter(name); }); };
    connect(entry.entry, &QLineEdit::editingFinished, this,
            [this, name] { guard([this, name] { commitVoiceParameter(name); }); });
    voiceGrid_->addWidget(label, row, 0);
    voiceGrid_->addWidget(slider, row, 1);
    voiceGrid_->addWidget(entry.entry, row, 2);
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
    auto& row = voiceRows_[name];
    const auto value = voiceValues_[name];
    row.entry->setText(q(voiceValueText(name, value)));
    row.slider->setNumber(std::clamp(voiceSliderValue(name, value), row.lo, row.hi));
}

void StudioWindow::previewVoiceSlider(const std::string& name, double value) {
    const auto& row = voiceRows_[name];
    value = std::clamp(row.lo + std::round((value - row.lo) / row.step) * row.step, row.lo, row.hi);
    row.entry->setText(name == "outputLevel" && value <= voiceGainFloor ? QString("-inf")
                                                                         : q(format("%.12g", value)));
}

// Apply one edit to the displayed note. A sounding note is restarted with the new values, so
// the change is heard as in the Python Studio.
void StudioWindow::commitVoiceParameter(const std::string& name) {
    if (!voiceValues_.count(name) || !voiceRows_.count(name))
        return;
    if (s(voiceNote_->text().trimmed()) != voiceParameterNote_) {
        restoreVoiceParameter(name);
        return;
    }
    const auto text = s(voiceRows_[name].entry->text().trimmed());
    if (text == voiceValueText(name, voiceValues_[name])) {
        restoreVoiceParameter(name);
        return;
    }
    std::string value;
    try {
        value = voiceTextValue(name, text);
    } catch (const std::exception& error) {
        setStatus(error.what());
        restoreVoiceParameter(name);
        return;
    }
    try {
        safe({"voice_edit", voiceParameterNote_, name, value});
    } catch (const Aborted&) {
        restoreVoiceParameter(name);
        return;
    }
    voiceEdited();
}

void StudioWindow::voiceEdited() {
    const int n = voiceNote_->text().toInt();
    const bool sounding = currentWorkspace() == "voice" &&
                          std::find(pressed_.begin(), pressed_.end(), n) != pressed_.end();
    invalidate();
    refreshVoice();
    if (sounding)
        note(n, true);
}

void StudioWindow::selectVoiceTermination() {
    const auto closed = voiceTerminationChoice_->currentIndex() == 1 ? "1" : "0";
    try {
        safe({"voice_edit", s(voiceNote_->text()), "closed", closed});
    } catch (const Aborted&) {
        refreshVoice();
        return;
    }
    voiceEdited();
}

void StudioWindow::applyVoiceTerminationToAll() {
    if (!confirm("Apply this termination to all 128 notes? Retuning is recommended."))
        return;
    safe({"voice_termination", s(voiceNote_->text())});
    voiceEdited();
}

void StudioWindow::applyVoiceFootage() {
    const auto text = s(voiceFootage_->currentText().trimmed());
    std::string value;
    for (const auto& row : rows(call({"voice_footages"})))
        if (row.at(0) == text)
            value = row.at(1);
    if (value.empty()) {
        const auto number = s(q(text).replace(',', '.'));
        static const std::regex fraction("^([0-9]+)/([0-9]+)$");
        std::smatch match;
        if (std::regex_match(number, match, fraction) && std::stod(match[2]) != 0) {
            value = shortest(std::stod(match[1]) / std::stod(match[2]));
        } else if (isNumber(number)) {
            value = number;
        } else {
            refreshVoice();
            throw std::runtime_error("Enter a footage, fraction or number between 1/4 and 64.");
        }
    }
    if (toNumber(value) == toNumber(fieldLookup("voice", "/frequency_multiplier")))
        return;
    try {
        safe({"fields_apply", "voice", "/frequency_multiplier", value});
    } catch (const Aborted&) {
        refreshVoice();
        return;
    }
    voiceEdited();
    setStatus("Multiplier changed \xE2\x80\x94 retuning recommended");
}

void StudioWindow::toggleVoicePlay() {
    const int n = voiceNote_->text().toInt();
    if (std::find(pressed_.begin(), pressed_.end(), n) != pressed_.end()) {
        note(n, false);
    } else {
        audition_->setChecked(true);
        note(n, true);
    }
    syncVoicePlayButton();
}

void StudioWindow::syncVoicePlayButton() {
    if (!voicePlay_ || !voiceNote_)
        return;
    const int n = voiceNote_->text().toInt();
    const bool sounding = std::find(pressed_.begin(), pressed_.end(), n) != pressed_.end();
    voicePlay_->setText(QString::fromUtf8(sounding ? "■ Stop" : "▶ Play"));
}

void StudioWindow::voiceTuneNote() {
    halt();
    safe({"voice_tune", s(voiceNote_->text())});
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
    voiceMonitor_->setCurrentIndex(0);
    scopeView_ = ScopeView::Analysis;
    voiceScope_->update();
}

void StudioWindow::paintVoiceScope(QPainter& p) {
    if (scopeView_ != ScopeView::Analysis) {
        drawScope(p, voiceScope_->size());
        return;
    }
    const double aw = std::max(300., double(voiceScope_->width()));
    const double ah = std::max(80., double(voiceScope_->height()));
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
        const double y = ah - 5 - (ah - 13) * std::clamp((analysisHarmonics_[i] + 60) / 60., 0., 1.);
        p.fillRect(QRectF(x, y, bw * .8, ah - 5 - y), QColor("#a6a6a6"));
    }
}

void StudioWindow::propagate() {
    const auto n = s(voiceNote_->text().trimmed());
    const auto level = voiceValueText("outputLevel", voiceValues_["outputLevel"]);
    askValue("Propagate to all notes",
             q("Copy MIDI " + n + " to all 128 notes (bore scaling follows the pitch). Reference "
               "output level: " + level + " dB.\nVolume decay in dB/octave, positive toward "
               "higher notes:"),
             "0", [this, n](const std::string& decay) {
                 if (!confirm("Overwrite all 128 notes? Individual tuning offsets will be lost; "
                              "retune afterwards."))
                     return;
                 safe({"voice_propagate", n, decay});
                 voiceEdited();
             });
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
// As in the Python Stop Builder (stop_editor.py): the current keyboard section with its
// navigation and break tools, the voice library, the pipes of the section with their
// volumes in dB, and the stop master, division and decay.

namespace {
std::string midiNoteName(int n) {
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return std::string(names[n % 12]) + std::to_string(n / 12 - 1);
}
}

void StudioWindow::buildStop(QWidget* page) {
    auto* layout = new QVBoxLayout(page);
    layout->setContentsMargins(4, 4, 4, 4);
    auto* top = bar(layout);
    button(top, "New", [this] {
        if (confirmReplace("stop")) {
            safe({"new", "stop"});
            checkoutVoice_.clear();
            checkoutStop_.clear();
            stopSection_ = 0;
            invalidate();
            refreshStop();
        }
    });
    button(top, "Open", [this] { openDoc("stop", ".stop.json"); });
    button(top, "Save", [this] {
        commitStopName();
        commitStopLevels();
        saveDoc("stop", ".stop.json");
    });
    button(top, "Add to organ", [this] { sendStop(); });
    button(top, "Update organ stop", [this] { replaceStop(); });
    top->addStretch(1);
    button(top, "Edit JSON", [this] { jsonEditor("stop", "all"); });

    auto* name = bar(layout);
    stopName_ = field(name, "Name", "", 0);
    name->setStretch(1, 1);
    connect(stopName_, &QLineEdit::editingFinished, this,
            [this] { guard([this] { commitStopName(); }); });

    auto* breaks = new QGroupBox("Breaks / keyboard sections");
    auto* breaksLayout = new QVBoxLayout(breaks);
    layout->addWidget(breaks);
    auto* current = bar(breaksLayout);
    current->addWidget(new QLabel("Current section"));
    stopSectionChoice_ = new QComboBox;
    current->addWidget(stopSectionChoice_, 1);
    connect(stopSectionChoice_, qOverload<int>(&QComboBox::activated), this,
            [this](int index) { guard([this, index] { switchStopSection(index); }); });
    stopBreakToggle_ = button(current, QString::fromUtf8("New break…"),
                              [this] { toggleBreakTools(); });
    auto* nav = bar(breaksLayout);
    stopPrevious_ = button(nav, QString::fromUtf8("‹ Previous"),
                           [this] { switchStopSection(stopSection_ - 1); });
    stopNext_ = button(nav, QString::fromUtf8("Next ›"),
                       [this] { switchStopSection(stopSection_ + 1); });
    stopRemoveBreak_ = button(nav, QString::fromUtf8("Remove break…"),
                              [this] { removeStopBreak(); });
    stopUndoBreak_ = button(nav, "Undo", [this] { undoStopBreak(); });
    stopClear_ = button(nav, QString::fromUtf8("Clear pipes…"), [this] { clearStopSection(); });
    nav->addStretch(1);
    stopBreakTools_ = new QWidget;
    auto* tools = new QHBoxLayout(stopBreakTools_);
    tools->setContentsMargins(0, 0, 0, 0);
    tools->addWidget(new QLabel("New break"));
    stopBreakGrid_ = new QComboBox;
    stopBreakGrid_->addItems({"Octave (12)", "Half octave (6)", "Chromatic (1)"});
    tools->addWidget(stopBreakGrid_);
    connect(stopBreakGrid_, qOverload<int>(&QComboBox::activated), this,
            [this] { guard([this] { refreshBreakChoices(); }); });
    stopBreakChoice_ = new QComboBox;
    stopBreakChoice_->setMinimumContentsLength(10);
    tools->addWidget(stopBreakChoice_);
    stopAddBreak_ = button(tools, "Add empty break", [this] { addStopBreak(); });
    tools->addWidget(new QLabel("New sections start empty."));
    tools->addStretch(1);
    breaksLayout->addWidget(stopBreakTools_);
    stopOverview_ = new Sketch;
    stopOverview_->background = QColor("#e9e9e9");
    stopOverview_->setFixedHeight(24);
    stopOverview_->paint = [this](QPainter& p) { paintStopOverview(p); };
    stopOverview_->press = [this](QMouseEvent* event) {
        guard([this, event] {
            const int n = std::clamp(
                int(event->position().x() * 128 / std::max(1, stopOverview_->width())), 0, 127);
            int at = 0, index = 0;
            for (int start : stopSectionStarts()) {
                if (start <= n)
                    at = index;
                ++index;
            }
            switchStopSection(at);
        });
    };
    breaksLayout->addWidget(stopOverview_);
    stopBreakTools_->hide();
    stopOverview_->hide();

    auto* lists = new QSplitter(Qt::Horizontal);
    layout->addWidget(lists, 1);
    auto* left = new QGroupBox("1. Available voices");
    auto* leftLayout = new QVBoxLayout(left);
    auto* library = bar(leftLayout);
    button(library, QString::fromUtf8("Import voices…"), [this] { importVoice(); });
    button(library, "Remove voice", [this] {
        stopOp({"remove_voice", voiceId()});
        checkoutVoice_.clear();
    });
    button(library, "Edit voice", [this] { editLibraryVoice(); });
    library->addStretch(1);
    primary(button(leftLayout, QString::fromUtf8("Add selected voice  →"),
                   [this] { stopAddVoice(); }));
    voices_ = table({"Voice", "Model", "Footage"}, {150, 55, 80});
    leftLayout->addWidget(voices_, 1);
    leftLayout->addWidget(new QLabel("Double-click a voice to add it."));
    connect(voices_, &QTreeWidget::itemDoubleClicked, this,
            [this] { guard([this] { stopAddVoice(); }); });
    lists->addWidget(left);

    auto* right = new QGroupBox("2. Pipes in current section");
    auto* rightLayout = new QVBoxLayout(right);
    auto* pipes = bar(rightLayout);
    button(pipes, "Remove", [this] { stopRemoveRank(); });
    button(pipes, "Up", [this] { stopMoveRank(-1); });
    button(pipes, "Down", [this] { stopMoveRank(1); });
    stopFine_ = button(pipes, QString::fromUtf8("Fine tuning…"), [this] { fineTuningDialog(); });
    button(pipes, QString::fromUtf8("Tools…"), [this] { rankTools(); });
    pipes->addStretch(1);
    ranks_ = table({"Pipe", "Footage", "Cents", "Pipe dB", "Key dB", "Hz / status"},
                   {115, 70, 55, 60, 60, 85});
    rightLayout->addWidget(ranks_, 1);
    connect(ranks_, &QTreeWidget::itemSelectionChanged, this,
            [this] { guard([this] { stopRankChanged(); }); });
    connect(ranks_, &QTreeWidget::itemDoubleClicked, this, [this] { stopPipeDb_->setFocus(); });
    auto* remove = new QShortcut(QKeySequence::Delete, ranks_);
    remove->setContext(Qt::WidgetShortcut);
    connect(remove, &QShortcut::activated, this, [this] {
        guard([this] {
            if (hasSelection(ranks_))
                stopRemoveRank();
        });
    });
    auto* gain = new QGroupBox("Volumes (dB)");
    auto* gainGrid = new QGridLayout(gain);
    int column = 0;
    for (auto [label, entry] : {std::pair{"Section gain", &stopSectionDb_},
                                {"Pipe gain", &stopPipeDb_}, {"Key trim", &stopKeyDb_}}) {
        gainGrid->addWidget(new QLabel(label), 0, column, 1, 2);
        *entry = new Entry({}, 7);
        (*entry)->enter = [this] { guard([this] { commitStopLevels(); }); };
        gainGrid->addWidget(*entry, 1, column);
        auto* set = new QPushButton("Set");
        set->setAutoDefault(false);
        set->setMaximumWidth(48);
        connect(set, &QPushButton::clicked, this, [this] { guard([this] { commitStopLevels(); }); });
        gainGrid->addWidget(set, 1, column + 1);
        column += 2;
    }
    auto* quick = new QHBoxLayout;
    gainGrid->addLayout(quick, 2, 0, 1, 6);
    quick->addWidget(new QLabel("Pipe:"));
    for (auto [label, action] : {std::pair{"\xE2\x88\x92" "3 dB", "-3"}, {"+3 dB", "3"},
                                 {"Mute", "mute"}, {"Reset", "0"}}) {
        const std::string value = action;
        button(quick, QString::fromUtf8(label), [this, value] { stopQuickGain(value); });
    }
    button(quick, "Reset key", [this] {
        if (!commitStopLevels())
            return;
        stopOp({"key_gain", std::to_string(stopSection_), std::to_string(selected(ranks_)),
                std::to_string(selectedNote_), "0"});
    });
    quick->addStretch(1);
    rightLayout->addWidget(gain);
    lists->addWidget(right);

    auto* footer = bar(layout);
    stopMasterDb_ = field(footer, "Master (dB)", "", 7);
    stopMasterDb_->enter = [this] { guard([this] { commitStopLevels(); }); };
    button(footer, "Set", [this] { commitStopLevels(); });
    footer->addSpacing(8);
    footer->addWidget(new QLabel("Division"));
    stopDivision_ = new QComboBox;
    stopDivision_->setMinimumContentsLength(10);
    footer->addWidget(stopDivision_);
    connect(stopDivision_, qOverload<int>(&QComboBox::activated), this,
            [this] { guard([this] { applyStopDivision(); }); });
    footer->addStretch(1);
    stopDecayDb_ = field(footer, "Decay (dB/oct)", "0", 6);
    stopDecaySpan_ = new QComboBox;
    stopDecaySpan_->addItems({"Octave (12)", "Half octave (6)"});
    footer->addWidget(stopDecaySpan_);
    button(footer, "Set", [this] { applyStopDecay(); });
    stopMapping_ = new QLabel;
    stopMapping_->setWordWrap(true);
    layout->addWidget(stopMapping_);
}

int StudioWindow::selectedSection() {
    return stopSection_;
}

int StudioWindow::selectedRank() {
    return hasSelection(ranks_) ? selected(ranks_) : -1;
}

std::vector<int> StudioWindow::stopSectionStarts() {
    std::vector<int> starts;
    for (const auto& row : rows(call({"stop_sections"})))
        starts.push_back(std::stoi(row.at(0)));
    return starts;
}

std::string StudioWindow::voiceId() {
    return stopLibraryIds_.at(selected(voices_));
}

void StudioWindow::refreshStop() {
    const auto library = rows(call({"stop_library"}));
    stopLibraryIds_.clear();
    Rows shown;
    for (const auto& row : library) {
        stopLibraryIds_.push_back(row.at(0));
        shown.push_back({row.begin() + 1, row.end()});
    }
    fill(voices_, shown);
    const auto sections = rows(call({"stop_sections"}));
    stopSection_ = std::clamp(stopSection_, 0, std::max(0, int(sections.size()) - 1));
    {
        const QSignalBlocker blocker(stopSectionChoice_);
        stopSectionChoice_->clear();
        for (const auto& label : items(call({"stop_section_labels"})))
            stopSectionChoice_->addItem(q(label));
        stopSectionChoice_->setCurrentIndex(stopSection_);
    }
    stopPrevious_->setEnabled(stopSection_ > 0);
    stopNext_->setEnabled(stopSection_ + 1 < int(sections.size()));
    stopRemoveBreak_->setEnabled(stopSection_ > 0);
    stopUndoBreak_->setEnabled(call({"stop_undo_available"}) == "1");
    stopClear_->setEnabled(!sections.empty() && toNumber(sections[stopSection_].at(2)) > 0);
    refreshBreakChoices();
    stopOverview_->update();
    {
        const QSignalBlocker blocker(stopName_);
        stopName_->setText(q(fieldLookup("stop", "/name")));
    }
    const auto division = fieldLookup("stop", "/division_id");
    const QSignalBlocker blocker(stopDivision_);
    stopDivision_->clear();
    for (const auto& d : items(call({"organ_divisions"})))
        stopDivision_->addItem(q(d));
    if (stopDivision_->findText(q(division)) < 0)
        stopDivision_->addItem(q(division));
    stopDivision_->setCurrentText(q(division));
    refreshRanks();
}

void StudioWindow::refreshRanks() {
    int keep = selectedRank();
    {
        const QSignalBlocker blocker(ranks_);
        fill(ranks_, rows(call({"stop_rank_rows", std::to_string(stopSection_),
                                std::to_string(selectedNote_)})));
        const int count = ranks_->topLevelItemCount();
        if (count) {
            if (keep < 0 || keep >= count)
                keep = 0;
            select(ranks_, keep);
        }
    }
    loadStopLevels();
    refreshStopMapping();
}

void StudioWindow::loadStopLevels() {
    const int rank = selectedRank();
    std::vector<std::string> args = {"stop_levels", std::to_string(stopSection_)};
    if (rank >= 0)
        args.insert(args.end(), {std::to_string(rank), std::to_string(selectedNote_)});
    const auto levels = items(call(args));
    StopLevels loaded;
    loaded.loaded = true;
    loaded.section = stopSection_;
    loaded.rank = rank;
    loaded.note = selectedNote_;
    loaded.master = levels.at(0);
    loaded.sectionDb = levels.at(1);
    loaded.pipe = rank >= 0 ? levels.at(2) : "";
    loaded.key = rank >= 0 ? levels.at(3) : "";
    stopLevels_ = loaded;
    stopMasterDb_->setText(q(loaded.master));
    stopSectionDb_->setText(q(loaded.sectionDb));
    stopPipeDb_->setText(q(loaded.pipe));
    stopKeyDb_->setText(q(loaded.key));
    for (auto* entry : {stopMasterDb_, stopSectionDb_, stopPipeDb_, stopKeyDb_})
        entry->setCursorPosition(0);
    stopFine_->setEnabled(rank >= 0);
}

// Applies the typed volumes to the section, pipe and key they were loaded for. Returns false
// when a value is refused, so that the caller keeps the current selection.
bool StudioWindow::commitStopLevels() {
    if (!stopLevels_.loaded)
        return true;
    const auto& l = stopLevels_;
    std::vector<std::string> now;
    const std::vector<std::string> old = {l.master, l.sectionDb, l.pipe, l.key};
    int i = 0;
    for (auto* entry : {stopMasterDb_, stopSectionDb_, stopPipeDb_, stopKeyDb_}) {
        const auto text = s(entry->text().trimmed());
        now.push_back(text == old[i++] ? std::string() : text);
    }
    if (l.rank < 0)
        now[2] = now[3] = "";
    if (now[0].empty() && now[1].empty() && now[2].empty() && now[3].empty())
        return true;
    try {
        safe({"stop_set_levels", std::to_string(l.section), std::to_string(l.rank),
              std::to_string(l.note), now[0], now[1], now[2], now[3]});
    } catch (const Aborted&) {
        return false;
    }
    stopEdited();
    return true;
}

void StudioWindow::stopEdited() {
    const bool sounding = currentWorkspace() == "stop" && !pressed_.empty();
    invalidate();
    refreshStop();
    if (sounding)
        note(selectedNote_, true);
}

void StudioWindow::stopOp(const std::vector<std::string>& args) {
    std::vector<std::string> command = {"stop_operation"};
    command.insert(command.end(), args.begin(), args.end());
    safe(command);
    stopEdited();
}

void StudioWindow::quickRankGain(const std::string& action) {
    stopOp({"quick_rank_gain", std::to_string(stopSection_), std::to_string(selected(ranks_)),
            action});
}

void StudioWindow::stopQuickGain(const std::string& action) {
    if (commitStopLevels())
        quickRankGain(action);
}

void StudioWindow::refreshStopMapping() {
    const int n = selectedNote_;
    std::string text = midiNoteName(n) + " \xC2\xB7 MIDI " + std::to_string(n) + " \xC2\xB7 " +
                       format("%.2f", 440 * std::pow(2., (n - 69) / 12.)) + " Hz";
    std::vector<std::string> info;
    try {
        const auto mapping = items(call({"stop_mapping", std::to_string(n)}));
        for (const auto& row : rows(mapping.at(1))) {
            if (row.at(3) == "Playable")
                info.push_back(row.at(0) + ": " + format("%.2f", toNumber(row.at(1))) +
                               " Hz target / " + format("%.1f", toNumber(row.at(2))) + " dB");
            else
                info.push_back(row.at(0) + ": " + row.at(3));
        }
    } catch (const std::exception&) {
    }
    if (info.empty())
        info.push_back("Empty section \xE2\x80\x94 add voices from the left");
    for (const auto& part : info)
        text += "  |  " + part;
    stopMapping_->setText(q(text));
}

void StudioWindow::switchStopSection(int index) {
    const auto starts = stopSectionStarts();
    if (index < 0 || index >= int(starts.size()) || index == stopSection_)
        return;
    if (!commitStopLevels()) {
        refreshStop();
        return;
    }
    releaseKeys();
    stopSection_ = index;
    const int start = starts[index];
    const int end = index + 1 < int(starts.size()) ? starts[index + 1] - 1 : 127;
    if (selectedNote_ < start || selectedNote_ > end)
        selectedNote_ = start;
    refreshStop();
}

void StudioWindow::stopKeySelected(int n) {
    commitStopLevels();
    selectedNote_ = n;
    int at = 0, index = 0;
    for (int start : stopSectionStarts()) {
        if (start <= n)
            at = index;
        ++index;
    }
    if (at != stopSection_) {
        stopSection_ = at;
        refreshStop();
    } else {
        refreshRanks();
    }
}

void StudioWindow::toggleBreakTools() {
    const bool show = stopBreakTools_->isHidden();
    stopBreakTools_->setVisible(show);
    stopOverview_->setVisible(show);
    stopBreakToggle_->setText(show ? QString("Hide tools") : QString::fromUtf8("New break…"));
    stopOverview_->update();
}

void StudioWindow::refreshBreakChoices() {
    const int index = stopBreakGrid_->currentIndex();
    const int step = index == 2 ? 1 : index == 1 ? 6 : 12;
    const auto starts = stopSectionStarts();
    const auto previous = stopBreakChoice_->currentText();
    QStringList choices;
    for (int m = step; m < 128; m += step)
        if (std::find(starts.begin(), starts.end(), m) == starts.end())
            choices << q(std::to_string(m) + " \xE2\x80\x94 " + midiNoteName(m));
    stopBreakChoice_->clear();
    stopBreakChoice_->addItems(choices);
    stopAddBreak_->setEnabled(!choices.isEmpty());
    if (choices.contains(previous)) {
        stopBreakChoice_->setCurrentText(previous);
        return;
    }
    for (int i = 0; i < choices.size(); ++i)
        if (choices[i].split(' ').first().toInt() >= selectedNote_) {
            stopBreakChoice_->setCurrentIndex(i);
            return;
        }
    stopBreakChoice_->setCurrentIndex(choices.size() - 1);
}

void StudioWindow::addStopBreak() {
    const auto choice = stopBreakChoice_->currentText();
    if (choice.isEmpty())
        throw std::runtime_error("No available break on this grid");
    if (!commitStopLevels())
        return;
    const int start = choice.split(' ').first().toInt();
    safe({"stop_operation", "empty_break", std::to_string(start)});
    const auto starts = stopSectionStarts();
    stopSection_ = int(std::find(starts.begin(), starts.end(), start) - starts.begin());
    selectedNote_ = start;
    stopEdited();
    setStatus("Empty section created. Add voices from the left.");
}

void StudioWindow::removeStopBreak() {
    if (stopSection_ == 0)
        return;
    if (!confirm("Remove this section and its pipe assignments? The preceding section will "
                 "extend over its keys."))
        return;
    if (!commitStopLevels())
        return;
    safe({"remove_section", std::to_string(stopSection_)});
    --stopSection_;
    stopEdited();
    setStatus("Break removed. The preceding section now covers its keys. Undo is available.");
}

void StudioWindow::undoStopBreak() {
    const auto before = stopSectionStarts();
    safe({"stop_operation", "undo_break", "0"});
    const auto after = stopSectionStarts();
    for (std::size_t i = 0; i < after.size(); ++i)
        if (std::find(before.begin(), before.end(), after[i]) == before.end()) {
            stopSection_ = int(i);
            selectedNote_ = after[i];
        }
    stopEdited();
    setStatus("Break restored with its pipes, volumes and fine tuning");
}

void StudioWindow::clearStopSection() {
    if (!confirm("Remove every pipe from this section? Imported voices remain in the library."))
        return;
    stopOp({"clear", std::to_string(stopSection_)});
    setStatus("Section emptied; library unchanged");
}

void StudioWindow::paintStopOverview(QPainter& p) {
    Rows sections;
    try {
        sections = rows(call({"stop_sections"}));
    } catch (const std::exception&) {
        return;
    }
    const double w = std::max(1, stopOverview_->width());
    for (std::size_t i = 0; i < sections.size(); ++i) {
        const int start = std::stoi(sections[i].at(0));
        const int end = i + 1 < sections.size() ? std::stoi(sections[i + 1].at(0)) : 128;
        const int pipes = int(toNumber(sections[i].at(2)));
        const double a = start * w / 128, b = end * w / 128;
        const bool current = int(i) == stopSection_;
        p.fillRect(QRectF(a, 0, b - a, 24),
                   QColor(current ? "#262626" : pipes ? "#c4c4c4" : "#e2e2e2"));
        p.setPen(QColor("#f3f3f3"));
        p.drawLine(QPointF(a, 0), QPointF(a, 24));
        if (b - a > 35) {
            p.setPen(QColor(current ? "#ffffff" : "#303030"));
            p.drawText(QRectF(a, 0, b - a, 24), Qt::AlignCenter,
                       q(midiNoteName(start) + " \xC2\xB7 " + std::to_string(pipes)));
        }
    }
}

void StudioWindow::stopAddVoice() {
    if (!hasSelection(voices_))
        throw std::runtime_error("Select an imported voice on the left");
    const auto id = voiceId();
    bool used = false;
    for (const auto& row : rows(call({"stop_ranks", std::to_string(stopSection_)})))
        used |= row.at(0) == id;
    if (used && !confirm("Add another independent pipe using this same voice?"))
        return;
    if (!commitStopLevels())
        return;
    safe({"add_rank", std::to_string(stopSection_), id, "1", "0"});
    stopEdited();
    select(ranks_, ranks_->topLevelItemCount() - 1);
}

void StudioWindow::stopRemoveRank() {
    const int rank = selectedRank();
    if (rank < 0)
        throw std::runtime_error("Select a pipe on the right first");
    if (!commitStopLevels())
        return;
    safe({"remove_rank", std::to_string(stopSection_), std::to_string(rank)});
    stopEdited();
}

void StudioWindow::stopMoveRank(int step) {
    const int rank = selectedRank();
    const int to = rank + step;
    if (rank < 0 || to < 0 || to >= ranks_->topLevelItemCount() || !commitStopLevels())
        return;
    stopOp({"move", std::to_string(stopSection_), std::to_string(rank), std::to_string(step)});
    select(ranks_, to);
}

void StudioWindow::stopRankChanged() {
    if (stopLevels_.loaded && stopLevels_.rank != selectedRank()) {
        const int keep = selectedRank();
        if (!commitStopLevels())
            return;
        if (keep >= 0 && keep < ranks_->topLevelItemCount() && selectedRank() != keep) {
            const QSignalBlocker blocker(ranks_);
            select(ranks_, keep);
        }
    }
    loadStopLevels();
}

void StudioWindow::applyStopDecay() {
    if (!commitStopLevels())
        return;
    const auto span = stopDecaySpan_->currentIndex() == 1 ? "6" : "12";
    stopOp({"decay", std::to_string(stopSection_), std::to_string(selected(ranks_)),
            std::to_string(selectedNote_), s(stopDecayDb_->text().trimmed().replace(',', '.')),
            span});
}

void StudioWindow::applyStopDivision() {
    try {
        safe({"stop_set_division", s(stopDivision_->currentText())});
    } catch (const Aborted&) {
        refreshStop();
        return;
    }
    stopEdited();
}

void StudioWindow::commitStopName() {
    if (s(stopName_->text()) != fieldLookup("stop", "/name"))
        safe({"stop_set_name", s(stopName_->text())});
}

void StudioWindow::fineTuningDialog() {
    const int rank = selectedRank();
    if (rank < 0)
        throw std::runtime_error("Select a pipe on the right first");
    if (!commitStopLevels())
        return;
    const auto row = values(ranks_, rank);
    auto* d = dialog("fine", "Fine tuning / unison", 470, 300, true);
    auto* layout = new QVBoxLayout(d);
    layout->addWidget(sectionTitle(q(row.at(0))));
    layout->addWidget(new QLabel(
        "Pitch offset (cents), -50 to +50. Footage and voice bank stay unchanged."));
    auto* line = new QHBoxLayout;
    layout->addLayout(line);
    auto* cents = new Entry(q(row.at(2)).remove('+'), 10);
    cents->setObjectName("fineCents");
    line->addWidget(cents);
    const auto section = std::to_string(stopSection_), pipe = std::to_string(rank);
    auto apply = [this, section, pipe](const std::string& value) {
        safe({"stop_set_detune", section, pipe, s(q(value).trimmed().replace(',', '.'))});
        destroyDialog("fine");
        stopEdited();
    };
    cents->enter = [this, apply, cents] { guard([apply, cents] { apply(s(cents->text())); }); };
    primary(button(line, "Apply", [apply, cents] { apply(s(cents->text())); }));
    button(line, "Reset to 0", [apply] { apply("0"); });
    line->addStretch(1);
    layout->addWidget(new QLabel(q(midiNoteName(selectedNote_) + ": " + row.at(5))));
    auto* rule = new QFrame;
    rule->setFrameShape(QFrame::HLine);
    layout->addWidget(rule);
    auto* help = new QLabel(
        "Spread the pipes of the same nominal footage (overwrites their offsets).");
    help->setWordWrap(true);
    layout->addWidget(help);
    auto* spread = new QHBoxLayout;
    layout->addLayout(spread);
    auto* spacing = field(spread, "Spacing (cents)", "4.00", 8);
    button(spread, "Spread unisons", [this, section, pipe, spacing] {
        destroyDialog("fine");
        stopOp({"spread", section, pipe, s(spacing->text().trimmed().replace(',', '.'))});
    });
    spread->addStretch(1);
    layout->addWidget(
        new QLabel(QString::fromUtf8("Example: 4 cents spacing → -2 / +2 for two pipes.")));
    layout->addStretch(1);
    auto* close = new QHBoxLayout;
    layout->addLayout(close);
    close->addStretch(1);
    button(close, "Cancel", [this] { destroyDialog("fine"); });
    d->show();
    cents->setFocus();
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

void StudioWindow::sendStop() {
    commitStopName();
    commitStopLevels();
    const auto divisions = items(call({"organ_divisions"}));
    auto division = s(stopDivision_->currentText());
    if (std::find(divisions.begin(), divisions.end(), division) == divisions.end())
        division = divisionValue();
    safe({"send_stop", division});
    invalidate();
    refreshOrgan();
    selectWorkspace("organ");
}

void StudioWindow::editStop() {
    if (!confirmReplace("stop"))
        return;
    checkoutStop_ = std::to_string(selected(registration_));
    safe({"edit_stop", checkoutStop_});
    stopSection_ = 0;
    invalidate();
    refreshStop();
    selectWorkspace("stop");
}

void StudioWindow::replaceStop() {
    if (checkoutStop_.empty())
        throw std::runtime_error("Open an organ stop first");
    commitStopName();
    commitStopLevels();
    safe({"replace_stop", checkoutStop_});
    invalidate();
    refreshOrgan();
    selectWorkspace("organ");
}

// --- Organ ----------------------------------------------------------------------------------
// As in the Python Organ Builder (registration_editor.py): the organ name and room summary,
// the registration with each stop's level, and the instrument settings below it.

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
    button(top, "Save", [this] {
        commitOrganName();
        commitOrganMaster();
        saveDoc("organ", ".organ.json");
    });
    top->addStretch(1);
    button(top, "Edit JSON", [this] { jsonEditor("organ", "all"); });

    auto* name = bar(layout);
    organName_ = field(name, "Organ name", "", 0);
    name->setStretch(1, 1);
    connect(organName_, &QLineEdit::editingFinished, this,
            [this] { guard([this] { commitOrganName(); }); });
    button(name, QString::fromUtf8("Church acoustics\u2026"), [this] { acousticsDialog(); });
    button(name, QString::fromUtf8("Raw settings\u2026"), [this] { organTools(); });
    button(name, QString::fromUtf8("Couplers\u2026"), [this] { couplerDialog("organ"); });
    organSummary_ = sectionTitle("");
    layout->addWidget(organSummary_);

    auto* box = new QGroupBox(QString::fromUtf8("Registration \u2014 shared C / C-sharp zones"));
    auto* boxLayout = new QVBoxLayout(box);
    layout->addWidget(box, 1);
    registration_ = table({"Enabled", "Stop", "Division", "Stop dB"}, {80, 300, 160, 80});
    boxLayout->addWidget(registration_, 1);
    connect(registration_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem* item) {
        guard([this, item] {
            select(registration_, registration_->indexOfTopLevelItem(item));
            toggleRegistration();
        });
    });
    connect(registration_, &QTreeWidget::itemSelectionChanged, this, [this] {
        const QSignalBlocker blocker(assignDivision_);
        assignDivision_->setCurrentIndex(
            hasSelection(registration_)
                ? assignDivision_->findText(q(values(registration_, selected(registration_)).at(2)))
                : -1);
    });
    auto* actions = bar(boxLayout);
    button(actions, QString::fromUtf8("Import stops\u2026"), [this] { importStop(); });
    primary(button(actions, "Enable / disable", [this] { toggleRegistration(); }));
    button(actions, "Edit stop", [this] { editStop(); });
    button(actions, "Remove", [this] {
        safe({"remove_stop", std::to_string(selected(registration_))});
        checkoutStop_.clear();
        invalidate();
        refreshOrgan();
    });
    actions->addSpacing(12);
    actions->addWidget(new QLabel("Assign division"));
    assignDivision_ = new QComboBox;
    assignDivision_->setMinimumContentsLength(12);
    actions->addWidget(assignDivision_);
    connect(assignDivision_, qOverload<int>(&QComboBox::activated), this,
            [this] { guard([this] { assignOrganStop(); }); });
    actions->addStretch(1);

    auto* footer = bar(layout);
    organMaster_ = field(footer, "Organ master (dB)", "", 9);
    organMaster_->enter = [this] { guard([this] { commitOrganMaster(); }); };
    button(footer, "Set", [this] { commitOrganMaster(); });
    button(footer, QString::fromUtf8("Audio\u2026"), [this] { audioDialog(); });
    button(footer, QString::fromUtf8("Compass\u2026"), [this] { compassDialog(); });
    button(footer, QString::fromUtf8("Wind\u2026"), [this] { windDialog(); });
    footer->addStretch(1);
    footer->addWidget(new QLabel("Play division"));
    division_ = new QComboBox;
    division_->setMinimumContentsLength(12);
    footer->addWidget(division_);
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
    {
        const QSignalBlocker blocker(division_);
        division_->clear();
        for (const auto& d : divisions)
            division_->addItem(q(d));
        division_->setCurrentIndex(division_->findText(q(current)));
    }
    {
        const QSignalBlocker blocker(assignDivision_);
        assignDivision_->clear();
        for (const auto& d : divisions)
            assignDivision_->addItem(q(d));
        assignDivision_->setCurrentIndex(
            hasSelection(registration_)
                ? assignDivision_->findText(q(values(registration_, selected(registration_)).at(2)))
                : -1);
    }
    {
        const QSignalBlocker blocker(organName_);
        organName_->setText(q(fieldLookup("organ", "/name")));
    }
    organMaster_->setText(q(call({"organ_master"})));
    organSummary_->setText(q(call({"organ_summary"})));
    keyboard_->update();
}

void StudioWindow::commitOrganName() {
    if (s(organName_->text()) == fieldLookup("organ", "/name"))
        return;
    try {
        safe({"organ_set_name", s(organName_->text())});
    } catch (const Aborted&) {
        organName_->setText(q(fieldLookup("organ", "/name")));
        return;
    }
    organSummary_->setText(q(call({"organ_summary"})));
}

void StudioWindow::commitOrganMaster() {
    if (s(organMaster_->text().trimmed()) == call({"organ_master"}))
        return;
    try {
        safe({"organ_set_master", s(organMaster_->text().trimmed())});
    } catch (const Aborted&) {
        organMaster_->setText(q(call({"organ_master"})));
        return;
    }
    invalidate();
    refreshOrgan();
}

void StudioWindow::assignOrganStop() {
    if (!hasSelection(registration_) || assignDivision_->currentIndex() < 0)
        return;
    const int row = selected(registration_);
    safe({"assign_stop", std::to_string(row), s(assignDivision_->currentText())});
    invalidate();
    refreshOrgan();
    select(registration_, row);
}

void StudioWindow::compassDialog() {
    const auto division = divisionValue();
    const auto compass = items(safe({"organ_compass", division}));
    auto* d = dialog("compass", "Division compass", 360, 160, true);
    auto* grid = new QGridLayout(d);
    grid->addWidget(sectionTitle(q("Compass of " + division)), 0, 0, 1, 2);
    auto* low = new QSpinBox;
    low->setRange(0, 127);
    low->setValue(std::stoi(compass.at(0)));
    low->setObjectName("compassLow");
    auto* high = new QSpinBox;
    high->setRange(0, 127);
    high->setValue(std::stoi(compass.at(1)));
    high->setObjectName("compassHigh");
    grid->addWidget(new QLabel(QString::fromUtf8("Lowest MIDI key (0\u2013127)")), 1, 0);
    grid->addWidget(low, 1, 1);
    grid->addWidget(new QLabel(QString::fromUtf8("Highest MIDI key (0\u2013127)")), 2, 0);
    grid->addWidget(high, 2, 1);
    auto* buttons = new QHBoxLayout;
    grid->addLayout(buttons, 3, 0, 1, 2);
    buttons->addStretch(1);
    primary(button(buttons, "Apply", [this, division, low, high] {
        safe({"fields_apply", "organ", "/compasses/" + division + "/0", std::to_string(low->value()),
              "/compasses/" + division + "/1", std::to_string(high->value())});
        destroyDialog("compass");
        invalidate();
        refreshOrgan();
    }));
    button(buttons, "Cancel", [this] { destroyDialog("compass"); });
    d->show();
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
    // Each stop keeps its own division when the organ has it.
    std::vector<std::string> args = {"import_stops", ""};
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
