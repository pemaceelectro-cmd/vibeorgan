#include "Application/VpoSession.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>

namespace {
void require(bool condition, const char *message) {
    if (!condition)
        throw std::runtime_error(message);
}

template <typename Items, typename Predicate>
const auto &find(const Items &items, Predicate matches) {
    const auto item = std::find_if(items.begin(), items.end(), matches);
    require(item != items.end(), "Expected console control was not found");
    return *item;
}

void testDocuments(const std::filesystem::path &examples) {
    const vpo::VpoSession single(
        examples / "01 English Romantic - Harlton - Bishop and Starr 1869.organ.json");
    const auto &singleDefinition = single.console().definition();
    require(singleDefinition.manuals.size() == 1, "Single manual organ has extra divisions");
    require(!singleDefinition.manuals.front().pedalboard, "Unexpected pedalboard");
    require(singleDefinition.couplers.size() == 2 &&
                std::all_of(singleDefinition.couplers.begin(), singleDefinition.couplers.end(),
                            [](const auto &coupler) { return std::abs(coupler.semitones) == 12; }),
            "Single manual organ should offer upper and lower octave couplers");

    const vpo::VpoSession coupled(examples /
                                  "35 English Chamber - Morecambe - St Barnabas.organ.json");
    const auto &definition = coupled.console().definition();
    require(definition.manuals.size() == 2, "Two divisions were expected");
    require(std::count_if(definition.couplers.begin(), definition.couplers.end(),
                          [](const auto &coupler) { return coupler.semitones == 0; }) == 2,
            "Expected both direct unison directions");
    const auto &couplers = coupled.console().state().registration.couplers;
    require(std::count_if(couplers.begin(), couplers.end(),
                          [](const auto &item) { return item.second; }) == 1,
            "The document's initial coupler was lost");
}

void testConsole(const std::filesystem::path &path) {
    organ::StopRanks ranks;
    const auto bank = organ::compileDocument(path, 48000, ranks);
    require(bank == organ::compileDocument(path, 48000),
            "Console metadata changed the native bank");
    std::istringstream input(bank);
    const auto engine = organ::Engine::load(input);
    const vpo::OrganConsole baseline(*engine, ranks);
    const auto &definition = baseline.definition();
    require(definition.manuals.size() == 3, "Three divisions were expected");
    const auto &pedal = find(definition.manuals,
                             [](const auto &manual) { return manual.division.name == "pedal"; });
    require(pedal.pedalboard, "Pedal division was not identified as a pedalboard");
    const auto &mixture =
        find(definition.stops, [](const auto &stop) { return stop.name == "Fourniture III"; });
    const auto &mixtureSection =
        find(mixture.sections, [](const auto &section) { return section.firstNote == 36; });
    require(mixtureSection.frequencyMultipliers == std::vector<double>{4, 6, 8},
            "Mixture rank definitions were lost");
    require(std::any_of(definition.stops.begin(), definition.stops.end(),
                        [](const auto &stop) {
                            return std::any_of(
                                stop.sections.begin(), stop.sections.end(),
                                [](const auto &section) {
                                    const auto &ratios = section.frequencyMultipliers;
                                    return ratios.size() == 1 && ratios.front() == 3.0;
                                });
                        }),
            "Mutation frequency ratio was lost");

    const auto &stopId = mixture.id;
    const auto &couplerId = definition.couplers.front().id;
    const auto &tremulantId = definition.tremulants.front().id;
    require(definition.expressionPedals.size() == 1 &&
                definition.expressionPedals.front().divisionId == "swell",
            "The default expression pedal should target the swell");
    const auto &expressionId = definition.expressionPedals.front().id;
    const auto &crescendoId = definition.crescendo.id;
    const auto &pistonId = definition.pistons.front().id;

    vpo::ConsoleOptions options;
    options.pedalDivisions = std::vector<std::string>{"pedal", "swell"};
    options.crescendoSteps = {{{stopId}, {}}, {{}, {couplerId}}};
    vpo::VpoSession session(path, options);
    const auto &console = session.console();
    const auto &state = console.state();
    const auto &manuals = console.definition().manuals;
    require(std::count_if(manuals.begin(), manuals.end(),
                          [](const auto &manual) { return manual.pedalboard; }) == 2,
            "Explicit pedalboard mappings were lost");

    require(!session.apply(vpo::RecallPiston{pistonId}), "Empty piston should reject recall");
    require(session.apply(vpo::SetStop{stopId, false}), "Stop ID changed between loads");
    require(session.apply(vpo::SetCoupler{couplerId, false}), "Coupler ID changed between loads");
    require(session.apply(vpo::SetTremulant{tremulantId, {6, 0.1}}), "Tremulant command failed");
    require(session.apply(vpo::SetExpression{expressionId, 0.4}), "Expression command failed");
    require(!session.apply(vpo::SetExpression{expressionId, -0.1}), "Invalid expression accepted");
    require(!session.apply(vpo::SetTremulant{tremulantId, {13, 0.1}}),
            "Invalid tremulant accepted");
    require(!session.apply(vpo::SetStop{"unknown", true}), "Unknown stop accepted");

    require(session.apply(vpo::SetKey{"pedal", pedal.division.low, true}), "Pedal key failed");
    require(!session.apply(vpo::SetKey{"pedal", pedal.division.low - 1, true}),
            "Key outside pedal compass accepted");
    require(state.heldKeys.at("pedal").test(pedal.division.low), "Pedal key was not held");

    require(session.apply(vpo::SetCrescendo{crescendoId, 0.5}), "Crescendo command failed");
    auto effective = console.effectiveRegistration();
    require(effective.stops.at(stopId) && !effective.couplers.at(couplerId),
            "First crescendo step should activate only the stop");
    require(session.apply(vpo::SetCrescendo{crescendoId, 1}), "Crescendo maximum failed");
    effective = console.effectiveRegistration();
    require(effective.stops.at(stopId) && effective.couplers.at(couplerId),
            "Maximum crescendo should activate both steps");
    require(session.apply(vpo::CapturePiston{pistonId}), "Piston capture failed");
    require(session.apply(vpo::SetStop{stopId, true}), "Stop update failed");
    require(session.apply(vpo::SetTremulant{tremulantId, {5, 0}}), "Tremulant update failed");
    require(session.apply(vpo::RecallPiston{pistonId}), "Piston recall failed");
    require(session.apply(vpo::SetCrescendo{crescendoId, 0}), "Crescendo reset failed");
    effective = console.effectiveRegistration();
    require(!effective.stops.at(stopId) && !effective.couplers.at(couplerId),
            "Piston captured the crescendo overlay instead of the base registration");
    require(effective.tremulants.at(tremulantId).rateHz == 6 &&
                effective.tremulants.at(tremulantId).depth == 0.1,
            "Piston did not restore the tremulant");
    require(state.expression.at(expressionId) == 0.4, "Piston changed expression");
    require(
        !session.apply(vpo::SetCrescendo{crescendoId, std::numeric_limits<double>::quiet_NaN()}),
        "Nonfinite crescendo value accepted");
    require(session.apply(vpo::ReleaseKeys{}) && state.heldKeys.at("pedal").none(),
            "Release did not clear the held key");
}
}

int main() {
    try {
        const auto examples = std::filesystem::current_path();
        testDocuments(examples);
        testConsole(examples / "02 French Romantic - Le Havre - Sacre Coeur.organ.json");
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
