// Realtime rendering and acoustic monitoring.
#include "OrganEngineState.h"
#include "sdn/SdnProfile.h"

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
    for (auto &room : p->rooms) room.targetWet = std::clamp(wet, 0., 1.);
}
// Invalid external input must not poison the feedback or propagation histories.
static double finiteMonitorSample(double sample) noexcept {
    return std::isfinite(sample) && std::abs(sample) <= std::numeric_limits<float>::max()
               ? sample : 0.;
}

void Engine::renderMonitor(const double *sources, int frames, double *stereo) noexcept {
    if (!sources || !stereo || frames <= 0) return;
    ScopedDenormals denormals;
    p->syncLate();
    const int nz = int(p->rooms.size());
    const bool feedSdn = p->sdnInputMix > 0. ||
                         p->lateModel == LateReverbModel::ScatteringDelayNetwork;
    double *buses = feedSdn && p->sdnZoneBuses ? p->sdnBuses.data() : nullptr;
    for (int i = 0; i < frames; ++i) {
        double a = 0., b = 0., excite = 0.;
        bool active = false;
        p->advanceBalance();
        for (int z = 0; z < nz; ++z) {
            auto &room = p->rooms[z];
            const auto offset = std::size_t(i) * 2 * nz + z;
            const double mid = finiteMonitorSample(sources[offset]);
            const double side = finiteMonitorSample(sources[offset + nz]);
            const bool used = mid != 0. || side != 0.;
            excite += room.earlyTick(mid, used, a, b, side, p->earlyMix,
                                     buses ? buses + 2 * z : nullptr);
            active |= used || room.remaining > 0;
        }
        p->lateTick(p->reverbBypass ? 0. : excite, !p->reverbBypass && active, a, b);
        const auto output = std::size_t(i) * 2;
        stereo[output] = std::isfinite(a) ? a : 0.;
        stereo[output + 1] = std::isfinite(b) ? b : 0.;
    }
}
void Engine::Impl::syncLate() noexcept {
    sdn = sdnLive.load(std::memory_order_acquire);
    const auto wanted = requestedLate.load(std::memory_order_relaxed) == 1 && sdn
                            ? LateReverbModel::ScatteringDelayNetwork
                            : LateReverbModel::SharedFdn;
    lateModel = wanted;
}

// Per sample: direct, early and late trims, and the second-order image sources,
// which fade out while the SDN (with zone buses) renders the higher orders.
void Engine::Impl::advanceBalance() noexcept {
    for (int i = 0; i < 3; ++i) {
        const double target = balanceTarget[i].load(std::memory_order_relaxed);
        balance[i] = std::abs(target - balance[i]) < 1e-9 ? target
                                                          : balance[i] + sm * (target - balance[i]);
    }
    const double orderTarget =
        lateModel == LateReverbModel::ScatteringDelayNetwork && sdnZoneBuses ? 0. : 1.;
    secondOrder = std::abs(orderTarget - secondOrder) < 1e-6
                      ? orderTarget
                      : secondOrder + sm * (orderTarget - secondOrder);
    earlyMix.direct = acoustic.directGain * balance[0];
    earlyMix.early = balance[1];
    earlyMix.secondOrder = secondOrder;
}

// The SDN sends less late energy than the FDN for the same room (about 2 to
// 5 dB on the reference instrument, depending on the space): +3 dB brings the
// two engines to a similar loudness. Measured by acoustic_integration_test.
constexpr double sdnLevel = 1.4125375446227544;

// Both networks run while either one holds energy: the selected network
// receives the excitation, the other decays freely (no cut when switching).
// The SDN applies the room's band gains in its output stage, then the room's
// wet gain, stereo width and diffuse microphone gains, as the FDN does.
void Engine::Impl::lateTick(double excite, bool sounding, double &left,
                            double &right) noexcept {
    auto &room = rooms.front();
    const double trim = balance[2];
    if (trim == 1. && sdnInputMix == 0. && sdnRemaining == 0 &&
        lateModel == LateReverbModel::SharedFdn) {
        room.lateTick(excite, sounding, left, right); // unchanged reference path
        return;
    }
    if (sdn) {
        const double target = lateModel == LateReverbModel::ScatteringDelayNetwork ? 1. : 0.;
        sdnInputMix = std::abs(target - sdnInputMix) < 1e-6
                          ? target : sdnInputMix + sm * (target - sdnInputMix);
    }
    const double fdnInput = 1. - sdnInputMix;
    double fdn[2]{};
    room.lateTick(fdnInput * excite, sounding && fdnInput > 0., fdn[0], fdn[1]);
    left += trim * fdn[0];
    right += trim * fdn[1];
    if (!sdn)
        return;
    const double sdnInput = reverbBypass ? 0. : sdnInputMix;
    if (sounding && sdnInput > 0.)
        sdnRemaining = sdnTailSamples;
    else if (sdnRemaining > 0)
        --sdnRemaining;
    else
        return;
    if (sdnInput == 0.)
        std::fill(sdnBuses.begin(), sdnBuses.end(), 0.);
    else if (!sdnZoneBuses)
        sdnBuses[0] = sdnInput * excite;
    else if (sdnInput != 1.)
        for (auto &bus : sdnBuses)
            bus *= sdnInput;
    double late[2]{};
    sdn->process(sdnBuses.data(), late[0], late[1]);
    const auto &parameters = room.parameters;
    const double mid = .5 * (late[0] + late[1]), wet = sdnLevel * room.wetGain * trim;
    left += wet * (mid + parameters[RoomParam::Stereo] * (late[0] - mid)) *
            parameters[RoomParam::MicLeft];
    right += wet * (mid + parameters[RoomParam::Stereo] * (late[1] - mid)) *
             parameters[RoomParam::MicRight];
}

namespace {
constexpr int sideOffset = PitchResampler::zones;

// A pipe's recursive state is touched by exactly one worker per dispatch.
inline void mixPipe(PitchResampler::Frame *frames, Pipe &pipe,
                    const double (*wind)[maxDivisions], int count, int sr) noexcept {
#ifdef ORGAN_SDN_PROFILE
    auto &profile = sdn::profile::counters;
    if (count > 0 && profile.enabled && ++profile.pipeTiles % 127 == 0) {
        // Split a sampled pipe tile on the stack to attribute synthesis and zone
        // accumulation separately. Normal renders still run the fused loop.
        double samples[PitchResampler::capacity];
        sdn::profile::Sample timing(true, count);
        for (int i = 0; i < count; ++i)
            samples[i] = pipe.tick(wind[i][pipe.division], sr);
        timing.finish(sdn::profile::Stage::PipeSynthesis);
        if (pipe.sideGain == 0 && !pipe.panFrames) {
            for (int i = 0; i < count; ++i)
                frames[i][pipe.zone] += samples[i];
        } else {
            const int ramp = std::min(count, pipe.panFrames);
            for (int i = 0; i < ramp; ++i) {
                frames[i][pipe.zone] += samples[i] * pipe.midGain;
                frames[i][pipe.zone + sideOffset] += samples[i] * pipe.sideGain;
                pipe.advancePan();
            }
            for (int i = ramp; i < count; ++i) {
                frames[i][pipe.zone] += samples[i] * pipe.midGain;
                frames[i][pipe.zone + sideOffset] += samples[i] * pipe.sideGain;
            }
        }
        timing.finish(sdn::profile::Stage::PipeMix);
        return;
    }
#endif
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
    p->syncLate();
    const bool feedSdn = p->sdnInputMix > 0. ||
                         p->lateModel == LateReverbModel::ScatteringDelayNetwork;
    double *buses = feedSdn && p->sdnZoneBuses ? p->sdnBuses.data() : nullptr;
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
#ifdef ORGAN_SDN_PROFILE
        sdn::profile::Sample tileTiming(true, frames);
#endif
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
#ifdef ORGAN_SDN_PROFILE
        tileTiming.finish(sdn::profile::Stage::SynthesisAndMix);
#endif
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
            p->advanceBalance();
#ifdef ORGAN_SDN_PROFILE
            auto &profile = sdn::profile::counters;
            sdn::profile::Sample earlyTiming(++profile.renderFrames % 257 == 0);
#endif
            for (std::size_t z = 0; z < p->rooms.size(); ++z) {
                auto &room = p->rooms[z];
                const bool used = usedByZone[z][i];
                excite += room.earlyTick(zones[z], used, a, b, zones[z + sideOffset], p->earlyMix,
                                         buses ? buses + 2 * z : nullptr);
                roomActive |= used || room.remaining > 0;
            }
#ifdef ORGAN_SDN_PROFILE
            earlyTiming.finish(sdn::profile::Stage::Early);
#endif
            // All zones excite one shared late reverberation network.
            p->lateTick(p->reverbBypass ? 0. : excite, !p->reverbBypass && roomActive, a, b);
#ifdef ORGAN_SDN_PROFILE
            earlyTiming.finish(sdn::profile::Stage::Late);
#endif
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
