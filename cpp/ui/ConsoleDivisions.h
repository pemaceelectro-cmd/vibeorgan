#pragma once
#include "../src/OrganEngine.h"
#include <algorithm>
#include <vector>

namespace organ::ui {
// Visual order only: never change engine indices or MIDI routing.
// Stop navigation begins with the Great, regardless of
// the physical position of the manuals.
inline int divisionPriority(const std::string &id) noexcept {
    if (id == "great")
        return 0;
    if (id == "positive" || id == "choir")
        return 1;
    if (id == "swell")
        return 2;
    if (id == "pedal")
        return 4;
    return 3;
}

enum class ManualConvention { Romantic, Classical };

// Manual numbers increase from bottom to top. The British Choir is
// normally below the Great, unlike the Romantic French Positive.
// Custom divisions remain above the standard manuals.
inline int manualPriority(const std::string &id, ManualConvention convention) noexcept {
    if (id == "choir")
        return 0;
    if (id == "positive")
        return convention == ManualConvention::Classical ? 1 : 3;
    if (id == "great")
        return 2;
    if (id == "swell")
        return 4;
    return 5;
}

inline bool canChooseConvention(const std::vector<Division> &divisions) noexcept {
    bool great = false, positive = false;
    for (const auto &division : divisions) {
        great |= division.name == "great";
        positive |= division.name == "positive";
    }
    return great && positive;
}

struct KeyboardOrder {
    std::vector<int> manuals; // Top to bottom on screen.
    int pedal = -1;
};
inline KeyboardOrder keyboardOrder(const std::vector<Division> &divisions,
                                   ManualConvention convention = ManualConvention::Romantic) {
    KeyboardOrder result;
    for (int d = 0; d < int(divisions.size()); ++d) {
        if (divisions[d].name == "pedal")
            result.pedal = d;
        else
            result.manuals.push_back(d);
    }
    // Sort indices only, never the divisions or stops themselves.
    std::stable_sort(result.manuals.begin(), result.manuals.end(), [&](int a, int b) {
        return manualPriority(divisions[a].name, convention) >
               manualPriority(divisions[b].name, convention);
    });
    return result;
}
} // namespace organ::ui
