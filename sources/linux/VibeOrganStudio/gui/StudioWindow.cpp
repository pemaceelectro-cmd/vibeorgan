// Main layout, commands, shared transport, keyboard audition and live MIDI input
// (studio.tcl and the transport procedures of editors.tcl).
#include "StudioWindow.h"
#include "OrganEngine.h"

#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QProgressBar>
#include <QPushButton>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <filesystem>

namespace studio::gui {
namespace {
const char* const workspaces[] = {"voice", "stop", "organ", "midi"};
const QStringList temperaments = {"Equal",          "Quarter-comma meantone",
                                  "Werckmeister III", "Vallotti",
                                  "Pythagorean",    "Fifth-comma meantone",
                                  "Sixth-comma meantone", "Kirnberger III",
                                  "Kellner",        "Young II",
                                  "Lehman Bach"};

std::string number(double value) {
    return format("%.10g", value);
}

bool contains(const std::vector<std::string>& values, const std::string& value) {
    return std::find(values.begin(), values.end(), value) != values.end();
}

// Computer keys that play the keyboard while it has the focus.
int computerNote(int key) {
    switch (key) {
    case Qt::Key_A: return 60;
    case Qt::Key_W: return 61;
    case Qt::Key_S: return 62;
    case Qt::Key_E: return 63;
    case Qt::Key_D: return 64;
    case Qt::Key_F: return 65;
    case Qt::Key_T: return 66;
    case Qt::Key_G: return 67;
    case Qt::Key_Y: return 68;
    case Qt::Key_H: return 69;
    case Qt::Key_U: return 70;
    case Qt::Key_J: return 71;
    case Qt::Key_K: return 72;
    default: return -1;
    }
}

struct KeyShape {
    int note;
    QRectF rect;
    bool black;
};

// The keys of the keyboard strip, white keys first.
std::vector<KeyShape> keyShapes(int low, int high, double width) {
    static const std::set<int> naturals = {0, 2, 4, 5, 7, 9, 11};
    int first = low, last = high;
    while (!naturals.count(((first % 12) + 12) % 12))
        --first;
    while (!naturals.count(last % 12))
        ++last;
    std::vector<std::pair<int, int>> whites, blacks;
    int index = 0;
    for (int n = first; n <= last; ++n) {
        if (naturals.count(((n % 12) + 12) % 12))
            whites.emplace_back(n, index++);
        else
            blacks.emplace_back(n, index);
    }
    const double kw = width / std::max(1, index);
    std::vector<KeyShape> keys;
    for (auto [n, i] : whites)
        keys.push_back({n, QRectF(i * kw, 0, kw, 67), false});
    for (auto [n, i] : blacks)
        keys.push_back({n, QRectF((i - .31) * kw, 0, .62 * kw, 41), true});
    return keys;
}
}

void applyTheme(QApplication& application) {
    application.setStyle(QStyleFactory::create("Fusion"));
    QPalette palette;
    palette.setColor(QPalette::Window, QColor("#f3f3f3"));
    palette.setColor(QPalette::WindowText, QColor("#1c1c1c"));
    palette.setColor(QPalette::Base, QColor("#ffffff"));
    palette.setColor(QPalette::AlternateBase, QColor("#f3f3f3"));
    palette.setColor(QPalette::Text, QColor("#1c1c1c"));
    palette.setColor(QPalette::Button, QColor("#ffffff"));
    palette.setColor(QPalette::ButtonText, QColor("#1c1c1c"));
    palette.setColor(QPalette::Highlight, QColor("#262626"));
    palette.setColor(QPalette::HighlightedText, QColor("#f2f2f2"));
    palette.setColor(QPalette::ToolTipBase, QColor("#ffffff"));
    palette.setColor(QPalette::ToolTipText, QColor("#1c1c1c"));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor("#8c8c8c"));
    palette.setColor(QPalette::Disabled, QPalette::Text, QColor("#8c8c8c"));
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor("#8c8c8c"));
    application.setPalette(palette);
    application.setStyleSheet(
        "#header { background: #262626; }"
        "#header QLabel { color: #f2f2f2; font-size: 14pt; font-weight: bold; }"
        "#header QPushButton { background: #3c3c3c; color: #f2f2f2; border: 1px solid #555555;"
        " padding: 3px 10px; }"
        "#header QPushButton:hover { background: #4a4a4a; }"
        "#header QPushButton:pressed { background: #5a5a5a; }"
        "QPushButton[primary=\"true\"] { background: #262626; color: #f2f2f2;"
        " border: 1px solid #262626; padding: 3px 10px; }"
        "QPushButton[primary=\"true\"]:hover { background: #454545; }"
        "QPushButton[primary=\"true\"]:disabled { background: #e9e9e9; color: #8c8c8c; }"
        "#transport { background: #262626; }"
        "#transport QLabel, #transport QCheckBox { color: #f2f2f2; background: transparent; }"
        "#transport QCheckBox:disabled { color: #8c8c8c; }"
        "#transportPrimary { background: #f2f2f2; color: #1c1c1c; font-weight: bold;"
        " border: 1px solid #f2f2f2; padding: 3px 10px; }"
        "#transportPrimary:hover { background: #ffffff; }"
        "QLabel[section=\"true\"] { font-weight: bold; color: #3a3a3a; padding: 3px 4px; }"
        "#status { background: #e9e9e9; color: #6a6a6a; padding: 4px 12px; }"
        "QTreeView::item { padding: 3px 2px; }"
        "QToolTip { background: #ffffff; color: #1c1c1c; border: 1px solid #1c1c1c; }");
}

StudioWindow::StudioWindow(Session& session, std::string examples, QWidget* parent)
    : QWidget(parent), session_(session), examples_(std::move(examples)) {
    confirm = [this](const QString& question) {
        return QMessageBox::question(this, "VibeOrgan Studio", question) == QMessageBox::Yes;
    };
    showError = [this](const QString& message) {
        QMessageBox::critical(this, "VibeOrgan Studio", message);
    };
    showInfo = [this](const QString& message) {
        QMessageBox::information(this, "VibeOrgan Studio", message);
    };
    setWindowTitle("VibeOrgan Studio");
    setMinimumSize(760, 540);
    resize(1080, 760);
    for (const char* k : workspaces) {
        wetByWorkspace_[k] = -12;
        dryByWorkspace_[k] = false;
        volumeDb_[k] = std::string(k) == "midi" ? 0 : -6;
    }
    std::string startup;
    try {
        startup = call({"audio_startup_status"});
    } catch (const std::exception&) {
    }

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    buildHeader(layout);

    tabs_ = new QTabWidget;
    const char* titles[] = {"1  Voices", "2  Stops", "3  Organ", "4  MIDI Offline"};
    for (int i = 0; i < 4; ++i) {
        auto* page = new QWidget;
        if (i == 0)
            buildVoice(page);
        else if (i == 1)
            buildStop(page);
        else if (i == 2)
            buildOrgan(page);
        else
            buildMidi(page);
        tabs_->addTab(page, titles[i]);
    }
    auto* tabsBox = new QHBoxLayout;
    tabsBox->setContentsMargins(12, 2, 12, 6);
    tabsBox->addWidget(tabs_);
    layout->addLayout(tabsBox, 1);
    buildTransport(layout);

    wetTimer_ = new QTimer(this);
    wetTimer_->setSingleShot(true);
    connect(wetTimer_, &QTimer::timeout, this, [this] { guard([this] { wetChanged(); }); });

    setStatus(startup.empty() ? "Ready" : startup);
    refreshAll();
    workspaceChanged();
    connect(tabs_, &QTabWidget::currentChanged, this, [this] {
        guard([this] { workspaceChanged(); });
    });
    tabs_->setCurrentIndex(2);
    if (!startup.empty())
        setStatus(startup);

    auto every = [this](int ms, std::function<void()> action) {
        auto* timer = new QTimer(this);
        connect(timer, &QTimer::timeout, this, [this, action] { guard(action); });
        timer->start(ms);
    };
    every(200, [this] { poll(); });
    every(100, [this] { updateAudioMonitor(); });
    every(10, [this] { pollMidiInput(); });
}

StudioWindow::~StudioWindow() {
    for (auto& [key, dialog] : dialogs_)
        if (dialog)
            delete dialog.data();
    try {
        call({"cancel"});
        call({"stop_audio"});
    } catch (const std::exception&) {
    }
}

// --- Commands -------------------------------------------------------------------------------

std::string StudioWindow::call(const std::vector<std::string>& args) {
    if (intercept)
        if (auto answer = intercept(args))
            return *answer;
    return session_.command(args);
}

std::string StudioWindow::safe(const std::vector<std::string>& args) {
    std::string result;
    try {
        result = call(args);
    } catch (const std::exception& error) {
        setStatus(error.what());
        if (showError)
            showError(q(error.what()));
        throw Aborted{};
    }
    if (!result.empty())
        setStatus(result);
    return result;
}

void StudioWindow::guard(const std::function<void()>& action) {
    try {
        action();
    } catch (const Aborted&) {
    } catch (const std::exception& error) {
        setStatus(error.what());
    }
}

QPushButton* StudioWindow::button(QLayout* layout, const QString& text,
                                  std::function<void()> action) {
    auto* b = new QPushButton(text);
    b->setAutoDefault(false);
    connect(b, &QPushButton::clicked, this, [this, action] { guard(action); });
    layout->addWidget(b);
    return b;
}

void StudioWindow::setStatus(const std::string& text) {
    if (statusLine_)
        statusLine_->setText(q(text));
}

QString StudioWindow::status() const {
    return statusLine_ ? statusLine_->text() : QString();
}

std::string StudioWindow::fieldLookup(const std::string& kind, const std::string& path) {
    const auto found = rows(call({"fields", kind, path}));
    return found.empty() || found[0].size() < 3 ? std::string() : found[0][2];
}

std::vector<std::string> StudioWindow::initialDirectory(const std::vector<std::string>& parts) const {
    if (examples_.empty())
        return {};
    auto path = fs::u8path(examples_);
    for (const auto& part : parts)
        path /= fs::u8path(part);
    std::error_code error;
    if (fs::is_directory(path, error))
        return {path.u8string()};
    return {};
}

QString StudioWindow::openFile(const QString& title, const std::vector<std::string>& folder,
                               const QString& filter) {
    const auto start = initialDirectory(folder);
    return QFileDialog::getOpenFileName(this, title, start.empty() ? QString() : q(start[0]),
                                        filter);
}

QStringList StudioWindow::openFiles(const QString& title, const std::vector<std::string>& folder,
                                    const QString& filter) {
    const auto start = initialDirectory(folder);
    return QFileDialog::getOpenFileNames(this, title, start.empty() ? QString() : q(start[0]),
                                         filter);
}

QString StudioWindow::saveFile(const QString& title, const QString& suffix,
                               const QString& filter) {
    auto path = QFileDialog::getSaveFileName(this, title, QString(), filter);
    if (!path.isEmpty() && !path.endsWith(suffix))
        path += suffix;
    return path;
}

bool StudioWindow::confirmReplace(const std::string& kind) {
    try {
        if (call({"dirty", kind}) != "1")
            return true;
    } catch (const std::exception&) {
        return true;
    }
    return confirm(q("Discard unsaved " + kind + " changes?"));
}

Dialog* StudioWindow::dialog(const std::string& key, const QString& title, int width, int height,
                             bool modal) {
    destroyDialog(key);
    auto* d = new Dialog(this);
    d->setWindowTitle(title);
    d->resize(width, height);
    if (modal)
        d->setWindowModality(Qt::ApplicationModal);
    dialogs_[key] = d;
    return d;
}

QWidget* StudioWindow::existing(const std::string& key) const {
    const auto found = dialogs_.find(key);
    return found == dialogs_.end() ? nullptr : found->second.data();
}

void StudioWindow::destroyDialog(const std::string& key) {
    const auto found = dialogs_.find(key);
    if (found == dialogs_.end())
        return;
    // The dialog may be closed from one of its own buttons: delete it from the event loop.
    if (auto* d = found->second.data()) {
        d->closing = nullptr;
        d->hide();
        d->deleteLater();
    }
    dialogs_.erase(found);
}

// --- Main layout ----------------------------------------------------------------------------

void StudioWindow::buildHeader(QLayout* layout) {
    auto* head = new QFrame;
    head->setObjectName("header");
    auto* row = new QHBoxLayout(head);
    row->setContentsMargins(12, 7, 12, 7);
    row->addWidget(new QLabel("VibeOrgan Studio"));
    row->addStretch(1);
    button(row, "MIDI input", [this] { midiInputDialog(); });
    row->addSpacing(6);
    button(row, "Audio settings", [this] { audioDialog(); });
    layout->addWidget(head);
}

void StudioWindow::buildTransport(QVBoxLayout* layout) {
    auto* divider = new QFrame;
    divider->setFrameShape(QFrame::HLine);
    divider->setFrameShadow(QFrame::Sunken);
    auto* box = new QVBoxLayout;
    box->setContentsMargins(12, 0, 12, 0);
    box->setSpacing(0);
    box->addWidget(divider);

    auto* audio = new QHBoxLayout;
    audio->setContentsMargins(0, 3, 0, 4);
    audio->setSpacing(6);
    button(audio, "Prepare audio", [this] { prepare(); });
    button(audio, "Stop", [this] { halt(); });
    audio->addSpacing(8);
    divisionLabel_ = new QLabel("Division");
    audio->addWidget(divisionLabel_);
    audioDivision_ = new QComboBox;
    audioDivision_->setMinimumContentsLength(9);
    audio->addWidget(audioDivision_);
    connect(audioDivision_, qOverload<int>(&QComboBox::activated), this,
            [this] { guard([this] { keyboardDivisionChanged(); }); });
    audio->addWidget(new QLabel("Threads"));
    workers_ = new Entry(QString::number(organ::Engine::defaultWorkerCount()), 3);
    audio->addWidget(workers_);
    audio->addWidget(new QLabel("A4 (Hz)"));
    a4_ = new Entry("440", 5);
    audio->addWidget(a4_);
    temperament_ = new QComboBox;
    temperament_->addItems(temperaments);
    audio->addWidget(temperament_);
    audio->addStretch(1);
    box->addLayout(audio);

    auto* transport = new QFrame;
    transport->setObjectName("transport");
    auto* grid = new QGridLayout(transport);
    grid->setContentsMargins(6, 4, 6, 4);
    playButton_ = new QPushButton("Play / release");
    playButton_->setObjectName("transportPrimary");
    connect(playButton_, &QPushButton::clicked, this, [this] { guard([this] { playSelected(); }); });
    audition_ = new QCheckBox("Audition");
    audition_->setChecked(true);
    connect(audition_, &QCheckBox::toggled, this, [this](bool on) {
        if (!on)
            guard([this] {
                releaseMidi();
                releaseKeys();
            });
    });
    dry_ = new QCheckBox("Dry");
    if (auto* voiceDry = findChild<QCheckBox*>("voiceDry"))
        connect(dry_, &QCheckBox::toggled, voiceDry, [voiceDry](bool on) {
            const QSignalBlocker blocker(voiceDry);
            voiceDry->setChecked(on);
        });
    connect(dry_, &QCheckBox::clicked, this, [this] { guard([this] { wetChanged(); }); });
    auto* monitor = new QPushButton("Monitor");
    connect(monitor, &QPushButton::clicked, this, [this] { guard([this] { scopeDialog(); }); });
    level_ = new QLabel(q(meterText_));
    auto* top = new QHBoxLayout;
    top->addWidget(playButton_);
    top->addWidget(audition_);
    top->addWidget(dry_);
    top->addWidget(monitor);
    top->addStretch(1);
    top->addWidget(level_);
    grid->addLayout(top, 0, 0, 1, 7);
    grid->addWidget(new QLabel("Volume"), 1, 0);
    volume_ = new ValueSlider(-80, 24);
    grid->addWidget(volume_, 1, 1);
    volumeValue_ = new QLabel;
    volumeValue_->setMinimumWidth(70);
    grid->addWidget(volumeValue_, 1, 2);
    grid->addWidget(new QLabel("Wet/Dry"), 1, 3);
    wet_ = new ValueSlider(-80, 24);
    wet_->setNumber(wetDb_);
    wet_->moved = [this](double v) { guard([this, v] { wetSliderChanged(v); }); };
    volume_->moved = [this](double v) {
        guard([this, v] { volumeChanged(currentWorkspace(), v); });
    };
    grid->addWidget(wet_, 1, 4);
    wetValue_ = new QLabel("-12.0 dB");
    wetValue_->setMinimumWidth(70);
    grid->addWidget(wetValue_, 1, 5);
    roomDefault_ = new QPushButton("Room default");
    connect(roomDefault_, &QPushButton::clicked, this, [this] { guard([this] { resetWet(); }); });
    grid->addWidget(roomDefault_, 1, 6);
    grid->setColumnStretch(1, 1);
    grid->setColumnStretch(4, 1);
    box->addWidget(transport);

    keyboard_ = new Sketch;
    keyboard_->background = QColor("#f3f3f3");
    keyboard_->setFixedHeight(69);
    keyboard_->setFocusPolicy(Qt::StrongFocus);
    keyboard_->paint = [this](QPainter& p) { paintKeyboard(p); };
    keyboard_->press = [this](QMouseEvent* e) { guard([this, e] { keyboardPress(e); }); };
    keyboard_->key = [this](QKeyEvent* e, bool down) {
        guard([this, e, down] { keyboardKey(e, down); });
    };
    keyboard_->focusLost = [this] { computerKeys_.clear(); };
    box->addWidget(keyboard_);
    layout->addLayout(box);

    statusLine_ = new QLabel;
    statusLine_->setObjectName("status");
    statusLine_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto* statusBox = new QVBoxLayout;
    statusBox->setContentsMargins(0, 6, 0, 0);
    statusBox->addWidget(statusLine_);
    layout->addLayout(statusBox);
}

std::string StudioWindow::currentWorkspace() const {
    const int index = tabs_ ? tabs_->currentIndex() : 0;
    return workspaces[std::clamp(index, 0, 3)];
}

void StudioWindow::selectWorkspace(const std::string& workspace) {
    for (int i = 0; i < 4; ++i)
        if (workspace == workspaces[i])
            tabs_->setCurrentIndex(i);
}

void StudioWindow::workspaceChanged() {
    const auto k = currentWorkspace();
    if (!lastWorkspace_.empty() && lastWorkspace_ != k) {
        wetByWorkspace_[lastWorkspace_] = wetDb_;
        dryByWorkspace_[lastWorkspace_] = dry_->isChecked();
    }
    if (lastWorkspace_ != k) {
        wetDb_ = wetByWorkspace_[k];
        wet_->setNumber(wetDb_);
        dry_->setChecked(dryByWorkspace_[k]);
    }
    wetTimer_->stop();
    const auto previous = lastWorkspace_;
    lastWorkspace_ = k;
    volume_->setNumber(volumeDb_[k]);
    volumeValue_->setText(q(format("%.1f", volumeDb_[k]) + " dB"));
    if (k == "midi") {
        divisionLabel_->setText("Keyboard division");
        refreshMidiKeyboard();
        syncMidiWet();
        playButton_->hide();
        dry_->setEnabled(false);
    } else {
        if (previous == "midi") {
            divisionLabel_->setText("Division");
            setAudioDivisions({}, "");
        }
        showWet(wetDb_);
        playButton_->show();
        wet_->setEnabled(true);
        roomDefault_->setEnabled(true);
        dry_->setEnabled(true);
    }
    invalidate();
    if (existing("monitor"))
        refreshScopeDiagnostics();
}

void StudioWindow::closeEvent(QCloseEvent* event) {
    for (const char* k : workspaces) {
        if (!confirmReplace(k)) {
            event->ignore();
            return;
        }
    }
    try {
        call({"cancel"});
    } catch (const std::exception&) {
    }
    halt();
    event->accept();
}

// --- Refresh --------------------------------------------------------------------------------

void StudioWindow::refreshAll() {
    refreshVoice();
    refreshStop();
    refreshOrgan();
    refreshMidi();
    refreshMidiRegistration();
}

void StudioWindow::halt() {
    try {
        call({"stop_audio"});
    } catch (const std::exception&) {
    }
    syncMidiTransport();
    audioReady_ = false;
    pressed_.clear();
    midiHeld_.clear();
    midiSustain_.clear();
    meterText_ = "Peak -inf dBFS";
    level_->setText(q(meterText_));
    clearScope();
    keyboard_->update();
}

// --- Keyboard and audition ------------------------------------------------------------------

std::string StudioWindow::audioDivisionValue() const {
    return s(audioDivision_->currentText());
}

void StudioWindow::setAudioDivisions(const std::vector<std::string>& values,
                                     const std::string& current) {
    const QSignalBlocker blocker(audioDivision_);
    audioDivision_->clear();
    for (const auto& value : values)
        audioDivision_->addItem(q(value));
    audioDivision_->setCurrentIndex(audioDivision_->findText(q(current)));
}

void StudioWindow::prepare() {
    const auto k = currentWorkspace();
    if (k == "midi" && midiKeyboardBusy())
        return;
    halt();
    const int t = std::max(0, temperament_->currentIndex());
    audioDivisions_ = items(safe({"prepare", k, s(workers_->text()), number(wetDb_),
                                  number(volumeDb_[k]), s(a4_->text()), std::to_string(t),
                                  dry_->isChecked() ? "1" : "0"}));
    std::string division = audioDivisions_.empty() ? std::string() : audioDivisions_[0];
    if (k == "stop") {
        division = call({"json", "stop", "division_id"});
        division.erase(std::remove(division.begin(), division.end(), '"'), division.end());
    } else if (k == "organ") {
        division = divisionValue();
    } else if (k == "midi") {
        division = midiKeyboardDivision_;
    }
    if (!contains(audioDivisions_, division))
        division = audioDivisions_.empty() ? std::string() : audioDivisions_[0];
    setAudioDivisions(audioDivisions_, division);
    if (k == "midi")
        midiKeyboardDivision_ = division;
    audioReady_ = true;
    preparedWorkspace_ = k;
    setStatus("Audio ready | click or play keyboard");
}

bool StudioWindow::midiKeyboardBusy() {
    if (call({"midi_playing"}) != "1")
        return false;
    setStatus("Stop MIDI playback to audition the keyboard.");
    return true;
}

void StudioWindow::refreshMidiKeyboard() {
    const auto divisions = items(call({"midi_keyboard_divisions"}));
    if (!contains(divisions, midiKeyboardDivision_))
        midiKeyboardDivision_ = divisions.empty() ? std::string() : divisions[0];
    setAudioDivisions(divisions, midiKeyboardDivision_);
    keyboard_->update();
}

void StudioWindow::keyboardDivisionChanged() {
    releaseMidi();
    releaseKeys();
    if (currentWorkspace() == "midi")
        midiKeyboardDivision_ = audioDivisionValue();
    keyboard_->update();
}

std::pair<int, int> StudioWindow::keyboardCompass() {
    const auto workspace = currentWorkspace();
    try {
        std::vector<std::string> keys;
        if (workspace == "midi")
            keys = items(call({"organ_compass", midiKeyboardDivision_, "midi"}));
        else if (workspace == "organ")
            keys = items(call({"organ_compass",
                               audioReady_ ? audioDivisionValue() : divisionValue()}));
        if (keys.size() == 2)
            return {std::stoi(keys[0]), std::stoi(keys[1])};
    } catch (const std::exception&) {
    }
    return {36, 96};
}

void StudioWindow::note(int n, bool on) {
    const auto workspace = currentWorkspace();
    if (on && workspace == "midi" && midiKeyboardBusy())
        return;
    if (on && (workspace == "organ" || workspace == "midi")) {
        const auto [low, high] = keyboardCompass();
        if (n < low || n > high)
            return;
    }
    if (on) {
        selectedNote_ = n;
        if (workspace == "voice") {
            voiceNote_->setText(QString::number(n));
            refreshVoice();
        }
        if (workspace == "stop")
            stopKeySelected(n);
        if (!audition_->isChecked())
            return;
    }
    if (!audioReady_) {
        if (!on)
            return;
        prepare();
    }
    const auto found = std::find(audioDivisions_.begin(), audioDivisions_.end(),
                                 audioDivisionValue());
    if (found == audioDivisions_.end())
        return;
    const int d = static_cast<int>(found - audioDivisions_.begin());
    const bool down = std::find(pressed_.begin(), pressed_.end(), n) != pressed_.end();
    if (on && !down) {
        clearScope();
        safe({"note", std::to_string(d), std::to_string(n), "1"});
        pressedDivision_ = d;
        pressed_.push_back(n);
    }
    if (!on && down) {
        safe({"note", std::to_string(pressedDivision_), std::to_string(n), "0"});
        pressed_.erase(std::remove(pressed_.begin(), pressed_.end(), n), pressed_.end());
    }
    keyboard_->update();
    syncVoicePlayButton();
}

void StudioWindow::toggleNote(int n) {
    note(n, std::find(pressed_.begin(), pressed_.end(), n) == pressed_.end());
}

void StudioWindow::paintKeyboard(QPainter& p) {
    std::set<int> sounding(pressed_.begin(), pressed_.end());
    for (const auto& [key, state] : midiHeld_)
        sounding.insert(key.second);
    const auto [low, high] = keyboardCompass();
    p.setRenderHint(QPainter::Antialiasing, false);
    QFont small = p.font();
    small.setPointSize(8);
    p.setFont(small);
    for (const auto& key : keyShapes(low, high, keyboard_->width() - 1)) {
        const bool on = sounding.count(key.note) > 0;
        if (key.black) {
            p.setPen(QColor("#141414"));
            p.setBrush(QColor(on ? "#707070" : "#252525"));
            p.drawRect(key.rect);
        } else {
            p.setPen(QColor("#a8a8a8"));
            p.setBrush(QColor(on ? "#9a9a9a"
                               : key.note < low || key.note > high ? "#d6d6d6" : "#ffffff"));
            p.drawRect(key.rect);
            if (key.note % 12 == 0) {
                p.setPen(QColor("#1c1c1c"));
                p.drawText(QRectF(key.rect.left(), 50, key.rect.width(), 16), Qt::AlignCenter,
                           QString("C%1").arg(key.note / 12 - 1));
            }
        }
    }
}

void StudioWindow::keyboardPress(QMouseEvent* event) {
    keyboard_->setFocus();
    if (event->button() != Qt::LeftButton)
        return;
    const auto [low, high] = keyboardCompass();
    const auto keys = keyShapes(low, high, keyboard_->width() - 1);
    // Black keys lie above the white ones.
    for (auto it = keys.rbegin(); it != keys.rend(); ++it) {
        if (it->rect.contains(event->position())) {
            if (it->note >= low && it->note <= high)
                toggleNote(it->note);
            return;
        }
    }
}

void StudioWindow::keyboardKey(QKeyEvent* event, bool down) {
    const int n = computerNote(event->key());
    if (n < 0 || event->isAutoRepeat())
        return;
    if (!down) {
        computerKeys_.erase(n);
        return;
    }
    if (computerKeys_.count(n))
        return;
    computerKeys_.insert(n);
    toggleNote(n);
}

void StudioWindow::releaseKeys() {
    if (audioReady_)
        for (int n : pressed_)
            call({"note", std::to_string(pressedDivision_), std::to_string(n), "0"});
    pressed_.clear();
    keyboard_->update();
    syncVoicePlayButton();
}

void StudioWindow::playSelected() {
    if (!pressed_.empty()) {
        releaseKeys();
        return;
    }
    if (currentWorkspace() == "midi") {
        toggleMidiPlayback();
        return;
    }
    const int n = currentWorkspace() == "voice" ? voiceNote_->text().toInt() : selectedNote_;
    audition_->setChecked(true);
    note(n, true);
}

void StudioWindow::volumeChanged(const std::string& workspace, double value) {
    volumeDb_[workspace] = value;
    volumeValue_->setText(q(format("%.1f", value) + " dB"));
    call({"audio_gain", workspace, number(value)});
}

void StudioWindow::wetChanged() {
    if (audioReady_)
        safe({"audio_wet", number(wetDb_), dry_->isChecked() ? "1" : "0"});
}

void StudioWindow::showWet(double value) {
    wetDb_ = value;
    wet_->setNumber(value);
    wetValue_->setText(q(format("%.1f", value) + " dB"));
}

void StudioWindow::wetSliderChanged(double value) {
    const auto db = format("%.1f", value);
    wetDb_ = value;
    wetValue_->setText(q(db + " dB"));
    if (currentWorkspace() == "midi")
        call({"midi_wet", db});
    else if (audioReady_ && !wetTimer_->isActive())
        wetTimer_->start(20);
}

void StudioWindow::resetWet() {
    if (currentWorkspace() == "midi") {
        resetMidiKeyboardAudio();
        call({"midi_wet", "auto"});
        syncMidiWet();
        return;
    }
    const double mix = toNumber(fieldLookup("organ", "/acoustics/room/wet"));
    double wet;
    if (mix <= 0)
        wet = -80;
    else if (mix >= 1)
        wet = 24;
    else
        wet = std::clamp(20 * std::log10(std::tan(M_PI * mix / 2)), -80., 24.);
    showWet(wet);
    wetChanged();
}

void StudioWindow::syncMidiWet() {
    const auto value = call({"midi_wet"});
    if (isNumber(value) && toNumber(value) >= -80 && toNumber(value) <= 24) {
        showWet(toNumber(value));
    } else {
        wetDb_ = -12;
        wet_->setNumber(-12);
        wetValue_->setText(value == "auto" ? "Auto" : "-12.0 dB");
    }
    wet_->setEnabled(!value.empty());
    roomDefault_->setEnabled(!value.empty());
}

// --- Live MIDI input ------------------------------------------------------------------------

void StudioWindow::midiInputDialog() {
    if (auto* open = existing("midiInput")) {
        open->raise();
        open->activateWindow();
        return;
    }
    auto* d = dialog("midiInput", "MIDI input", 520, 320);
    auto* layout = new QVBoxLayout(d);
    midiInputTable_ = table({"ID", "Device"}, {60, 380});
    layout->addWidget(midiInputTable_, 1);
    auto* actions = new QHBoxLayout;
    actions->addWidget(new QLabel("Channel"));
    auto* channel = new QComboBox;
    channel->addItem("All");
    for (int i = 1; i <= 16; ++i)
        channel->addItem(QString::number(i));
    channel->setCurrentText(q(midiChannel_));
    actions->addWidget(channel);
    auto refresh = [this] {
        fill(midiInputTable_, rows(call({"midi_inputs"})));
        for (int i = 0; i < midiInputTable_->topLevelItemCount(); ++i)
            if (values(midiInputTable_, i).at(0) == std::to_string(midiDevice_))
                select(midiInputTable_, i);
    };
    button(actions, "Apply", [this, channel] {
        const auto row = values(midiInputTable_, selected(midiInputTable_));
        midiDevice_ = std::stoi(safe({"midi_input", row.at(0)}));
        midiChannel_ = s(channel->currentText());
        releaseMidi();
        setStatus("MIDI input: " + row.at(1));
        destroyDialog("midiInput");
    });
    button(actions, "Refresh", refresh);
    button(actions, "Close", [this] { destroyDialog("midiInput"); });
    actions->addStretch(1);
    layout->addLayout(actions);
    refresh();
    d->show();
}

void StudioWindow::releaseMidiKey(std::pair<int, int> key) {
    const auto found = midiHeld_.find(key);
    if (found == midiHeld_.end())
        return;
    const int division = found->second.first;
    midiHeld_.erase(found);
    if (audioReady_)
        call({"note", std::to_string(division), std::to_string(key.second), "0"});
}

void StudioWindow::releaseMidi(int channel) {
    std::vector<std::pair<int, int>> keys;
    for (const auto& [key, state] : midiHeld_)
        if (channel < 0 || key.first == channel)
            keys.push_back(key);
    for (const auto& key : keys)
        releaseMidiKey(key);
    if (channel < 0)
        midiSustain_.clear();
    else
        midiSustain_.erase(channel);
    keyboard_->update();
}

void StudioWindow::midiInputEvent(int message) {
    if (message < 0) {
        releaseMidi();
        return;
    }
    if (!audition_->isChecked())
        return;
    if (currentWorkspace() == "midi" && call({"midi_playing"}) == "1")
        return;
    const int channel = (message & 15) + 1;
    if (midiChannel_ != "All" && std::to_string(channel) != midiChannel_)
        return;
    const int type = message & 240;
    const int n = (message >> 8) & 127;
    const int value = (message >> 16) & 127;
    const std::pair<int, int> key{channel, n};
    if (type == 144 && value != 0) {
        if (!audioReady_) {
            const auto sustain = midiSustain_;
            prepare();
            midiSustain_ = sustain;
        }
        const auto found = std::find(audioDivisions_.begin(), audioDivisions_.end(),
                                     audioDivisionValue());
        if (found == audioDivisions_.end())
            return;
        const int division = static_cast<int>(found - audioDivisions_.begin());
        if (const auto held = midiHeld_.find(key); held != midiHeld_.end()) {
            if (held->second.second)
                return;
            releaseMidiKey(key);
        }
        call({"note", std::to_string(division), std::to_string(n), "1"});
        midiHeld_[key] = {division, true};
    } else if (type == 128 || type == 144) {
        const auto held = midiHeld_.find(key);
        if (held == midiHeld_.end())
            return;
        if (midiSustain_.count(channel))
            held->second.second = false;
        else
            releaseMidiKey(key);
    } else if (type == 176) {
        if (n == 120 || n == 123)
            releaseMidi(channel);
        if (n == 64 || n == 121) {
            if (n == 64 && value >= 64) {
                midiSustain_.insert(channel);
            } else {
                midiSustain_.erase(channel);
                std::vector<std::pair<int, int>> released;
                for (const auto& [heldKey, state] : midiHeld_)
                    if (heldKey.first == channel && !state.second)
                        released.push_back(heldKey);
                for (const auto& heldKey : released)
                    releaseMidiKey(heldKey);
            }
        }
    }
}

void StudioWindow::pollMidiInput() {
    if (midiDevice_ < 0)
        return;
    try {
        const auto messages = items(call({"midi_input_poll"}));
        for (const auto& message : messages)
            midiInputEvent(std::stoi(message));
        if (!messages.empty())
            keyboard_->update();
    } catch (const Aborted&) {
        halt();
    } catch (const std::exception& error) {
        halt();
        setStatus(error.what());
    }
}

// --- Background jobs ------------------------------------------------------------------------

void StudioWindow::poll() {
    const auto result = call({"poll"});
    if (!result.empty())
        setStatus(result);
    syncMidiTransport();
    if (auto* d = existing("calibration")) {
        const auto state = items(call({"calibration_state"}));
        const int progress = state.empty() ? 0 : std::stoi(state[0]);
        const std::string phase = state.size() > 1 ? state[1] : "idle";
        auto* text = d->findChild<QLabel*>("calibrationText");
        d->findChild<QProgressBar*>("calibrationProgress")->setValue(progress);
        if (phase == "ready" && !calibrationReady_) {
            const auto report = items(call({"calibration_report"}));
            text->setText(q(report.at(0) + " verified within ±1 cent; " + report.at(1) +
                            " failed; " + report.at(2) + " excluded; " + report.at(4) +
                            " interpolated (not verified); " + report.at(5) +
                            " untouched. Full mode is required to verify every note."));
            fill(calibrationTable_, rows(report.at(3)));
            d->findChild<QPushButton*>("calibrationCancel")->setEnabled(false);
            d->findChild<QPushButton*>("calibrationApply")->setEnabled(true);
            d->findChild<QPushButton*>("calibrationDiscard")->setEnabled(true);
            calibrationReady_ = true;
            static_cast<Dialog*>(d)->closing = [this] {
                // Not from inside this handler: closing the dialog replaces it.
                QTimer::singleShot(0, this, [this] {
                    guard([this] {
                        safe({"calibration_discard"});
                        closeCalibration();
                    });
                });
                return false;
            };
        } else if (phase == "idle") {
            closeCalibration();
        }
        if (phase == "running")
            text->setText(q("Measuring MIDI bank: " + std::to_string(progress) + " / 128"));
    }
    try {
        midiProgress_->setValue(std::stoi(call({"render_progress"})));
    } catch (const std::exception&) {
    }
}
}
