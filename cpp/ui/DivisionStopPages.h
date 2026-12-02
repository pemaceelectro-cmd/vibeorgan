#pragma once
#include "../src/OrganEngine.h"
#include "ConsoleLayout.h"
#include "ConsoleDivisions.h"
#include <algorithm>
#include <string>
#include <vector>

namespace organ::ui {
// Display-only navigation. Engine indices are preserved:
// switching pages changes neither registration nor MIDI routing.
class DivisionStopPages {
public:
    void reset(const std::vector<Division> &divisions, const std::vector<StopInfo> &stops) {
        groups.clear();
        for (int d = 0; d < int(divisions.size()); ++d)
            groups.push_back({d, {}});
        // Browsing order, independent of MIDI channel order.
        std::stable_sort(groups.begin(), groups.end(), [&](const Group &a, const Group &b) {
            return divisionPriority(divisions[a.division].name) <
                   divisionPriority(divisions[b.division].name);
        });
        for (int i = 0; i < int(stops.size()); ++i)
            for (auto &group : groups)
                if (group.division == stops[i].division) {
                    group.indices.push_back(i);
                    break;
                }
        current = 0;
        offset = 0;
    }

    int count() const noexcept {
        return int(groups.size());
    }
    int selectedTab() const noexcept {
        return current;
    }
    int division(int tab) const noexcept {
        return groups[tab].division;
    }
    int selectedDivision() const noexcept {
        return groups.empty() ? -1 : division(current);
    }
    const std::vector<int> &stops(int tab) const noexcept {
        return groups[tab].indices;
    }
    int page() const noexcept {
        return offset;
    }
    int pages() const noexcept {
        return groups.empty() ? 1 : layout::pageCount(int(stops(current).size()));
    }
    void select(int tab) noexcept {
        if (tab >= 0 && tab < count() && tab != current) {
            current = tab;
            offset = 0;
        }
    }
    void move(int delta) noexcept {
        offset = std::clamp(offset + delta, 0, pages() - 1);
    }
    int begin() const noexcept {
        return offset * layout::stopsPerPage;
    }
    int end() const noexcept {
        return groups.empty()
                   ? 0
                   : std::min(int(stops(current).size()), begin() + layout::stopsPerPage);
    }

private:
    struct Group {
        int division;
        std::vector<int> indices;
    };
    std::vector<Group> groups;
    int current = 0;
    int offset = 0;
};
} // namespace organ::ui
