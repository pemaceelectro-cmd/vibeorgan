#pragma once

#include "SessionSerializer.h"
#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace vpo::session_json {
using Json = nlohmann::json;
constexpr int version = 1;
constexpr int maxBanks = 256;
constexpr int maxPistons = 256;

inline void check(bool valid, const char *description) {
    if (!valid)
        throw std::runtime_error(description);
}

inline void object(const Json &value) {
    check(value.is_object(), "Expected an object");
}
inline void array(const Json &value) {
    check(value.is_array(), "Expected an array");
}

inline std::string text(const Json &value) {
    check(value.is_string(), "Expected a string");
    auto result = value.get<std::string>();
    check(!result.empty() && result.size() <= 4096 && result.find('\0') == std::string::npos,
          "Invalid string");
    return result;
}

inline double real(const Json &value, double low, double high) {
    check(value.is_number(), "Expected a number");
    const auto number = value.get<double>();
    check(std::isfinite(number) && number >= low && number <= high, "Number out of range");
    return number;
}

inline int integer(const Json &value, int low, int high) {
    check(value.is_number_integer(), "Expected an integer");
    return static_cast<int>(real(value, low, high));
}

inline bool boolean(const Json &value) {
    check(value.is_boolean(), "Expected a boolean");
    return value.get<bool>();
}

template <class Read>
auto optional(const Json &json, const char *key, Read read) -> std::optional<decltype(read(json))> {
    const auto found = json.find(key);
    if (found == json.end() || found->is_null())
        return std::nullopt;
    try {
        return read(*found);
    } catch (const std::exception &error) {
        throw std::runtime_error(std::string(key) + ": " + error.what());
    }
}

template <class Read> auto require(const Json &json, const char *key, Read read) {
    auto result = optional(json, key, read);
    if (!result)
        throw std::runtime_error(std::string("Required field: ") + key);
    return std::move(*result);
}

template <class T> void put(Json &json, const char *key, const std::optional<T> &value) {
    if (value)
        json[key] = *value;
}

template <class Read>
auto mapping(const Json &json, Read read) -> std::map<std::string, decltype(read(json))> {
    object(json);
    std::map<std::string, decltype(read(json))> result;
    for (auto it = json.begin(); it != json.end(); ++it) {
        try {
            result.emplace(text(it.key()), read(it.value()));
        } catch (const std::exception &error) {
            throw std::runtime_error(it.key() + ": " + error.what());
        }
    }
    return result;
}

template <class Read> auto mapField(const Json &json, const char *key, Read read) {
    using Map = std::map<std::string, decltype(read(json))>;
    return optional(json, key, [&](const Json &value) { return mapping(value, read); })
        .value_or(Map{});
}

template <class Map, class Encode> Json encodeMap(const Map &map, Encode encode) {
    auto result = Json::object();
    for (const auto &[id, item] : map)
        result[id] = encode(item);
    return result;
}

inline std::vector<std::string> strings(const Json &json) {
    array(json);
    std::vector<std::string> result;
    for (const auto &item : json)
        result.push_back(text(item));
    return result;
}

inline void header(const Json &json, const char *format) {
    object(json);
    check(require(json, "format", text) == format, "Unexpected file format");
    check(require(json, "version", [](const Json &item) { return integer(item, 0, 65535); }) ==
              version,
          "Unsupported format version");
}

template <class Enum, std::size_t Size>
Enum enumValue(const Json &json, const std::array<const char *, Size> &names) {
    const auto name = text(json);
    const auto found = std::find(names.begin(), names.end(), name);
    check(found != names.end(), "Unknown enum value");
    return static_cast<Enum>(found - names.begin());
}

AudioSettings decodeAudio(const Json &json);
Json encodeAudioSettings(const AudioSettings &audio);
ConsoleProfile decodeProfile(const Json &json);
Json encodeProfile(const ConsoleProfile &profile);
OrganMidiMapping decodeOrganMapping(const Json &json);
Json encodeOrganMapping(const OrganMidiMapping &mapping);
RegistrationSnapshot decodeRegistrations(const Json &json);
Json encodeRegistrations(const RegistrationSnapshot &value);
ConsoleOptions decodeConsoleOptions(const Json &json);
Json encodeConsoleOptions(const ConsoleOptions &value);
}
