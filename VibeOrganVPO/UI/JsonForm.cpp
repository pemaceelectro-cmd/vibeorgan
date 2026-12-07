#include "UI/JsonForm.h"

#include <nlohmann/json.hpp>

#include <cctype>
#include <cmath>
#include <locale>
#include <map>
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
        {"dry_delay_ms", "Dry delay (ms)"}, {"rank_offsets", "Rank offsets"}};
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
}

std::vector<FormEntry> formEntries(const std::string &document, int element) {
    auto json = parse(document);
    const auto &object = target(json, element);
    std::vector<FormEntry> entries;
    for (const auto &[key, value] : object.items()) {
        if (value.is_number()) {
            entries.push_back({key, label(key), value.dump(), FormEntry::Kind::Number});
        } else if (value.is_string()) {
            entries.push_back({key, label(key), value.get<std::string>(), FormEntry::Kind::Text,
                               key == "id"});
        } else if (numberList(value)) {
            std::string text;
            for (const auto &item : value)
                text += (text.empty() ? "" : ", ") + item.dump();
            entries.push_back({key, label(key), text, FormEntry::Kind::NumberList});
        }
    }
    return entries;
}

std::string applyForm(const std::string &document, const std::vector<FormEntry> &entries,
                      int element) {
    auto json = parse(document);
    auto &object = target(json, element);
    for (const auto &entry : entries) {
        if (!object.contains(entry.key))
            throw std::invalid_argument(entry.label + ": unknown setting");
        auto &value = object[entry.key];
        if (entry.readOnly)
            continue;
        if (entry.kind == FormEntry::Kind::Text) {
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
