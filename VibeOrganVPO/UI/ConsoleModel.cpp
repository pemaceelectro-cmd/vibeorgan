#include "UI/ConsoleModel.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <map>
#include <tuple>

namespace vpo::ui {
namespace {
// Conventional manual numbering, from the lowest keyboard upwards.
int manualRank(const std::string &id) {
    static const std::map<std::string, int> ranks{
        {"choir", 0}, {"positive", 1}, {"great", 2}, {"bombarde", 3},
        {"swell", 4}, {"solo", 5},     {"echo", 6}};
    const auto found = ranks.find(id);
    return found == ranks.end() ? 7 : found->second;
}

std::string lowercase(std::string text) {
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

bool containsAny(const std::string &text, std::initializer_list<const char *> words) {
    return std::any_of(words.begin(), words.end(),
                       [&](const char *word) { return text.find(word) != std::string::npos; });
}

// Lower stages enter the crescendo first. Negative values never enter it.
int crescendoStage(const StopControl &stop) {
    const auto name = lowercase(stop.name);
    if (containsAny(name, {"celeste", "c\xc3\xa9leste", "unda maris", "voix humaine", "vox humana",
                           "vox angelica", "voix angelique"}))
        return -1;
    if (containsAny(name, {"trompet", "trumpet", "bombard", "clairon", "posaune", "tuba", "cornopean",
                           "trombone", "fagott", "basson", "bassoon", "hautbois", "oboe", "cromorne",
                           "krummhorn", "regal", "clarin", "dulzian", "schalmei", "ophicleide",
                           "cor anglais", "cornet"}))
        return containsAny(name, {"cornet"}) ? 4 : 5;
    double lowest = 0;
    std::size_t ranks = 0;
    for (const auto &section : stop.sections) {
        ranks = std::max(ranks, section.frequencyMultipliers.size());
        for (const double ratio : section.frequencyMultipliers)
            lowest = lowest == 0 ? ratio : std::min(lowest, ratio);
    }
    if (ranks > 1 || containsAny(name, {"fourniture", "cymbal", "mixtur", "plein jeu", "scharf",
                                        "sesquialt", "acuta", "progressio"}))
        return 4;
    if (lowest <= 0)
        return 2;
    const double octave = std::log2(lowest);
    if (std::abs(octave - std::round(octave)) > 0.01)
        return 3; // Mutations.
    if (octave < -1.5)
        return 2; // 32' tone after the foundations.
    if (octave <= 0.01)
        return 0; // 16' and 8'.
    return octave <= 1.01 ? 1 : 2;
}
}

std::string divisionLabel(const std::string &id) {
    if (id.empty())
        return "Division";
    std::string label = id;
    bool start = true;
    for (char &c : label) {
        if (c == '_' || c == '-') {
            c = ' ';
            start = true;
        } else if (start) {
            c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
            start = false;
        }
    }
    return label;
}

std::string couplerLabel(const std::string &played, const std::string &sounding, int semitones) {
    const auto from = divisionLabel(sounding);
    if (played == sounding)
        return from + (semitones > 0 ? " Super-Octave" : " Sub-Octave");
    auto label = from + " to " + divisionLabel(played);
    if (semitones > 0)
        label += " 4'";
    else if (semitones < 0)
        label += " 16'";
    return label;
}

std::shared_ptr<const ConsoleLayoutModel>
buildLayoutModel(const ConsoleDefinition &definition, std::string organName,
                 std::filesystem::path organPath) {
    auto model = std::make_shared<ConsoleLayoutModel>();
    model->organName = std::move(organName);
    model->organPath = std::move(organPath);
    std::map<std::string, int> divisionIndex;
    for (const auto &manual : definition.manuals) {
        const auto &division = manual.division;
        divisionIndex.emplace(division.name, static_cast<int>(model->divisions.size()));
        model->divisions.push_back({division.name, divisionLabel(division.name), division.low,
                                    division.high, manual.pedalboard, {}, {}, {}, {}});
    }
    for (const auto &tremulant : definition.tremulants)
        model->divisions.at(divisionIndex.at(tremulant.divisionId)).tremulantId = tremulant.id;
    for (const auto &stop : definition.stops) {
        const int division = divisionIndex.at(stop.divisionId);
        model->divisions[division].stops.push_back(static_cast<int>(model->stops.size()));
        model->stops.push_back({stop.id, stop.name, division});
    }
    // Unison couplers come first, then octave couplers, in definition order.
    for (const int semitones : {0, 12, -12})
        for (std::size_t i = 0; i < definition.couplers.size(); ++i) {
            const auto &coupler = definition.couplers[i];
            if (coupler.semitones != semitones)
                continue;
            const int played = divisionIndex.at(coupler.playedDivisionId);
            const int sounding = divisionIndex.at(coupler.soundingDivisionId);
            model->divisions[played].couplers.push_back(static_cast<int>(model->couplers.size()));
            model->couplers.push_back(
                {coupler.id,
                 couplerLabel(coupler.playedDivisionId, coupler.soundingDivisionId, semitones),
                 played, sounding, semitones});
        }
    for (const auto &pedal : definition.expressionPedals)
        model->expressions.push_back(
            {pedal.id, divisionLabel(pedal.divisionId), divisionIndex.at(pedal.divisionId)});
    for (const auto &piston : definition.pistons) {
        if (!piston.divisionId) {
            model->generalPistons.push_back(piston.id);
            continue;
        }
        const int division = divisionIndex.at(*piston.divisionId);
        model->divisions[division].pistons.push_back(
            static_cast<int>(model->divisionalPistons.size()));
        model->divisionalPistons.push_back(piston.id);
        model->divisionalPistonDivisions.push_back(division);
    }
    model->crescendoId = definition.crescendo.id;
    model->crescendoLevels = definition.crescendo.steps.size();
    model->banks = static_cast<unsigned>(std::max<std::size_t>(1, definition.combinationBanks.size()));

    // Keyboards: highest manual at the top, pedalboards below the manuals.
    // Jambs: pedal on the left, then the manuals from the lowest keyboard upwards.
    std::vector<int> manuals;
    for (int d = 0; d < static_cast<int>(model->divisions.size()); ++d)
        (model->divisions[d].pedalboard ? model->pedalboards : manuals).push_back(d);
    std::stable_sort(manuals.begin(), manuals.end(), [&](int a, int b) {
        return manualRank(model->divisions[a].id) < manualRank(model->divisions[b].id);
    });
    model->jambs = model->pedalboards;
    model->jambs.insert(model->jambs.end(), manuals.begin(), manuals.end());
    model->manuals.assign(manuals.rbegin(), manuals.rend());
    return model;
}

void captureConsoleState(const OrganConsole &console, ConsoleSnapshot &snapshot) {
    const auto &layout = *snapshot.layout;
    const auto &state = console.state();
    const auto effective = console.effectiveRegistration();
    snapshot.stops.resize(layout.stops.size());
    snapshot.effectiveStops.resize(layout.stops.size());
    for (std::size_t i = 0; i < layout.stops.size(); ++i) {
        snapshot.stops[i] = state.registration.stops.at(layout.stops[i].id);
        snapshot.effectiveStops[i] = effective.stops.at(layout.stops[i].id);
    }
    snapshot.couplers.resize(layout.couplers.size());
    snapshot.effectiveCouplers.resize(layout.couplers.size());
    for (std::size_t i = 0; i < layout.couplers.size(); ++i) {
        snapshot.couplers[i] = state.registration.couplers.at(layout.couplers[i].id);
        snapshot.effectiveCouplers[i] = effective.couplers.at(layout.couplers[i].id);
    }
    const auto activations = console.keyActivations(effective);
    snapshot.tremulants.resize(layout.divisions.size());
    snapshot.held.resize(layout.divisions.size());
    snapshot.sounding.resize(layout.divisions.size());
    for (std::size_t d = 0; d < layout.divisions.size(); ++d) {
        const auto &division = layout.divisions[d];
        snapshot.tremulants[d] = state.registration.tremulants.at(division.tremulantId).depth > 0;
        snapshot.held[d] = state.heldKeys.at(division.id);
        auto &sounding = snapshot.sounding[d];
        sounding.reset();
        for (int note = 0; note < 128; ++note)
            sounding.set(note, (activations.keys[d][note / 64] >> (note % 64)) & 1u);
    }
    snapshot.expression.resize(layout.expressions.size());
    for (std::size_t i = 0; i < layout.expressions.size(); ++i)
        snapshot.expression[i] = state.expression.at(layout.expressions[i].id);
    snapshot.crescendo = state.crescendo;
    snapshot.crescendoLevel = console.definition().crescendo.level(state.crescendo);

    const auto &memory = state.combinations;
    snapshot.bank = memory.activeBank();
    const auto stored = [&](const std::string &id) {
        return memory.find(memory.activeBank(), id) != nullptr;
    };
    snapshot.generalActive.resize(layout.generalPistons.size());
    snapshot.generalStored.resize(layout.generalPistons.size());
    for (std::size_t i = 0; i < layout.generalPistons.size(); ++i) {
        snapshot.generalActive[i] = console.pistonActive(layout.generalPistons[i]).value_or(false);
        snapshot.generalStored[i] = stored(layout.generalPistons[i]);
    }
    snapshot.divisionalActive.resize(layout.divisionalPistons.size());
    snapshot.divisionalStored.resize(layout.divisionalPistons.size());
    for (std::size_t i = 0; i < layout.divisionalPistons.size(); ++i) {
        snapshot.divisionalActive[i] =
            console.pistonActive(layout.divisionalPistons[i]).value_or(false);
        snapshot.divisionalStored[i] = stored(layout.divisionalPistons[i]);
    }
    snapshot.setArmed = state.setArmed;
    snapshot.canNavigate = console.canNavigate();
    snapshot.cancelled = console.generalCancelled();
}

std::vector<CrescendoStep> defaultCrescendo(const ConsoleDefinition &definition,
                                            std::size_t levels) {
    struct Candidate {
        int stage;
        int order;
        std::string id;
    };
    std::map<std::string, int> manualOrder;
    for (const auto &manual : definition.manuals)
        manualOrder.emplace(manual.division.name,
                            manual.pedalboard ? -1 : manualRank(manual.division.name));
    std::vector<Candidate> candidates;
    for (std::size_t i = 0; i < definition.stops.size(); ++i) {
        const auto &stop = definition.stops[i];
        const int stage = crescendoStage(stop);
        if (stage >= 0)
            candidates.push_back({stage, static_cast<int>(i), stop.id});
    }
    // Within a stage, alternate divisions so that every keyboard grows together.
    std::map<std::string, int> seen;
    std::vector<std::pair<int, int>> keys(candidates.size());
    for (std::size_t i = 0; i < candidates.size(); ++i) {
        const auto &division = definition.stops[candidates[i].order].divisionId;
        keys[i] = {seen[division + "/" + std::to_string(candidates[i].stage)]++,
                   manualOrder[division]};
    }
    std::vector<std::size_t> order(candidates.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
        return std::tie(candidates[a].stage, keys[a].first, keys[a].second) <
               std::tie(candidates[b].stage, keys[b].first, keys[b].second);
    });

    std::vector<CrescendoStep> steps(std::max<std::size_t>(levels, 2));
    const std::size_t stopLevels = steps.size();
    for (std::size_t i = 0; i < order.size(); ++i)
        steps[i * stopLevels / order.size()].stopIds.push_back(candidates[order[i]].id);
    // Unison couplers to the Great and the pedalboards join after the first third of the travel.
    std::map<std::string, bool> pedalboard;
    for (const auto &manual : definition.manuals)
        pedalboard[manual.division.name] = manual.pedalboard;
    auto &couplerStep = steps[steps.size() / 3];
    for (const auto &coupler : definition.couplers)
        if (coupler.semitones == 0 && !pedalboard[coupler.soundingDivisionId] &&
            (coupler.playedDivisionId == "great" || pedalboard[coupler.playedDivisionId]))
            couplerStep.couplerIds.push_back(coupler.id);
    return steps;
}
}
