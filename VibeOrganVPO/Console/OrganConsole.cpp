#include "Console/OrganConsole.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace vpo {
namespace {
// Length prefixes keep IDs unambiguous even when names contain punctuation.
std::string idPart(const std::string &value) {
    return "/" + std::to_string(value.size()) + ":" + value;
}

template <typename Map, typename Value>
bool setValue(Map &values, const std::string &id, Value value) {
    auto entry = values.find(id);
    if (entry == values.end())
        return false;
    entry->second = value;
    return true;
}

bool validPosition(double value) {
    return std::isfinite(value) && value >= 0 && value <= 1;
}

bool validTremulant(const TremulantSetting &setting) {
    return std::isfinite(setting.rateHz) && setting.rateHz >= 0.1 && setting.rateHz <= 12 &&
           std::isfinite(setting.depth) && setting.depth >= 0 && setting.depth <= 0.5;
}
}

OrganConsole::OrganConsole(const organ::Engine &engine, organ::StopRanks ranks,
                           ConsoleOptions options)
    : state_(options.bankCount) {
    if (options.transpose < -24 || options.transpose > 24)
        throw std::invalid_argument("Transposition must be within -24 to +24 semitones");
    transpose_ = options.transpose;
    const auto &divisions = engine.divisions();
    const auto &stops = engine.stops();
    if (ranks.size() != stops.size())
        throw std::invalid_argument("Stop metadata does not match the instrument");

    auto pedalDivisions = options.pedalDivisions.value_or(std::vector<std::string>{});
    auto enclosedDivisions = options.enclosedDivisions.value_or(std::vector<std::string>{});
    for (const auto &division : divisions) {
        const auto &id = division.name;
        if (!options.pedalDivisions && id == "pedal")
            pedalDivisions.push_back(id);
        if (!options.enclosedDivisions && id == "swell")
            enclosedDivisions.push_back(id);
        divisionIndices_.emplace(id, definition_.manuals.size());
        definition_.manuals.push_back({division, false});
        state_.heldKeys.try_emplace(id);
    }
    for (const auto &id : pedalDivisions) {
        auto manual = std::find_if(definition_.manuals.begin(), definition_.manuals.end(),
                                   [&](const Manual &item) { return item.division.name == id; });
        if (manual == definition_.manuals.end() || manual->pedalboard)
            throw std::invalid_argument("Invalid pedalboard division: " + id);
        manual->pedalboard = true;
    }
    for (const auto &id : enclosedDivisions) {
        const auto pedalId = "expression" + idPart(id);
        if (!state_.heldKeys.count(id) || !state_.expression.emplace(pedalId, 1.0).second)
            throw std::invalid_argument("Invalid expression division: " + id);
        definition_.expressionPedals.push_back({pedalId, id});
    }

    std::map<std::string, unsigned> stopOccurrences;
    for (std::size_t i = 0; i < stops.size(); ++i) {
        const auto &stop = stops[i];
        const auto &divisionId = divisions.at(stop.division).name;
        const auto prefix = "stop" + idPart(divisionId) + idPart(stop.name);
        const auto id = prefix + "/" + std::to_string(++stopOccurrences[prefix]);
        definition_.stops.push_back({id, stop.name, divisionId, std::move(ranks[i])});
        state_.registration.stops.emplace(id, stop.enabled);
    }
    for (std::size_t i = 0; i < divisions.size(); ++i) {
        const auto &played = divisions[i].name;
        const auto tremulantId = "tremulant" + idPart(played);
        definition_.tremulants.push_back({tremulantId, played});
        state_.registration.tremulants.emplace(
            tremulantId, TremulantSetting{engine.tremRate(int(i)), engine.tremDepth(int(i))});
    }
    for (const int semitones : {0, 12, -12}) {
        for (std::size_t played = 0; played < divisions.size(); ++played) {
            for (std::size_t sounding = 0; sounding < divisions.size(); ++sounding) {
                if (semitones == 0 && played == sounding)
                    continue;
                const auto &origin = divisions[played].name;
                const auto &target = divisions[sounding].name;
                auto id = "coupler" + idPart(origin) + idPart(target);
                if (semitones != 0)
                    id += "/" + std::to_string(semitones);
                definition_.couplers.push_back({id, origin, target, semitones});
                routes_.push_back({played, sounding});
                state_.registration.couplers.emplace(
                    id, semitones == 0 && engine.coupled(int(played), int(sounding)));
            }
        }
    }

    if (!validCrescendo(options.crescendoSteps))
        throw std::invalid_argument("Invalid initial crescendo sequence");
    definition_.crescendo.steps = std::move(options.crescendoSteps);
    for (unsigned i = 0; i < options.bankCount; ++i)
        definition_.combinationBanks.push_back("bank/" + std::to_string(i + 1));
    for (unsigned i = 0; i < options.pistonCount; ++i)
        definition_.pistons.push_back({"piston/" + std::to_string(i + 1), std::nullopt});
    for (const auto &division : divisions)
        for (unsigned i = 0; i < options.divisionPistonCount; ++i)
            definition_.pistons.push_back(
                {"divisional" + idPart(division.name) + "/" + std::to_string(i + 1),
                 division.name});
    for (auto &item : options.reversiblePistons) {
        if (item.id.empty() || reversible(item.id) ||
            (item.control == ReversibleControl::Tremulant &&
             (!validTremulant({5., item.tremulantDepth}) || item.tremulantDepth == 0.)))
            throw std::invalid_argument("Invalid reversible piston: " + item.id);
        definition_.reversiblePistons.push_back(std::move(item));
        if (!reversibleActive(definition_.reversiblePistons.back().id).has_value())
            throw std::invalid_argument("Unknown reversible piston target");
    }
}

Registration OrganConsole::effectiveRegistration() const {
    auto result = state_.registration;
    definition_.crescendo.apply(result, state_.crescendo);
    return result;
}

bool OrganConsole::validCrescendo(const std::vector<CrescendoStep> &steps) const {
    const auto validChanges = [](const auto &known, const auto &add, const auto &remove) {
        return std::all_of(add.begin(), add.end(),
                           [&](const auto &id) {
                               return known.count(id) &&
                                      std::find(remove.begin(), remove.end(), id) == remove.end();
                           }) &&
               std::all_of(remove.begin(), remove.end(),
                           [&](const auto &id) { return known.count(id); });
    };
    return std::all_of(steps.begin(), steps.end(), [&](const auto &step) {
        return validChanges(state_.registration.stops, step.stopIds, step.removeStopIds) &&
               validChanges(state_.registration.couplers, step.couplerIds, step.removeCouplerIds);
    });
}

bool KeyActivations::hasSource(std::size_t destination, int note, std::size_t origin,
                               int originNote) const {
    if (destination >= sources_.size() || origin >= sources_.size() || note < 0 || note >= 128 ||
        originNote < 0 || originNote >= 128)
        return false;
    const int shift = note - originNote;
    return (shift == -12 || shift == 0 || shift == 12) &&
           sources_[destination][note].test(origin * shifts + (shift / 12 + 1));
}

std::size_t KeyActivations::sourceCount(std::size_t destination, int note) const {
    return destination < sources_.size() && note >= 0 && note < 128
               ? sources_[destination][note].count()
               : 0;
}

void KeyActivations::add(std::size_t destination, int note, std::size_t origin, int semitones) {
    sources_[destination][note].set(origin * shifts + (semitones / 12 + 1));
    keys[destination][note / 64] |= std::uint64_t{1} << (note % 64);
}

KeyActivations OrganConsole::keyActivations(const Registration &registration) const {
    KeyActivations result;
    for (std::size_t d = 0; d < definition_.manuals.size(); ++d) {
        const auto &manual = definition_.manuals[d].division;
        const auto &keys = state_.heldKeys.at(manual.name);
        for (int n = std::max(manual.low, manual.low - transpose_);
             n <= std::min(manual.high, manual.high - transpose_); ++n)
            if (keys[n])
                result.add(d, n + transpose_, d, 0);
    }
    // A route reads physical keys from its origin. Coupled keys never drive another route.
    for (std::size_t i = 0; i < routes_.size(); ++i) {
        const auto &control = definition_.couplers[i];
        if (!registration.couplers.at(control.id))
            continue;
        const auto [played, sounding] = routes_[i];
        const auto &origin = definition_.manuals[played].division;
        const auto &target = definition_.manuals[sounding].division;
        const auto &keys = state_.heldKeys.at(origin.name);
        const int shift = transpose_ + control.semitones;
        const int low = std::max({origin.low, origin.low - transpose_, target.low - shift});
        const int high = std::min({origin.high, origin.high - transpose_, target.high - shift});
        for (int n = low; n <= high; ++n)
            if (keys[n])
                result.add(sounding, n + shift, played, control.semitones);
    }
    return result;
}

std::vector<std::string> OrganConsole::cyclicCouplers() const {
    const auto registration = effectiveRegistration();
    const auto count = definition_.manuals.size();
    std::array<std::bitset<organ::maxDivisions>, organ::maxDivisions> reachable{};
    for (std::size_t i = 0; i < routes_.size(); ++i) {
        const auto [played, sounding] = routes_[i];
        if (played != sounding && registration.couplers.at(definition_.couplers[i].id))
            reachable[played].set(sounding);
    }
    for (std::size_t via = 0; via < count; ++via)
        for (std::size_t from = 0; from < count; ++from)
            if (reachable[from][via])
                reachable[from] |= reachable[via];

    std::vector<std::string> cyclic;
    for (std::size_t i = 0; i < routes_.size(); ++i) {
        const auto [played, sounding] = routes_[i];
        const auto &id = definition_.couplers[i].id;
        if (played != sounding && reachable[sounding][played] && registration.couplers.at(id))
            cyclic.push_back(id);
    }
    return cyclic;
}

bool OrganConsole::apply(const ConsoleCommand &command) {
    const bool applied =
        std::visit([this](const auto &value) { return applyCommand(value); }, command);
    if (applied && observer_)
        observer_();
    return applied;
}

bool OrganConsole::applyCommand(const SetKey &command) {
    const auto index = divisionIndices_.find(command.divisionId);
    if (index == divisionIndices_.end())
        return false;
    const auto &division = definition_.manuals[index->second].division;
    if (command.note < division.low || command.note > division.high)
        return false;
    auto &sources = heldBySource_[index->second];
    sources[command.source == KeySource::Midi ? 1 : 0].set(command.note, command.down);
    state_.heldKeys.at(command.divisionId)
        .set(command.note, sources[0][command.note] || sources[1][command.note]);
    return true;
}

bool OrganConsole::applyCommand(const ReleaseKeys &) {
    heldBySource_ = {};
    for (auto &entry : state_.heldKeys)
        entry.second.reset();
    return true;
}

bool OrganConsole::applyCommand(const SetStop &command) {
    return setValue(state_.registration.stops, command.id, command.enabled);
}

bool OrganConsole::applyCommand(const SetCoupler &command) {
    return setValue(state_.registration.couplers, command.id, command.enabled);
}

bool OrganConsole::applyCommand(const SetTremulant &command) {
    return validTremulant(command.setting) &&
           setValue(state_.registration.tremulants, command.id, command.setting);
}

bool OrganConsole::applyCommand(const SetExpression &command) {
    return validPosition(command.position) &&
           setValue(state_.expression, command.id, command.position);
}

bool OrganConsole::applyCommand(const SetCrescendo &command) {
    if (command.id != definition_.crescendo.id || !validPosition(command.position))
        return false;
    state_.crescendo = command.position;
    return true;
}

const ConsolePiston *OrganConsole::piston(const std::string &id) const {
    const auto found = std::find_if(definition_.pistons.begin(), definition_.pistons.end(),
                                    [&](const auto &item) { return item.id == id; });
    return found == definition_.pistons.end() ? nullptr : &*found;
}

std::optional<bool> OrganConsole::pistonActive(const std::string &id) const {
    const auto *control = piston(id);
    if (!control)
        return std::nullopt;
    if (!control->divisionId)
        return state_.activePiston == id;
    const auto active = state_.activeDivisionPistons.find(*control->divisionId);
    return active != state_.activeDivisionPistons.end() && active->second == id;
}

const ReversiblePiston *OrganConsole::reversible(const std::string &id) const {
    const auto &items = definition_.reversiblePistons;
    const auto found =
        std::find_if(items.begin(), items.end(), [&](const auto &item) { return item.id == id; });
    return found == items.end() ? nullptr : &*found;
}

std::optional<bool> OrganConsole::reversibleActive(const std::string &id) const {
    const auto *item = reversible(id);
    if (!item)
        return std::nullopt;
    const auto &state = state_.registration;
    switch (item->control) {
    case ReversibleControl::Stop: {
        const auto control = state.stops.find(item->targetId);
        if (control != state.stops.end())
            return control->second;
        break;
    }
    case ReversibleControl::Coupler: {
        const auto control = state.couplers.find(item->targetId);
        if (control != state.couplers.end())
            return control->second;
        break;
    }
    case ReversibleControl::Tremulant: {
        const auto control = state.tremulants.find(item->targetId);
        if (control != state.tremulants.end())
            return control->second.depth > 0;
        break;
    }
    }
    return std::nullopt;
}

bool OrganConsole::copyRegistration(Registration &target, const Registration &source,
                                    const ConsolePiston &scope) const {
    const auto owns = [&](const std::string &division) {
        return !scope.divisionId || *scope.divisionId == division;
    };
    bool applied = false;
    for (const auto &stop : definition_.stops) {
        const auto value = source.stops.find(stop.id);
        if (owns(stop.divisionId) && value != source.stops.end()) {
            target.stops.insert_or_assign(stop.id, value->second);
            applied = true;
        }
    }
    for (const auto &coupler : definition_.couplers) {
        const auto value = source.couplers.find(coupler.id);
        if (owns(coupler.playedDivisionId) && value != source.couplers.end()) {
            target.couplers.insert_or_assign(coupler.id, value->second);
            applied = true;
        }
    }
    for (const auto &tremulant : definition_.tremulants) {
        const auto value = source.tremulants.find(tremulant.id);
        if (owns(tremulant.divisionId) && value != source.tremulants.end() &&
            validTremulant(value->second)) {
            target.tremulants.insert_or_assign(tremulant.id, value->second);
            applied = true;
        }
    }
    return applied;
}

bool OrganConsole::applyCommand(const CapturePiston &command) {
    const auto *control = piston(command.id);
    Registration captured;
    if (!control || !copyRegistration(captured, state_.registration, *control))
        return false;
    return state_.combinations.store(state_.combinations.activeBank(), command.id,
                                     std::move(captured));
}

bool OrganConsole::applyCommand(const RecallPiston &command) {
    const auto *control = piston(command.id);
    const auto *stored = state_.combinations.find(state_.combinations.activeBank(), command.id);
    if (!control || !stored)
        return false;
    auto recalled = state_.registration;
    if (!copyRegistration(recalled, *stored, *control))
        return false;
    if (control->divisionId)
        state_.activeDivisionPistons.insert_or_assign(*control->divisionId, command.id);
    else {
        state_.activePiston = command.id;
        state_.activeDivisionPistons.clear();
    }
    state_.registration = std::move(recalled);
    return true;
}

std::vector<std::string> OrganConsole::sequenceSlots() const {
    std::vector<std::string> slots;
    for (const auto &control : definition_.pistons) {
        if (control.divisionId)
            continue;
        const auto *registration =
            state_.combinations.find(state_.combinations.activeBank(), control.id);
        Registration compatible;
        if (registration && copyRegistration(compatible, *registration, control))
            slots.push_back(control.id);
    }
    return slots;
}

bool OrganConsole::canNavigate() const {
    return !sequenceSlots().empty();
}

bool OrganConsole::applyCommand(const NavigateRegistration &command) {
    const auto next =
        CombinationSequencer::step(sequenceSlots(), state_.activePiston, command.forward);
    return next && applyCommand(RecallPiston{*next});
}

bool OrganConsole::applyCommand(const PressPiston &command) {
    if (!state_.setArmed)
        return applyCommand(RecallPiston{command.id});
    if (!applyCommand(CapturePiston{command.id}))
        return false;
    state_.setArmed = false;
    return true;
}

bool OrganConsole::applyCommand(const SelectCombinationBank &command) {
    const auto previous = state_.combinations.activeBank();
    if (!state_.combinations.select(command.bank))
        return false;
    if (previous != command.bank) {
        state_.activePiston.reset();
        state_.activeDivisionPistons.clear();
    }
    return true;
}

bool OrganConsole::applyCommand(const StoreCombination &command) {
    return piston(command.id) &&
           state_.combinations.store(command.bank, command.id, command.registration);
}

bool OrganConsole::applyCommand(const ArmCombinationSet &command) {
    state_.setArmed = command.armed;
    return true;
}

bool OrganConsole::generalCancelled() const {
    const auto &state = state_.registration;
    const auto enabled = [](const auto &entry) { return entry.second; };
    return state_.crescendo == 0 && std::none_of(state.stops.begin(), state.stops.end(), enabled) &&
           std::none_of(state.couplers.begin(), state.couplers.end(), enabled) &&
           std::none_of(state.tremulants.begin(), state.tremulants.end(),
                        [](const auto &entry) { return entry.second.depth > 0; });
}

bool OrganConsole::applyCommand(const GeneralCancel &) {
    for (auto &entry : state_.registration.stops)
        entry.second = false;
    for (auto &entry : state_.registration.couplers)
        entry.second = false;
    for (auto &entry : state_.registration.tremulants)
        entry.second.depth = 0;
    state_.crescendo = 0;
    state_.setArmed = false;
    state_.activePiston.reset();
    state_.activeDivisionPistons.clear();
    return true;
}

bool OrganConsole::applyCommand(const PressReversiblePiston &command) {
    const auto *item = reversible(command.id);
    const auto active = reversibleActive(command.id);
    if (!item || !active.has_value())
        return false;
    switch (item->control) {
    case ReversibleControl::Stop:
        return applyCommand(SetStop{item->targetId, !*active});
    case ReversibleControl::Coupler:
        return applyCommand(SetCoupler{item->targetId, !*active});
    case ReversibleControl::Tremulant: {
        auto setting = state_.registration.tremulants.at(item->targetId);
        setting.depth = *active ? 0. : item->tremulantDepth;
        return applyCommand(SetTremulant{item->targetId, setting});
    }
    }
    return false;
}

RegistrationSnapshot OrganConsole::registrationSnapshot() const {
    return {state_.registration, state_.combinations, state_.expression, state_.crescendo,
            state_.activePiston, state_.activeDivisionPistons};
}

void OrganConsole::restoreRegistration(const RegistrationSnapshot &snapshot) {
    auto manual = state_.registration;
    copyRegistration(manual, snapshot.manual, {});
    CombinationMemory memory(state_.combinations.bankCount());
    memory.select(snapshot.memory.activeBank());
    for (const auto &[address, registration] : snapshot.memory.slots()) {
        const auto &[bank, id] = address;
        if (piston(id))
            memory.store(bank, id, registration);
    }
    const auto selected = [&](const std::string &id, const std::optional<std::string> &division) {
        const auto *control = piston(id);
        const auto *saved = memory.find(memory.activeBank(), id);
        Registration compatible;
        return control && control->divisionId == division && saved &&
               copyRegistration(compatible, *saved, *control);
    };
    auto expression = state_.expression;
    for (const auto &[id, position] : snapshot.expression)
        if (validPosition(position))
            setValue(expression, id, position);
    std::map<std::string, std::string> divisional;
    for (const auto &[division, id] : snapshot.activeDivisional)
        if (selected(id, division))
            divisional.emplace(division, id);
    state_.activePiston = snapshot.activeGeneral && selected(*snapshot.activeGeneral, {})
                              ? snapshot.activeGeneral
                              : std::nullopt;
    state_.activeDivisionPistons = std::move(divisional);
    state_.registration = std::move(manual);
    state_.expression = std::move(expression);
    state_.combinations = std::move(memory);
    state_.crescendo = validPosition(snapshot.crescendo) ? snapshot.crescendo : 0.;
    state_.setArmed = false;
    if (observer_)
        observer_();
}

bool OrganConsole::applyCommand(const ConfigureCrescendo &command) {
    if (!validCrescendo(command.steps))
        return false;
    definition_.crescendo.steps = command.steps;
    return true;
}

bool OrganConsole::applyCommand(const ProgramCrescendoLevel &command) {
    auto &steps = definition_.crescendo.steps;
    if (command.remove) {
        if (command.index >= steps.size())
            return false;
        steps.erase(steps.begin() + static_cast<std::ptrdiff_t>(command.index));
        return true;
    }
    if (command.index > steps.size())
        return false;
    definition_.crescendo.program(command.index, state_.registration);
    return true;
}
}
