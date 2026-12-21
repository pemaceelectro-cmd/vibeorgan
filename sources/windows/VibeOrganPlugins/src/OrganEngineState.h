#pragma once
// Internal engine state shared by bank loading, registration and rendering.
// Not part of the public native API.
#include "OrganEngine.h"
#include "OutputRateConverter.h"
#include "PitchResampler.h"
#include "PipeStereo.h"
#include "ScopedDenormals.h"
#include "RenderWorkers.h"
#include "dsp/WindSupply.h"
#include "dsp/PipeModel.h"
#include "dsp/RoomAcoustics.h"
#include "dsp/Tremulant.h"
#include "reverb/LateReverb.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <atomic>
#include <utility>
#include <locale>

namespace organ {

using detail::Reader;
using detail::Pipe;
using detail::Room;
using detail::EarlyScatter;
using detail::Trem;
using detail::bound;
using detail::pi;
namespace RoomParam = detail::RoomParam;

// Wet control in dB (wet/dry amplitude ratio) to the room's wet fraction:
// 2/pi atan(10^(dB/20)), reaching fully wet (no dry) progressively between
// +12 and +24 dB. dbFromWet is its inverse.
inline double wetFromDb(double db) noexcept {
    if (db <= -80)
        return 0;
    db = bound(db, -80, 24);
    double w = 2 / pi * std::atan(std::pow(10., db / 20));
    if (db > 12) {
        const double top = 2 / pi * std::atan(std::pow(10., 24. / 20)), t = (db - 12) / 12;
        w += (1 - top) * t * t;
    }
    return std::min(w, 1.);
}
inline double dbFromWet(double wet) noexcept {
    if (wet <= 0)
        return -80;
    if (wet >= 1)
        return 24;
    double low = -80, high = 24;
    for (int i = 0; i < 60; ++i) {
        const double middle = .5 * (low + high);
        (wetFromDb(middle) < wet ? low : high) = middle;
    }
    return .5 * (low + high);
}

// Private engine state. byNote indexes pipes by MIDI key; active
// contains speaking and releasing pipes without duplicates.
struct Engine::Impl {
    static constexpr int alignment = 40;
    static constexpr int maxWorkers = 8;
    int sr = 48000;
    bool fixedLatency = false, safetyClip = false, reverbBypass = false;
    bool dynamicWind = false;
    int reservoirCount = 0;
    std::array<int, maxDivisions> reservoirFor{};
    std::array<detail::WindSupply, maxDivisions> reservoirs{};
    // The reservoirs run once, on the master clock. The source clocks read their
    // pressure history with a fixed delay, at the master time of each source sample:
    // the result does not depend on the block sizes.
    static constexpr int windHistory = 1024, windDelay = 128;
    double reservoirHistory[windHistory][maxDivisions]{};
    long long windClock = 0;
    std::array<long long, 12> pitchWindCount{};
    std::array<long long, 12> pitchWindOrigin{};
    std::array<double, maxDivisions> flowLoad{};
    // One small alignment delay per group, before acoustic propagation.
    struct Alignment {
        std::array<PitchResampler::Frame, alignment + 1> history{};
        int cursor = 0, delay = 0, remaining = 0;
        void clear() noexcept { history = {}; cursor = remaining = 0; }
        void add(const PitchResampler::Frame *src, PitchResampler::Frame *dst, int n) noexcept {
            for (int i = 0; i < n; ++i) {
                history[cursor] = src[i];
                const auto &sample = history[(cursor + alignment + 1 - delay) % (alignment + 1)];
                for (std::size_t z = 0; z < sample.size(); ++z) dst[i][z] += sample[z];
                if (std::any_of(src[i].begin(), src[i].end(), [](double x){return x != 0.;}))
                    remaining = delay;
                else if (remaining > 0) --remaining;
                cursor = (cursor + 1) % (alignment + 1);
            }
        }
    };
    std::array<Alignment, 12> alignments{};
    // Scratch lives in the engine, not on worker stacks or the callback heap.
    struct alignas(64) MixScratch {
        PitchResampler::Frame frames[PitchResampler::capacity]{};
    };
    // One buffer per job of a dispatch: a pitch group split in several jobs uses
    // one per job, at most maxWorkers jobs in all plus one per group left whole.
    static constexpr int maxJobs = maxWorkers + 12;
    std::array<MixScratch, maxJobs> workerMix{};
    // Source-clock input of each pitch group (pipes and wind), kept in the engine:
    // all groups are mixed by one dispatch before their resamplers run.
    struct alignas(64) PitchScratch {
        PitchResampler::Frame source[PitchResampler::capacity];
        double wind[PitchResampler::capacity][maxDivisions];
    };
    std::array<PitchScratch, 12> pitchScratch{};
    std::unique_ptr<RenderWorkers> workers;
    void configureAlignment() noexcept;
    void updateLoad(const Pipe &pipe, bool on) noexcept;
    void resetWind() noexcept;
    OutputRateConverter output;
    std::string name;
    double master = .5, wetDb = -6, gain = 1, targetGain = 1, sm = 0;
    double lastWet = std::numeric_limits<double>::quiet_NaN(),
           lastGain = std::numeric_limits<double>::quiet_NaN();
    Engine::KeyMasks keyMasks{};
    std::vector<Division> divs;
    std::vector<StopInfo> stops;
    std::vector<Room> rooms;
    // Late reverberation of all zones, prepared on load.
    reverb::LateReverb late;
    // Scattered part of the early reflections, per microphone.
    EarlyScatter scatter[2];
    LateNetwork authoredNetwork = LateNetwork::Coupled;
    struct Acoustics; // layout trailer of the bank (OrganEngine.cpp)
    void readAcoustics(Reader &r, bool chests);
    void prepareLate(const Acoustics &a);
    double directGain = 1;
    // Wet fraction: target, smoothed value and the gains derived from it.
    double targetWet = 0, wet = 0, dryGain = 1, wetGain = 0, wetSmooth = 0;
    void updateWetGains() noexcept;
    // Live balance: targets set by setAcousticBalanceDb, smoothed per sample.
    std::array<std::atomic<double>, 3> balanceTarget{};
    std::array<double, 3> balance{1, 1, 1};
    std::vector<Pipe> pipes;
    // Precomputed key index; never rebuild it in real time.
    std::array<std::vector<int>, 128> byNote;
    std::vector<int> active;
    std::array<std::vector<int>, 12> pitchGroups;
    std::array<PitchResampler, 12> pitchBuses;
    const PitchResampler::Table *pitchTable = &PitchResampler::coefficients();
    double a4 = 440;
    int temperament = 0;
    double defaultWidth = 0, stereoWidth = 0;
    const PipePanTable *panTable = nullptr;
    bool spatial = false;
    std::array<PipePlacement, maxZones> placements;
    bool pitchEnabled = false;
    std::array<std::array<Trem, maxDivisions>, 12> pitchTrem{};
    bool couplers[maxDivisions][maxDivisions]{};
    int routes[16]{};
    // Separate MIDI and mouse counters: releasing one source leaves the other held.
    uint16_t held[16][128]{};
    uint16_t directHeld[maxDivisions][128]{};
    Trem trem[maxDivisions];
    struct Expression {
        double gain = 1.;
        double target = 1.;
    };
    std::array<Expression, maxDivisions> expression{};
    bool expressionActive = false;
    void updatePan(Pipe &pipe, int frames) const noexcept;

    void updateActivePan(int zone = -1) noexcept;

    // Resolve physical key states and sounding divisions (couplers)
    // independently. A physical pipe must sound only once.
    void updateNote(int n) noexcept;
    void updateAll() noexcept;

    // Rendering helpers. Wind samples are supplied on the relevant source clock.
    // A segment is one list of pipes mixed into one destination (the whole
    // registration, or one pitch group).
    struct MixSegment {
        const std::vector<int> *ids = nullptr;
        PitchResampler::Frame *destination = nullptr;
        const double (*wind)[maxDivisions] = nullptr;
        int frames = 0;
    };
    // The room of the previous tile, rendered by the same dispatch as the pipes
    // of the current tile: it depends on none of their state.
    struct RoomJob {
        const PitchResampler::Frame *zones = nullptr;
        const bool (*used)[PitchResampler::zones][PitchResampler::tile] = nullptr;
        int frames = 0;
        double *left = nullptr, *right = nullptr;
    };
    // Mix all segments with one dispatch of the render workers, together with the
    // optional room job. Each segment's sum is the same as mixing it alone.
    void mixSegments(const MixSegment *segments, int count, const RoomJob *room) noexcept;
    // Master clock: ticks the reservoirs and keeps their pressure for the pitch clocks.
    void fillWind(double (*out)[maxDivisions], int frames, double rate, Trem *tremulants) noexcept;
    // Pitch clock k: its own tremulants and the delayed master reservoir pressure.
    void fillPitchWind(double (*out)[maxDivisions], int needed, int k, double rate,
                       Trem *tremulants) noexcept;
    void restartPitchWind() noexcept;

    // Direct sound, early reflections and late field of at most Room::maximumFrames
    // frames. `used` tells which samples of each zone may differ from zero.
    using ZoneActivity = bool[PitchResampler::zones][PitchResampler::tile];
    void renderRoom(const PitchResampler::Frame *zones, const ZoneActivity &used, int frames,
                    double *left, double *right) noexcept;
};

} // namespace organ
