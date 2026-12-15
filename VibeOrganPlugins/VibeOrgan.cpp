#include "VibeOrgan.h"
#include "src/OrganDocument.h"
#include "src/PitchResampler.h"
#include "IPlug_include_in_plug_src.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <sstream>
#include <stdexcept>
#include <cctype>
#include <cstdlib>

namespace {
constexpr int maxBank = 64 * 1024 * 1024;
constexpr int legacyMagic = 0x564f3031;
// 0x564f3032: zone stereo and five parameters. 0x564f3033 adds the late engine
// and the direct / early / late levels after them.
constexpr int fiveParameterMagic = 0x564f3032;
constexpr int magic = 0x564f3033;

} // namespace

#include "ui/ConsolePanel.h"
#if IPLUG_EDITOR
#include "ui/ConsoleLayout.h"
#include "ui/ConsoleTheme.h"
#endif

VibeOrgan::VibeOrgan(const InstanceInfo &info) : iplug::Plugin(info, MakeConfig(NumParams, 1)) {
    GetParam(Wet)->InitDouble("Wet / dry", -6., -80., 24., .1, "dB");
    GetParam(Gain)->InitDouble("Gain", 0., -80., 24., .1, "dB");
    GetParam(ReferencePitch)
        ->InitDouble("Reference pitch", 440., 392., 470., .1, "Hz", IParam::kFlagCannotAutomate);
    GetParam(StereoWidth)->InitDouble("Stereo Width", 0., 0., 100., .1, "%");
    GetParam(Temperament)
        ->InitEnum("Temperament", 0,
                   {"Equal", "Quarter-comma meantone", "Werckmeister III", "Vallotti",
                    "Pythagorean", "Fifth-comma meantone", "Sixth-comma meantone",
                    "Kirnberger III", "Kellner", "Young II", "Lehman Bach"},
                   IParam::kFlagCannotAutomate);
    // The SDN is the only late engine. The parameter keeps its index and two
    // values so that saved sessions keep their layout; both select the SDN.
    GetParam(LateEngine)
        ->InitEnum("Late engine", 1, {"Architectural SDN", "Architectural SDN"},
                   IParam::kFlagCannotAutomate);
    GetParam(DirectLevel)->InitDouble("Direct level", 0., -80., 12., .1, "dB");
    GetParam(EarlyLevel)->InitDouble("Early level", 0., -80., 12., .1, "dB");
    GetParam(LateLevel)->InitDouble("Late level", 0., -80., 12., .1, "dB");
#if IPLUG_EDITOR
    mMakeGraphicsFunc = [&] {
        return MakeGraphics(*this, PLUG_WIDTH, PLUG_HEIGHT, PLUG_FPS,
                            GetScaleForScreen(PLUG_WIDTH, PLUG_HEIGHT));
    };
    mLayoutFunc = [&](IGraphics *g) {
        g->LoadFont("OrganFont", ROBOTO_FN);
        g->LoadFont("Roboto-Regular", ROBOTO_FN);
        namespace layout = organ::ui::layout;
        namespace theme = organ::ui::theme;
        static_assert(PLUG_WIDTH == layout::width && PLUG_HEIGHT == layout::height);
        // The background is independent of the controls: repainting a MIDI note
        // no longer covers the gain and reverb sliders.
        g->AttachPanelBackground(theme::background);
        g->EnableMouseOver(true); // Long stop names are visible in the footer.
        g->AttachCornerResizer(EUIResizerMode::Scale, false, theme::border, theme::muted,
                               theme::text);
        g->AttachControl(
            CreateOrganPanel({0, 0, float(layout::width), float(layout::panelHeight)}, *this));
        const auto style = theme::sliderStyle();
        const auto rect = [](organ::ui::Rect r) { return IRECT(r.l, r.t, r.r, r.b); };
        g->AttachControl(new IVSliderControl(rect(layout::wet), Wet, "Wet / dry (dB)", style, true,
                                             EDirection::Horizontal));
        g->AttachControl(new IVSliderControl(rect(layout::gain), Gain, "Gain (dB)", style, true,
                                             EDirection::Horizontal));
        // Acoustics page: slider with an editable value (click the value to type).
        const std::pair<int, const char *> levels[] = {
            {DirectLevel, "Direct (dB)"}, {EarlyLevel, "Early reflections (dB)"},
            {LateLevel, "Late reverberation (dB)"}};
        for (int i = 0; i < 3; ++i) {
            auto *slider = new IVSliderControl(rect(layout::acousticLevel(i)), levels[i].first,
                                               levels[i].second, style, true,
                                               EDirection::Horizontal);
            g->AttachControl(slider, DirectTag + i);
            slider->Hide(true);
        }
    };
#endif
}

// Control thread: publish a prepared engine and its controls.
// The audio consumer adopts the new state at a block boundary.
void VibeOrgan::Install(std::unique_ptr<organ::Engine> next, std::string bytes) {
    const int rate = int(std::lround(hostRate.load()));
    if (next) {
        if (rate > 0) next->setOutputRate(rate);
        next->enableFixedLatency(true);
        // Build the SDN here, off the audio thread (Engine::load normally has
        // already). A failure is reported in the header.
        std::string sdnError;
        if (!next->prepareLateReverb(&sdnError)) {
            std::lock_guard<std::mutex> e(errorMutex);
            error = "Architectural SDN unavailable: " + sdnError;
        }
        // Opt-in per instance, to avoid oversubscribing DAW worker threads.
        if (const char *workers = std::getenv("VIBEORGAN_RT_THREADS")) {
            char *end = nullptr;
            const long count = std::strtol(workers, &end, 10);
            if (end != workers && *end == '\0' && count >= 2 && count <= 8)
                next->prepareWorkers(int(count));
        }
    }
    const bool sdnReady = !next || next->lateReverbPrepared();
    auto nextControls = next ? std::make_shared<organ::ConsoleControls>(*next) : nullptr;
    auto nextBank = std::make_shared<const std::string>(std::move(bytes));
    std::shared_ptr<const SaveState> snapshot =
        std::make_shared<SaveState>(SaveState{nextBank, nextControls});
    auto state = std::make_unique<AudioState>(AudioState{std::move(next), nextControls});
    std::lock_guard<std::mutex> l(installMutex);
    exchange.publish(std::move(state));
    std::atomic_store(&saveState, std::move(snapshot));
    std::atomic_store(&controls, std::move(nextControls));
    if (sdnReady) {
        std::lock_guard<std::mutex> e(errorMutex);
        error.clear();
    }
}

bool VibeOrgan::LoadBank(const char *path) {
    try {
        const double sr = hostRate.load();
        const int rate = sr > 0 ? int(std::lround(sr)) : 48000;
        auto bytes = organ::compileDocument(std::filesystem::u8path(path), rate);
        std::istringstream in(bytes);
        auto e = organ::Engine::load(in);
        // A freshly opened instrument starts with every stop off; host sessions
        // restore their own registration through UnserializeState instead.
        for (int stop = 0; stop < static_cast<int>(e->stops().size()); ++stop)
            e->setStop(stop, false);
        auto wet = e->defaultWetDb();
        const auto width = e->defaultStereoWidth();
        const double late = double(e->defaultLateReverbModel());
        GetParam(StereoWidth)->Set(width);
        GetParam(LateEngine)->Set(late);
        Install(std::move(e), std::move(bytes));
#if IPLUG_EDITOR
        BeginInformHostOfParamChangeFromUI(Wet);
        SendParameterValueFromUI(Wet, GetParam(Wet)->ToNormalized(wet));
        EndInformHostOfParamChangeFromUI(Wet);
        SendParameterValueFromDelegate(Wet, GetParam(Wet)->ToNormalized(wet), true);
        const auto normalizedWidth = GetParam(StereoWidth)->ToNormalized(width);
        BeginInformHostOfParamChangeFromUI(StereoWidth);
        SendParameterValueFromUI(StereoWidth, normalizedWidth);
        EndInformHostOfParamChangeFromUI(StereoWidth);
        SendParameterValueFromDelegate(StereoWidth, normalizedWidth, true);
        const auto normalizedLate = GetParam(LateEngine)->ToNormalized(late);
        BeginInformHostOfParamChangeFromUI(LateEngine);
        SendParameterValueFromUI(LateEngine, normalizedLate);
        EndInformHostOfParamChangeFromUI(LateEngine);
        SendParameterValueFromDelegate(LateEngine, normalizedLate, true);
#endif
        return true;
    } catch (const std::exception &e) {
        std::lock_guard<std::mutex> l(errorMutex);
        error = e.what();
        return false;
    }
}

#if IPLUG_DSP
void VibeOrgan::OnReset() {
    // Host reset precedes the next processing cycle. The live engine is reset
    // by its owner at the next block boundary, not from a control thread.
    hostRate = GetSampleRate();
    const int latency = organ::Engine::fixedOutputLatency(int(std::lround(GetSampleRate())));
    if (GetLatency() != latency) SetLatency(latency);
    resetRevision.fetch_add(1, std::memory_order_release);
    count = 0;
    overflow = false;
}

void VibeOrgan::ProcessMidiMsg(const IMidiMsg &m) {
    if (count < int(events.size()))
        events[count++] = m;
    else
        overflow = true;
}

// Real-time callback: do not add disk reads, allocation,
// logging or blocking locks. MIDI events divide the render into segments.
void VibeOrgan::ProcessBlock(sample **, sample **out, int n) {
    std::fill_n(out[0], n, 0);
    std::fill_n(out[1], n, 0);
    bool changed = false;
    auto *state = exchange.consume(changed);
    auto *engine = state ? state->engine.get() : nullptr;
    auto *controls = state ? state->controls.get() : nullptr;
    if (changed)
        appliedKey = -1;
    const unsigned revision = resetRevision.load(std::memory_order_acquire);
    const int rate = int(std::lround(GetSampleRate()));
    if (!engine || !engine->setOutputRate(rate)) {
        active = 0;
        audioRate = 0;
        tuningPending.store(false);
        count = 0;
        overflow = false;
        return;
    }
    audioRate = rate;
    if (revision != appliedReset) {
        engine->reset();
        if (controls)
            controls->release();
        appliedKey = -1;
        appliedReset = revision;
    }
    if (overflow) {
        engine->allOff();
        appliedKey = -1;
        count = 0;
        overflow = false;
    }
    tuningPending.store(
        !engine->setTuning(GetParam(ReferencePitch)->Value(), int(GetParam(Temperament)->Value())));
    if (controls)
        controls->apply(*engine, appliedKey);
    engine->setWetDb(GetParam(Wet)->Value());
    engine->setGainDb(GetParam(Gain)->Value());
    engine->setStereoWidth(GetParam(StereoWidth)->Value());
    engine->setLateReverbModel(organ::LateReverbModel::ScatteringDelayNetwork);
    engine->setAcousticBalanceDb(GetParam(DirectLevel)->Value(), GetParam(EarlyLevel)->Value(),
                                 GetParam(LateLevel)->Value());
    std::array<float, 256> a{}, b{};
    int cursor = 0;
    auto render = [&](int end) {
        while (cursor < end) {
            int k = std::min(256, end - cursor);
            engine->render(a.data(), b.data(), k);
            for (int i = 0; i < k; ++i) {
                out[0][cursor + i] = a[i];
                out[1][cursor + i] = b[i];
            }
            cursor += k;
        }
    };
    for (int i = 1; i < count; ++i) {
        auto m = events[i];
        int j = i;
        while (j > 0 && events[j - 1].mOffset > m.mOffset) {
            events[j] = events[j - 1];
            --j;
        }
        events[j] = m;
    }
    for (int i = 0; i < count; ++i) {
        auto &m = events[i];
        render(std::clamp(m.mOffset, cursor, n));
        int c = m.Channel();
        switch (m.StatusMsg()) {
        case IMidiMsg::kNoteOn:
            if (m.mData2)
                engine->noteOn(c, m.mData1);
            else
                engine->noteOff(c, m.mData1);
            break;
        case IMidiMsg::kNoteOff:
            engine->noteOff(c, m.mData1);
            break;
        case IMidiMsg::kControlChange:
            if (m.mData1 == 120 || m.mData1 == 123)
                engine->allOff(c);
            break;
        default:
            break;
        }
    }
    render(n);
    count = 0;
    active = engine->activePipes();
    if (controls)
        controls->publishKeys(*engine);
}
#endif

bool VibeOrgan::SerializeState(IByteChunk &chunk) const {
    const auto snapshot = std::atomic_load(&saveState);
    const auto bank = snapshot ? snapshot->bank : nullptr;
    const auto settings = snapshot ? snapshot->controls : nullptr;
    const int marker = magic;
    const int bankSize = bank ? static_cast<int>(bank->size()) : 0;
    chunk.Put(&marker);
    chunk.Put(&bankSize);
    if (bankSize && settings) {
        // The host state stores the bank, stop flags, routes and division controls in order.
        chunk.PutBytes(bank->data(), bankSize);
        for (size_t stop = 0; stop < settings->stops.size(); ++stop) {
            const int enabled = settings->enabled[stop].load();
            chunk.Put(&enabled);
        }
        for (int channel = 0; channel < 16; ++channel) {
            const int division = settings->routes[channel].load();
            chunk.Put(&division);
        }
        const int divisionCount = static_cast<int>(settings->divisions.size());
        for (int source = 0; source < divisionCount; ++source) {
            for (int destination = 0; destination < divisionCount; ++destination) {
                const int enabled = settings->couplers[source][destination].load();
                chunk.Put(&enabled);
            }
            const double rate = settings->tremRate[source].load();
            const double depth = settings->tremDepth[source].load();
            chunk.Put(&rate);
            chunk.Put(&depth);
        }
        for (size_t z = 0; z < settings->zoneNames.size(); ++z) {
            const double width = settings->zoneWidth[z].load();
            const int layout = settings->zoneLayout[z].load();
            chunk.Put(&width);
            chunk.Put(&layout);
        }
    }
    return SerializeParams(chunk);
}

int VibeOrgan::UnserializeState(const IByteChunk &chunk, int pos) {
    try {
        const auto read = [&](auto &value) {
            pos = chunk.Get(&value, pos);
            if (pos < 0) {
                throw std::runtime_error("Truncated state");
            }
        };

        int marker = 0;
        int bankSize = 0;
        read(marker);
        read(bankSize);
        if ((marker != magic && marker != fiveParameterMagic && marker != legacyMagic) ||
            bankSize < 0 || bankSize > maxBank) {
            return -1;
        }

        std::string bank(bankSize, '\0');
        std::unique_ptr<organ::Engine> restored;
        if (bankSize) {
            pos = chunk.GetBytes(bank.data(), bankSize, pos);
            if (pos < 0) {
                return -1;
            }
            std::istringstream input(bank);
            restored = organ::Engine::load(input);
            const int stopCount = static_cast<int>(restored->stops().size());
            for (int stop = 0; stop < stopCount; ++stop) {
                int enabled;
                read(enabled);
                if (enabled < 0 || enabled > 1) {
                    return -1;
                }
                restored->setStop(stop, enabled);
            }

            const int divisionCount = static_cast<int>(restored->divisions().size());
            for (int channel = 0; channel < 16; ++channel) {
                int division;
                read(division);
                if (division < -1 || division >= divisionCount) {
                    return -1;
                }
                restored->setRoute(channel, division);
            }

            for (int source = 0; source < divisionCount; ++source) {
                for (int destination = 0; destination < divisionCount; ++destination) {
                    int enabled;
                    read(enabled);
                    if (enabled < 0 || enabled > 1) {
                        return -1;
                    }
                    restored->setCoupler(source, destination, enabled);
                }

                double rate;
                double depth;
                read(rate);
                read(depth);
                if (!std::isfinite(rate) || !std::isfinite(depth) || rate < 0.1 || rate > 12 ||
                    depth < 0 || depth > 0.5) {
                    return -1;
                }
                restored->setTremulant(source, rate, depth);
            }
            if (marker != legacyMagic) {
                for (int z = 0; z < restored->zoneCount(); ++z) {
                    double width;
                    int layout;
                    read(width);
                    read(layout);
                    if (!std::isfinite(width) || width < 0 || width > 100 || layout < 0 ||
                        layout >= int(organ::pipeLayoutNames.size()))
                        return -1;
                    restored->setZoneStereo(z, width, static_cast<organ::PipeLayout>(layout));
                }
            }
        }

        // Older states hold fewer parameters; the new ones take their defaults
        // (the late engine selected by the document).
        if (marker == legacyMagic || marker == fiveParameterMagic) {
            const int stored = marker == legacyMagic ? StereoWidth : LateEngine;
            double values[LateEngine];
            for (int i = 0; i < stored; ++i) {
                read(values[i]);
                if (!std::isfinite(values[i]))
                    return -1;
            }
            for (int i = 0; i < stored; ++i)
                GetParam(i)->Set(values[i]);
            if (marker == legacyMagic)
                GetParam(StereoWidth)->Set(0.);
            GetParam(LateEngine)
                ->Set(restored ? double(restored->defaultLateReverbModel()) : 0.);
            for (int i : {DirectLevel, EarlyLevel, LateLevel})
                GetParam(i)->Set(0.);
            OnParamReset(kPresetRecall);
            Install(std::move(restored), std::move(bank));
            return pos;
        }
        const int end = UnserializeParams(chunk, pos);
        if (end < 0) {
            return -1;
        }
        Install(std::move(restored), std::move(bank));
        return end;
    } catch (...) {
        return -1;
    }
}

#if defined(VST3_API)
// iPlug2's IPlugVST3State::SetState returns success even when UnserializeState rejects the
// data, and then reads the bypass flag after seeking to -1. Read the stream the same way,
// but leave the bypass and controller untouched and report failure when the state is rejected.
Steinberg::tresult PLUGIN_API VibeOrgan::setState(Steinberg::IBStream *state) {
    if (!state)
        return Steinberg::kInvalidArgument;
    IByteChunk chunk;
    char buffer[4096];
    for (;;) {
        Steinberg::int32 read = 0;
        const auto status = state->read(buffer, Steinberg::int32(sizeof buffer), &read);
        if (read <= 0 || (status != Steinberg::kResultTrue && GetHost() != kHostWaveLab))
            break;
        chunk.PutBytes(buffer, read);
    }
    const int pos = UnserializeState(chunk, 0);
    if (pos < 0)
        return Steinberg::kResultFalse;
    int bypass = 0;
    if (chunk.Get(&bypass, pos) < 0)
        return Steinberg::kResultFalse; // as iPlug2: the VST3 state ends with the bypass flag
    UpdateParams(this, bypass);
    OnRestoreState();
    return Steinberg::kResultOk;
}
#endif
