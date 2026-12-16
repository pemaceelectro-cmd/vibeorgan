// Live waveform monitor and tuner, bank calibration and audio output (editors.tcl and
// studio.tcl). The dry trigger and the three traces share the same native sample timeline;
// normalization affects the display coordinates only.
#include "StudioWindow.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

namespace studio::gui {
namespace {
std::string noteName(double f) {
    static const char* names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    const long n = std::lround(69 + 12 * std::log2(f / 440.));
    return std::string(names[((n % 12) + 12) % 12]) +
           std::to_string(static_cast<long>(std::floor(n / 12.)) - 1);
}

std::vector<double> numbers(const std::string& list) {
    std::vector<double> out;
    for (const auto& x : items(list))
        out.push_back(toNumber(x));
    return out;
}
}

void StudioWindow::refreshScopeDiagnostics() {
    scopeDiagnostics_.clear();
    if (currentWorkspace() == "voice") {
        try {
            scopeDiagnostics_ = call({"voice_diagnostics", s(voiceNote_->text())});
        } catch (const std::exception&) {
        }
    }
    if (voiceDiagnostics_)
        voiceDiagnostics_->setText(q(scopeDiagnostics_));
    if (auto* d = existing("monitor"))
        d->findChild<QLabel*>("diagnostics")->setText(q(scopeDiagnostics_));
}

void StudioWindow::scopeDialog() {
    if (auto* open = existing("monitor")) {
        open->raise();
        return;
    }
    auto* d = dialog("monitor", "Waveform and tuner", 670, 350);
    auto* layout = new QVBoxLayout(d);
    auto* top = new QHBoxLayout;
    layout->addLayout(top);
    top->addWidget(new QLabel("Waveform source"));
    auto* mode = new QComboBox;
    mode->addItems({"Dry", "Wet / Left", "Wet / Right", "Wet / Stereo"});
    mode->setCurrentText(q(scopeMode_));
    top->addWidget(mode);
    auto* normalize = new QCheckBox("Normalize amplitude");
    normalize->setChecked(scopeNormalize_);
    top->addWidget(normalize);
    top->addStretch(1);
    auto label = [&](const char* name) {
        auto* l = new QLabel;
        l->setObjectName(name);
        l->setWordWrap(true);
        layout->addWidget(l);
        return l;
    };
    label("tuner");
    label("diagnostics");
    auto* plot = new Sketch;
    plot->setObjectName("plot");
    plot->background = QColor("#181818");
    plot->paint = [this, plot](QPainter& p) { drawScope(p, plot->size()); };
    layout->addWidget(plot, 1);
    label("info");
    label("peak")->setText(q(meterText_));
    // The window and the embedded monitor of the Voices tab share the source and scaling.
    connect(mode, &QComboBox::currentTextChanged, d, [this, plot](const QString& text) {
        voiceScopeMode_->setCurrentText(text);
        scopeMode_ = s(text);
        updateScopeText();
        plot->update();
    });
    connect(normalize, &QCheckBox::toggled, d, [this, plot](bool on) {
        voiceScopeNormalize_->setChecked(on);
        scopeNormalize_ = on;
        updateScopeText();
        plot->update();
    });
    refreshScopeDiagnostics();
    updateScopeText();
    d->show();
}

void StudioWindow::clearScope() {
    scopeData_.clear();
    scopeInfo_ = "Start playback";
    scopeTuner_ = "Tuner: —";
    updateScopeText();
    if (auto* d = existing("monitor"))
        d->findChild<Sketch*>("plot")->update();
    if (scopeView_ == ScopeView::Live)
        scopeView_ = ScopeView::None;
    if (voiceScope_)
        voiceScope_->update();
}

void StudioWindow::updateScopeText() {
    if (scopeData_.size() >= 11) {
        const auto& a = scopeData_;
        const double measured = toNumber(a[7]), target = toNumber(a[8]);
        const bool hasDry = a[9] == "1", settled = a[10] == "1", locked = a[6] == "1";
        if (target > 0 && measured > 0) {
            char text[200];
            std::snprintf(text, sizeof(text),
                          "Tuner: %s | %.5f Hz | %+.2f cents relative to target",
                          noteName(measured).c_str(), measured,
                          1200 * std::log2(measured / target));
            scopeTuner_ = text;
        } else if (target > 0 && !settled) {
            scopeTuner_ = "Tuner: settling…";
        } else if (target > 0) {
            scopeTuner_ = "Tuner: signal unstable, non-periodic or too weak";
        } else {
            scopeTuner_ = "Tuner: single-note Voice Editor audition required";
        }
        if (scopeMode_ == "Dry" && !hasDry) {
            scopeInfo_ = "Dry signal unavailable for rendered MIDI preview";
        } else if (items(a[4]).size() < 2) {
            scopeInfo_ = "Collecting waveform…";
        } else {
            double actual = 0;
            for (int column : {1, 2, 3}) {
                const bool shown = (column == 3 && scopeMode_ == "Dry") ||
                                   (column == 1 && scopeMode_ != "Dry" &&
                                    scopeMode_ != "Wet / Right") ||
                                   (column == 2 && (scopeMode_ == "Wet / Right" ||
                                                    scopeMode_ == "Wet / Stereo"));
                if (shown)
                    for (double v : numbers(a[column]))
                        actual = std::max(actual, std::abs(v));
            }
            const std::string pitch = locked ? format("%.2f Hz (dry pitch)", measured)
                                             : "Unlocked — display span only";
            const std::string db = actual > 0 ? format("%.1f", 20 * std::log10(actual)) : "-inf";
            scopeInfo_ = scopeMode_ + " | " + pitch + " | " +
                         (scopeNormalize_ ? "Normalized" : "Absolute") + " | actual peak: " + db +
                         " dBFS | time: ms";
            if (scopeMode_ == "Wet / Stereo")
                scopeInfo_ += " | L: solid, R: dashed";
        }
    }
    if (voiceTuner_) {
        voiceTuner_->setText(q(scopeTuner_));
        voiceScopeInfo_->setText(q(scopeInfo_));
    }
    auto* d = existing("monitor");
    if (!d)
        return;
    d->findChild<QLabel*>("tuner")->setText(q(scopeTuner_));
    d->findChild<QLabel*>("info")->setText(q(scopeInfo_));
    d->findChild<QLabel*>("peak")->setText(q(meterText_));
}

void StudioWindow::drawScope(QPainter& p, QSize size) {
    if (scopeData_.size() < 11)
        return;
    const auto& a = scopeData_;
    if (scopeMode_ == "Dry" && a[9] != "1")
        return;
    const auto positions = numbers(a[4]);
    if (positions.size() < 2)
        return;
    const double w = size.width(), h = size.height();
    if (w < 60 || h < 30)
        return;
    const double l = 48, r = w - 12, t = 12, b = h - 25;
    struct Trace {
        std::vector<double> values;
        QColor color;
        bool dashed;
    };
    std::vector<Trace> traces;
    if (scopeMode_ == "Dry")
        traces.push_back({numbers(a[3]), QColor("#eeeeee"), false});
    else if (scopeMode_ == "Wet / Left")
        traces.push_back({numbers(a[1]), QColor("#eeeeee"), false});
    else if (scopeMode_ == "Wet / Right")
        traces.push_back({numbers(a[2]), QColor("#b3b3b3"), false});
    else
        traces = {{numbers(a[1]), QColor("#eeeeee"), false},
                  {numbers(a[2]), QColor("#b3b3b3"), true}};
    double actual = 0;
    for (const auto& trace : traces)
        for (double v : trace.values)
            actual = std::max(actual, std::abs(v));
    const double scale = scopeNormalize_ && actual > 0 ? actual : std::max(1., actual);
    const double axis = scopeNormalize_ ? 1. : scale;
    const double span = toNumber(a[5]);
    p.setRenderHint(QPainter::Antialiasing, false);
    for (double fraction : {-1., -.5, 0., .5, 1.}) {
        const double y = t + (1 - fraction) * (b - t) / 2;
        p.setPen(QColor(fraction == 0 ? "#626262" : "#353535"));
        p.drawLine(QPointF(l, y), QPointF(r, y));
        p.setPen(QColor("#c0c0c0"));
        p.drawText(QRectF(0, y - 8, l - 6, 16), Qt::AlignRight | Qt::AlignVCenter,
                   q(format("%.2g", fraction * axis)));
    }
    for (int i = 0; i < 4; ++i) {
        const double x = l + i * (r - l) / 3;
        p.setPen(QPen(QColor("#414141"), 1, Qt::DashLine));
        p.drawLine(QPointF(x, t), QPointF(x, b));
        p.setPen(QColor("#c0c0c0"));
        p.drawText(QRectF(x - 40, b + 3, 80, 16), Qt::AlignHCenter | Qt::AlignTop,
                   q(format("%.3f", span * i / 3)));
    }
    p.setRenderHint(QPainter::Antialiasing);
    for (const auto& trace : traces) {
        QPainterPath path;
        for (std::size_t i = 0; i < positions.size() && i < trace.values.size(); ++i) {
            const QPointF point(l + positions[i] * (r - l),
                                t + (1 - trace.values[i] / scale) * (b - t) / 2);
            if (i == 0)
                path.moveTo(point);
            else
                path.lineTo(point);
        }
        p.setPen(QPen(trace.color, 1, trace.dashed ? Qt::DashLine : Qt::SolidLine));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

void StudioWindow::updateAudioMonitor() {
    // The Voices tab shows the waveform and tuner beside the parameters, as in the Python
    // Studio; the Monitor window shows the same view for the other workspaces.
    const bool active = existing("monitor") != nullptr;
    const bool embedded = audioReady_ && currentWorkspace() == "voice";
    std::string reply;
    try {
        reply = call({"audio_monitor", active || embedded ? "waveform" : "meter"});
    } catch (const std::exception&) {
        return;
    }
    if (reply.empty())
        return;
    const auto a = items(reply);
    const double peak = toNumber(a.at(0));
    meterText_ = peak > 0 ? format("Peak %.1f dBFS", 20 * std::log10(peak)) +
                                (peak > 1 ? " — clipping" : "")
                          : "Peak -inf dBFS";
    level_->setText(q(meterText_));
    if (!active && !embedded)
        return;
    scopeData_ = a;
    updateScopeText();
    if (active)
        existing("monitor")->findChild<Sketch*>("plot")->update();
    if (embedded && a.size() >= 11 && items(a[4]).size() >= 2) {
        scopeView_ = ScopeView::Live;
        voiceScope_->update();
    }
}

// --- Bank calibration -----------------------------------------------------------------------

void StudioWindow::tuneBank(const std::string& mode) {
    if (existing("calibration"))
        return;
    halt();
    safe({"voice_tune_bank", mode});
    calibrationReady_ = false;
    auto* d = dialog("calibration", q("Tune bank — " + mode), 510, 420, true);
    auto* layout = new QVBoxLayout(d);
    auto* text = new QLabel("Measuring at A440, nominal pressure...");
    text->setObjectName("calibrationText");
    text->setWordWrap(true);
    layout->addWidget(text);
    auto* progress = new QProgressBar;
    progress->setObjectName("calibrationProgress");
    progress->setRange(0, 128);
    layout->addWidget(progress);
    calibrationTable_ = table({"MIDI", "Hz", "Status", "Cents"}, {60, 100, 120, 90});
    layout->addWidget(calibrationTable_, 1);
    auto* actions = new QHBoxLayout;
    layout->addLayout(actions);
    button(actions, "Cancel", [this] { cancelBank(); })->setObjectName("calibrationCancel");
    auto* apply = button(actions, "Apply corrections", [this] {
        safe({"calibration_apply"});
        closeCalibration();
    });
    apply->setObjectName("calibrationApply");
    auto* discard = button(actions, "Discard", [this] {
        safe({"calibration_discard"});
        closeCalibration();
    });
    discard->setObjectName("calibrationDiscard");
    actions->addStretch(1);
    apply->setEnabled(false);
    discard->setEnabled(false);
    d->closing = [this] {
        guard([this] { cancelBank(); });
        return false;
    };
    d->show();
}

void StudioWindow::cancelBank() {
    if (auto* d = existing("calibration"))
        d->findChild<QPushButton*>("calibrationCancel")->setEnabled(false);
    safe({"cancel"});
}

void StudioWindow::closeCalibration() {
    destroyDialog("calibration");
    calibrationReady_ = false;
    invalidate();
    refreshVoice();
}

// --- Audio output ---------------------------------------------------------------------------

void StudioWindow::audioDialog() {
    if (auto* open = existing("audioSettings")) {
        open->raise();
        return;
    }
    const auto devices = rows(safe({"audio_devices"}));
    const auto settings = items(call({"audio_settings"}));
    auto* d = dialog("audioSettings", "Audio output", 620, 370);
    auto* layout = new QVBoxLayout(d);
    auto* info = new QLabel(
        "Stereo output, 48 kHz. Device and buffer size are saved automatically on Apply.");
    info->setWordWrap(true);
    layout->addWidget(info);
    audioTable_ = table({"ID", "Device", "API", "Compatible"}, {45, 250, 120, 90});
    Rows display;
    int selection = -1;
    for (const auto& device : devices) {
        if (device.at(0) == settings.at(0))
            selection = static_cast<int>(display.size());
        display.push_back({device.at(0), device.at(1), device.at(2),
                           device.at(3) == "1" ? "Yes" : "No"});
    }
    fill(audioTable_, display);
    if (selection >= 0)
        select(audioTable_, selection);
    layout->addWidget(audioTable_, 1);
    auto* actions = new QHBoxLayout;
    layout->addLayout(actions);
    actions->addWidget(new QLabel("Buffer (frames)"));
    auto* buffer = new QComboBox;
    buffer->setObjectName("audioBuffer");
    buffer->addItems({"Automatic", "32", "64", "128", "256", "512", "1024", "2048", "4096"});
    buffer->setCurrentText(settings.at(1) == "0" ? "Automatic" : q(settings.at(1)));
    actions->addWidget(buffer);
    button(actions, "Apply", [this] { applyAudioSettings(); });
    button(actions, "Close", [this] { destroyDialog("audioSettings"); });
    actions->addStretch(1);
    d->show();
}

void StudioWindow::applyAudioSettings() {
    const auto row = values(audioTable_, selected(audioTable_));
    if (row.at(3) != "Yes") {
        showError("This device does not support stereo 48 kHz output.");
        return;
    }
    const auto buffer =
        s(existing("audioSettings")->findChild<QComboBox*>("audioBuffer")->currentText());
    const auto result =
        safe({"audio_configure", row.at(0), buffer == "Automatic" ? "0" : buffer});
    halt();
    destroyDialog("audioSettings");
    if (result.find("not saved") != std::string::npos) {
        setStatus(result);
        showError(q(result));
    } else {
        setStatus("Audio output saved: " + row.at(1) + " | buffer " + buffer);
    }
}
}
