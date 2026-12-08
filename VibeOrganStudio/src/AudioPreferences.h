#pragma once
#include <filesystem>
#include <string>
#include <vector>
namespace studio {
struct AudioDevice { int id; std::string name; std::string host; bool supported; };
struct AudioPreferences {
    bool systemDefault=true;
    std::string name, host;
    unsigned long frames=256;
};
bool validAudioBuffer(unsigned long frames) noexcept;
std::filesystem::path audioPreferencesPath();
AudioPreferences loadAudioPreferences(const std::filesystem::path& path);
void saveAudioPreferences(const std::filesystem::path& path, const AudioPreferences& preferences);
// Device indexes are session-local. Never silently choose an ambiguous match.
int resolveAudioDevice(const AudioPreferences&, const std::vector<AudioDevice>&) noexcept;
}
