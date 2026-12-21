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
    static_assert(PitchResampler::zones == Room::maximumZones);
    Room::Output sum;
    const int nz = int(rooms.size());
    for (int c = 0; c < 2; ++c) {
        for (auto *bus : {sum.direct[c], sum.early[c], sum.scattered[c]})
            std::fill_n(bus, frames, 0.f);
        for (int z = 0; z < nz; ++z)
            std::fill_n(sum.late[z][c], frames, 0.f);
    }
    bool sounding[PitchResampler::tile]{};
    bool zoneSounding[Room::maximumZones][PitchResampler::tile]{};
    const bool reflections = wetGain != 0. || targetWet != 0.;
    const std::size_t stride = std::tuple_size<PitchResampler::Frame>::value;
    for (int z = 0; z < nz; ++z) {
        rooms[std::size_t(z)].process(zones[0].data() + z,
                                      zones[0].data() + z + PitchResampler::zones, stride, used[z],
                                      frames, reflections, z, sum, zoneSounding[z]);
        for (int i = 0; i < frames; ++i)
            sounding[i] = sounding[i] || zoneSounding[z][i];
    }
    // Before the bypass: it silences the late field only.
    for (int c = 0; c < 2; ++c)
        scatter[c].process(sum.scattered[c], sounding, sum.early[c], frames);
    if (reverbBypass)
        for (int z = 0; z < nz; ++z)
            std::fill_n(zoneSounding[z], frames, false);
    float tail[2][PitchResampler::tile];
    late.processZones(sum.late, zoneSounding, nz, tail[0], tail[1], frames);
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
// The pipe renders the whole block with its model chosen once (Pipe::render).
inline void mixPipe(PitchResampler::Frame *frames, Pipe &pipe,
                    const double (*wind)[maxDivisions], int count, int sr) noexcept {
    const double *pipeWind = &wind[0][pipe.division];
    const int zone = pipe.zone;
    if (pipe.sideGain == 0 && !pipe.panFrames) {
        pipe.render(pipeWind, maxDivisions, count, sr,
                    [frames, zone](int i, double sample) { frames[i][zone] += sample; });
        return;
    }
    const int ramp = std::min(count, pipe.panFrames);
    pipe.render(pipeWind, maxDivisions, count, sr, [&, frames, zone](int i, double sample) {
        frames[i][zone] += sample * pipe.midGain;
        frames[i][zone + sideOffset] += sample * pipe.sideGain;
        if (i < ramp)
            pipe.advancePan();
    });
}

// After pitch conversion or alignment, activity includes residual filter output.
void markUsedZones(const PitchResampler::Frame *zones, int frames, int count,
                   bool (*used)[PitchResampler::tile]) noexcept {
    for (int i = 0; i < frames; ++i)
        for (int z = 0; z < count; ++z)
            used[z][i] = zones[i][z] != 0 || zones[i][z + sideOffset] != 0;
}
} // namespace

// Partition each segment into contiguous ranges by estimated work. A segment left
// whole is mixed straight into its destination, exactly as a serial mix; a split
// segment sums its ranges in their order, independent of worker scheduling. All
// segments (pitch groups) and the room job share one dispatch: the audio thread
// also executes jobs.
void Engine::Impl::mixSegments(const MixSegment *segments, int count,
                               const RoomJob *room) noexcept {
    auto mixRange = [&](const MixSegment &segment, std::size_t begin, std::size_t end,
                        PitchResampler::Frame *to) noexcept {
        for (auto i = begin; i < end; ++i) {
            auto &v = pipes[(*segment.ids)[i]];
            mixPipe(to, v, segment.wind, v.gate ? segment.frames : std::min(segment.frames, v.tail), sr);
        }
    };
    auto renderRoomJob = [&]() noexcept {
        renderRoom(room->zones, *room->used, room->frames, room->left, room->right);
    };
    auto cost = [&](int id) {
        const auto &v = pipes[id];
        return v.factor * (v.reed ? 2 + v.substeps : 3);
    };
    const int available = workers ? workers->size() : 1;
    std::size_t sounding = 0;
    for (int s = 0; s < count; ++s)
        sounding += segments[s].ids->size();
    // Use the serial path for small registrations (as few as 48 pipes in all).
    if (available <= 1 || sounding < 48) {
        for (int s = 0; s < count; ++s)
            mixRange(segments[s], 0, segments[s].ids->size(), segments[s].destination);
        if (room)
            renderRoomJob();
        return;
    }
    struct Job {
        int segment = 0, scratch = -1, cost = 0;
        std::size_t begin = 0, end = 0;
    };
    constexpr int maxSegments = 12, roomJob = -1, jobLimit = maxJobs + maxSegments + 1;
    std::array<Job, jobLimit> jobs;
    std::array<int, maxSegments> firstJob{}, jobCount{};
    std::array<int, maxSegments> segmentCost{};
    int total = 0;
    for (int s = 0; s < count; ++s) {
        segmentCost[s] = 0;
        for (int id : *segments[s].ids)
            segmentCost[s] += cost(id);
        total += segmentCost[s];
    }
    int jobsUsed = 0, scratchUsed = 0;
    if (room)
        jobs[jobsUsed++] = Job{roomJob, -1, 0, 0, 0};
    for (int s = 0; s < count && s < maxSegments; ++s) {
        const auto &ids = *segments[s].ids;
        // A large segment is split in proportion to its share of the work; alone,
        // that is min(workers, pipes / 16) ranges, as for the whole registration.
        int parts = 1;
        if (ids.size() >= 48 && segments[s].frames >= 32 && total > 0) {
            const double share = double(available) * segmentCost[s] / total;
            parts = std::clamp(int(share + .5), 1, std::min(available, int(ids.size() / 16)));
            parts = std::min(parts, maxJobs - scratchUsed);
            if (parts < 2) parts = 1;
        }
        firstJob[s] = jobsUsed;
        jobCount[s] = parts;
        if (parts == 1) {
            jobs[jobsUsed++] = Job{s, -1, segmentCost[s], 0, ids.size()};
            continue;
        }
        // Contiguous, cost-weighted ranges.
        std::array<std::size_t, maxWorkers + 1> boundaries{};
        int sum = 0, boundary = 1;
        for (std::size_t i = 0; i < ids.size() && boundary < parts; ++i) {
            sum += cost(ids[i]);
            if (sum >= segmentCost[s] * boundary / parts) boundaries[boundary++] = i + 1;
        }
        while (boundary <= parts) boundaries[boundary++] = ids.size();
        for (int part = 0; part < parts; ++part) {
            int work = 0;
            for (auto i = boundaries[part]; i < boundaries[part + 1]; ++i)
                work += cost(ids[i]);
            jobs[jobsUsed++] = Job{s, scratchUsed++, work, boundaries[part], boundaries[part + 1]};
        }
    }
    // Longest jobs first (the room before the pipes): claiming in this order keeps
    // the workers busy until the end. The order does not change any sum.
    std::array<int, jobLimit> order{};
    for (int j = 0; j < jobsUsed; ++j)
        order[j] = j;
    // Stable insertion sort: std::stable_sort may allocate a buffer (libstdc++),
    // which the audio thread must not do. There are at most jobLimit jobs.
    auto before = [&](int a, int b) {
        const bool roomA = jobs[a].segment == roomJob, roomB = jobs[b].segment == roomJob;
        return roomA != roomB ? roomA : jobs[a].cost > jobs[b].cost;
    };
    for (int j = 1; j < jobsUsed; ++j) {
        const int value = order[j];
        int k = j;
        for (; k > 0 && before(value, order[k - 1]); --k)
            order[k] = order[k - 1];
        order[k] = value;
    }
    auto work = [&](int index) noexcept {
        const Job &job = jobs[order[index]];
        if (job.segment == roomJob) {
            renderRoomJob();
            return;
        }
        const auto &segment = segments[job.segment];
        if (job.scratch < 0) {
            mixRange(segment, job.begin, job.end, segment.destination);
            return;
        }
        auto *local = workerMix[job.scratch].frames;
        std::fill_n(local, segment.frames, PitchResampler::Frame{});
        mixRange(segment, job.begin, job.end, local);
    };
    workers->run(jobsUsed, work);
    for (int s = 0; s < count && s < maxSegments; ++s) {
        if (jobCount[s] == 1)
            continue;
        auto *destination = segments[s].destination;
        for (int j = firstJob[s]; j < firstJob[s] + jobCount[s]; ++j)
            for (int i = 0; i < segments[s].frames; ++i)
                for (int z = 0; z < 2 * sideOffset; ++z)
                    destination[i][z] += workerMix[jobs[j].scratch].frames[i][z];
    }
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
    // Two tiles in flight: the room of the previous tile is rendered by the same
    // dispatch as the pipes of the current one. Both stay within this call, so no
    // latency is added; each stage still runs in tile order.
    struct Tile {
        PitchResampler::Frame zones[tileSize];
        bool used[PitchResampler::zones][tileSize];
        double left[tileSize], right[tileSize];
        int begin = 0, frames = 0;
    };
    Tile tiles[2];
    Tile *pending = nullptr;
    auto finish = [&](const Tile &tile) noexcept {
        for (int i = 0; i < tile.frames; ++i) {
            double a = tile.left[i], b = tile.right[i];
            p->gain += p->sm * (p->targetGain - p->gain);
            a *= p->master * p->gain;
            b *= p->master * p->gain;
            // Finite guard and conservative clipping protection at the plugin boundary.
            l[tile.begin + i] = float(std::isfinite(a) && std::abs(a) <= std::numeric_limits<float>::max() ? a : 0);
            r[tile.begin + i] = float(std::isfinite(b) && std::abs(b) <= std::numeric_limits<float>::max() ? b : 0);
        }
    };
    int slot = 0;
    for (int begin = 0; begin < n; begin += tileSize) {
        Tile &tile = tiles[slot];
        slot ^= 1;
        const int frames = std::min(tileSize, n - begin);
        tile.begin = begin;
        tile.frames = frames;
        auto *zonesByFrame = tile.zones;
        auto &usedByZone = tile.used;
        std::fill_n(zonesByFrame, tileSize, PitchResampler::Frame{});
        std::fill_n(&usedByZone[0][0], PitchResampler::zones * tileSize, false);
        double windByFrame[tileSize][maxDivisions]{};
        Impl::RoomJob roomJob;
        const Impl::RoomJob *room = nullptr;
        if (pending) {
            roomJob = {pending->zones, &pending->used, pending->frames, pending->left, pending->right};
            room = &roomJob;
        }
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
                const Impl::MixSegment segment{&p->active, source, windByFrame, frames};
                p->mixSegments(&segment, 1, room);
                p->alignments[0].add(source, zonesByFrame, frames);
                markUsedZones(zonesByFrame, frames, int(p->rooms.size()), usedByZone);
            } else {
                const Impl::MixSegment segment{&p->active, zonesByFrame, windByFrame, frames};
                p->mixSegments(&segment, 1, room);
            }
        } else {
            const int groups = p->temperament == 0 ? 1 : 12;
            std::array<Impl::MixSegment, 12> segments;
            std::array<bool, 12> silent{}, useSide{};
            std::array<int, 12> needed{};
            int count = 0;
            // Wind and source buffers of every group first: the groups do not share
            // any state, so all of them are mixed by one dispatch.
            for (int k = 0; k < groups; ++k) {
                auto &bus = p->pitchBuses[k];
                auto &scratch = p->pitchScratch[k];
                needed[k] = bus.required(frames);
                // Keep tremulant speed in real time, not in resampled time.
                p->fillPitchWind(scratch.wind, needed[k], k, p->sr * bus.speed(), p->pitchTrem[k].data());
                silent[k] = p->pitchGroups[k].empty() && !bus.hasTail();
                if (silent[k])
                    continue;
                useSide[k] = p->spatial || bus.hasSideTail();
                for (int id : p->pitchGroups[k]) {
                    auto &v = p->pipes[id];
                    useSide[k] = useSide[k] || v.panFrames != 0;
                }
                std::fill_n(scratch.source, needed[k], PitchResampler::Frame{});
                if (!p->pitchGroups[k].empty())
                    segments[count++] = {&p->pitchGroups[k], scratch.source, scratch.wind, needed[k]};
            }
            p->mixSegments(segments.data(), count, room);
            for (int k = 0; k < groups; ++k) {
                auto &bus = p->pitchBuses[k];
                if (silent[k]) {
                    bus.advanceSilent(frames, needed[k]);
                    if (p->fixedLatency && p->alignments[k].remaining) {
                        PitchResampler::Frame silence[tileSize]{};
                        p->alignments[k].add(silence, zonesByFrame, frames);
                    }
                    continue;
                }
                const auto *source = p->pitchScratch[k].source;
                const int channels = useSide[k] ? 2 * sideOffset : sideOffset;
                if (p->fixedLatency) {
                    PitchResampler::Frame aligned[tileSize]{};
                    bus.mix(source, frames, aligned, *p->pitchTable, channels);
                    p->alignments[k].add(aligned, zonesByFrame, frames);
                } else bus.mix(source, frames, zonesByFrame, *p->pitchTable, channels);
            }
            markUsedZones(zonesByFrame, frames, int(p->rooms.size()), usedByZone);
        }
        if (pending)
            finish(*pending);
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
        pending = &tile;
    }
    if (pending) {
        p->renderRoom(pending->zones, pending->used, pending->frames, pending->left, pending->right);
        finish(*pending);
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
