#include "AudioPreferences.h"
#include <nlohmann/json.hpp>
#include <fstream>
#include <cstdlib>
#include <stdexcept>
#include <chrono>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#endif
namespace studio {
namespace fs=std::filesystem;
using Json=nlohmann::json;
bool validAudioBuffer(unsigned long n) noexcept {return !n || (n>=32 && n<=4096 && !(n&(n-1)));}
fs::path audioPreferencesPath() {
    if(auto p=std::getenv("VIBEORGAN_STUDIO_AUDIO_PREFS");p&&*p)return fs::u8path(p);
#ifdef _WIN32
    if(auto p=_wgetenv(L"APPDATA");p&&*p)return fs::path(p)/"VibeOrgan"/"Studio"/"audio.json";
#elif defined(__APPLE__)
    if(auto p=std::getenv("HOME");p&&*p)return fs::u8path(p)/"Library/Application Support/VibeOrgan/Studio/audio.json";
#else
    if(auto p=std::getenv("XDG_CONFIG_HOME");p&&*p)return fs::u8path(p)/"vibeorgan/studio/audio.json";
    if(auto p=std::getenv("HOME");p&&*p)return fs::u8path(p)/".config/vibeorgan/studio/audio.json";
#endif
    throw std::runtime_error("User configuration directory unavailable");
}
AudioPreferences loadAudioPreferences(const fs::path& path) {
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    if(!in || in.tellg()<1 || in.tellg()>65536)throw std::runtime_error("Cannot read audio preferences");
    in.seekg(0); auto j=Json::parse(in);
    if(j.at("version")!=1)throw std::runtime_error("Unsupported audio preferences version");
    AudioPreferences p; p.systemDefault=j.at("system_default").get<bool>();
    p.name=j.at("name").get<std::string>();p.host=j.at("host").get<std::string>();
    if(!j.at("buffer_frames").is_number_integer())throw std::runtime_error("Invalid audio buffer type");
    auto n=j.at("buffer_frames").get<long long>();
    if(n<0||n>4096||!validAudioBuffer(static_cast<unsigned long>(n))||(!p.systemDefault&&p.name.empty()))throw std::runtime_error("Invalid audio preferences");
    p.frames=static_cast<unsigned long>(n);return p;
}
void saveAudioPreferences(const fs::path& path,const AudioPreferences& p) {
    if(!validAudioBuffer(p.frames)||(!p.systemDefault&&p.name.empty()))throw std::runtime_error("Invalid audio preferences");
    if(!path.parent_path().empty())fs::create_directories(path.parent_path());
    auto temp=path;temp+= ".tmp-"+std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    try {
        std::ofstream out(temp,std::ios::binary|std::ios::trunc);
        out<<Json{{"version",1},{"system_default",p.systemDefault},{"name",p.name},{"host",p.host},{"buffer_frames",p.frames}}.dump(2)<<'\n';
        out.close();if(!out)throw std::runtime_error("Cannot write audio preferences");
#ifdef _WIN32
        if(!MoveFileExW(temp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH))throw std::runtime_error("Cannot replace audio preferences");
#else
        fs::rename(temp,path);
#endif
    }catch(...){std::error_code ec;fs::remove(temp,ec);throw;}
}
int resolveAudioDevice(const AudioPreferences& p,const std::vector<AudioDevice>& devices) noexcept {
    if(p.systemDefault)return -1;
    int match=-1;
    for(auto& d:devices)if(d.id>=0&&d.supported&&d.name==p.name&&d.host==p.host){if(match>=0)return -1;match=d.id;}
    return match;
}
}
