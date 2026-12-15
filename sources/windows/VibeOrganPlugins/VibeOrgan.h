#pragma once
#include "IPlug_include_in_plug_hdr.h"
#include "IControls.h"
#include "src/OrganEngine.h"
#include "src/ConsoleControls.h"
#include "src/RealtimeExchange.h"
#include <array>
#include <mutex>
#include <atomic>
#include <string>
using namespace iplug;
using namespace igraphics;
class OrganPanel;
class VibeOrgan final : public iplug::Plugin {
public:
    // Parameters after StereoWidth were added with state marker 0x564f3033.
    enum {
        Wet,
        Gain,
        ReferencePitch,
        Temperament,
        StereoWidth,
        LateEngine,
        DirectLevel,
        EarlyLevel,
        LateLevel,
        NumParams
    };
    // Control tags of the acoustic sliders, shown only on the Acoustics page.
    enum { DirectTag = 100, EarlyTag, LateTag };
    VibeOrgan(const InstanceInfo &info);
    bool SerializeState(IByteChunk &chunk) const override;
    int UnserializeState(const IByteChunk &chunk, int pos) override;
#if defined(VST3_API)
    // Reports a rejected session state to the host (iPlug2 always answers success).
    Steinberg::tresult PLUGIN_API setState(Steinberg::IBStream *state) override;
#endif
#if IPLUG_DSP
    void ProcessBlock(sample **inputs, sample **outputs, int nFrames) override;
    void ProcessMidiMsg(const IMidiMsg &msg) override;
    void OnReset() override;
#endif
private:
    friend class OrganPanel;
    struct AudioState {
        std::unique_ptr<organ::Engine> engine;
        std::shared_ptr<organ::ConsoleControls> controls;
    };
    struct SaveState {
        std::shared_ptr<const std::string> bank;
        std::shared_ptr<organ::ConsoleControls> controls;
    };
    // Control-side publication only. The callback never acquires installMutex.
    mutable std::mutex installMutex;
    organ::RealtimeExchange<AudioState> exchange;
    std::shared_ptr<const SaveState> saveState;
    std::atomic<unsigned> resetRevision{0};
    unsigned appliedReset = 0;
    std::atomic<int> audioRate{0};
    std::shared_ptr<organ::ConsoleControls>
        controls; // atomic shared_ptr operations on UI/control threads only
    int appliedKey = -1;
    mutable std::mutex errorMutex;
    std::string error;
    std::array<IMidiMsg, 4096> events{};
    int count = 0;
    bool overflow = false;
    std::atomic<int> active{0};
    std::atomic<bool> tuningPending{false};
    std::atomic<double> hostRate{0};
    bool LoadBank(const char *path);
    void Install(std::unique_ptr<organ::Engine> next, std::string bytes);
};
