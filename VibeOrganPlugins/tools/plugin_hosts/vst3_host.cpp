// Minimal VST3 host built on the SDK hosting helpers: one component, stereo main output,
// note events on event input bus 0, state through IComponent/IEditController.
#include "host_common.h"

#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivstcomponent.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/utility/stringconvert.h"

#include <cstdlib>
#include <cstring>

namespace {

using namespace hosttest;
using namespace Steinberg;
using namespace Steinberg::Vst;

VST3::Hosting::Module::Ptr module; // loaded once; instances share it
HostApplication *hostApp = nullptr;

class Vst3Host final : public PluginHost {
public:
    static std::unique_ptr<PluginHost> create(const std::string &path, std::string &error) {
        auto h = std::unique_ptr<Vst3Host>(new Vst3Host());
        return h->open(path, error) ? std::move(h) : nullptr;
    }

    ~Vst3Host() override {
        stop();
        data.unprepare();
        processor = nullptr;
        component = nullptr;
        controller = nullptr;
        provider = nullptr;
    }

    std::string describe() const override {
        return description;
    }

    std::string parameters() override {
        std::string out;
        if (!controller)
            return out;
        for (int32 i = 0; i < controller->getParameterCount(); ++i) {
            ParameterInfo info{};
            controller->getParameterInfo(i, info);
            String128 text{};
            controller->getParamStringByValue(info.id, controller->getParamNormalized(info.id),
                                              text);
            out += "  " + std::to_string(i) + " " + VST3::StringConvert::convert(info.title) +
                   " = " + VST3::StringConvert::convert(text) + "\n";
        }
        return out;
    }

    bool saveState(std::vector<uint8_t> &out) override {
        MemoryStream stream;
        if (component->getState(&stream) != kResultOk)
            return false;
        const auto *p = reinterpret_cast<const uint8_t *>(stream.getData());
        out.assign(p, p + stream.getSize());
        return true;
    }

    bool loadState(const std::vector<uint8_t> &in) override {
        MemoryStream stream;
        int32 written = 0;
        stream.write(const_cast<uint8_t *>(in.data()), int32(in.size()), &written);
        stream.seek(0, IBStream::kIBSeekSet, nullptr);
        if (skipComponentState) {
            // A host that only hands the state to the edit controller.
            return controller && controller->setComponentState(&stream) == kResultOk;
        }
        const bool ok = component->setState(&stream) == kResultOk;
        if (ok && controller) {
            // As a DAW does: mirror the component state into the controller.
            stream.seek(0, IBStream::kIBSeekSet, nullptr);
            controller->setComponentState(&stream);
        }
        return ok;
    }

    bool start(double rate, int maxBlock) override {
        stop();
        ProcessSetup setup{kRealtime, kSample32, maxBlock, rate};
        if (processor->setupProcessing(setup) != kResultOk)
            return false;
        data.unprepare();
        if (!data.prepare(*component, maxBlock, kSample32))
            return false;
        if (component->setActive(true) != kResultOk)
            return false;
        active = true;
        processing = processor->setProcessing(true) == kResultOk;
        context = {};
        context.sampleRate = rate;
        context.tempo = 120;
        context.timeSigNumerator = context.timeSigDenominator = 4;
        context.state = ProcessContext::kPlaying | ProcessContext::kTempoValid;
        // Some plug-ins report kNotImplemented for setProcessing; only a hard error fails.
        return true;
    }

    void stop() override {
        if (processing)
            processor->setProcessing(false);
        processing = false;
        if (active)
            component->setActive(false);
        active = false;
    }

    bool process(const std::vector<NoteEvent> &events, float *left, float *right,
                 int frames) override {
        eventList.clear();
        for (const auto &n : events) {
            Event e{};
            e.busIndex = 0;
            e.sampleOffset = n.frame;
            if (n.on) {
                e.type = Event::kNoteOnEvent;
                e.noteOn.channel = int16(n.channel);
                e.noteOn.pitch = int16(n.key);
                e.noteOn.velocity = 0.8f;
                e.noteOn.noteId = -1;
            } else {
                e.type = Event::kNoteOffEvent;
                e.noteOff.channel = int16(n.channel);
                e.noteOff.pitch = int16(n.key);
                e.noteOff.velocity = 0.f;
                e.noteOff.noteId = -1;
            }
            eventList.addEvent(e);
        }
        data.numSamples = frames;
        data.inputEvents = &eventList;
        data.processContext = skipContext ? nullptr : &context;
        const auto result = processor->process(data);
        context.projectTimeSamples += frames;
        if (data.numOutputs < 1 || data.outputs[0].numChannels < 2)
            return false;
        std::memcpy(left, data.outputs[0].channelBuffers32[0], sizeof(float) * size_t(frames));
        std::memcpy(right, data.outputs[0].channelBuffers32[1], sizeof(float) * size_t(frames));
        return result == kResultOk;
    }

private:
    bool open(const std::string &path, std::string &error) {
        if (!hostApp) {
            hostApp = new HostApplication();
            PluginContextFactory::instance().setPluginContext(hostApp);
        }
        if (!module) {
            module = VST3::Hosting::Module::create(path, error);
            if (!module)
                return false;
        }
        const auto &factory = module->getFactory();
        for (const auto &info : factory.classInfos()) {
            if (info.category() != kVstAudioEffectClass)
                continue;
            provider = owned(new PlugProvider(factory, info, true));
            if (!provider->initialize())
                return error = "PlugProvider initialize failed", false;
            component = provider->getComponentPtr();
            controller = provider->getControllerPtr();
            processor = FUnknownPtr<IAudioProcessor>(component);
            description =
                info.name() + " " + info.version() + " (" + info.subCategoriesString() + ")";
            break;
        }
        if (!component || !processor)
            return error = "no audio processor class", false;
        const int32 outs = component->getBusCount(kAudio, kOutput);
        const int32 evIn = component->getBusCount(kEvent, kInput);
        description += ", audio out buses " + std::to_string(outs) + ", event in buses " +
                       std::to_string(evIn);
        SpeakerArrangement stereo = SpeakerArr::kStereo;
        processor->setBusArrangements(nullptr, 0, &stereo, outs > 0 ? 1 : 0);
        // Variants that mimic less thorough hosts (set to 1 to skip a step).
        skipAudioBus = std::getenv("VST3_HOST_SKIP_AUDIO_BUS") != nullptr;
        skipEventBus = std::getenv("VST3_HOST_SKIP_EVENT_BUS") != nullptr;
        skipContext = std::getenv("VST3_HOST_SKIP_CONTEXT") != nullptr;
        skipComponentState = std::getenv("VST3_HOST_CONTROLLER_STATE_ONLY") != nullptr;
        BusInfo bus{};
        if (outs > 0 && component->getBusInfo(kAudio, kOutput, 0, bus) == kResultOk)
            description += std::string(", output bus default ") +
                           ((bus.flags & BusInfo::kDefaultActive) ? "active" : "inactive");
        if (evIn > 0 && component->getBusInfo(kEvent, kInput, 0, bus) == kResultOk)
            description += std::string(", event bus default ") +
                           ((bus.flags & BusInfo::kDefaultActive) ? "active" : "inactive");
        for (int32 i = 0; i < outs && !skipAudioBus; ++i)
            component->activateBus(kAudio, kOutput, i, true);
        for (int32 i = 0; i < evIn && !skipEventBus; ++i)
            component->activateBus(kEvent, kInput, i, true);
        return true;
    }

    IPtr<PlugProvider> provider;
    IPtr<IComponent> component;
    IPtr<IEditController> controller;
    IPtr<IAudioProcessor> processor;
    HostProcessData data;
    EventList eventList{512};
    ProcessContext context{};
    std::string description;
    bool active = false, processing = false;
    bool skipAudioBus = false, skipEventBus = false, skipContext = false,
         skipComponentState = false;
};

} // namespace

int main(int argc, char **argv) {
    const int result = hosttest::mainWith(argc, argv, "VST3", true, Vst3Host::create);
    module.reset();
    return result;
}
