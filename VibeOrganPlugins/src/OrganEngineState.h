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
#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>
#include <locale>

namespace organ {

using detail::Reader;
using detail::Pipe;
using detail::Room;
using detail::Trem;
using detail::bound;
using detail::pi;
namespace RoomParam = detail::RoomParam;

// Private engine state. byNote indexes pipes by MIDI key; active
// contains speaking and releasing pipes without duplicates.
struct Engine::Impl {
    static constexpr int alignment = 40;
    static constexpr int maxWorkers = 8;
    int sr = 48000;
    bool fixedLatency = false, safetyClip = false, reverbBypass = false;
    bool dynamicWind = false;
    int reservoirCount = 0;
    std::array<int, 4> reservoirFor{};
    std::array<detail::WindSupply, 4> reservoirs{};
    std::array<std::array<detail::WindSupply, 4>, 12> pitchReservoirs{};
    std::array<double, 4> flowLoad{};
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
    std::array<MixScratch, maxWorkers> workerMix{};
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
    std::array<std::array<Trem, 4>, 12> pitchTrem{};
    bool couplers[4][4]{};
    int routes[16]{};
    // Separate MIDI and mouse counters: releasing one source leaves the other held.
    uint16_t held[16][128]{};
    uint16_t directHeld[4][128]{};
    Trem trem[4];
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
    void mixGroup(const std::vector<int> &ids, PitchResampler::Frame *destination,
                  const double (*wind)[4], int frames) noexcept;
    void fillWind(double (*out)[4], int frames, double rate, Trem *tremulants,
                  std::array<detail::WindSupply, 4> &supply) noexcept;
};

} // namespace organ
