#include "JsonCodec.h"
#include "OutputRateConverter.h"
#include "PitchResampler.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <fstream>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

namespace vpo {
namespace {
namespace fs = std::filesystem;
using namespace session_json;

constexpr std::size_t maxBytes = 4 * 1024 * 1024;
constexpr std::size_t maxDepth = 48;

AudioSettings audioSettings(const Json &json) {
    object(json);
    AudioSettings result;
    result.device = optional(json, "device", text);
    result.driver = optional(json, "driver", text);
    auto &format = result.format;
    format.sampleRate =
        optional(json, "sample_rate", [](const Json &item) {
            const int rate = integer(item, 0, 192000);
            check(organ::OutputRateConverter::supported(rate), "Unsupported sample rate");
            return rate;
        }).value_or(format.sampleRate);
    format.bufferFrames = optional(json, "buffer_frames", [](const Json &item) {
                              return integer(item, 0, 65536);
                          }).value_or(format.bufferFrames);
    const auto channel = [](const Json &item) { return integer(item, 0, 63); };
    format.left = optional(json, "left", channel).value_or(format.left);
    format.right = optional(json, "right", channel).value_or(format.right);
    format.renderThreads = optional(json, "render_threads", [](const Json &item) {
                               return integer(item, 0, 8);
                           }).value_or(format.renderThreads);
    check(format.left != format.right, "Stereo output channels must differ");
    return result;
}

Json encodeAudio(const AudioSettings &audio) {
    Json json{{"sample_rate", audio.format.sampleRate},
              {"buffer_frames", audio.format.bufferFrames},
              {"left", audio.format.left},
              {"right", audio.format.right},
              {"render_threads", audio.format.renderThreads}};
    put(json, "device", audio.device);
    put(json, "driver", audio.driver);
    return json;
}

VpoSettings decodeSession(const Json &json, const fs::path &path) {
    header(json, "vpo-session");
    VpoSettings result;
    if (const auto organ = optional(json, "organ", text)) {
        const auto relative = fs::u8path(*organ);
        const auto filename = relative.filename().u8string();
        check(filename.size() >= 11 && filename.substr(filename.size() - 11) == ".organ.json",
              "Expected an .organ.json path");
        result.organ = fs::absolute(path.parent_path() / relative).lexically_normal();
    }
    const auto gain = [](const Json &item) { return real(item, -80., 24.); };
    result.gainDb = optional(json, "gain_db", gain).value_or(0.);
    result.wetDb = optional(json, "wet_db", gain);
    result.keepAwake = optional(json, "keep_awake", boolean).value_or(false);
    result.midiInput = optional(json, "midi_input", text);
    if (const auto recording = json.find("recording"); recording != json.end()) {
        object(*recording);
        if (const auto folder = optional(*recording, "folder", text); folder && !folder->empty())
            result.recordingFolder = fs::u8path(*folder);
        result.recordOnFirstNote =
            optional(*recording, "start_on_first_note", boolean).value_or(false);
    }
    result.tuning = optional(json, "tuning", [](const Json &item) {
        object(item);
        return VpoTuning{
            optional(item, "a4", [](const Json &note) { return real(note, 392., 470.); })
                .value_or(440.),
            optional(item, "temperament", [](const Json &mode) {
                return integer(mode, 0, organ::temperamentCount - 1);
            }).value_or(0)};
    });
    if (const auto acoustics = json.find("acoustics"); acoustics != json.end()) {
        object(*acoustics);
        if (acoustics->contains("room")) {
            object(acoustics->at("room"));
            result.acoustics.room = acoustics->at("room").dump();
        }
        if (acoustics->contains("zones")) {
            array(acoustics->at("zones"));
            result.acoustics.zones = acoustics->at("zones").dump();
        }
    }
    result.audio = optional(json, "audio", audioSettings).value_or(AudioSettings{});
    result.console = optional(json, "console", decodeConsoleOptions).value_or(ConsoleOptions{});
    result.mapping = optional(json, "mapping", decodeOrganMapping).value_or(OrganMidiMapping{});
    result.profile = optional(json, "profile", decodeProfile).value_or(ConsoleProfile{});
    if (auto saved = optional(json, "registrations", decodeRegistrations)) {
        if (json.contains("console") && json.at("console").is_object() &&
            json.at("console").contains("banks"))
            check(saved->memory.bankCount() == result.console.bankCount,
                  "Inconsistent combination bank counts");
        result.console.bankCount = saved->memory.bankCount();
        result.registrations = std::move(*saved);
    } else {
        result.registrations.memory = CombinationMemory(result.console.bankCount);
    }
    return result;
}

Json encodeSession(const VpoSettings &value) {
    Json json{{"format", "vpo-session"},
              {"version", version},
              {"gain_db", value.gainDb},
              {"keep_awake", value.keepAwake},
              {"audio", encodeAudio(value.audio)},
              {"console", encodeConsoleOptions(value.console)},
              {"profile", encodeProfile(value.profile)},
              {"mapping", encodeOrganMapping(value.mapping)},
              {"registrations", encodeRegistrations(value.registrations)}};
    if (!value.organ.empty())
        json["organ"] = value.organ.u8string();
    put(json, "midi_input", value.midiInput);
    put(json, "wet_db", value.wetDb);
    json["recording"] = {{"start_on_first_note", value.recordOnFirstNote}};
    if (!value.recordingFolder.empty())
        json["recording"]["folder"] = value.recordingFolder.u8string();
    if (value.tuning)
        json["tuning"] = {{"a4", value.tuning->a4}, {"temperament", value.tuning->temperament}};
    if (!value.acoustics.room.empty())
        json["acoustics"]["room"] = Json::parse(value.acoustics.room);
    if (!value.acoustics.zones.empty())
        json["acoustics"]["zones"] = Json::parse(value.acoustics.zones);
    return json;
}

Json readFile(const fs::path &path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    const auto size = file.tellg();
    check(size > 0 && size <= static_cast<std::streamoff>(maxBytes),
          "Cannot read file or invalid size");
    std::string data(static_cast<std::size_t>(size), '\0');
    file.seekg(0);
    check(static_cast<bool>(file.read(data.data(), size)), "Cannot read file");
    std::array<std::set<std::string>, maxDepth + 1> keys;
    return Json::parse(data, [&](int depth, Json::parse_event_t event, Json &item) {
        if (event == Json::parse_event_t::object_start || event == Json::parse_event_t::array_start)
            check(depth < static_cast<int>(maxDepth), "JSON nesting limit exceeded");
        if (event == Json::parse_event_t::object_start)
            keys[depth + 1].clear();
        if (event == Json::parse_event_t::key)
            check(keys[depth].insert(item.get<std::string>()).second, "Duplicate JSON object key");
        return true;
    });
}

void writeAtomically(const fs::path &path, const std::string &data) {
    check(!path.empty() && data.size() <= maxBytes, "Invalid destination or file size");
    const auto destination = fs::absolute(path);
    fs::create_directories(destination.parent_path());
    static std::atomic<unsigned> serial{0};
    const auto generation = std::chrono::steady_clock::now().time_since_epoch().count();
    fs::path stage;
    for (int attempt = 0; attempt < 32; ++attempt) {
        const auto candidate =
            destination.parent_path() /
            (".vpo-save-" + std::to_string(generation) + "-" + std::to_string(serial.fetch_add(1)));
        if (fs::create_directory(candidate)) {
            stage = candidate;
            break;
        }
    }
    check(!stage.empty(), "Cannot reserve a staging directory");
    const auto temporary = stage / "session.json";
    const auto cleanup = [&] {
        std::error_code ignored;
        fs::remove(temporary, ignored);
        fs::remove(stage, ignored);
    };
    try {
        std::ofstream file(temporary, std::ios::binary | std::ios::trunc);
        file.write(data.data(), static_cast<std::streamsize>(data.size()));
        file.close();
        check(static_cast<bool>(file), "Cannot write staged file");
#ifdef _WIN32
        if (!MoveFileExW(temporary.c_str(), destination.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            throw std::system_error(GetLastError(), std::system_category(),
                                    "Cannot atomically replace destination");
#else
        const int fd = ::open(temporary.c_str(), O_RDONLY);
        check(fd >= 0, "Cannot open staged file for synchronization");
        const int synced = ::fsync(fd);
        ::close(fd);
        check(synced == 0, "Cannot synchronize staged file");
        fs::rename(temporary, destination);
#endif
    } catch (...) {
        cleanup();
        throw;
    }
    cleanup();
}

template <class Read> auto load(const fs::path &path, Read decode) {
    try {
        return decode(readFile(path));
    } catch (const std::exception &error) {
        throw std::runtime_error(path.u8string() + ": " + error.what());
    }
}
}

AudioSettings session_json::decodeAudio(const Json &json) {
    return audioSettings(json);
}

session_json::Json session_json::encodeAudioSettings(const AudioSettings &audio) {
    return encodeAudio(audio);
}

ConsoleProfile SessionSerializer::loadProfile(const fs::path &path) {
    return load(path, decodeProfile);
}

void SessionSerializer::saveProfile(const fs::path &path, const ConsoleProfile &profile) {
    const auto json = encodeProfile(profile);
    decodeProfile(json);
    writeAtomically(path, json.dump(2) + "\n");
}

RegistrationSnapshot SessionSerializer::loadRegistrations(const fs::path &path) {
    return load(path, decodeRegistrations);
}

void SessionSerializer::saveRegistrations(const fs::path &path, const RegistrationSnapshot &value) {
    const auto json = encodeRegistrations(value);
    decodeRegistrations(json);
    writeAtomically(path, json.dump(2) + "\n");
}

VpoSettings SessionSerializer::loadSession(const fs::path &path) {
    return load(path, [&](const Json &json) { return decodeSession(json, path); });
}

void SessionSerializer::saveSession(const fs::path &path, const VpoSettings &settings) {
    const auto json = encodeSession(settings);
    decodeSession(json, path);
    writeAtomically(path, json.dump(2) + "\n");
}

bool SessionAutosave::saveIfChanged(const VpoSettings &settings) {
    const auto json = encodeSession(settings);
    auto data = json.dump(2) + "\n";
    if (data == saved_)
        return false;
    decodeSession(json, path_);
    writeAtomically(path_, data);
    saved_ = std::move(data);
    return true;
}

fs::path SessionSerializer::lastSessionPath() {
#ifdef _WIN32
    if (const auto *path = _wgetenv(L"VPO_SESSION_FILE"); path && *path)
        return fs::path(path);
    if (const auto *path = _wgetenv(L"LOCALAPPDATA"); path && *path)
        return fs::path(path) / "VibeOrgan" / "VPO" / "last.vpo.json";
#else
    if (const auto *path = std::getenv("VPO_SESSION_FILE"); path && *path)
        return fs::u8path(path);
#ifdef __APPLE__
    if (const auto *path = std::getenv("HOME"); path && *path)
        return fs::u8path(path) / "Library/Application Support/VibeOrgan/VPO/last.vpo.json";
#else
    if (const auto *path = std::getenv("XDG_CONFIG_HOME"); path && *path)
        return fs::u8path(path) / "vibeorgan/vpo/last.vpo.json";
    if (const auto *path = std::getenv("HOME"); path && *path)
        return fs::u8path(path) / ".config/vibeorgan/vpo/last.vpo.json";
#endif
#endif
    throw std::runtime_error("User configuration directory unavailable");
}
}
