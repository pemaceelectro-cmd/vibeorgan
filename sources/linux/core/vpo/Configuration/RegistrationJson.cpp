#include "JsonCodec.h"

#include <algorithm>

namespace vpo::session_json {
namespace {
constexpr std::array reversibleControls{"stop", "coupler", "tremulant"};

TremulantSetting tremulant(const Json &json) {
    object(json);
    return {require(json, "rate", [](const Json &item) { return real(item, 0.1, 12.); }),
            require(json, "depth", [](const Json &item) { return real(item, 0., 0.5); })};
}

Registration registration(const Json &json) {
    object(json);
    return {mapField(json, "stops", boolean), mapField(json, "couplers", boolean),
            mapField(json, "tremulants", tremulant)};
}

Json encodeRegistration(const Registration &value) {
    return {{"stops", value.stops},
            {"couplers", value.couplers},
            {"tremulants", encodeMap(value.tremulants, [](const auto &trem) {
                 return Json{{"rate", trem.rateHz}, {"depth", trem.depth}};
             })}};
}

std::vector<std::string> divisions(const Json &value) {
    auto result = strings(value);
    const std::set<std::string> distinct(result.begin(), result.end());
    check(distinct.size() == result.size(), "Duplicate division ID");
    return result;
}
}

RegistrationSnapshot decodeRegistrations(const Json &json) {
    header(json, "vpo-registration");
    RegistrationSnapshot result;
    const auto banks =
        require(json, "banks", [](const Json &item) { return integer(item, 1, maxBanks); });
    result.memory = CombinationMemory(banks);
    const auto bankIndex = [&](const Json &item) { return integer(item, 0, banks - 1); };
    result.memory.select(optional(json, "active_bank", bankIndex).value_or(0));
    result.manual = optional(json, "manual", registration).value_or(Registration{});
    const auto position = [](const Json &item) { return real(item, 0., 1.); };
    result.crescendo = optional(json, "crescendo", position).value_or(0.);
    result.expression = mapField(json, "expression", position);
    result.activeGeneral = optional(json, "active_general", text);
    result.activeDivisional = mapField(json, "active_divisional", text);
    if (json.contains("slots")) {
        const auto &slots = json.at("slots");
        array(slots);
        for (const auto &item : slots) {
            object(item);
            const auto bank = require(item, "bank", bankIndex);
            const auto piston = require(item, "piston", text);
            check(!result.memory.find(bank, piston), "Duplicate combination slot");
            result.memory.store(bank, piston, require(item, "registration", registration));
        }
    }
    return result;
}

Json encodeRegistrations(const RegistrationSnapshot &value) {
    auto slots = Json::array();
    for (const auto &[address, registration] : value.memory.slots()) {
        const auto &[bank, piston] = address;
        slots.push_back({{"bank", bank},
                         {"piston", piston},
                         {"registration", encodeRegistration(registration)}});
    }
    Json json{{"format", "vpo-registration"},
              {"version", version},
              {"banks", value.memory.bankCount()},
              {"active_bank", value.memory.activeBank()},
              {"slots", std::move(slots)},
              {"manual", encodeRegistration(value.manual)},
              {"expression", value.expression},
              {"crescendo", value.crescendo},
              {"active_divisional", value.activeDivisional}};
    put(json, "active_general", value.activeGeneral);
    return json;
}

ConsoleOptions decodeConsoleOptions(const Json &json) {
    object(json);
    ConsoleOptions result;
    result.transpose = optional(json, "transpose", [](const Json &value) {
        return integer(value, -24, 24);
    }).value_or(0);
    result.pedalDivisions = optional(json, "pedal_divisions", divisions);
    result.enclosedDivisions = optional(json, "expression_divisions", divisions);
    const auto pistons = [](const Json &item) { return integer(item, 0, maxPistons); };
    result.pistonCount = optional(json, "general_pistons", pistons).value_or(result.pistonCount);
    result.divisionPistonCount =
        optional(json, "division_pistons", pistons).value_or(result.divisionPistonCount);
    result.bankCount = optional(json, "banks", [](const Json &item) {
                           return integer(item, 1, maxBanks);
                       }).value_or(result.bankCount);
    if (json.contains("reversible")) {
        const auto &items = json.at("reversible");
        array(items);
        std::set<std::string> ids;
        for (const auto &item : items) {
            object(item);
            auto id = require(item, "id", text);
            check(ids.insert(id).second, "Duplicate reversible piston");
            result.reversiblePistons.push_back(
                {std::move(id),
                 require(item, "kind",
                         [](const Json &value) {
                             return enumValue<ReversibleControl>(value, reversibleControls);
                         }),
                 require(item, "target", text),
                 optional(item, "tremulant_depth", [](const Json &value) {
                     const auto depth = real(value, 0., 0.5);
                     check(depth > 0., "Reversible tremulant depth must be positive");
                     return depth;
                 }).value_or(0.1)});
        }
    }
    if (json.contains("crescendo")) {
        const auto &steps = json.at("crescendo");
        array(steps);
        for (const auto &step : steps) {
            object(step);
            const auto entries = [&](const char *key) {
                return optional(step, key, strings).value_or(std::vector<std::string>{});
            };
            CrescendoStep value{entries("add_stops"), entries("add_couplers"),
                                entries("remove_stops"), entries("remove_couplers")};
            const auto compatible = [](const auto &add, const auto &remove) {
                return std::none_of(add.begin(), add.end(), [&](const auto &id) {
                    return std::find(remove.begin(), remove.end(), id) != remove.end();
                });
            };
            check(compatible(value.stopIds, value.removeStopIds) &&
                      compatible(value.couplerIds, value.removeCouplerIds),
                  "Conflicting crescendo changes");
            result.crescendoSteps.push_back(std::move(value));
        }
    }
    return result;
}

Json encodeConsoleOptions(const ConsoleOptions &value) {
    auto reversible = Json::array();
    for (const auto &item : value.reversiblePistons)
        reversible.push_back(
            {{"id", item.id},
             {"target", item.targetId},
             {"kind", reversibleControls.at(static_cast<std::size_t>(item.control))},
             {"tremulant_depth", item.tremulantDepth}});
    auto crescendo = Json::array();
    for (const auto &step : value.crescendoSteps)
        crescendo.push_back({{"add_stops", step.stopIds},
                             {"add_couplers", step.couplerIds},
                             {"remove_stops", step.removeStopIds},
                             {"remove_couplers", step.removeCouplerIds}});
    Json json{{"banks", value.bankCount},
              {"general_pistons", value.pistonCount},
              {"division_pistons", value.divisionPistonCount},
              {"reversible", std::move(reversible)},
              {"crescendo", std::move(crescendo)}};
    put(json, "pedal_divisions", value.pedalDivisions);
    put(json, "expression_divisions", value.enclosedDivisions);
    if (value.transpose != 0)
        json["transpose"] = value.transpose;
    return json;
}
}
