#include "Registration.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <stdexcept>

namespace vpo {
CombinationMemory::CombinationMemory(unsigned banks) : banks_(banks) {
    if (!banks)
        throw std::invalid_argument("At least one combination bank is required");
}

bool CombinationMemory::select(unsigned bank) {
    if (bank >= banks_)
        return false;
    activeBank_ = bank;
    return true;
}

const Registration *CombinationMemory::find(unsigned bank, const std::string &id) const {
    const auto stored = slots_.find({bank, id});
    return stored == slots_.end() ? nullptr : &stored->second;
}

bool CombinationMemory::store(unsigned bank, const std::string &id, Registration registration) {
    if (bank >= banks_ || id.empty())
        return false;
    slots_.insert_or_assign({bank, id}, std::move(registration));
    return true;
}

std::optional<std::string> CombinationSequencer::step(const std::vector<std::string> &slots,
                                                      const std::optional<std::string> &current,
                                                      bool forward) {
    if (slots.empty())
        return std::nullopt;
    const auto active = current ? std::find(slots.begin(), slots.end(), *current) : slots.end();
    if (active == slots.end())
        return forward ? slots.front() : slots.back();
    if (forward) {
        const auto next = std::next(active);
        return next == slots.end() ? slots.front() : *next;
    }
    return active == slots.begin() ? slots.back() : *std::prev(active);
}

std::size_t CrescendoSequence::level(double position) const {
    if (!std::isfinite(position))
        return 0;
    return static_cast<std::size_t>(std::clamp(position, 0., 1.) * steps.size());
}

void CrescendoSequence::program(std::size_t index, const Registration &target) {
    if (index > steps.size())
        throw std::out_of_range("Crescendo level out of range");
    Registration drawn{target.stops, target.couplers, {}};
    for (auto *values : {&drawn.stops, &drawn.couplers})
        for (auto &entry : *values)
            entry.second = false;
    applyLevels(drawn, index);
    CrescendoStep step;
    const auto difference = [](const auto &now, const auto &wanted, auto &add, auto &remove) {
        for (const auto &[id, enabled] : wanted) {
            if (enabled && !now.at(id))
                add.push_back(id);
            else if (!enabled && now.at(id))
                remove.push_back(id);
        }
    };
    difference(drawn.stops, target.stops, step.stopIds, step.removeStopIds);
    difference(drawn.couplers, target.couplers, step.couplerIds, step.removeCouplerIds);
    if (index == steps.size())
        steps.push_back(std::move(step));
    else
        steps[index] = std::move(step);
}

void CrescendoSequence::apply(Registration &registration, double position) const {
    applyLevels(registration, level(position));
}

void CrescendoSequence::applyLevels(Registration &registration, std::size_t count) const {
    const auto set = [](auto &values, const auto &ids, bool enabled) {
        for (const auto &id : ids) {
            const auto entry = values.find(id);
            if (entry != values.end())
                entry->second = enabled;
        }
    };
    for (std::size_t i = 0; i < count && i < steps.size(); ++i) {
        const auto &step = steps[i];
        set(registration.stops, step.stopIds, true);
        set(registration.couplers, step.couplerIds, true);
        set(registration.stops, step.removeStopIds, false);
        set(registration.couplers, step.removeCouplerIds, false);
    }
}
}
