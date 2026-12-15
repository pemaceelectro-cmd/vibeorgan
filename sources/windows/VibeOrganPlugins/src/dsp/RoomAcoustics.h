#pragma once
// Per-zone propagation and shared late FDN.
#include "DspMath.h"
#include "DspPrimitives.h"
#include "NativeParameters.h"
#include <cstdint>

namespace organ::detail {

// Energy-normalised projections: 1 / sqrt(8).
inline constexpr double is8 = .3535533905932737622;
inline constexpr std::array<double, 8> delays{701, 907, 1103, 1291, 1429, 1601, 1789, 1999};
inline constexpr int inputSign[8] = {1, 1, -1, 1, -1, -1, 1, -1};
inline constexpr int outputSign[2][8] = {{1, -1, 1, 1, -1, 1, -1, -1},
                                         {1, 1, 1, -1, 1, -1, -1, -1}};
// Four series Schroeder all-pass diffusers on the shared late excitation, before
// the band split, about 12 ms in total. Reference delays at 44.1 kHz, independent
// of room size so that the onset of the late field moves little; gains are the
// base gains scaled by diffusion / 0.85. All-pass: flat magnitude response.
inline constexpr std::array<double, 4> allpassDelays{113, 79, 197, 149};
inline constexpr std::array<double, 4> allpassGains{.75, .75, .625, .625};
// Live balance applied by earlyTick. direct and early multiply the authored
// gains; secondOrder scales the second-order image sources (0 when the SDN
// renders the higher orders, so they are not counted twice).
struct EarlyMix {
    double direct = 1, early = 1, secondOrder = 1;
};
// Each zone owns an early propagation history. Only the first
// zone allocates the shared 8 x 8 FDN delays (network=true on load).
struct Room {
    std::string name;
    int division = 0, sr = 48000;
    double zoneGain = 1;
    int pathCount = 0;
    uint64_t pos = 0;
    // 48 kHz counters: early propagation stops independently of the FDN tail.
    int remaining = 0, tailLength = 0, earlyTail = 0, lateRemaining = 0;
    std::array<double, 32> parameters{};
    double targetWet = 0, cachedWet = -1, dryGain = 1, wetGain = 0;
    // Paths retain their global delay/gain pairs. Side history is optional.
    std::vector<double> paths, hist, rightHist;
    int stereoRemaining = 0;
    struct EarlyPath {
        std::size_t delay = 1;
        double fraction = 0, gain = 1;
    };
    std::vector<EarlyPath> preparedPaths;
    EarlyPath preparedPredelay;
    // Direct path plus first-order images (images() sorts by order).
    int firstOrderPaths = 1;
    // Extra (authored) predelay of the SDN spatial buses: the SDN adds the
    // geometric propagation itself.
    EarlyPath sdnPredelay{1, 0, 1};
    std::array<std::array<Biquad, 8>, 8> inFilters;
    std::array<std::array<std::array<Biquad, 8>, 8>, 2> outFilters;
    // First index: frequency band; second: FDN delay line.
    std::array<std::array<std::vector<double>, 8>, 8> memory;
    std::array<std::vector<double>, 4> allpassMemory;
    std::array<std::size_t, 4> allpassCursor{}, allpassDelay{};
    std::array<double, 4> allpassGain{};
    double d[8][8]{}, g[8][8]{}, rot[8][4][2]{}, random[8][4][2]{}, initialRandom[8][4][2]{};
    double phase = 0, wander = 0, cs = 1, sn = 0, smooth = 0;
    int64_t rng = 1376312589;
    std::size_t cursor[8][8]{}, delaySamples[8][8]{}, historyCursor = 0;
    static std::size_t back(std::size_t at, std::size_t delay, std::size_t size) noexcept {
        return at >= delay ? at - delay : size - (delay - at);
    }
    static EarlyPath preparePath(double delay, double gain = 1) noexcept {
        const auto whole = static_cast<std::size_t>(delay);
        return {whole, delay - whole, gain};
    }
    double tap(const EarlyPath &path, const std::vector<double> &history) const noexcept {
        const auto at = back(historyCursor, path.delay, hist.size());
        const auto prev = at ? at - 1 : hist.size() - 1;
        return ((1 - path.fraction) * history[at] + path.fraction * history[prev]) * path.gain;
    }
    void read(Reader &r, int rate, int nd, int np, bool network) {
        sr = rate;
        pathCount = np;
        name = r.name();
        division = r.integer(0, nd - 1);
        zoneGain = r.real(0, 16);
        paths.resize(4 * np);
        for (auto &a : paths)
            a = r.real();
        r.array(parameters);
        const double lo[32] = {0,        0,        0,        .3,       0,        1,        0,
                               0,        0,        0,        .0630957, 0,        0,        .15,
                               .15,      .15,      .15,      .15,      .15,      .15,      .15,
                               .0630957, .0630957, .0630957, .0630957, .0630957, .0630957, .0630957,
                               .0630957, 0,        .05,      0};
        const double hi[32] = {0,  0,  0,  2.5, .85, sr * 1.6 + 6, 4,  4, 1, 1, 4, 1, 1, 12,
                               12, 12, 12, 12,  12,  12,           12, 4, 4, 4, 4, 4, 4, 4,
                               4,  1,  3,  2};
        for (int i = 0; i < 32; ++i)
            if (parameters[i] < lo[i] - 1e-6 || parameters[i] > hi[i] + 1e-6)
                r.fail();
        for (std::size_t i = 0; i < paths.size(); i += 2)
            if (paths[i] < 1 || paths[i] > sr * 1.6 + 6 || std::abs(paths[i + 1]) > 2.000001)
                r.fail();
        targetWet = parameters[RoomParam::Wet];
        smooth = 1 - std::exp(-1 / (.035 * sr));
        for (int b = 0; b < 8; ++b)
            for (int j = 0; j < 8; ++j) {
                inFilters[b][j].read(r);
                for (auto &a : outFilters)
                    a[b][j] = inFilters[b][j];
            }
        for (auto &b : random)
            for (auto &j : b)
                for (auto &a : j)
                    a = r.real(-1, 1);
        for (int b = 0; b < 8; ++b)
            for (int j = 0; j < 4; ++j)
                for (int c = 0; c < 2; ++c)
                    initialRandom[b][j][c] = random[b][j][c];
        earlyTail = int(std::ceil(parameters[RoomParam::Predelay])) + 2;
        for (std::size_t i = 0; i < paths.size(); i += 2)
            earlyTail = std::max(earlyTail, int(std::ceil(paths[i])) + 2);
        hist.resize(earlyTail);
        r.allocate(hist.size() * sizeof(double));
        preparedPredelay = preparePath(parameters[RoomParam::Predelay]);
        firstOrderPaths = std::min(np, 7);
        preparedPaths.reserve(paths.size() / 2);
        for (std::size_t i = 0; i < paths.size(); i += 2)
            preparedPaths.push_back(preparePath(paths[i], paths[i + 1]));
        if (!network)
            return;
        for (int b = 0; b < 8; ++b)
            for (int j = 0; j < 8; ++j) {
                auto size = std::size_t(
                    std::ceil((delays[j] + 11 * b + 3 * ((b * j) % 7)) * sr / 44100. * 2.5) + 3);
                r.allocate(size * sizeof(double));
                memory[b][j].resize(size);
            }
        for (int k = 0; k < 4; ++k) {
            allpassDelay[k] = std::max<std::size_t>(
                1, std::size_t(std::round(allpassDelays[k] * sr / 44100.)));
            r.allocate((allpassDelay[k] + 1) * sizeof(double));
            allpassMemory[k].resize(allpassDelay[k] + 1);
            allpassGain[k] = allpassGains[k] * parameters[RoomParam::Diffusion] / .85;
        }
        tailLength =
            int(sr * (1.4 * (*std::max_element(parameters.begin() + RoomParam::RT60Start,
                                               parameters.begin() + RoomParam::BandGainStart)) +
                      2));
        // Room size and decay are fixed for the lifetime of this compiled room.
        for (int b = 0; b < 8; ++b)
            for (int j = 0; j < 8; ++j) {
                d[b][j] = std::round((delays[j] + 11 * b + 3 * ((b * j) % 7)) * sr / 44100. *
                                     parameters[RoomParam::Size]);
                g[b][j] = std::exp(-6.907755278982137 * d[b][j] /
                                   (sr * parameters[RoomParam::RT60Start + b]));
                delaySamples[b][j] =
                    std::size_t(bound(d[b][j], 1., double(memory[b][j].size() - 2)));
            }
        const double base = .24 + .63 * parameters[RoomParam::Diffusion] / .85;
        cs = std::cos(base);
        sn = std::sin(base);
    }
    void reset() {
        pos = 0;
        remaining = lateRemaining = 0;
        historyCursor = 0;
        for (auto &b : cursor)
            for (auto &j : b)
                j = 0;
        std::fill(hist.begin(), hist.end(), 0);
        std::fill(rightHist.begin(), rightHist.end(), 0);
        stereoRemaining = 0;
        for (auto &b : memory)
            for (auto &j : b)
                std::fill(j.begin(), j.end(), 0);
        for (auto &a : allpassMemory)
            std::fill(a.begin(), a.end(), 0);
        allpassCursor.fill(0);
        for (auto &b : inFilters)
            for (auto &j : b)
                j.reset();
        for (auto &a : outFilters)
            for (auto &b : a)
                for (auto &j : b)
                    j.reset();
        phase = wander = 0;
        rng = 1376312589;
        for (int b = 0; b < 8; ++b)
            for (int j = 0; j < 4; ++j)
                for (int c = 0; c < 2; ++c)
                    random[b][j][c] = initialRandom[b][j][c];
    }
    // Orthogonal matrix modulation, calculated at the control interval (32 samples).
    void update() noexcept {
        if (wander >= 1) {
            wander -= 1;
            for (auto &b : random)
                for (auto &j : b) {
                    j[0] = j[1];
                    rng = (48271 * rng) % 2147483647;
                    j[1] = 2. * rng / 2147483647. - 1;
                }
        }
        double u = wander * wander * (3 - 2 * wander),
               base = .24 + .63 * parameters[RoomParam::Diffusion] / .85;
        for (int b = 0; b < 8; ++b) {
            for (int j = 0; j < 4; ++j) {
                double a = base + parameters[RoomParam::Modulation] *
                                      parameters[RoomParam::Wander] *
                                      (.35 * std::sin(phase + 2.39996323 * (4 * b + j)) +
                                       .65 * ((1 - u) * random[b][j][0] + u * random[b][j][1]));
                rot[b][j][0] = std::cos(a);
                rot[b][j][1] = std::sin(a);
            }
        }
        phase = std::fmod(phase + 2 * pi * parameters[RoomParam::Spin] * 32 / sr, 2 * pi);
        wander += .5 * parameters[RoomParam::Spin] * 32 / sr;
    }
    static void rotate(double *v, int i, int j, double c, double s) {
        double a = v[i], b = v[j];
        v[i] = c * a - s * b;
        v[j] = s * a + c * b;
    }
    void updateMix() noexcept {
        if (cachedWet != parameters[RoomParam::Wet]) {
            cachedWet = parameters[RoomParam::Wet];
            // Exactly no dry sound when fully wet (cos(pi/2) is not exactly zero).
            dryGain = cachedWet >= 1 ? 0. : std::cos(cachedWet * pi / 2);
            wetGain = std::sin(cachedWet * pi / 2);
        }
    }
    // Produce stereo direct sound and early reflections, and return the
    // pre-delayed mono FDN excitation. The late wet gain is applied only once.
    // With sdnBus, also writes the two spatial buses of the zone (left and right
    // of the case) for the shared SDN: undelayed apart from the extra predelay.
    double earlyTick(double input, bool active, double &l, double &r, double side = 0.,
                     const EarlyMix &mix = EarlyMix{}, double *sdnBus = nullptr) noexcept {
        if (std::abs(targetWet - parameters[RoomParam::Wet]) < 1e-12)
            parameters[RoomParam::Wet] = targetWet;
        else
            parameters[RoomParam::Wet] += smooth * (targetWet - parameters[RoomParam::Wet]);
        updateMix();
        if (active)
            remaining = earlyTail;
        else if (remaining > 0)
            --remaining;
        else {
            if (sdnBus)
                sdnBus[0] = sdnBus[1] = 0;
            return 0.;
        }
        // Decode before evaluating the path bank. Each ear reads one history.
        // Keep both histories aligned even when side is temporarily zero.
        if (side != 0)
            stereoRemaining = earlyTail;
        const bool stereoTail = stereoRemaining != 0;
        if (stereoTail)
            --stereoRemaining;
        hist[historyCursor] = input + side;
        rightHist[historyCursor] = input - side;
        const double leftExcite = tap(preparedPredelay, hist);
        const double ex = stereoTail ? .5 * (leftExcite + tap(preparedPredelay, rightHist))
                                     : leftExcite;
        const double dg = dryGain * mix.direct, wg = wetGain;
        const int first = wg == 0. ? 1 : firstOrderPaths;
        const int last = wg == 0. || mix.secondOrder == 0. ? first : pathCount;
        double out[2]{};
        for (int c = 0; c < 2; ++c) {
            const auto &history = c && stereoTail ? rightHist : hist;
            const EarlyPath *path = &preparedPaths[std::size_t(c) * pathCount];
            const double dry = tap(path[0], history);
            double early = 0;
            for (int j = 1; j < first; ++j)
                early += tap(path[j], history);
            if (mix.secondOrder == 1.) {
                for (int j = first; j < last; ++j) // same summation order as before
                    early += tap(path[j], history);
            } else {
                double second = 0;
                for (int j = first; j < last; ++j)
                    second += tap(path[j], history);
                early += mix.secondOrder * second;
            }
            out[c] = zoneGain * parameters[RoomParam::OutputGain] *
                     (dg * dry + wg * parameters[RoomParam::EarlyGain] * mix.early * early);
        }
        if (sdnBus) {
            // 1/sqrt(2) each: the two buses reach the nodes with different delays,
            // so their energies add up to the mono excitation.
            const double scale = .7071067811865476 * zoneGain * parameters[RoomParam::OutputGain] *
                                 parameters[RoomParam::LateGain];
            const double left = tap(sdnPredelay, hist);
            sdnBus[0] = scale * left;
            sdnBus[1] = scale * (stereoTail ? tap(sdnPredelay, rightHist) : left);
        }
        if (++historyCursor == hist.size())
            historyCursor = 0;
        l += out[0];
        r += out[1];
        return zoneGain * parameters[RoomParam::OutputGain] * parameters[RoomParam::LateGain] * ex;
    }
    // Shared diffuse field: eight bands, eight delays per band,
    // orthogonal rotations, RT60 attenuation, filtering and stereo projection.
    void lateTick(double ex, bool active, double &l, double &r) noexcept {
        if (active)
            lateRemaining = tailLength;
        else if (lateRemaining > 0)
            --lateRemaining;
        else
            return;
        if (pos % 32 == 0)
            update();
        // w[n] = x[n] + g w[n - D], y[n] = w[n - D] - g w[n].
        for (int k = 0; k < 4; ++k) {
            auto &line = allpassMemory[k];
            auto &at = allpassCursor[k];
            const double delayed = line[back(at, allpassDelay[k], line.size())];
            const double w = ex + allpassGain[k] * delayed;
            ex = delayed - allpassGain[k] * w;
            line[at] = w;
            if (++at == line.size())
                at = 0;
        }
        double late[2]{};
        for (int b = 0; b < 8; ++b) {
            double e = ex;
            for (auto &f : inFilters[b])
                e = f.tick(e);
            double v[8], out[2]{};
            for (int j = 0; j < 8; ++j) {
                double a =
                    memory[b][j][back(cursor[b][j], delaySamples[b][j], memory[b][j].size())];
                for (int c = 0; c < 2; ++c)
                    out[c] += is8 * outputSign[c][j] * a;
                v[j] = g[b][j] * a;
            }
            for (int j = 0; j < 4; ++j)
                rotate(v, 2 * j, 2 * j + 1, rot[b][j][0], rot[b][j][1]);
            for (int j = 0; j < 8; j += 4) {
                rotate(v, j, j + 2, cs, sn);
                rotate(v, j + 1, j + 3, cs, sn);
            }
            for (int j = 0; j < 4; ++j)
                rotate(v, j, j + 4, cs, sn);
            for (int j = 0; j < 8; ++j) {
                auto &at = cursor[b][j];
                auto &line = memory[b][j];
                line[at] = is8 * inputSign[j] * e + v[j];
                if (++at == line.size())
                    at = 0;
            }
            for (int c = 0; c < 2; ++c) {
                double a = out[c];
                for (auto &f : outFilters[c][b])
                    a = f.tick(a);
                late[c] += a * parameters[RoomParam::BandGainStart + b];
            }
        }
        const double mid = .5 * (late[0] + late[1]), wg = wetGain;
        l += wg * (mid + parameters[RoomParam::Stereo] * (late[0] - mid)) *
             parameters[RoomParam::MicLeft];
        r += wg * (mid + parameters[RoomParam::Stereo] * (late[1] - mid)) *
             parameters[RoomParam::MicRight];
        ++pos;
    }
};

} // namespace organ::detail
