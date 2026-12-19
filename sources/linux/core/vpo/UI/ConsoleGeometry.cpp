#include "UI/ConsoleGeometry.h"

#include "UI/ConsoleModel.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace vpo::ui {
namespace {
float keyEdge(int note, bool low) {
    const float half = organ::ui::isBlack(note) ? .32f : .5f;
    return organ::ui::whitePosition(note) + (low ? -half : half);
}

// Lays out a row of fixed-width items from the left edge.
Rect take(float &x, float top, float bottom, float w, float gap) {
    const Rect r{x, top, x + w, bottom};
    x += w + gap;
    return r;
}

ColumnGeometry layoutColumn(const Rect &frame, const GeometryInput::Column &column, float s) {
    ColumnGeometry result;
    result.frame = frame;
    const float pad = 4 * s;
    const float gap = 4 * s;
    const float rowHeight = std::max(28.f, 28 * s);
    const float left = frame.l + pad, right = frame.r - pad;
    float y = frame.t + pad;

    result.title = {left, y, right, y + rowHeight};
    y += rowHeight + gap;
    if (column.pistons) {
        // One row while each piston keeps its 28 px touch width; narrow jambs (five divisions
        // in a small window) wrap the pistons onto further rows.
        const float available = right - left;
        const auto perRow = std::min<std::size_t>(
            column.pistons,
            static_cast<std::size_t>(std::max(1.f, std::floor((available + gap) / (28 + gap)))));
        const float step = std::min(46 * s, (available + gap) / perRow);
        for (std::size_t first = 0; first < column.pistons; first += perRow) {
            float x = left;
            for (std::size_t i = first; i < std::min(column.pistons, first + perRow); ++i)
                result.pistons.push_back(take(x, y, y + rowHeight, step - gap, gap));
            y += rowHeight + gap;
        }
    }

    const float innerWidth = right - left;
    const float innerHeight = frame.b - pad - y;
    const float minSlotWidth = 84 * s;
    const float minSlotHeight = std::max(28.f, 30 * s);
    const float maxSlotHeight = 40 * s;
    const auto columns = static_cast<std::size_t>(
        std::max(1.f, std::floor((innerWidth + gap) / (minSlotWidth + gap))));
    auto rows = static_cast<std::size_t>(
        std::max(1.f, std::floor((innerHeight + gap) / (minSlotHeight + gap))));
    const std::size_t items = std::max<std::size_t>(column.items, 1);
    rows = std::min(rows, (items + columns - 1) / columns);
    const std::size_t perPage = rows * columns;
    result.pages = (items + perPage - 1) / perPage;

    const float slotWidth = (innerWidth - (columns - 1) * gap) / columns;
    const float slotHeight =
        std::min(maxSlotHeight, (innerHeight - (rows - 1) * gap) / static_cast<float>(rows));
    for (std::size_t row = 0; row < rows; ++row)
        for (std::size_t c = 0; c < columns; ++c) {
            const float x = left + c * (slotWidth + gap);
            const float top = y + row * (slotHeight + gap);
            result.slots.push_back({x, top, x + slotWidth, top + slotHeight});
        }

    if (result.pages > 1) {
        const float button = std::clamp((right - left) / 4, 28.f, 40 * s);
        result.next = {right - button, result.title.t, right, result.title.b};
        result.previous = {result.next.l - gap - button, result.title.t, result.next.l - gap,
                           result.title.b};
        result.title.r = result.previous.l - gap;
    }
    return result;
}
}

ConsoleGeometry computeConsoleGeometry(const GeometryInput &input) {
    ConsoleGeometry g;
    const float W = std::max(input.width, 1.f), H = std::max(input.height, 1.f);
    const float s = std::clamp(std::min(W / 1100.f, H / 720.f), 1.f, 1.6f);
    g.scale = s;
    g.fontSize = 12.5f * s;
    g.minimumFont = 11.f;
    g.bounds = {0, 0, W, H};
    const float m = 6 * s;
    const float gap = 6 * s;

    // Header: identity, tab, organ, file and Panic.
    const float headerHeight = std::max(36.f, 40 * s);
    g.header = {m, m, W - m, m + headerHeight};
    {
        const float top = g.header.t + 4 * s, bottom = g.header.b - 4 * s;
        float right = g.header.r - 6 * s;
        g.panic = {right - 84 * s, top, right, bottom};
        right = g.panic.l - gap;
        g.load = {right - 112 * s, top, right, bottom};
        right = g.load.l - gap * 2;
        g.recordMode = {right - 92 * s, top, right, bottom};
        right = g.recordMode.l - gap;
        g.record = {right - 96 * s, top, right, bottom};
        // A narrow window gives the brand's room to the organ name.
        float x = g.header.l + 8 * s;
        const float brand = 128 * s;
        const bool showBrand = g.record.l - gap * 2 - (x + brand + gap + 88 * s + gap * 2) >= 150;
        g.brand = showBrand ? take(x, top, bottom, brand, gap) : Rect{x, top, x, bottom};
        g.tab = take(x, top, bottom, 88 * s, gap * 2);
        const float middle = (top + bottom) * .5f;
        g.title = {x, top, g.record.l - gap * 2, middle + 2 * s};
        g.status = {x, middle + 2 * s, g.record.l - gap * 2, bottom};
    }

    // Keyboards and their rows, from the bottom of the window.
    const std::size_t manualRows = input.manuals.size();
    const std::size_t pedalRows = input.pedals.size();
    const float rowGap = 3 * s;
    const float keyslipHeight = std::max(36.f, 40 * s);
    const float available = H - g.header.b - keyslipHeight - 3 * gap - m;
    const float rowUnits = manualRows + 1.3f * pedalRows;
    const float gaps = rowGap * std::max<float>(0, manualRows + pedalRows - 1.f);
    float manualHeight = rowUnits > 0 ? (available * .44f - gaps) / rowUnits : 0;
    manualHeight = std::clamp(manualHeight, 28.f, 76 * s);
    const float minimumJambs = 28 * s + 28 * s + 2 * 30 * s + 24 * s;
    while (manualHeight > 22.f &&
           available - (rowUnits * manualHeight + gaps) < minimumJambs)
        manualHeight -= 1;
    const float pedalHeight = std::min(1.3f * manualHeight, 96 * s);
    const float keyboardHeight = manualRows * manualHeight + pedalRows * pedalHeight + gaps;
    g.keyboardArea = {m, H - m - keyboardHeight, W - m, H - m};
    g.keyslip = {m, g.keyboardArea.t - gap - keyslipHeight, W - m, g.keyboardArea.t - gap};
    g.jambs = {m, g.header.b + gap, W - m, g.keyslip.t - gap};

    // Expression shoes, crescendo and output faders on the right of the keyboards.
    const float sliderWidth = std::clamp(48 * s, 44.f, 72.f);
    float sliderLeft = g.keyboardArea.r - input.sliders * (sliderWidth + gap) + gap;
    for (std::size_t i = 0; i < input.sliders; ++i) {
        const float x = sliderLeft + i * (sliderWidth + gap);
        g.sliders.push_back({x, g.keyboardArea.t, x + sliderWidth, g.keyboardArea.b});
    }
    const float labelWidth = std::clamp(W * .085f, 64.f, 120 * s);
    const float keysLeft = g.keyboardArea.l + labelWidth + gap;
    const float keysRight = (input.sliders ? sliderLeft - gap * 2 : g.keyboardArea.r);

    // All manuals share one key scale so that equal pitches line up vertically.
    int lowest = 127, highest = 0;
    for (const auto &compass : input.manuals) {
        lowest = std::min(lowest, compass.low);
        highest = std::max(highest, compass.high);
    }
    float scale = 0, origin = keysLeft;
    if (lowest <= highest) {
        const float start = keyEdge(lowest, true), end = keyEdge(highest, false);
        scale = std::min((keysRight - keysLeft) / (end - start), 30 * s);
        origin = (keysLeft + keysRight - (end - start) * scale) * .5f - start * scale;
    }
    float y = g.keyboardArea.t;
    for (const auto &compass : input.manuals) {
        const Rect keys{origin + keyEdge(compass.low, true) * scale, y,
                        origin + keyEdge(compass.high, false) * scale, y + manualHeight};
        g.manuals.push_back({{g.keyboardArea.l, y, g.keyboardArea.l + labelWidth, keys.b}, keys});
        y += manualHeight + rowGap;
    }
    for (const auto &compass : input.pedals) {
        const float start = keyEdge(compass.low, true), end = keyEdge(compass.high, false);
        const float centre = lowest <= highest ? origin + (keyEdge(lowest, true) +
                                                           keyEdge(highest, false)) * .5f * scale
                                               : (keysLeft + keysRight) * .5f;
        const float pedalScale =
            std::min((keysRight - keysLeft) / (end - start), std::max(scale * 1.7f, 14.f));
        float left = centre - (end - start) * pedalScale * .5f;
        // Rounding can put the right bound a fraction below the left one: keep them ordered.
        left = std::clamp(left, keysLeft,
                          std::max(keysLeft, keysRight - (end - start) * pedalScale));
        const Rect keys{left, y, left + (end - start) * pedalScale, y + pedalHeight};
        g.pedals.push_back({{g.keyboardArea.l, y, g.keyboardArea.l + labelWidth, keys.b}, keys});
        y += pedalHeight + rowGap;
    }

    // Keyslip: bank, Set, general pistons, General Cancel and the sequencer.
    {
        const float top = g.keyslip.t + 4 * s, bottom = g.keyslip.b - 4 * s;
        const float inner = 8 * s;
        float sequence = 76 * s, bankLabel = 80 * s, arrow = 40 * s, action = 56 * s;
        const float generalMin = 32 * s, generalMax = 60 * s;
        const std::size_t generals = input.generalPistons;
        const auto required = [&](float generalWidth) {
            return 2 * inner + arrow * 2 + bankLabel + action * 2 + sequence * 2 +
                   generals * (generalWidth + gap) + 6 * gap + 4 * gap;
        };
        const float total = width(g.keyslip);
        if (required(generalMin) > total) {
            const float ratio = std::max(.6f, total / required(generalMin));
            sequence *= ratio;
            bankLabel *= ratio;
            action *= ratio;
        }
        const float fixed = required(0) - generals * gap;
        const float generalWidth =
            generals ? std::clamp((total - fixed) / generals - gap, std::min(generalMin, 30.f),
                                  generalMax)
                     : 0;
        float x = g.keyslip.l + inner;
        g.bankPrevious = take(x, top, bottom, arrow, gap);
        g.bank = take(x, top, bottom, bankLabel, gap);
        g.bankNext = take(x, top, bottom, arrow, gap * 3);
        g.set = take(x, top, bottom, action, gap);
        for (std::size_t i = 0; i < generals; ++i)
            g.generals.push_back(take(x, top, bottom, generalWidth, gap));
        g.cancel = take(x, top, bottom, action, gap * 3);
        const float right = g.keyslip.r - inner;
        g.next = {right - sequence, top, right, bottom};
        g.previous = {g.next.l - gap - sequence, top, g.next.l - gap, bottom};
    }

    // Jambs: one column per division, wider for larger divisions.
    const std::size_t columns = input.columns.size();
    if (columns) {
        const std::size_t totalItems = std::accumulate(
            input.columns.begin(), input.columns.end(), std::size_t{0},
            [](std::size_t sum, const auto &column) { return sum + std::max<std::size_t>(column.items, 1); });
        const float jambWidth = width(g.jambs) - (columns - 1) * gap;
        float x = g.jambs.l;
        for (std::size_t i = 0; i < columns; ++i) {
            const float share = .5f / columns +
                                .5f * std::max<std::size_t>(input.columns[i].items, 1) / totalItems;
            const float w = i + 1 == columns ? g.jambs.r - x : jambWidth * share;
            g.columns.push_back(layoutColumn({x, g.jambs.t, x + w, g.jambs.b}, input.columns[i], s));
            x += w + gap;
        }
    }
    return g;
}

std::size_t jambItemCount(const ConsoleLayoutModel &model, int division) {
    const auto &item = model.divisions.at(division);
    return item.stops.size() + 1 + item.couplers.size();
}

GeometryInput geometryInput(const ConsoleLayoutModel *model, float width, float height) {
    GeometryInput input;
    input.width = width;
    input.height = height;
    if (!model)
        return input;
    for (const int division : model->jambs)
        input.columns.push_back({jambItemCount(*model, division),
                                 model->divisions[division].pistons.size()});
    for (const int division : model->manuals)
        input.manuals.push_back({model->divisions[division].low, model->divisions[division].high});
    for (const int division : model->pedalboards)
        input.pedals.push_back({model->divisions[division].low, model->divisions[division].high});
    input.sliders = model->expressions.size() + 1 + outputFaders;
    input.generalPistons = model->generalPistons.size();
    return input;
}
}
