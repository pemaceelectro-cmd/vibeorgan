#include "UI/JsonForm.h"
#include "OrganSchema.h"
#include "reverb/LegacySpaces.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <iterator>
#include <locale>
#include <map>
#include <set>
#include <sstream>
#include <stdexcept>

namespace vpo::ui {
namespace {
using Json = nlohmann::json;

Json parse(const std::string &document) {
    auto json = Json::parse(document, nullptr, false);
    if (json.is_discarded())
        throw std::invalid_argument("The settings document is not valid JSON");
    return json;
}

Json &target(Json &document, int element) {
    if (element < 0) {
        if (!document.is_object())
            throw std::invalid_argument("Expected a settings object");
        return document;
    }
    if (!document.is_array() || static_cast<std::size_t>(element) >= document.size() ||
        !document[element].is_object())
        throw std::invalid_argument("Expected a list of settings objects");
    return document[element];
}

bool numberList(const Json &value) {
    if (!value.is_array())
        return false;
    for (const auto &item : value)
        if (!item.is_number())
            return false;
    return true;
}

std::string label(const std::string &key) {
    // Abbreviated VibeVerb keys get readable names; others are derived from the key.
    static const std::map<std::string, std::string> names{
        {"mx", "Mic X (m)"}, {"my", "Mic Y (m)"}, {"mz", "Mic Z (m)"},
        {"wall_absorption", "Wall absorb."}, {"floor_absorption", "Floor absorb."},
        {"ceiling_absorption", "Ceiling absorb."},
        {"x", "X (m)"}, {"y", "Y (m)"}, {"z", "Z (m)"},
        {"width", "Width (m)"}, {"depth", "Depth (m)"}, {"height", "Height (m)"},
        {"angle_l", "Left mic angle"}, {"angle_r", "Right mic angle"},
        {"mic_l", "Left mic"}, {"mic_r", "Right mic"},
        {"rt60_bands", "RT60 per band (s)"}, {"band_gain_db", "Band gains (dB)"},
        {"gain_db", "Gain (dB)"}, {"output_db", "Output (dB)"}, {"predelay", "Predelay (s)"},
        {"dry_delay_ms", "Dry delay (ms)"}, {"rank_offsets", "Rank offsets"},
        {"late_network", "Late reverberation"}, {"direct_gain", "Direct gain"},
        {"coupled_decay_ratio", "2nd volume decay (x)"},
        {"coupled_level_db", "2nd volume level (dB)"},
        {"source_width", "Chest width (m, empty auto)"},
        {"air_temperature", "Air temperature (C)"}, {"air_humidity", "Air humidity (%)"}};
    if (const auto found = names.find(key); found != names.end())
        return found->second;
    std::string text = key;
    for (auto &c : text)
        if (c == '_')
            c = ' ';
    if (!text.empty())
        text[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(text[0])));
    return text;
}

// Text members with a fixed set of values, as {label, value}.
std::vector<std::pair<std::string, std::string>> choicesFor(const std::string &key) {
    if (key == "late_network") {
        std::vector<std::pair<std::string, std::string>> networks;
        for (int i = 0; i < 2; ++i)
            networks.emplace_back(organ::schema::lateNetworkNames[i],
                                  organ::schema::lateNetworkKeys[i]);
        return networks;
    }
    if (key == "mic_l" || key == "mic_r") {
        std::vector<std::pair<std::string, std::string>> patterns;
        for (const char *name : {"Omni", "Wide cardioid", "Cardioid", "Supercardioid",
                                 "Hypercardioid", "Figure 8"})
            patterns.emplace_back(name, name);
        return patterns;
    }
    return {};
}

double number(const std::string &text, const std::string &field) {
    std::istringstream input(text);
    input.imbue(std::locale::classic());
    double value = 0;
    const auto invalid = [&] { return std::invalid_argument(field + ": enter a number"); };
    if (!(input >> value) || !std::isfinite(value))
        throw invalid();
    // Skipping trailing blanks at the end would fail the stream, so only skip before it.
    if (!input.eof() && (input >> std::ws, !input.eof()))
        throw invalid();
    return value;
}

Json numberValue(double value, const Json &original) {
    if (original.is_number_integer() && value == std::floor(value) && std::abs(value) < 9e15)
        return static_cast<std::int64_t>(value);
    return value;
}

bool isRoom(const Json &object) { return object.contains("rt60_bands"); }
bool isZone(const Json &object) {
    return object.contains("id") && object.contains("x") && object.contains("gain_db");
}

// Upgrade the settings of the retired late engine, and write the defaults of the
// late reverberation so that a form shows them all.
void completeRoom(Json &room) {
    if (const auto problem = organ::reverb::upgradeLegacyRoom(room); !problem.empty())
        throw std::invalid_argument(problem);
    for (const auto &option : organ::schema::roomOptional)
        if (!room.contains(option.name))
            room[option.name] = option.fallback;
    const auto size = [&](const char *key) {
        return room.contains(key) && room[key].is_number() ? room[key].get<double>() : 0.;
    };
    if (!room.contains("late_network"))
        room["late_network"] = organ::schema::lateNetworkKeys[organ::schema::defaultLateNetwork(
            size("width"), size("depth"), size("height"))];
}
}

std::vector<FormEntry> formEntries(const std::string &document, int element) {
    auto json = parse(document);
    auto &object = target(json, element);
    // A room hides the parameters of the Python reference path. They stay in the
    // document untouched.
    const bool room = isRoom(object);
    if (room)
        completeRoom(object);
    static const std::set<std::string> hidden(std::begin(organ::schema::referenceRoomKeys),
                                              std::end(organ::schema::referenceRoomKeys));
    std::vector<FormEntry> entries;
    for (const auto &[key, value] : object.items()) {
        if (room && hidden.count(key))
            continue;
        if (value.is_number()) {
            entries.push_back({key, label(key), value.dump(), FormEntry::Kind::Number});
        } else if (value.is_string()) {
            auto choices = choicesFor(key);
            entries.push_back({key, label(key), value.get<std::string>(),
                               choices.empty() ? FormEntry::Kind::Text : FormEntry::Kind::Choice,
                               key == "id", std::move(choices)});
        } else if (numberList(value)) {
            std::string text;
            for (const auto &item : value)
                text += (text.empty() ? "" : ", ") + item.dump();
            entries.push_back({key, label(key), text, FormEntry::Kind::NumberList});
        }
    }
    if (isZone(object) && !object.contains("source_width"))
        entries.push_back({"source_width", label("source_width"), "", FormEntry::Kind::Number});
    return entries;
}

std::string applyForm(const std::string &document, const std::vector<FormEntry> &entries,
                      int element) {
    auto json = parse(document);
    auto &object = target(json, element);
    if (isRoom(object))
        completeRoom(object);
    for (const auto &entry : entries) {
        if (entry.key == "source_width" && isZone(object)) { // optional: empty is automatic
            if (entry.text.find_first_not_of(" \t") == std::string::npos)
                object.erase("source_width");
            else
                object["source_width"] = number(entry.text, entry.label);
            continue;
        }
        if (!object.contains(entry.key))
            throw std::invalid_argument(entry.label + ": unknown setting");
        auto &value = object[entry.key];
        if (entry.readOnly)
            continue;
        if (entry.kind == FormEntry::Kind::Text) {
            value = entry.text;
        } else if (entry.kind == FormEntry::Kind::Choice) {
            const auto found = std::find_if(entry.choices.begin(), entry.choices.end(),
                                            [&](const auto &c) { return c.second == entry.text; });
            if (found == entry.choices.end())
                throw std::invalid_argument(entry.label + ": choose one of the listed values");
            value = entry.text;
        } else if (entry.kind == FormEntry::Kind::Number) {
            value = numberValue(number(entry.text, entry.label), value);
        } else {
            Json list = Json::array();
            std::string item;
            std::istringstream input(entry.text);
            while (std::getline(input, item, ','))
                if (item.find_first_not_of(" \t") != std::string::npos)
                    list.push_back(number(item, entry.label));
            value = std::move(list);
        }
    }
    return json.dump(2);
}

std::vector<std::string> formElementNames(const std::string &document) {
    const auto json = parse(document);
    if (!json.is_array())
        throw std::invalid_argument("Expected a list of settings objects");
    std::vector<std::string> names;
    for (const auto &item : json) {
        std::string name = "Zone " + std::to_string(names.size() + 1);
        if (item.is_object()) {
            if (item.contains("name") && item["name"].is_string())
                name = item["name"].get<std::string>();
            else if (item.contains("id") && item["id"].is_string())
                name = item["id"].get<std::string>();
        }
        names.push_back(std::move(name));
    }
    return names;
}
}
