#pragma once
#include <nlohmann/json.hpp>
#include "OrganEngine.h"
#include <filesystem>
#include <functional>
namespace studio {
using Json = nlohmann::json;
namespace fs = std::filesystem;
Json read(const fs::path& path);
void writeAtomically(const fs::path& path, const std::function<void(const fs::path&)>& writeStaged);
void write(const fs::path& path, const Json& value);
void validateVoice(const Json& voice);
void validateStop(const Json& stop);
Json newVoice();
Json newOrgan();
Json newStop(const std::string& name, const std::string& division = "great");
std::string importVoice(Json& stop, const Json& voice, const std::string& source);
void addRank(Json& stop, int section, const std::string& id, double gain, double cents);
void addSection(Json& stop, int start);
// Previews need the stop sounding; the Organ workspace adds stops switched off.
void addStop(Json& organ, Json stop, const std::string& division, bool enabled = true);
Json previewDocument(const Json& organ, const Json& stop);
std::unique_ptr<organ::Engine> engine(const Json& organ, int workers = 1);
Json emptyOrgan(const Json& reference);
void editVoice(Json& voice, int note, const std::string& parameter, double value);
double frequency(const Json& voice, int note);
}
