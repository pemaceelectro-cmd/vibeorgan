#include "SettingsPages.h"

#include "JsonFormWidget.h"
#include "PitchResampler.h"

#include <QFileDialog>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include <algorithm>
#include <array>
#include <iomanip>
#include <sstream>

namespace vpo::ui {
namespace {
std::optional<std::string> port(std::string selected) {
    return selected.empty() ? std::nullopt : std::make_optional(std::move(selected));
}

QString text(const std::string &value) {
    return QString::fromStdString(value);
}

std::string read(const QLineEdit *field) {
    return field->text().trimmed().toStdString();
}

QLabel *heading(const char *value) {
    auto *label = new QLabel(value);
    QFont font = label->font();
    font.setBold(true);
    label->setFont(font);
    return label;
}
}

// --- ChoiceBox -------------------------------------------------------------------

void ChoiceBox::setChoices(Choices choices, const std::optional<std::string> &saved) {
    if (choices == choices_)
        return;
    const auto current = choices_.empty() ? saved.value_or("") : value();
    const QSignalBlocker block(this);
    clear();
    int index = 0;
    for (std::size_t i = 0; i < choices.size(); ++i) {
        addItem(text(choices[i].first));
        if (choices[i].second == current)
            index = static_cast<int>(i);
    }
    choices_ = std::move(choices);
    setCurrentIndex(choices_.empty() ? -1 : index);
}

std::string ChoiceBox::value() const {
    const int index = currentIndex();
    if (index < 0 || static_cast<std::size_t>(index) >= choices_.size())
        return {};
    return choices_[static_cast<std::size_t>(index)].second;
}

void ChoiceBox::select(const std::string &value) {
    for (std::size_t i = 0; i < choices_.size(); ++i)
        if (choices_[i].second == value) {
            const QSignalBlocker block(this);
            setCurrentIndex(static_cast<int>(i));
        }
}

// --- Page base -----------------------------------------------------------------

SettingsPageWidget::SettingsPageWidget(ConsoleController &controller, SettingsPage page,
                                       const char *title, QWidget *parent)
    : QWidget(parent), controller_(controller), page_(page) {
    auto *layout = new QVBoxLayout(this);
    auto *label = new QLabel(title);
    QFont font = label->font();
    font.setPointSizeF(font.pointSizeF() * 1.5);
    font.setBold(true);
    label->setFont(font);
    layout->addWidget(label);
    body_ = new QWidget;
    layout->addWidget(body_, 1);
    status_ = new QLabel;
    status_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    status_->setWordWrap(true);
    layout->addWidget(status_);
}

void SettingsPageWidget::entered() {
    shownDocument_ = 0;
    snapshot_.reset();
}

void SettingsPageWidget::showSnapshot(std::shared_ptr<const SettingsSnapshot> snapshot) {
    if (!snapshot || snapshot->page != page_ || snapshot == snapshot_)
        return;
    const auto previous = snapshot_;
    snapshot_ = std::move(snapshot);
    updatePage(*snapshot_);
    shownDocument_ = snapshot_->documentRevision;
}

QPushButton *SettingsPageWidget::button(const char *label, std::function<void()> action) {
    auto *result = new QPushButton(label);
    connect(result, &QPushButton::clicked, this, [action = std::move(action)] { action(); });
    return result;
}

void SettingsPageWidget::setStatus(const std::string &value, bool error) {
    status_->setText(text(value));
    status_->setStyleSheet(error ? "QLabel { background: #464646; color: white; padding: 2px; }"
                                 : "");
}

void SettingsPageWidget::showDocument(const SettingsSnapshot &snapshot, JsonFormWidget &form) {
    if (documentChanged(snapshot))
        form.setDocument(snapshot.document);
}

std::filesystem::path SettingsPageWidget::chooseFile(bool save, const char *title,
                                                     const char *filter, const char *suffix) {
    QString file;
    if (save) {
        QFileDialog dialog(this, title, QString(), filter);
        dialog.setAcceptMode(QFileDialog::AcceptSave);
        dialog.setDefaultSuffix(suffix);
        if (dialog.exec() == QDialog::Accepted && !dialog.selectedFiles().isEmpty())
            file = dialog.selectedFiles().front();
    } else {
        file = QFileDialog::getOpenFileName(this, title, QString(), filter);
    }
    return file.isEmpty() ? std::filesystem::path() : std::filesystem::u8path(file.toStdString());
}

// --- MIDI ------------------------------------------------------------------------

MidiPage::MidiPage(ConsoleController &controller, QWidget *parent)
    : SettingsPageWidget(controller, SettingsPage::Midi, "MIDI Settings", parent) {
    auto *layout = new QGridLayout(body_);
    layout->setContentsMargins(0, 0, 0, 0);

    auto *ports = new QHBoxLayout;
    ports->addWidget(heading("Input"));
    input_ = new ChoiceBox;
    ports->addWidget(input_, 1);
    ports->addWidget(heading("Output"));
    output_ = new ChoiceBox;
    ports->addWidget(output_, 1);
    ports->addWidget(button("Set ports", [this] {
        post(SelectMidiPorts{port(input_->value()), port(output_->value())});
    }));
    layout->addLayout(ports, 0, 0, 1, 2);

    auto *left = new QVBoxLayout;
    auto *assignments = heading("Learned assignments");
    left->addWidget(assignments);
    learned_ = new QListWidget;
    mappings_ = new JsonFormWidget(false);
    mappings_->setRawOnly();
    mappings_->hide();
    left->addWidget(learned_, 1);
    left->addWidget(mappings_, 1);
    auto *actions = new QHBoxLayout;
    remove_ = button("Remove", [this] {
        if (const int row = learned_->currentRow(); row >= 0 && snapshot_ &&
                                                    static_cast<std::size_t>(row) <
                                                        snapshot_->learned.size())
            post(RemoveLearnedBinding{static_cast<std::size_t>(row)});
    });
    apply_ = button("Apply mappings", [this] {
        post(ApplyMidiSettings{mappings_->editor()->toPlainText().toStdString()});
    });
    apply_->hide();
    actions->addWidget(remove_);
    actions->addWidget(apply_);
    actions->addWidget(button("Import profile", [this] {
        const auto file = chooseFile(false, "Import console profile",
                                     "VPO console profiles (*.console.json);;JSON files (*.json)",
                                     "console.json");
        if (!file.empty())
            post(MidiFile{file, false});
    }));
    actions->addWidget(button("Export profile", [this] {
        const auto file = chooseFile(true, "Export console profile",
                                     "VPO console profiles (*.console.json);;JSON files (*.json)",
                                     "console.json");
        if (!file.empty())
            post(MidiFile{file, true});
    }));
    toggle_ = button("JSON", [this, assignments] {
        const bool raw = learned_->isVisible();
        learned_->setVisible(!raw);
        remove_->setVisible(!raw);
        mappings_->setVisible(raw);
        apply_->setVisible(raw);
        toggle_->setText(raw ? "List" : "JSON");
        assignments->setText(raw ? "Keyboard assignments, mappings and feedback"
                                 : "Learned assignments");
    });
    actions->addWidget(toggle_);
    actions->addStretch();
    left->addLayout(actions);
    layout->addLayout(left, 1, 0);

    auto *right = new QVBoxLayout;
    right->addWidget(heading("MIDI monitor"));
    monitor_ = new QPlainTextEdit;
    monitor_->setReadOnly(true);
    monitor_->setLineWrapMode(QPlainTextEdit::NoWrap);
    right->addWidget(monitor_, 1);
    auto *monitorActions = new QHBoxLayout;
    monitorActions->addWidget(button("Clear", [this] { post(MonitorCommand{false}); }));
    monitorActions->addWidget(button("Resend feedback", [this] { post(MonitorCommand{true}); }));
    monitorActions->addStretch();
    right->addLayout(monitorActions);
    layout->addLayout(right, 1, 1);
    layout->setColumnStretch(0, 56);
    layout->setColumnStretch(1, 44);
    layout->setRowStretch(1, 1);

    auto *learn = new QHBoxLayout;
    learn->addWidget(heading("MIDI Learn"));
    target_ = new ChoiceBox;
    learn->addWidget(target_, 2);
    mode_ = new ChoiceBox;
    mode_->setChoices({{"Keyboard", "0"}, {"Activation", "1"}, {"Deactivation", "2"},
                       {"Toggle", "3"}, {"Continuous", "4"}},
                      {});
    learn->addWidget(mode_, 1);
    learn_ = button("Learn", [this] {
        const auto target = target_->value();
        const auto mode = mode_->value();
        if (snapshot_ && !target.empty() && !mode.empty()) {
            const auto &entry = snapshot_->targets.at(std::stoul(target));
            post(MidiLearnRequest{entry.second, static_cast<MidiLearnMode>(std::stoi(mode))});
        }
    });
    learn->addWidget(learn_);
    layout->addLayout(learn, 2, 0, 1, 2);

    auto *decisions = new QHBoxLayout;
    replace_ = button("Replace conflicts", [this] { post(MidiLearnDecision::Replace); });
    keep_ = button("Keep both", [this] { post(MidiLearnDecision::Keep); });
    cancel_ = button("Cancel learn", [this] { post(MidiLearnDecision::Cancel); });
    for (auto *control : {replace_, keep_, cancel_})
        decisions->addWidget(control);
    decisions->addStretch();
    layout->addLayout(decisions, 3, 0, 1, 2);
    for (auto *control : {learn_, replace_, keep_, cancel_})
        control->setEnabled(false);
}

void MidiPage::updatePage(const SettingsSnapshot &s) {
    const auto endpoints = [](const auto &available, const auto &saved, const char *any) {
        ChoiceBox::Choices items{{any, ""}};
        bool availableSaved = false;
        for (const auto &endpoint : available) {
            items.emplace_back(endpoint.name, endpoint.id);
            availableSaved |= saved == endpoint.id;
        }
        if (saved && !availableSaved)
            items.emplace_back("Unavailable: " + *saved, *saved);
        return items;
    };
    input_->setChoices(endpoints(s.inputs, s.midiInput, "All inputs"), s.midiInput);
    output_->setChoices(endpoints(s.outputs, s.midiOutput, "No default output"), s.midiOutput);
    ChoiceBox::Choices targets;
    for (std::size_t i = 0; i < s.targets.size(); ++i)
        targets.emplace_back(s.targets[i].first, std::to_string(i));
    target_->setChoices(std::move(targets), {});
    showDocument(s, *mappings_);
    if (firstUpdate_ || s.learned != shownLearned_) {
        const int row = learned_->currentRow();
        learned_->clear();
        for (const auto &line : s.learned)
            learned_->addItem(text(line));
        if (s.learned.empty())
            learned_->addItem("No learned assignments. Use MIDI Learn below.");
        else
            learned_->setCurrentRow(std::clamp(row, 0, static_cast<int>(s.learned.size()) - 1));
        shownLearned_ = s.learned;
    }
    if (firstUpdate_ || s.monitor != shownMonitor_) {
        shownMonitor_ = s.monitor;
        QString log;
        for (const auto &line : s.monitor)
            log += text(line) + '\n';
        monitor_->setPlainText(log);
        monitor_->verticalScrollBar()->setValue(monitor_->verticalScrollBar()->maximum());
    }
    firstUpdate_ = false;
    setStatus(s.status);
    learn_->setEnabled(s.loaded);
    replace_->setEnabled(s.learnReady);
    keep_->setEnabled(s.learnReady);
    cancel_->setEnabled(s.learnArmed || s.learnReady);
}

// --- Registrations -----------------------------------------------------------------

RegistrationsPage::RegistrationsPage(ConsoleController &controller, QWidget *parent)
    : SettingsPageWidget(controller, SettingsPage::Registrations, "Registrations", parent) {
    auto *layout = new QVBoxLayout(body_);
    layout->setContentsMargins(0, 0, 0, 0);
    const auto bank = [this](bool forward) {
        if (!snapshot_ || snapshot_->banks == 0)
            return;
        const auto count = snapshot_->banks;
        post(ConsoleCommand{
            SelectCombinationBank{(snapshot_->bank + (forward ? 1 : count - 1)) % count}});
    };
    auto *navigation = new QHBoxLayout;
    navigation->addWidget(button("<", [bank] { bank(false); }));
    bank_ = heading("Bank");
    bank_->setAlignment(Qt::AlignCenter);
    bank_->setMinimumWidth(110);
    navigation->addWidget(bank_);
    navigation->addWidget(button(">", [bank] { bank(true); }));
    navigation->addSpacing(12);
    previous_ = button("Previous", [this] { post(ConsoleCommand{NavigateRegistration{false}}); });
    next_ = button("Next", [this] { post(ConsoleCommand{NavigateRegistration{true}}); });
    navigation->addWidget(previous_);
    navigation->addWidget(next_);
    navigation->addSpacing(12);
    navigation->addWidget(button("Read console", [this] { post(ViewSettings{page()}); }));
    navigation->addStretch();
    layout->addLayout(navigation);

    auto *pistons = new QHBoxLayout;
    pistons->addWidget(heading("Piston"));
    piston_ = new ChoiceBox;
    pistons->addWidget(piston_, 1);
    store_ = button("Store current", [this] {
        if (const auto id = piston_->value(); !id.empty())
            post(ConsoleCommand{CapturePiston{id}});
    });
    recall_ = button("Recall", [this] {
        const auto id = piston_->value();
        if (id.empty() || !snapshot_)
            return;
        const auto &reversible = snapshot_->reversibles;
        if (std::find(reversible.begin(), reversible.end(), id) != reversible.end())
            post(ConsoleCommand{PressReversiblePiston{id}});
        else
            post(ConsoleCommand{RecallPiston{id}});
    });
    pistons->addWidget(store_);
    pistons->addWidget(recall_);
    layout->addLayout(pistons);

    auto *crescendo = new QHBoxLayout;
    crescendo->addWidget(heading("Crescendo level"));
    crescendo_ = new ChoiceBox;
    crescendo->addWidget(crescendo_, 1);
    storeLevel_ = button("Store registration in level", [this] {
        if (const auto level = crescendo_->value(); !level.empty())
            post(ConsoleCommand{ProgramCrescendoLevel{std::stoul(level), false}});
    });
    removeLevel_ = button("Remove level", [this] {
        if (const auto level = crescendo_->value(); !level.empty())
            post(ConsoleCommand{ProgramCrescendoLevel{std::stoul(level), true}});
    });
    crescendo->addWidget(storeLevel_);
    crescendo->addWidget(removeLevel_);
    layout->addLayout(crescendo);
    connect(piston_, &QComboBox::currentIndexChanged, this, [this] { refreshButtons(); });
    connect(crescendo_, &QComboBox::currentIndexChanged, this, [this] { refreshButtons(); });

    layout->addWidget(heading("Registration, crescendo and piston configuration"));
    editor_ = new JsonFormWidget(false);
    editor_->setRawOnly();
    layout->addWidget(editor_, 1);
    auto *actions = new QHBoxLayout;
    actions->addWidget(button("Apply edits", [this] {
        post(ApplyRegistrations{editor_->editor()->toPlainText().toStdString()});
    }));
    actions->addWidget(button("Import", [this] {
        const auto file = chooseFile(false, "Import registrations",
                                     "VPO registrations (*.registration.json)", "registration.json");
        if (!file.empty())
            post(RegistrationFile{file, false});
    }));
    actions->addWidget(button("Export", [this] {
        const auto file = chooseFile(true, "Export registrations",
                                     "VPO registrations (*.registration.json)", "registration.json");
        if (!file.empty())
            post(RegistrationFile{file, true});
    }));
    actions->addStretch();
    layout->addLayout(actions);
}

void RegistrationsPage::updatePage(const SettingsSnapshot &s) {
    showDocument(s, *editor_);
    bank_->setText(s.loaded ? text("Bank " + std::to_string(s.bank + 1) + "/" +
                                   std::to_string(s.banks))
                            : "No organ");
    ChoiceBox::Choices items;
    for (const auto &id : s.pistons)
        items.emplace_back(id, id);
    for (const auto &id : s.reversibles)
        items.emplace_back("Reversible: " + id, id);
    piston_->setChoices(std::move(items), {});
    ChoiceBox::Choices levels;
    for (std::size_t i = 0; i < s.crescendoLevels; ++i)
        levels.emplace_back("Level " + std::to_string(i + 1) + " of " +
                                std::to_string(s.crescendoLevels),
                            std::to_string(i));
    levels.emplace_back("New level " + std::to_string(s.crescendoLevels + 1),
                        std::to_string(s.crescendoLevels));
    crescendo_->setChoices(std::move(levels), {});
    refreshButtons();
    setStatus(s.status);
}

void RegistrationsPage::refreshButtons() {
    if (!snapshot_)
        return;
    const auto &s = *snapshot_;
    const auto level = crescendo_->value();
    storeLevel_->setEnabled(s.loaded && !level.empty());
    removeLevel_->setEnabled(!level.empty() && std::stoul(level) < s.crescendoLevels);
    const auto id = piston_->value();
    previous_->setEnabled(s.canNavigate);
    next_->setEnabled(s.canNavigate);
    store_->setEnabled(std::find(s.pistons.begin(), s.pistons.end(), id) != s.pistons.end());
    recall_->setEnabled(!id.empty());
}

// --- Audio -------------------------------------------------------------------------

AudioPage::AudioPage(ConsoleController &controller, QWidget *parent)
    : SettingsPageWidget(controller, SettingsPage::Audio, "Audio Settings", parent) {
    auto *layout = new QVBoxLayout(body_);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *output = new QHBoxLayout;
    output->addWidget(heading("Driver"));
    driver_ = new ChoiceBox;
    output->addWidget(driver_, 1);
    output->addWidget(heading("Device"));
    device_ = new ChoiceBox;
    output->addWidget(device_, 2);
    layout->addLayout(output);
    // A new driver rebuilds the device list; a device of another driver falls back to
    // "Default output" because setChoices keeps only a selection that is still listed.
    connect(driver_, &QComboBox::activated, this, [this] { refreshDevices(); });

    auto *numbers = new QGridLayout;
    const auto number = [&](int column, const char *name) {
        numbers->addWidget(heading(name), 0, column);
        auto *field = new QLineEdit;
        numbers->addWidget(field, 1, column);
        return field;
    };
    rate_ = number(0, "Sample rate (Hz)");
    buffer_ = number(1, "Buffer (frames)");
    left_ = number(2, "Left channel");
    right_ = number(3, "Right channel");
    gain_ = number(4, "Master (dB)");
    wet_ = number(5, "Wet (dB)");
    layout->addLayout(numbers);
    layout->addWidget(new QLabel(
        "Channels start at 1. Buffer 0 uses the driver default. Blank Wet uses the organ setting."));
    layout->addWidget(heading("VibeVerb room parameters"));
    room_ = new JsonFormWidget(false);
    connect(room_, &JsonFormWidget::failed, this,
            [this](const QString &message) { setStatus(message.toStdString(), true); });
    layout->addWidget(room_, 1);

    auto *actions = new QHBoxLayout;
    actions->addWidget(button("Apply audio", [this] { apply(); }));
    toggle_ = button("Edit as JSON", [this] {
        try {
            room_->toggleRaw();
            toggle_->setText(room_->raw() ? "Edit as fields" : "Edit as JSON");
        } catch (const std::exception &failure) {
            setStatus(failure.what(), true);
        }
    });
    actions->addWidget(toggle_);
    actions->addSpacing(16);
    actions->addWidget(new QLabel("While playing"));
    keepAwake_ = new ChoiceBox;
    keepAwake_->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    actions->addWidget(keepAwake_);
    actions->addStretch();
    layout->addLayout(actions);
}

void AudioPage::apply() {
    try {
        const auto channel = [](const QLineEdit *field) {
            const auto value = read(field);
            std::size_t end = 0;
            const int number = std::stoi(value, &end);
            if (end != value.size() || number < 1 || number > 64)
                throw std::invalid_argument("Output channels must be between 1 and 64");
            return std::to_string(number - 1);
        };
        const auto wet = read(wet_);
        auto document = "{\"stream\":{\"sample_rate\":" + read(rate_) +
                        ",\"buffer_frames\":" + read(buffer_) + ",\"left\":" + channel(left_) +
                        ",\"right\":" + channel(right_) + "},\"gain_db\":" + read(gain_) +
                        ",\"wet_db\":" + (wet.empty() ? "null" : wet) + ",\"keep_awake\":" +
                        (keepAwake_->value() == "on" ? "true" : "false");
        const auto room = room_->document();
        if (!room.empty())
            document += ",\"room\":" + room;
        auto driver = port(driver_->value());
        std::optional<std::string> device;
        const auto id = device_->value();
        if (snapshot_ && !id.empty()) {
            const auto &devices = snapshot_->devices;
            const auto found = std::find_if(devices.begin(), devices.end(), [&](const auto &item) {
                return std::to_string(item.index) == id;
            });
            if (found != devices.end()) {
                driver = found->driverName;
                device = found->name;
            }
        }
        post(ApplyAudioSettings{document + "}", std::move(driver), std::move(device)});
    } catch (const std::exception &failure) {
        setStatus(failure.what(), true);
    }
}

void AudioPage::refreshDevices() {
    if (!snapshot_)
        return;
    const auto &s = *snapshot_;
    // A selected driver lists only its own outputs; "System default" lists every output.
    // "Default output" is the selected driver's default, or the system output.
    const auto driver = driver_->value();
    ChoiceBox::Choices devices{{"Default output", ""}};
    std::optional<std::string> saved;
    for (const auto &device : s.devices) {
        if (!driver.empty() && device.driverName != driver)
            continue;
        const auto id = std::to_string(device.index);
        devices.emplace_back(device.name + " (" + device.driverName + ", " +
                                 std::to_string(device.channels) + " ch)",
                             id);
        if (s.device == device.name && (!s.driver || s.driver == device.driverName))
            saved = id;
    }
    device_->setChoices(std::move(devices), saved);
}

void AudioPage::updatePage(const SettingsSnapshot &s) {
    const bool reread = documentChanged(s);
    if (reread) {
        rate_->setText(QString::number(s.audioFormat.sampleRate));
        buffer_->setText(QString::number(s.audioFormat.bufferFrames));
        left_->setText(QString::number(s.audioFormat.left + 1));
        right_->setText(QString::number(s.audioFormat.right + 1));
        gain_->setText(QString::number(s.gainDb));
        wet_->setText(s.wetDb ? QString::number(*s.wetDb) : QString());
    }
    showDocument(s, *room_);
    ChoiceBox::Choices drivers{{"System default", ""}};
    for (const auto &device : s.devices)
        if (std::none_of(drivers.begin(), drivers.end(),
                         [&](const auto &entry) { return entry.second == device.driverName; }))
            drivers.emplace_back(device.driverName, device.driverName);
    if (s.driver && std::none_of(drivers.begin(), drivers.end(),
                                 [&](const auto &entry) { return entry.second == *s.driver; }))
        drivers.emplace_back("Unavailable: " + *s.driver, *s.driver);
    driver_->setChoices(std::move(drivers), s.driver);
    refreshDevices();
    keepAwake_->setChoices({{"Allow sleep (system settings)", "off"},
                            {"Prevent sleep, keep display on", "on"}},
                           std::string(s.keepAwake ? "on" : "off"));
    if (reread) // The controller may have refused the option.
        keepAwake_->select(s.keepAwake ? "on" : "off");
    setStatus(s.status);
}

// --- Organ -------------------------------------------------------------------------

OrganPage::OrganPage(ConsoleController &controller, QWidget *parent)
    : SettingsPageWidget(controller, SettingsPage::Organ, "Organ Settings", parent) {
    auto *layout = new QVBoxLayout(body_);
    layout->setContentsMargins(0, 0, 0, 0);
    auto *top = new QHBoxLayout;
    top->addWidget(button("Load organ...", [this] {
        const auto file = chooseFile(false, "Load organ", "VibeOrgan instruments (*.organ.json)",
                                     "organ.json");
        if (!file.empty())
            post(LoadOrgan{file});
    }));
    top->addSpacing(12);
    top->addWidget(heading("Temperament"));
    temperament_ = new ChoiceBox;
    top->addWidget(temperament_, 1);
    // A temperament takes effect when it is chosen, with the other organ fields.
    connect(temperament_, &QComboBox::activated, this, [this] { apply(); });
    layout->addLayout(top);

    info_ = heading("No organ loaded");
    path_ = new QLabel;
    path_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    layout->addWidget(info_);
    layout->addWidget(path_);
    auto *tuning = new QHBoxLayout;
    tuning->addWidget(heading("A4 pitch (Hz)"));
    pitch_ = new QLineEdit;
    pitch_->setMaximumWidth(120);
    tuning->addWidget(pitch_);
    tuning->addSpacing(16);
    tuning->addWidget(heading("Transpose (semitones)"));
    transpose_ = new QLineEdit;
    transpose_->setMaximumWidth(90);
    tuning->addWidget(transpose_);
    tuning->addStretch();
    layout->addLayout(tuning);
    layout->addWidget(heading("VibeVerb acoustic zones"));
    zones_ = new JsonFormWidget(true);
    connect(zones_, &JsonFormWidget::failed, this,
            [this](const QString &message) { setStatus(message.toStdString(), true); });
    layout->addWidget(zones_, 1);
    auto *actions = new QHBoxLayout;
    actions->addWidget(button("Apply organ", [this] { apply(); }));
    toggle_ = button("Edit as JSON", [this] {
        try {
            zones_->toggleRaw();
            toggle_->setText(zones_->raw() ? "Edit as fields" : "Edit as JSON");
        } catch (const std::exception &failure) {
            setStatus(failure.what(), true);
        }
    });
    actions->addWidget(toggle_);
    actions->addStretch();
    layout->addLayout(actions);
}

void OrganPage::apply() {
    const auto mode = temperament_->value();
    if (mode.empty())
        return;
    try {
        post(ApplyOrganSettings{"{\"a4_hz\":" + read(pitch_) + ",\"transpose\":" +
                                    read(transpose_) + ",\"zones\":" + zones_->document() + "}",
                                std::stoi(mode)});
    } catch (const std::exception &failure) {
        setStatus(failure.what(), true);
    }
}

void OrganPage::updatePage(const SettingsSnapshot &s) {
    if (documentChanged(s)) {
        pitch_->setText(QString::number(s.a4));
        transpose_->setText(QString::number(s.transpose));
    }
    showDocument(s, *zones_);
    ChoiceBox::Choices temperaments;
    for (int i = 0; i < organ::temperamentCount; ++i)
        temperaments.emplace_back(organ::temperamentNames[static_cast<std::size_t>(i)],
                                  std::to_string(i));
    temperament_->setChoices(std::move(temperaments), std::to_string(s.temperament));
    if (documentChanged(s))
        temperament_->select(std::to_string(s.temperament));
    info_->setText(s.organInfo.empty() ? "No organ loaded" : text(s.organInfo));
    path_->setText(text(s.organPath.u8string()));
    setStatus(s.status);
}

// --- Performance -------------------------------------------------------------------

PerformancePage::PerformancePage(ConsoleController &controller, QWidget *parent)
    : SettingsPageWidget(controller, SettingsPage::Performance, "Performance", parent) {
    auto *grid = new QGridLayout(body_);
    grid->setContentsMargins(0, 0, 0, 0);
    constexpr std::array names{"Audio CPU, last second", "Audio CPU since start",
                               "Block time p99, last second", "Maximum block time",
                               "Estimated output latency", "Process memory", "Active notes",
                               "Active pipes", "Pipes in release", "Audio incidents",
                               "State queue overflows", "MIDI input losses"};
    for (std::size_t i = 0; i < names.size(); ++i) {
        auto *panel = new QFrame;
        panel->setFrameShape(QFrame::StyledPanel);
        auto *box = new QVBoxLayout(panel);
        box->addWidget(new QLabel(names[i]));
        auto *meter = new QLabel("-");
        QFont font = meter->font();
        font.setPointSizeF(font.pointSizeF() * 1.6);
        font.setBold(true);
        meter->setFont(font);
        box->addWidget(meter);
        meters_.push_back(meter);
        grid->addWidget(panel, static_cast<int>(i / 3), static_cast<int>(i % 3));
    }
    grid->setRowStretch(static_cast<int>((names.size() + 2) / 3), 1);
}

void PerformancePage::updatePage(const SettingsSnapshot &s) {
    const auto format = [](double number, const char *unit) {
        std::ostringstream value;
        value << std::fixed << std::setprecision(2) << number << unit;
        return value.str();
    };
    const auto &p = s.performance;
    const auto &activity = s.playback;
    std::ostringstream memory;
    memory << std::fixed << std::setprecision(0) << s.memoryMb << " MB";
    const std::array values{format(p.recentCpuPercent, " %"), format(p.cpuPercent, " %"),
                            format(p.recentP99Ms, " ms"), format(p.maximumMs, " ms"),
                            format(p.latencyMs, " ms"), memory.str(),
                            std::to_string(activity.notes), std::to_string(activity.pipes),
                            std::to_string(activity.releasing), std::to_string(p.incidents),
                            std::to_string(activity.overflows), std::to_string(s.midiInputLosses)};
    for (std::size_t i = 0; i < values.size(); ++i)
        meters_[i]->setText(text(values[i]));
    std::ostringstream status;
    if (s.audioRunning)
        status << std::fixed << std::setprecision(2) << "Audio stream running | Last second: p95 "
               << p.recentP95Ms << " ms, maximum " << p.recentMaximumMs << " ms, budget "
               << p.budgetMs << " ms per block";
    else
        status << "Audio stream is stopped";
    setStatus(status.str());
}
}
