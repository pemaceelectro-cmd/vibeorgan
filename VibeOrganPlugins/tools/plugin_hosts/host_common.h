// Minimal plug-in host test harness shared by the VST3 and CLAP hosts.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace hosttest {

struct NoteEvent {
    int frame = 0; // offset inside the current block
    int key = 60;
    bool on = true;
    int channel = 0;
};

// One plug-in instance. Implementations hide the format-specific calls.
class PluginHost {
public:
    virtual ~PluginHost() = default;
    virtual std::string describe() const = 0;
    virtual bool saveState(std::vector<uint8_t> &out) = 0;
    virtual bool loadState(const std::vector<uint8_t> &in) = 0;
    virtual bool start(double rate, int maxBlock) = 0;
    virtual bool process(const std::vector<NoteEvent> &events, float *left, float *right,
                         int frames) = 0;
    virtual void stop() = 0;
    virtual std::string parameters() {
        return {};
    } // one "index name = value" per line
};

struct HostOptions {
    std::string format; // "VST3" or "CLAP"
    std::string pluginPath;
    std::string bankPath;        // compiled ORGAN_NATIVE bank (organ_compile_test output)
    std::string outputDir;       // WAV files are written here
    bool stateHasBypassSuffix{}; // iPlug2 VST3 state ends with an int32 bypass flag
};

using HostFactory =
    std::function<std::unique_ptr<PluginHost>(const std::string &path, std::string &error)>;

int runTests(const HostOptions &options, const HostFactory &make);
int mainWith(int argc, char **argv, const char *format, bool bypassSuffix, const HostFactory &make);

} // namespace hosttest
