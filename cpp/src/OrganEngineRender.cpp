// Realtime rendering and acoustic monitoring.
#include "OrganEngineState.h"

namespace organ {

void Engine::render(float *l, float *r, int n) noexcept {
    if (!l || !r || n <= 0)
        return;
    ScopedDenormals noDenormals;
    p->output.render(l, r, n,
                     [this](float *a, float *b, int frames) { renderInternal(a, b, frames); });
    if (p->safetyClip) for (int i = 0; i < n; ++i) {
        l[i] = std::clamp(l[i], -1.f, 1.f); r[i] = std::clamp(r[i], -1.f, 1.f);
    }
}
void Engine::renderWithDry(float *l, float *r, float *dry, int n) noexcept {
    if (!l || !r || !dry || n <= 0) return;
    if (p->output.rate() != OutputRateConverter::calibratedRate) {
        std::fill_n(dry, n, 0.f);
        render(l, r, n);
        return;
    }
    ScopedDenormals noDenormals;
    renderInternal(l, r, n, dry);
    if (p->safetyClip) for (int i = 0; i < n; ++i) {
        l[i] = std::clamp(l[i], -1.f, 1.f); r[i] = std::clamp(r[i], -1.f, 1.f);
    }
}
void Engine::setMonitorWet(double wet) noexcept {
    if (!std::isfinite(wet)) return;
    for (auto &room : p->rooms) room.targetWet = std::clamp(wet, 0., 1.);
}
void Engine::renderMonitor(const double *sources, int frames, double *stereo) noexcept {
    if (!sources || !stereo || frames <= 0) return;
    ScopedDenormals denormals;
    const int nz = int(p->rooms.size());
    for (int i = 0; i < frames; ++i) {
        double a = 0., b = 0., excite = 0.;
        bool active = false;
        for (int z = 0; z < nz; ++z) {
            auto &room = p->rooms[z];
            const double mid = sources[i * 2 * nz + z];
            const double side = sources[i * 2 * nz + nz + z];
            const bool used = mid != 0. || side != 0.;
            excite += room.earlyTick(mid, used, a, b, side);
            active |= used || room.remaining > 0;
        }
        p->rooms.front().lateTick(excite, active, a, b);
        stereo[2*i] = std::isfinite(a) ? a : 0.;
        stereo[2*i+1] = std::isfinite(b) ? b : 0.;
    }
}
namespace {
constexpr int sideOffset = PitchResampler::zones;

// A pipe's recursive state is touched by exactly one worker per dispatch.
inline void mixPipe(PitchResampler::Frame *frames, Pipe &pipe,
                    const double (*wind)[4], int count, int sr) noexcept {
    if (pipe.sideGain == 0 && !pipe.panFrames) {
        for (int i = 0; i < count; ++i)
            frames[i][pipe.zone] += pipe.tick(wind[i][pipe.division], sr);
        return;
    }
    const int ramp = std::min(count, pipe.panFrames);
    for (int i = 0; i < ramp; ++i) {
        const double sample = pipe.tick(wind[i][pipe.division], sr);
        frames[i][pipe.zone] += sample * pipe.midGain;
        frames[i][pipe.zone + sideOffset] += sample * pipe.sideGain;
        pipe.advancePan();
    }
    const double midGain = pipe.midGain, sideGain = pipe.sideGain;
    for (int i = ramp; i < count; ++i) {
        const double sample = pipe.tick(wind[i][pipe.division], sr);
        frames[i][pipe.zone] += sample * midGain;
        frames[i][pipe.zone + sideOffset] += sample * sideGain;
    }
}

// After pitch conversion or alignment, activity includes residual filter output.
void markUsedZones(const PitchResampler::Frame *zones, int frames, int count,
                   bool (*used)[PitchResampler::tile]) noexcept {
    for (int i = 0; i < frames; ++i)
        for (int z = 0; z < count; ++z)
            used[z][i] = zones[i][z] != 0 || zones[i][z + sideOffset] != 0;
}
} // namespace

// Partition contiguous ranges by estimated work. Keep reduction order stable.
void Engine::Impl::mixGroup(const std::vector<int> &ids,
                            PitchResampler::Frame *destination,
                            const double (*wind)[4], int frames) noexcept {
    // Use the serial path for small batches (including sparse pitch classes).
    const int jobs = workers && ids.size() >= 48 && frames >= 32
        ? std::min(workers->size(), int(ids.size() / 16)) : 1;
    if (jobs <= 1) {
        for (int id : ids) {
            auto &v = pipes[id];
            mixPipe(destination, v, wind, v.gate ? frames : std::min(frames, v.tail), sr);
        }
        return;
    }
    // Contiguous, cost-weighted ranges. Reduction order is independent of
    // worker scheduling. The audio thread also executes jobs.
    std::array<std::size_t, maxWorkers + 1> boundaries{};
    auto cost = [&](int id) {
        const auto &v = pipes[id];
        return v.factor * (v.reed ? 2 + v.substeps : 3);
    };
    int total = 0;
    for (int id : ids)
        total += cost(id);
    int sum = 0, boundary = 1;
    for (std::size_t i = 0; i < ids.size() && boundary < jobs; ++i) {
        sum += cost(ids[i]);
        if (sum >= total * boundary / jobs) boundaries[boundary++] = i + 1;
    }
    while (boundary <= jobs) boundaries[boundary++] = ids.size();
    auto work = [&](int job) noexcept {
        auto *local = workerMix[job].frames;
        std::fill_n(local, frames, PitchResampler::Frame{});
        for (auto i = boundaries[job]; i < boundaries[job + 1]; ++i) {
            auto &v = pipes[ids[i]];
            mixPipe(local, v, wind, v.gate ? frames : std::min(frames, v.tail), sr);
        }
    };
    workers->run(jobs, work);
    for (int job = 0; job < jobs; ++job)
        for (int i = 0; i < frames; ++i)
            for (int z = 0; z < 2 * sideOffset; ++z)
                destination[i][z] += workerMix[job].frames[i][z];
}

void Engine::Impl::fillWind(double (*out)[4], int frames, double rate,
                            Trem *tremulants,
                            std::array<detail::WindSupply, 4> &supply) noexcept {
    for (int i = 0; i < frames; ++i) {
        if (dynamicWind)
            for (int w = 0; w < reservoirCount; ++w)
                supply[w].tick();
        for (int d = 0; d < int(divs.size()); ++d)
            out[i][d] = tremulants[d].tick(rate, sm) *
                        (dynamicWind ? supply[reservoirFor[d]].pressure : 1.);
    }
}

// Internal DSP stays at 48 kHz; the output converter handles the host rate.
// Tiles add no latency: their size is bounded by the current segment.
void Engine::renderInternal(float *l, float *r, int n, float *dry) noexcept {
    // Small cache-resident tiles: each pipe's recursive state stays hot while
    // its contribution is accumulated in the original pipe order.
    constexpr int tileSize = PitchResampler::tile;
    if (p->pitchEnabled) {
        for (auto &group : p->pitchGroups)
            group.clear();
        // Equal temperament uses a single source clock for all notes.
        for (int id : p->active)
            p->pitchGroups[p->temperament == 0 ? 0 : p->pipes[id].note % 12].push_back(id);
    }
    for (int begin = 0; begin < n; begin += tileSize) {
        const int frames = std::min(tileSize, n - begin);
        PitchResampler::Frame zonesByFrame[tileSize]{};
        double windByFrame[tileSize][4]{};
        bool usedByZone[PitchResampler::zones][tileSize]{};
        // The master wind clock continues independently of the source clocks.
        p->fillWind(windByFrame, frames, p->sr, p->trem, p->reservoirs);
        if (!p->pitchEnabled) {
            for (int id : p->active) {
                auto &v = p->pipes[id];
                const int count = v.gate ? frames : std::min(frames, v.tail);
                std::fill_n(usedByZone[v.zone], count, true);
            }
            if (p->fixedLatency) {
                PitchResampler::Frame source[tileSize]{};
                p->mixGroup(p->active, source, windByFrame, frames);
                p->alignments[0].add(source, zonesByFrame, frames);
                markUsedZones(zonesByFrame, frames, int(p->rooms.size()), usedByZone);
            } else p->mixGroup(p->active, zonesByFrame, windByFrame, frames);
        } else {
            const int groups = p->temperament == 0 ? 1 : 12;
            for (int k = 0; k < groups; ++k) {
                auto &bus = p->pitchBuses[k];
                const int needed = bus.required(frames);
                PitchResampler::Frame source[PitchResampler::capacity]{};
                double wind[PitchResampler::capacity][4]{};
                // Keep tremulant speed in real time, not in resampled time.
                p->fillWind(wind, needed, p->sr * bus.speed(), p->pitchTrem[k].data(),
                            p->pitchReservoirs[k]);
                if (p->pitchGroups[k].empty() && !bus.hasTail()) {
                    bus.advanceSilent(frames, needed);
                    if (p->fixedLatency && p->alignments[k].remaining) {
                        PitchResampler::Frame silent[tileSize]{};
                        p->alignments[k].add(silent, zonesByFrame, frames);
                    }
                    continue;
                }
                bool useSide = p->spatial || bus.hasSideTail();
                for (int id : p->pitchGroups[k]) {
                    auto &v = p->pipes[id];
                    useSide |= v.panFrames != 0;
                }
                p->mixGroup(p->pitchGroups[k], source, wind, needed);
                if (p->fixedLatency) {
                    PitchResampler::Frame aligned[tileSize]{};
                    bus.mix(source, frames, aligned, *p->pitchTable, useSide ? 2 * sideOffset : sideOffset);
                    p->alignments[k].add(aligned, zonesByFrame, frames);
                } else bus.mix(source, frames, zonesByFrame, *p->pitchTable, useSide ? 2 * sideOffset : sideOffset);
            }
            markUsedZones(zonesByFrame, frames, int(p->rooms.size()), usedByZone);
        }
        for (int i = 0; i < frames; ++i) {
            auto &zones = zonesByFrame[i];
            if (p->expressionActive) {
                bool active = false;
                for (auto &pedal : p->expression) {
                    pedal.gain += p->sm * (pedal.target - pedal.gain);
                    if (std::abs(pedal.target - pedal.gain) < 1e-8)
                        pedal.gain = pedal.target;
                    active |= pedal.gain != 1.;
                }
                p->expressionActive = active;
                for (std::size_t z = 0; z < p->rooms.size(); ++z) {
                    const double gain = p->expression[p->rooms[z].division].gain;
                    zones[z] *= gain;
                    zones[z + sideOffset] *= gain;
                }
            }

            if (dry) {
                double mono = 0.;
                for (std::size_t z = 0; z < p->rooms.size(); ++z) mono += zones[z];
                dry[begin + i] = float(std::isfinite(mono) && std::abs(mono) <= std::numeric_limits<float>::max() ? mono : 0.);
            }
            double a = 0, b = 0;
            double excite = 0.;
            bool roomActive = false;
            for (std::size_t z = 0; z < p->rooms.size(); ++z) {
                auto &room = p->rooms[z];
                const bool used = usedByZone[z][i];
                excite += room.earlyTick(zones[z], used, a, b, zones[z + sideOffset]);
                roomActive |= used || room.remaining > 0;
            }
            // All zones excite one shared late reverberation network.
            p->rooms.front().lateTick(p->reverbBypass ? 0. : excite, !p->reverbBypass && roomActive, a, b);
            p->gain += p->sm * (p->targetGain - p->gain);
            a *= p->master * p->gain;
            b *= p->master * p->gain;
            // Finite guard and conservative clipping protection at the plugin boundary.
            l[begin + i] = float(std::isfinite(a) && std::abs(a) <= std::numeric_limits<float>::max() ? a : 0);
            r[begin + i] = float(std::isfinite(b) && std::abs(b) <= std::numeric_limits<float>::max() ? b : 0);
        }
    }
    // Compact once per render segment; no allocation or per-sample list maintenance.
    p->active.erase(std::remove_if(p->active.begin(), p->active.end(),
                                   [&](int id) {
                                       auto &v = p->pipes[id];
                                       if (v.gate || v.tail)
                                           return false;
                                       v.listed = false;
                                       return true;
                                   }),
                    p->active.end());
}

} // namespace organ
