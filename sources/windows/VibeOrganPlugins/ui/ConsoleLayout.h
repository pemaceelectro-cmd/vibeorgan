#pragma once
#include "KeyboardLayout.h"
#include <algorithm>

namespace organ::ui::layout {
// Compact logical size leaves room for window decorations on 800 x 600 displays.
// Proportional iPlug2 resizing remains available on larger screens.
constexpr int width = 736;
constexpr int height = 520;
constexpr int panelHeight = 462;
constexpr int stopsPerPage = 16;
constexpr Rect header{8, 8, 728, 88};
constexpr Rect brand{18, 13, 144, 43};
constexpr Rect instrument{158, 12, 572, 34};
constexpr Rect status{158, 34, 572, 50};
constexpr Rect console{8, 94, 728, 264};
constexpr Rect consoleTitle{18, 98, 718, 118};
constexpr Rect divisionTabs{8, 270, 728, 300};
constexpr Rect stopsPanel{8, 306, 728, 438};
constexpr Rect settings{8, 94, 728, 438};
constexpr Rect settingsTitle{18, 100, 718, 126};
constexpr Rect previous{8, 440, 96, 460};
constexpr Rect next{640, 440, 728, 460};
constexpr Rect footer{104, 440, 632, 460};
// The order selector shares the footer with status text without overlap.
constexpr Rect manualConvention{104, 440, 252, 460};
constexpr Rect footerWithConvention{258, 440, 632, 460};
// Reserve the bottom-right corner for the resize handle (20 px).
constexpr Rect resizeHandle{716, 500, 736, 520};
constexpr Rect wet{12, 466, 356, 512};
constexpr Rect gain{372, 466, 710, 512};
constexpr Rect open{578, 14, 660, 43};
constexpr Rect panic{666, 14, 718, 43};
// Six page tabs: Console, MIDI Routing, Couplers, Tremulant, Tuning, Acoustics.
constexpr int tabCount = 6;
inline Rect tab(int i) noexcept {
    const float x = 18.f + 117.f * i;
    return {x, 55, x + 112, 82};
}
// Acoustics page: the two late networks, then the direct / early / late sliders.
constexpr Rect lateNetwork(int i) {
    const float x = 18.f + 354.f * i;
    return {x, 132, x + 346, 172};
}
inline Rect acousticLevel(int i) noexcept {
    const float y = 236.f + 58.f * i;
    return {18, y, 718, y + 52};
}
inline Rect divisionTab(int index, int count) noexcept {
    const float step = (divisionTabs.r - divisionTabs.l) / std::max(1, count);
    const float x = divisionTabs.l + index * step;
    return {x + 2.f, divisionTabs.t, x + step - 2.f, divisionTabs.b};
}
// Four columns and four rows: every example division fits on one page.
inline Rect stop(int index) noexcept {
    const float x = 14.f + (index % 4) * 179.f;
    const float y = 310.f + (index / 4) * 31.f;
    return {x, y, x + 171, y + 29};
}
inline int pageCount(int stops) noexcept {
    return std::max(1, (stops + stopsPerPage - 1) / stopsPerPage);
}
inline Rect routing(int channel) noexcept {
    const float x = 18.f + (channel % 4) * 176.f;
    const float y = 136.f + (channel / 4) * 70.f;
    return {x, y, x + 170, y + 60};
}
inline Rect coupler(int index) noexcept {
    const float x = 18.f + (index % 2) * 352.f;
    const float y = 132.f + (index / 2) * 49.f;
    return {x, y, x + 344, y + 43};
}
// Labels sit to the left of the keys, even with four manuals.
inline Rect manual(int row, int count, bool hasPedal) noexcept {
    const int rows = std::max(1, count + (hasPedal ? 1 : 0));
    const float step = 138.f / rows;
    const float h = std::min(61.f, step - 5.f);
    const float stackHeight = (rows - 1) * step + h;
    const float y = 120.f + (138.f - stackHeight) * .5f + row * step;
    return {116, y, 718, y + h};
}
inline Rect pedal(int manualCount) noexcept {
    auto r = manual(manualCount, manualCount, true);
    // A slightly narrower pedalboard, centred below the manuals.
    r.l += 42;
    r.r -= 42;
    return r;
}
inline Rect keyboardLabel(Rect keys) noexcept {
    return {16, keys.t, 110, keys.b};
}
inline Rect tremRow(int division) noexcept {
    const float y = 132.f + division * 74.f;
    return {18, y, 718, y + 68};
}
inline Rect tremInfo(int division) noexcept {
    auto r = tremRow(division);
    r.r = 294;
    return r;
}
// 0/1 = rate -/+, 2/3 = depth -/+.
inline Rect tremButton(int division, int index) noexcept {
    const auto row = tremRow(division);
    const float x = index % 2 == 0 ? 304.f : 514.f;
    const float y = row.t + (index >= 2 ? 35.f : 0.f);
    return {x, y, x + 204.f, y + 32.f};
}
} // namespace organ::ui::layout
