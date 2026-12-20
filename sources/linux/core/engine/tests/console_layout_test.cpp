#include "../ui/ConsoleLayout.h"
#include "../ui/DivisionStopPages.h"
#include <iostream>
#include <stdexcept>
#include <vector>
using namespace organ::ui;
namespace l = organ::ui::layout;

void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}
bool inside(Rect outer, Rect inner) {
    return inner.l >= outer.l && inner.t >= outer.t && inner.r <= outer.r && inner.b <= outer.b &&
           inner.r > inner.l && inner.b > inner.t;
}
bool overlaps(Rect a, Rect b) {
    return a.l < b.r && a.r > b.l && a.t < b.b && a.b > b.t;
}
void disjoint(const std::vector<Rect> &rectangles) {
    for (size_t i = 0; i < rectangles.size(); ++i)
        for (size_t j = i + 1; j < rectangles.size(); ++j)
            require(!overlaps(rectangles[i], rectangles[j]), "overlapping controls");
}
int main() {
    try {
        const Rect panel{0, 0, l::width, l::panelHeight};
        const Rect window{0, 0, l::width, l::height};
        for (auto r : {l::header, l::console, l::divisionTabs, l::stopsPanel, l::settings,
                       l::previous, l::next, l::footer})
            require(inside(panel, r), "panel bounds");
        for (auto r : {l::wet, l::gain}) {
            require(inside(window, r), "slider bounds");
            require(!overlaps(panel, r), "slider overlaps panel");
            require(!overlaps(l::resizeHandle, r), "slider overlaps resize handle");
        }
        disjoint({l::wet, l::gain});
        require(l::width <= 760 && l::height <= 530, "compact desktop margin");
        disjoint({l::header, l::console, l::divisionTabs, l::stopsPanel, l::footer, l::previous,
                  l::next});
        disjoint({l::header, l::settings, l::footer});
        disjoint({l::previous, l::manualConvention, l::footerWithConvention, l::next});
        require(inside(l::footer, l::manualConvention) &&
                    inside(l::footer, l::footerWithConvention),
                "manual order selector bounds");
        std::vector<Rect> header{l::open, l::panic, l::brand, l::instrument, l::status};
        for (int i = 0; i < l::tabCount; ++i)
            header.push_back(l::tab(i));
        std::vector<Rect> acoustics{l::lateNetwork(0), l::lateNetwork(1)};
        for (int i = 0; i < 3; ++i)
            acoustics.push_back(l::acousticLevel(i));
        disjoint(acoustics);
        for (auto r : acoustics)
            require(inside(l::settings, r), "acoustics page bounds");
        disjoint(header);
        for (auto r : header)
            require(inside(l::header, r), "header control bounds");
        require(inside(l::console, l::consoleTitle), "keyboard section heading bounds");
        // Divisions may be declared in a MIDI order different from display order.
        const std::vector<organ::Division> divisions{{"pedal"}, {"positive"}, {"great"}, {"swell"}};
        DivisionStopPages pages;
        int divisionCases = 0;
        for (int count = 0; count <= 64; ++count) {
            for (int n = 1; n <= 4; ++n) {
                std::vector<organ::Division> ds(divisions.begin(), divisions.begin() + n);
                std::vector<organ::StopInfo> stops;
                for (int i = 0; i < count; ++i)
                    stops.push_back({"Stop", i % n, false});
                // Also test an instrument with all stops in a single division.
                for (bool concentrated : {false, true}) {
                    if (concentrated)
                        for (auto &stop : stops)
                            stop.division = 0;
                    pages.reset(ds, stops);
                    require(pages.count() == n && pages.page() == 0, "reset division pages");
                    if (n == 4)
                        require(pages.division(0) == 2 && pages.division(1) == 1 &&
                                    pages.division(2) == 3 && pages.division(3) == 0,
                                "division display order");
                    std::vector<int> seen(count, 0);
                    std::vector<Rect> controls{l::previous, l::next};
                    for (int tab = 0; tab < n; ++tab) {
                        pages.select(tab);
                        require(pages.page() == 0, "division change resets page");
                        const auto r = l::divisionTab(tab, n);
                        require(inside(l::divisionTabs, r), "division tab bounds");
                        controls.push_back(r);
                        pages.move(-1);
                        require(pages.page() == 0, "lower page bound");
                        for (int p = 0; p < pages.pages(); ++p) {
                            require(pages.page() == p, "local page position");
                            for (int pos = pages.begin(); pos < pages.end(); ++pos) {
                                const int i = pages.stops(tab)[pos];
                                require(stops[i].division == pages.selectedDivision(),
                                        "mixed divisions");
                                ++seen[i];
                            }
                            pages.move(1);
                        }
                        require(pages.page() == pages.pages() - 1, "upper page bound");
                    }
                    disjoint(controls);
                    for (int times : seen)
                        require(times == 1, "missing or duplicate stop");
                    ++divisionCases;
                }
            }
        }
        // All French compositions, in every document order.
        int combinations = 0;
        for (int mask = 1; mask < 16; ++mask) {
            std::vector<std::string> ids;
            const std::string known[] = {"great", "swell", "positive", "pedal"};
            for (int i = 0; i < 4; ++i)
                if (mask & (1 << i))
                    ids.push_back(known[i]);
            std::sort(ids.begin(), ids.end());
            do {
                std::vector<organ::Division> ds;
                std::vector<organ::StopInfo> stops;
                for (const auto &id : ids) {
                    stops.push_back({id, int(ds.size()), true});
                    ds.push_back({id, 36, id == "pedal" ? 67 : 96});
                }
                const auto order = keyboardOrder(ds);
                const bool pedal = (mask & 8) != 0;
                require((order.pedal >= 0) == pedal, "unexpected/missing pedal");
                require(order.manuals.size() + int(pedal) == ds.size(), "missing keyboard");
                if (pedal)
                    require(ds[order.pedal].name == "pedal", "wrong pedal index");
                // Test the complete order, not merely the presence of the Great.
                for (auto convention : {ManualConvention::Romantic, ManualConvention::Classical}) {
                    const auto actual = keyboardOrder(ds, convention);
                    const std::vector<std::string> expected =
                        convention == ManualConvention::Romantic
                            ? std::vector<std::string>{"swell", "positive", "great"}
                            : std::vector<std::string>{"swell", "great", "positive"};
                    std::vector<std::string> filtered, actualNames;
                    for (const auto &name : expected)
                        if (std::find(ids.begin(), ids.end(), name) != ids.end())
                            filtered.push_back(name);
                    for (int i : actual.manuals)
                        actualNames.push_back(ds[i].name);
                    require(actualNames == filtered, "incorrect physical manual order");
                    require(actual.pedal == order.pedal, "pedal moved by convention");
                    // A key retains its engine division identifier after sorting.
                    for (int row = 0; row < int(actual.manuals.size()); ++row) {
                        const int d = actual.manuals[row];
                        const auto keys =
                            keyboard(l::manual(row, int(actual.manuals.size()), pedal), d,
                                     ds[d].low, ds[d].high, false);
                        for (const auto &key : keys) {
                            const auto *pressed =
                                hit(keys, (key.rect.l + key.rect.r) * .5f,
                                    key.black ? (key.rect.t + key.rect.b) * .5f : key.rect.b - 1.f);
                            require(pressed && pressed->division == d && pressed->note == key.note,
                                    "manual reorder changed key routing");
                        }
                    }
                }
                require(canChooseConvention(ds) == bool((mask & 1) && (mask & 4)),
                        "incorrect convention availability");
                std::vector<Rect> rows;
                for (int i = 0; i < int(order.manuals.size()); ++i) {
                    require(ds[order.manuals[i]].name != "pedal", "pedal drawn as manual");
                    rows.push_back(l::manual(i, int(order.manuals.size()), pedal));
                }
                if (pedal)
                    rows.push_back(l::pedal(int(order.manuals.size())));
                disjoint(rows);
                for (auto r : rows)
                    require(inside(l::console, r), "keyboard outside console");
                pages.reset(ds, stops);
                require(pages.count() == int(ds.size()), "missing division tab");
                for (int i = 0; i < pages.count(); ++i)
                    require(pages.stops(i).size() == 1 &&
                                stops[pages.stops(i)[0]].division == pages.division(i),
                            "wrong stop tab");
                ++combinations;
            } while (std::next_permutation(ids.begin(), ids.end()));
        }
        // The English Choir remains below the Great in both modes.
        const std::vector<organ::Division> british{{"great"}, {"pedal"}, {"choir"}, {"swell"}};
        for (auto convention : {ManualConvention::Romantic, ManualConvention::Classical}) {
            const auto order = keyboardOrder(british, convention);
            require(order.manuals == std::vector<int>{3, 0, 2} && order.pedal == 1,
                    "incorrect British manual order");
        }
        require(!canChooseConvention(british), "unnecessary selector for British console");
        std::cout << "OK: " << combinations << " combinations and declaration orders\n";
        pages.reset({}, {});
        require(pages.selectedDivision() == -1 && pages.end() == 0, "empty instrument");
        int pageCases = 0;
        for (int count = 0; count <= 64; ++count) {
            for (int page = 0; page < l::pageCount(count); ++page) {
                std::vector<Rect> controls{l::previous, l::next, l::footer};
                for (int i = 0; i < std::min(l::stopsPerPage, count - page * l::stopsPerPage);
                     ++i) {
                    const auto r = l::stop(i);
                    require(inside(l::stopsPanel, r), "stop bounds");
                    controls.push_back(r);
                }
                disjoint(controls);
                ++pageCases;
            }
        }
        for (int page = 0; page < 3; ++page) {
            std::vector<Rect> controls{l::settingsTitle};
            const int count = page == 0 ? 16 : page == 1 ? 12 : 4;
            for (int i = 0; i < count; ++i) {
                const auto r = page == 0   ? l::routing(i)
                               : page == 1 ? l::coupler(i)
                                           : l::tremRow(i);
                require(inside(l::settings, r), "settings bounds");
                controls.push_back(r);
            }
            disjoint(controls);
        }
        for (int d = 0; d < 4; ++d) {
            std::vector<Rect> controls{l::tremInfo(d)};
            for (int i = 0; i < 4; ++i)
                controls.push_back(l::tremButton(d, i));
            disjoint(controls);
            for (auto r : controls)
                require(inside(l::tremRow(d), r), "tremulant button bounds");
        }
        int keyboardCases = 0;
        for (bool pedal : {false, true}) {
            for (int count = pedal ? 0 : 1; count <= (pedal ? 3 : 4); ++count) {
                std::vector<Rect> rows;
                for (int i = 0; i < count; ++i)
                    rows.push_back(l::manual(i, count, pedal));
                if (pedal)
                    rows.push_back(l::pedal(count));
                disjoint(rows);
                std::vector<Rect> keyboardControls = rows;
                keyboardControls.push_back(l::consoleTitle);
                for (auto r : rows) {
                    const auto label = l::keyboardLabel(r);
                    require(inside(l::console, label), "keyboard label bounds");
                    keyboardControls.push_back(label);
                }
                disjoint(keyboardControls);
                for (auto r : rows) {
                    require(inside(l::console, r), "manual bounds");
                    const bool isPedal = pedal && r.t == l::pedal(count).t;
                    for (int low = 0; low < 128; ++low)
                        for (int high = low; high < 128; ++high) {
                            const auto keys = keyboard(r, 0, low, high, isPedal);
                            require(keys.size() == size_t(high - low + 1), "key count");
                            for (const auto &k : keys) {
                                require(inside(r, k.rect), "key bounds");
                                const auto *pressed =
                                    hit(keys, (k.rect.l + k.rect.r) * .5f,
                                        k.black ? (k.rect.t + k.rect.b) * .5f : k.rect.b - 1.f);
                                require(pressed && pressed->note == k.note, "wrong note hit");
                            }
                            ++keyboardCases;
                        }
                }
            }
        }
        std::cout << "OK: " << pageCases << " stop pages, " << keyboardCases
                  << " keyboard layouts, " << divisionCases
                  << " division configurations; all settings and slider bounds valid\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
