// Realtime rendering and acoustic monitoring.
#include "OrganEngineState.h"

namespace organ {

static_assert(PitchResampler::zones >= maxZones, "The pitch resampler must carry every zone");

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
    p->targetWet = std::clamp(wet, 0., 1.);
}
// Invalid external input must not poison the feedback or propagation histories.
static double finiteMonitorSample(double sample) noexcept {
    return std::isfinite(sample) && std::abs(sample) <= std::numeric_limits<float>::max()
               ? sample : 0.;
}

void Engine::renderMonitor(const double *sources, int frames, double *stereo) noexcept {
    if (!sources || !stereo || frames <= 0) return;
    ScopedDenormals denormals;
    constexpr int tileSize = PitchResampler::tile;
    const int nz = int(p->rooms.size());
    for (int begin = 0; begin < frames; begin += tileSize) {
        const int count = std::min(tileSize, frames - begin);
        PitchResampler::Frame zones[tileSize]{};
        bool used[PitchResampler::zones][tileSize]{};
        for (int i = 0; i < count; ++i)
            for (int z = 0; z < nz; ++z) {
                const auto *source = sources + std::size_t(begin + i) * 2 * nz + z;
                const double mid = finiteMonitorSample(source[0]);
                const double side = finiteMonitorSample(source[nz]);
                zones[i][z] = mid;
                zones[i][z + PitchResampler::zones] = side;
                used[z][i] = mid != 0. || side != 0.;
            }
        double left[tileSize], right[tileSize];
        p->renderRoom(zones, used, count, left, right);
        for (int i = 0; i < count; ++i) {
            const auto output = std::size_t(begin + i) * 2;
            stereo[output] = std::isfinite(left[i]) ? left[i] : 0.;
            stereo[output + 1] = std::isfinite(right[i]) ? right[i] : 0.;
        }
    }
}

void Engine::Impl::updateWetGains() noexcept {
    // Exactly no dry sound when fully wet (cos(pi/2) is not exactly zero).
    dryGain = wet >= 1 ? 0. : std::cos(wet * pi / 2);
    wetGain = std::sin(wet * pi / 2);
}

void Engine::Impl::renderRoom(const PitchResampler::Frame *zones, const ZoneActivity &used,
                              int frames, double *left, double *right) noexcept {
    static_assert(PitchResampler::tile <= Room::maximumFrames &&
                  PitchResampler::tile <= reverb::LateReverb::maximumFrames);
    Room::Output sum;
    for (int c = 0; c < 2; ++c)
        for (auto *bus : {sum.direct[c], sum.early[c], sum.late[c]})
            std::fill_n(bus, frames, 0.f);
    bool sounding[PitchResampler::tile]{};
    const bool reflections = wetGain != 0. || targetWet != 0.;
    const std::size_t stride = std::tuple_size<PitchResampler::Frame>::value;
    for (std::size_t z = 0; z < rooms.size(); ++z)
        rooms[z].process(zones[0].data() + z, zones[0].data() + z + PitchResampler::zones, stride,
                         used[z], frames, reflections, sum, sounding);
    if (reverbBypass)
        std::fill_n(sounding, frames, false);
    float tail[2][PitchResampler::tile];
    late.process(sum.late[0], sum.late[1], sounding, tail[0], tail[1], frames);
    // Smoothed wet fraction and direct / early / late trims, per sample.
    for (int i = 0; i < frames; ++i) {
        if (wet != targetWet) {
            wet = std::abs(targetWet - wet) < 1e-12 ? targetWet : wet + wetSmooth * (targetWet - wet);
            updateWetGains();
        }
        for (int k = 0; k < 3; ++k) {
            const double target = balanceTarget[k].load(std::memory_order_relaxed);
            balance[k] = std::abs(target - balance[k]) < 1e-9
                             ? target : balance[k] + sm * (target - balance[k]);
        }
        const double direct = dryGain * directGain * balance[0], early = wetGain * balance[1],
                     diffuse = wetGain * balance[2];
        left[i] = direct * sum.direct[0][i] + early * sum.early[0][i] + diffuse * tail[0][i];
        right[i] = direct * sum.direct[1][i] + early * sum.early[1][i] + diffuse * tail[1][i];
    }
}

namespace {
constexpr int sideOffset = PitchResampler::zones;

// A pipe's recursive state is touched by exactly one worker per dispatch.
inline void mixPipe(PitchResampler::Frame *frames, Pipe &pipe,
                    const double (*wind)[maxDivisions], int count, int sr) noexcept {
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
                            const double (*wind)[maxDivisions], int frames) noexcept {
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

void Engine::Impl::fillWind(double (*out)[maxDivisions], int frames, double rate,
                            Trem *tremulants) noexcept {
    for (int i = 0; i < frames; ++i) {
        if (dynamicWind)
            for (int w = 0; w < reservoirCount; ++w)
                reservoirHistory[windClock & (windHistory - 1)][w] = reservoirs[w].tick();
        for (int d = 0; d < int(divs.size()); ++d)
            out[i][d] = tremulants[d].tick(rate, sm) *
                        (dynamicWind ? reservoirs[reservoirFor[d]].pressure : 1.);
        ++windClock;
    }
}

void Engine::Impl::fillPitchWind(double (*out)[maxDivisions], int needed, int k, double rate,
                                 Trem *tremulants) noexcept {
    const double speed = pitchBuses[k].speed();
    for (int i = 0; i < needed; ++i) {
        double x = 0., f = 0.;
        long long j = -1;
        if (dynamicWind) {
            // Master time of source sample s, delayed by windDelay. The delay covers the
            // resampler's look-ahead, so the samples read are already computed.
            x = double(pitchWindOrigin[k]) + double(pitchWindCount[k] + i) / speed - windDelay;
            j = (long long)std::floor(x);
            f = x - double(j);
            j = std::min(j, windClock - 2);
        }
        for (int d = 0; d < int(divs.size()); ++d) {
            double pressure = 1.;
            if (dynamicWind && j >= 0) {
                const int w = reservoirFor[d];
                const double a = reservoirHistory[j & (windHistory - 1)][w];
                const double b = reservoirHistory[(j + 1) & (windHistory - 1)][w];
                pressure = a + f * (b - a);
            }
            out[i][d] = tremulants[d].tick(rate, sm) * pressure;
        }
    }
    pitchWindCount[k] += needed;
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
        double windByFrame[tileSize][maxDivisions]{};
        bool usedByZone[PitchResampler::zones][tileSize]{};
        // The master wind clock continues independently of the source clocks.
        p->fillWind(windByFrame, frames, p->sr, p->trem);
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
                double wind[PitchResampler::capacity][maxDivisions]{};
                // Keep tremulant speed in real time, not in resampled time.
                p->fillPitchWind(wind, needed, k, p->sr * bus.speed(), p->pitchTrem[k].data());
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
        }
        double left[tileSize], right[tileSize];
        p->renderRoom(zonesByFrame, usedByZone, frames, left, right);
        for (int i = 0; i < frames; ++i) {
            double a = left[i], b = right[i];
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
