#pragma once
// State of the piano roll editor (PianoRoll.cpp), shared with the tests.
#include "StudioWindow.h"

#include <QComboBox>
#include <QLabel>
#include <QPointer>
#include <QScrollBar>

#include <algorithm>
#include <cmath>

namespace studio::gui {
namespace roll {
constexpr double rowHeight = 18, top = 42, rollHeight = top + 128 * rowHeight;
}

struct StudioWindow::Roll {
    double ppq = 480, zoom = 100;
    int snap = 4;
    int selection = -1;
    Rows notes, events;
    double extent = 0;
    QPointer<Sketch> canvas;
    QScrollBar* horizontal = nullptr;
    QScrollBar* vertical = nullptr;
    Entry* tick = nullptr;
    QLabel* info = nullptr;
    QComboBox* route = nullptr;
    ValueSlider* zoomSlider = nullptr;
    // Note drag: the note, its row as drawn, the tick and pitch grabbed, and the edge mode.
    bool dragging = false, resize = false, hasCandidate = false;
    int dragId = -1, dragPitch = 0;
    long dragTick = 0;
    Row dragNote, candidate;
    // Pan with the mouse on empty space or the middle button.
    bool panning = false, panMoved = false;
    QPointF panStart;
    int panHorizontal = 0, panVertical = 0;

    double x(double t) const { return 65 + t * zoom / ppq; }
    static double y(double n) { return roll::top + (127 - n) * roll::rowHeight; }
    long tickAt(double cx) const {
        const double quantum = ppq / snap;
        return std::max(0L, std::lround(std::round((cx - 65) * ppq / zoom / quantum) * quantum));
    }
    static int pitchAt(double cy) {
        return std::clamp(127 - static_cast<int>(std::floor((cy - roll::top) / roll::rowHeight)), 0, 127);
    }
    QPointF content(QPointF p) const {
        return {p.x() + horizontal->value(), p.y() + vertical->value()};
    }
    long cursor() const { return tick->text().toLong(); }
    // The note under a content point, the last drawn first.
    int hit(QPointF p) const {
        for (int i = static_cast<int>(notes.size()) - 1; i >= 0; --i) {
            const auto& n = notes[i];
            const double ny = y(toNumber(n.at(2)));
            const double a = x(toNumber(n.at(3)));
            const double b = std::max(a + 2, x(toNumber(n.at(4))));
            if (p.x() >= a && p.x() <= b && p.y() >= ny + 1 && p.y() <= ny + 17)
                return i;
        }
        return -1;
    }
};

}
