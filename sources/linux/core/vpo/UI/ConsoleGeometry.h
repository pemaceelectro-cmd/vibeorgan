#pragma once

#include "KeyboardLayout.h"

#include <cstddef>
#include <vector>

namespace vpo::ui {
using Rect = organ::ui::Rect;

// Smallest client area: it leaves room for the window frame and taskbar on an 800 x 600 screen.
constexpr float minimumWidth = 720;
constexpr float minimumHeight = 480;

// Faders after the crescendo pedal: wet/dry balance, then master volume.
constexpr std::size_t outputFaders = 2;

struct GeometryInput {
    struct Column {
        std::size_t items;   // Stops, tremulant and couplers.
        std::size_t pistons; // Divisional pistons.
    };
    struct Compass {
        int low;
        int high;
    };
    float width = minimumWidth;
    float height = minimumHeight;
    std::vector<Column> columns;  // Jambs from left to right.
    std::vector<Compass> manuals; // Top to bottom.
    std::vector<Compass> pedals;  // Top to bottom.
    std::size_t sliders = 0;      // Expression pedals, the crescendo and the output faders.
    std::size_t generalPistons = 0;
};

struct ColumnGeometry {
    Rect frame;
    Rect title;    // Division name, followed by the page number when paged.
    Rect previous; // Empty when the column has a single page.
    Rect next;
    std::vector<Rect> pistons;
    std::vector<Rect> slots; // Positions of the items on one page.
    std::size_t pages = 1;
};

struct KeyboardGeometry {
    Rect label;
    Rect keys;
};

struct ConsoleGeometry {
    float scale = 1;    // Proportional growth on large windows.
    float fontSize = 12;
    float minimumFont = 11;
    Rect bounds;
    Rect header, brand, tab, title, status, load, panic;
    // WAV recording: the Record button and the start-on-first-note switch.
    Rect record, recordMode;
    Rect jambs;
    std::vector<ColumnGeometry> columns;
    Rect keyslip, bankPrevious, bank, bankNext, set, cancel, previous, next;
    std::vector<Rect> generals;
    Rect keyboardArea;
    std::vector<KeyboardGeometry> manuals;
    std::vector<KeyboardGeometry> pedals;
    std::vector<Rect> sliders;
};

ConsoleGeometry computeConsoleGeometry(const GeometryInput &input);

struct ConsoleLayoutModel;
// Items of a jamb, in display order: stops, the tremulant, then couplers.
std::size_t jambItemCount(const ConsoleLayoutModel &model, int division);
// A null model describes the console before an organ is loaded.
GeometryInput geometryInput(const ConsoleLayoutModel *model, float width, float height);

inline bool empty(const Rect &r) noexcept {
    return r.r <= r.l || r.b <= r.t;
}
inline float width(const Rect &r) noexcept {
    return r.r - r.l;
}
inline float height(const Rect &r) noexcept {
    return r.b - r.t;
}
inline bool overlaps(const Rect &a, const Rect &b) noexcept {
    return !empty(a) && !empty(b) && a.l < b.r && b.l < a.r && a.t < b.b && b.t < a.b;
}
inline bool inside(const Rect &inner, const Rect &outer) noexcept {
    return inner.l >= outer.l - 0.01f && inner.t >= outer.t - 0.01f &&
           inner.r <= outer.r + 0.01f && inner.b <= outer.b + 0.01f;
}
}
