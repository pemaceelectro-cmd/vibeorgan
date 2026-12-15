// Editable piano roll with snapped tick positions, scroll, zoom, note movement and resize, and
// the automation editor (editors.tcl).
#include "PianoRoll.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QTabWidget>
#include <QVBoxLayout>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>
#include <memory>
#include <regex>

namespace studio::gui {
using roll::rollHeight;
using roll::rowHeight;

void StudioWindow::pianoEditor() {
    auto roll = std::make_shared<Roll>();
    roll->ppq = toNumber(safe({"midi_ppq"}), 480);
    QStringList routes;
    for (const auto& r : rows(call({"midi_routes"})))
        routes << QString("%1:%2").arg(std::stoi(r.at(0)) + 1).arg(std::stoi(r.at(1)) + 1);
    auto* d = dialog("piano", "Piano roll / automation", 760, 530);
    auto* layout = new QVBoxLayout(d);
    auto* bar = new QHBoxLayout;
    layout->addLayout(bar);
    bar->addWidget(new QLabel("Track:channel"));
    roll->route = new QComboBox;
    roll->route->setEditable(true);
    roll->route->addItems(routes);
    bar->addWidget(roll->route);
    bar->addSpacing(6);
    bar->addWidget(new QLabel("Grid"));
    auto* snap = new QComboBox;
    snap->addItems({"1", "2", "3", "4", "6", "8", "12", "16"});
    snap->setCurrentText("4");
    bar->addWidget(snap);
    bar->addWidget(new QLabel("Zoom"));
    roll->zoomSlider = new ValueSlider(30, 250);
    roll->zoomSlider->setNumber(100);
    roll->zoomSlider->setFixedWidth(140);
    bar->addWidget(roll->zoomSlider);
    bar->addStretch(1);

    auto* events = new QHBoxLayout;
    layout->addLayout(events);
    events->addWidget(new QLabel("Cursor tick"));
    roll->tick = new Entry("0", 9);
    events->addWidget(roll->tick);
    button(events, "Tempo", [this] {
        askValue("Tempo", "Beats per minute (10–600)", "120", [this](const std::string& bpm) {
            safe({"midi_edit", "tempo", std::to_string(roll_->cursor()), bpm});
            rollRefresh();
        });
    });
    button(events, "Automation", [this] { automationDialog(); });
    button(events, "Delete event", [this] {
        safe({"midi_edit", "delete_event", std::to_string(roll_->cursor())});
        rollRefresh();
    });
    auto undo = [this] {
        safe({"midi_edit", "undo"});
        roll_->selection = -1;
        rollRefresh();
    };
    button(events, "Undo", undo);
    events->addStretch(1);

    auto* body = new QGridLayout;
    layout->addLayout(body, 1);
    roll->canvas = new Sketch;
    roll->canvas->setFocusPolicy(Qt::StrongFocus);
    roll->horizontal = new QScrollBar(Qt::Horizontal);
    roll->vertical = new QScrollBar(Qt::Vertical);
    body->addWidget(roll->canvas, 0, 0);
    body->addWidget(roll->vertical, 0, 1);
    body->addWidget(roll->horizontal, 1, 0);
    auto* tip = new QLabel("Drag empty space or middle-drag to pan | Wheel to zoom | Double-click "
                           "to add | Drag a note or its right edge to edit");
    tip->setWordWrap(true);
    layout->addWidget(tip);
    roll->info = new QLabel;
    layout->addWidget(roll->info);
    roll_ = std::move(roll);

    auto* canvas = roll_->canvas.data();
    connect(roll_->horizontal, &QScrollBar::valueChanged, canvas, [canvas] { canvas->update(); });
    connect(roll_->vertical, &QScrollBar::valueChanged, canvas, [canvas] { canvas->update(); });
    connect(snap, &QComboBox::currentTextChanged, d,
            [this](const QString& text) { roll_->snap = std::max(1, text.toInt()); });
    roll_->zoomSlider->moved = [this](double zoom) {
        roll_->zoom = zoom;
        rollDraw();
    };
    connect(roll_->route, &QComboBox::currentTextChanged, d, [this] { rollDraw(); });
    canvas->resized = [this] { rollDraw(); };
    canvas->paint = [this](QPainter& p) {
        auto& r = *roll_;
        const double w = r.extent;
        p.setRenderHint(QPainter::Antialiasing, false);
        p.translate(-r.horizontal->value(), -r.vertical->value());
        QFont small = p.font();
        small.setPointSize(9);
        p.setFont(small);
        for (int n = 0; n < 128; ++n) {
            const double y = Roll::y(n);
            const int pc = n % 12;
            const bool dark = pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
            p.setPen(QColor("#202020"));
            p.setBrush(QColor(dark ? "#303030" : "#404040"));
            p.drawRect(QRectF(0, y, w, rowHeight));
            p.setPen(Qt::white);
            p.drawText(QRectF(0, y, 60, rowHeight), Qt::AlignCenter, QString::number(n));
        }
        double end = r.ppq * 8;
        for (const auto& n : r.notes)
            end = std::max(end, toNumber(n.at(4)) + r.ppq * 4);
        for (const auto& e : r.events)
            end = std::max(end, toNumber(e.at(0)) + r.ppq * 4);
        const double step = std::max(r.ppq, std::ceil(end / 1000. / r.ppq) * r.ppq);
        for (double t = 0; t <= end; t += step) {
            const double x = r.x(t);
            p.setPen(QColor("#686868"));
            p.drawLine(QPointF(x, 20), QPointF(x, rollHeight));
            p.setPen(Qt::white);
            p.drawText(QRectF(x, 2, 80, 16), Qt::AlignLeft | Qt::AlignVCenter,
                       q(format("%g", 1 + t / r.ppq)));
        }
        for (const auto& e : r.events) {
            const double x = r.x(toNumber(e.at(0)));
            p.setPen(QPen(QColor("#a0a0a0"), 1, Qt::DashLine));
            p.drawLine(QPointF(x, 28), QPointF(x, rollHeight));
            double bpm = 0;
            if (std::sscanf(e.at(1).c_str(), "Tempo %lf BPM", &bpm) == 1) {
                p.setPen(Qt::white);
                p.drawText(QRectF(x, 16, 120, 14), Qt::AlignLeft | Qt::AlignVCenter,
                           q(format("%g", bpm) + " BPM"));
            }
        }
        const auto route = s(r.route->currentText());
        for (int i = 0; i < static_cast<int>(r.notes.size()); ++i) {
            const auto& n = r.dragging && r.hasCandidate && i == r.dragId ? r.candidate : r.notes[i];
            const double y = Roll::y(toNumber(n.at(2)));
            const double x = r.x(toNumber(n.at(3)));
            const double xx = std::max(x + 2, r.x(toNumber(n.at(4))));
            const bool same = std::to_string(std::stoi(n.at(0)) + 1) + ":" +
                                  std::to_string(std::stoi(n.at(1)) + 1) ==
                              route;
            p.setPen(QColor(i == r.selection ? "#ffffff" : "#202020"));
            p.setBrush(QColor(same ? "#d6d6d6" : "#838383"));
            p.drawRect(QRectF(x, y + 1, xx - x, 16));
        }
        const double cursor = r.x(r.cursor());
        p.setPen(QPen(QColor("#f5f5f5"), 2));
        p.drawLine(QPointF(cursor, 20), QPointF(cursor, rollHeight));
    };
    canvas->press = [this, canvas](QMouseEvent* event) {
        guard([&] {
            canvas->setFocus();
            auto& r = *roll_;
            if (event->button() == Qt::MiddleButton) {
                r.panning = true;
                r.panMoved = true;
                r.panStart = event->position();
                r.panHorizontal = r.horizontal->value();
                r.panVertical = r.vertical->value();
                return;
            }
            const auto p = r.content(event->position());
            if (event->button() == Qt::RightButton) {
                r.selection = r.hit(p);
                if (r.selection >= 0) {
                    safe({"midi_edit", "delete_note", std::to_string(r.selection)});
                    r.selection = -1;
                    rollRefresh();
                }
                return;
            }
            if (event->button() != Qt::LeftButton)
                return;
            r.selection = r.hit(p);
            r.dragging = r.hasCandidate = r.panning = false;
            if (r.selection < 0) {
                r.panning = true;
                r.panMoved = false;
                r.panStart = event->position();
                r.panHorizontal = r.horizontal->value();
                r.panVertical = r.vertical->value();
                return;
            }
            r.tick->setText(QString::number(r.tickAt(p.x())));
            const auto& n = r.notes[r.selection];
            r.dragging = true;
            r.dragId = r.selection;
            r.dragNote = n;
            r.dragTick = r.cursor();
            r.dragPitch = Roll::pitchAt(p.y());
            r.resize = std::abs(p.x() - r.x(toNumber(n.at(4)))) <= 6;
            rollDraw();
        });
    };
    canvas->move = [this, canvas](QMouseEvent* event) {
        auto& r = *roll_;
        if (r.panning) {
            const QPointF delta = event->position() - r.panStart;
            if (r.panMoved || std::abs(delta.x()) > 3 || std::abs(delta.y()) > 3) {
                r.horizontal->setValue(r.panHorizontal - static_cast<int>(delta.x()));
                r.vertical->setValue(r.panVertical - static_cast<int>(delta.y()));
                r.panMoved = true;
            }
            return;
        }
        if (!r.dragging)
            return;
        const auto p = r.content(event->position());
        long a = std::stol(r.dragNote.at(3)), b = std::stol(r.dragNote.at(4));
        int key = std::stoi(r.dragNote.at(2));
        long delta = r.tickAt(p.x()) - r.dragTick;
        if (r.resize) {
            b = std::max(a + 1, b + delta);
        } else {
            delta = std::max(-a, delta);
            a += delta;
            b += delta;
            key = std::clamp(key + Roll::pitchAt(p.y()) - r.dragPitch, 0, 127);
        }
        r.candidate = {r.dragNote.at(0), r.dragNote.at(1), std::to_string(key), std::to_string(a),
                       std::to_string(b), r.dragNote.at(5)};
        r.hasCandidate = true;
        canvas->update();
    };
    canvas->release = [this](QMouseEvent* event) {
        guard([&] {
            auto& r = *roll_;
            if (r.panning && !r.panMoved) {
                r.tick->setText(QString::number(r.tickAt(r.content(event->position()).x())));
                rollDraw();
            }
            r.panning = false;
            const bool changed = r.dragging && r.hasCandidate && r.candidate != r.dragNote;
            const auto candidate = r.candidate;
            const int id = r.dragId;
            r.dragging = r.hasCandidate = false;
            if (changed) {
                std::vector<std::string> args = {"midi_edit", "note", std::to_string(id)};
                args.insert(args.end(), candidate.begin(), candidate.end());
                safe(args);
                rollRefresh();
            } else {
                roll_->canvas->update();
            }
        });
    };
    canvas->doubleClick = [this](QMouseEvent* event) {
        guard([&] {
            auto& r = *roll_;
            r.dragging = r.hasCandidate = r.panning = false;
            if (event->button() != Qt::LeftButton)
                return;
            const auto p = r.content(event->position());
            if (r.hit(p) >= 0)
                return;
            std::smatch match;
            const auto route = s(r.route->currentText());
            if (!std::regex_match(route, match, std::regex("^([1-9][0-9]*):([1-9][0-9]*)$")))
                throw std::runtime_error("Enter the track and channel starting at 1");
            const long a = r.tickAt(p.x());
            const long b = a + std::max(1L, std::lround(r.ppq / r.snap));
            safe({"midi_edit", "note", "-1", std::to_string(std::stoi(match[1]) - 1),
                  std::to_string(std::stoi(match[2]) - 1), std::to_string(Roll::pitchAt(p.y())),
                  std::to_string(a), std::to_string(b), "100"});
            rollRefresh();
        });
    };
    canvas->wheel = [this](QWheelEvent* event) {
        auto& r = *roll_;
        const double delta = event->angleDelta().y();
        if (delta == 0)
            return;
        const double old = r.zoom;
        const double x = event->position().x();
        const double tick = (x + r.horizontal->value() - 65) * r.ppq / old;
        const double steps = std::clamp(delta / 120., -4., 4.);
        r.zoom = std::clamp(old * std::pow(1.2, steps), 30., 250.);
        if (r.zoom == old)
            return;
        r.zoomSlider->setNumber(r.zoom);
        rollDraw();
        r.horizontal->setValue(static_cast<int>(r.x(tick) - x));
    };
    // Delete removes the selected note and Ctrl+Z undoes, from anywhere in the editor.
    auto deleteNote = [this] {
        if (roll_->selection < 0)
            return;
        safe({"midi_edit", "delete_note", std::to_string(roll_->selection)});
        roll_->selection = -1;
        rollRefresh();
    };
    canvas->key = [this, deleteNote, undo](QKeyEvent* event, bool down) {
        if (!down)
            return;
        if (event->matches(QKeySequence::Delete) || event->key() == Qt::Key_Delete)
            guard(deleteNote);
        else if (event->matches(QKeySequence::Undo))
            guard(undo);
    };
    auto* remove = new QShortcut(QKeySequence::Delete, d);
    connect(remove, &QShortcut::activated, d, [this, deleteNote] { guard(deleteNote); });
    auto* undoKey = new QShortcut(QKeySequence::Undo, d);
    connect(undoKey, &QShortcut::activated, d, [this, undo] { guard(undo); });
    connect(roll_->tick, &QLineEdit::editingFinished, d, [this] { rollDraw(); });
    d->show();
    rollDraw();
    roll_->vertical->setValue(static_cast<int>(.42 * rollHeight));
}

void StudioWindow::rollDraw() {
    if (!roll_ || !roll_->canvas)
        return;
    auto& r = *roll_;
    r.notes = rows(call({"midi_note_rows"}));
    r.events = rows(call({"midi_events"}));
    double end = r.ppq * 8;
    for (const auto& n : r.notes)
        end = std::max(end, toNumber(n.at(4)) + r.ppq * 4);
    for (const auto& e : r.events)
        end = std::max(end, toNumber(e.at(0)) + r.ppq * 4);
    r.extent = r.x(end);
    r.horizontal->setRange(0, std::max(0, static_cast<int>(r.extent) - r.canvas->width()));
    r.horizontal->setPageStep(std::max(1, r.canvas->width()));
    r.vertical->setRange(0, std::max(0, static_cast<int>(rollHeight) - r.canvas->height()));
    r.vertical->setPageStep(std::max(1, r.canvas->height()));
    r.info->setText(q(std::to_string(r.notes.size()) + " notes | " +
                      std::to_string(r.events.size()) + " timeline events"));
    r.canvas->update();
}

void StudioWindow::rollRefresh() {
    refreshMidi();
    rollDraw();
}

void StudioWindow::automationDialog() {
    const long tick = roll_ ? roll_->cursor() : 0;
    const auto state = items(safe({"midi_automation_rows", std::to_string(tick)}));
    const auto stops = rows(state.at(0));
    const auto couplers = rows(state.at(1));
    const auto trem = rows(state.at(2));
    auto* d = dialog("automation", q("Automation at tick " + std::to_string(tick)), 680, 430, true);
    auto* layout = new QVBoxLayout(d);
    auto* tabs = new QTabWidget;
    layout->addWidget(tabs, 1);

    auto* scroll = new QScrollArea;
    scroll->setWidgetResizable(true);
    auto* inner = new QWidget;
    auto* stopList = new QVBoxLayout(inner);
    auto stopChecks = std::make_shared<std::vector<std::pair<std::string, QCheckBox*>>>();
    for (const auto& r : stops) {
        auto* check = new QCheckBox(q(r.at(1) + " — " + r.at(2)));
        check->setChecked(r.at(3) == "1");
        stopList->addWidget(check);
        stopChecks->emplace_back(r.at(0), check);
    }
    stopList->addStretch(1);
    scroll->setWidget(inner);
    tabs->addTab(scroll, "Registration");

    auto* couplerPage = new QWidget;
    auto* couplerList = new QVBoxLayout(couplerPage);
    auto couplerChecks = std::make_shared<std::vector<QCheckBox*>>();
    for (const auto& r : couplers) {
        auto* check = new QCheckBox(q(r.at(0) + " plays " + r.at(1)));
        check->setChecked(r.at(2) == "1");
        couplerList->addWidget(check);
        couplerChecks->push_back(check);
    }
    couplerList->addStretch(1);
    tabs->addTab(couplerPage, "Couplers");

    auto* tremPage = new QWidget;
    auto* tremGrid = new QGridLayout(tremPage);
    auto tremEntries = std::make_shared<std::vector<std::pair<Entry*, Entry*>>>();
    int line = 0;
    for (const auto& r : trem) {
        tremGrid->addWidget(new QLabel(q(r.at(0))), line, 0);
        auto* rate = new Entry(q(r.at(1)), 10);
        auto* depth = new Entry(q(r.at(2)), 10);
        tremGrid->addWidget(rate, line, 1);
        tremGrid->addWidget(depth, line, 2);
        tremEntries->emplace_back(rate, depth);
        ++line;
    }
    tremGrid->addWidget(new QLabel("Rate: 0.1–12 Hz | Depth: 0–0.5"), line, 0, 1, 3);
    tremGrid->setRowStretch(line + 1, 1);
    tremGrid->setColumnStretch(3, 1);
    tabs->addTab(tremPage, "Tremulant");

    auto* apply = new QHBoxLayout;
    layout->addLayout(apply);
    apply->addStretch(1);
    button(apply, "Apply at cursor",
           [this, tick, couplers, trem, stopChecks, couplerChecks, tremEntries] {
               std::vector<std::string> args = {"midi_edit", "automation", std::to_string(tick)};
               for (const auto& [index, check] : *stopChecks)
                   if (check->isChecked())
                       args.insert(args.end(), {"stop", index});
               for (std::size_t i = 0; i < couplers.size(); ++i)
                   if ((*couplerChecks)[i]->isChecked())
                       args.insert(args.end(), {"coupler", couplers[i].at(0), couplers[i].at(1)});
               for (std::size_t i = 0; i < trem.size(); ++i)
                   args.insert(args.end(), {"trem", trem[i].at(0),
                                            s((*tremEntries)[i].first->text()),
                                            s((*tremEntries)[i].second->text())});
               safe(args);
               destroyDialog("automation");
               rollRefresh();
           });
    apply->addStretch(1);
    d->show();
}
}
