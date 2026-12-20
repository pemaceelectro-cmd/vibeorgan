#pragma once
// Per-zone propagation: direct sound and early reflections of one organ zone.
//
// A zone is a stereo source. Its pipes are panned between the two ends of their
// windchest (PipeStereo.h): bus 0 is the left end, bus 1 the right end.
//  - Direct sound: each microphone receives the bus of its side, with the delay
//    and gain of the centre of the chest.
//  - Early reflections: every end of the chest has its own image sources, first
//    and second order, towards both microphones (four path lists per zone).
//  - Late field: both buses, delayed by the flight time, feed the shared stereo
//    input of reverb/LateReverb.h.
#include "DspMath.h"
#include "DspPrimitives.h"
#include "NativeParameters.h"
#include <algorithm>
#include <cstdint>

namespace organ::detail {

struct Room {
    static constexpr int maximumFrames = 64;
    struct Path {
        std::size_t delay = 1;
        float a = 1, b = 0; // gains of samples n - delay and n - delay - 1
    };
    std::string name;
    int division = 0, pathCount = 0;
    double level = 1; // zone gain x output gain
    std::array<double, 32> parameters{};
    Path direct[2], predelay;
    std::vector<Path> reflections[2][2]; // [end of the chest][microphone]

    static Path path(double delay, double gain) noexcept {
        const auto whole = static_cast<std::size_t>(delay);
        const double fraction = delay - double(whole);
        return {whole, float(gain * (1 - fraction)), float(gain * fraction)};
    }

    // Room record: direct path and images of the centre of the zone for each
    // microphone, then the shared parameters. Banks before version 8 add the
    // filters and random values of a retired network, read and ignored.
    void read(Reader &r, int rate, int nd, int np, bool retiredNetwork) {
        pathCount = np;
        name = r.name();
        division = r.integer(0, nd - 1);
        level = r.real(0, 16);
        const double longest = rate * 1.6 + 6;
        std::vector<double> paths(std::size_t(4) * np);
        for (auto &a : paths)
            a = r.real();
        for (std::size_t i = 0; i < paths.size(); i += 2)
            if (paths[i] < 1 || paths[i] > longest || std::abs(paths[i + 1]) > 2.000001)
                r.fail();
        r.array(parameters);
        const double lo[32] = {0,        0,        0,        .3,       0,        1,        0,
                               0,        0,        0,        .0630957, 0,        0,        .15,
                               .15,      .15,      .15,      .15,      .15,      .15,      .15,
                               .0630957, .0630957, .0630957, .0630957, .0630957, .0630957, .0630957,
                               .0630957, 0,        .05,      0};
        const double hi[32] = {0,  0,  0,  2.5, .85, longest, 4,  4, 1, 1, 4, 1, 1, 12,
                               12, 12, 12, 12,  12,  12,      12, 4, 4, 4, 4, 4, 4, 4,
                               4,  1,  3,  2};
        for (int i = 0; i < 32; ++i)
            if (parameters[i] < lo[i] - 1e-6 || parameters[i] > hi[i] + 1e-6)
                r.fail();
        for (int i = 0; retiredNetwork && i < 8 * 8 * 6 + 64; ++i)
            r.real();
        level *= parameters[RoomParam::OutputGain];
        predelay = path(parameters[RoomParam::Predelay], parameters[RoomParam::LateGain]);
        for (int ear = 0; ear < 2; ++ear) {
            const double *p = paths.data() + std::size_t(2) * np * ear;
            direct[ear] = path(p[0], p[1]);
            // Without a layout trailer (banks before version 8), both ends of the
            // chest use the images of its centre.
            for (int j = 1; j < np; ++j)
                for (auto &end : reflections)
                    addReflection(end[ear], p[2 * j], p[2 * j + 1]);
        }
    }
    // Version 8 banks: images of both ends of the chest.
    void readReflections(Reader &r, int rate) {
        for (auto &end : reflections)
            for (auto &ear : end) {
                ear.clear();
                for (int j = 1; j < pathCount; ++j) {
                    const double delay = r.real(1, rate * 1.6 + 6);
                    addReflection(ear, delay, r.real(-2.000001, 2.000001));
                }
            }
    }
    // Allocate the histories once every path is known.
    void prepare(Reader &r) {
        std::size_t longest = std::max({direct[0].delay, direct[1].delay, predelay.delay});
        for (const auto &end : reflections)
            for (const auto &ear : end)
                for (const auto &p : ear)
                    longest = std::max(longest, p.delay);
        tail = int(longest) + 2;
        size = longest + 2 + maximumFrames;
        for (auto &bus : history) {
            // The first samples are repeated at the end: a block reads without wrapping.
            r.allocate((size + maximumFrames) * sizeof(float));
            bus.assign(size + maximumFrames, 0.f);
        }
        reset();
    }
    void reset() noexcept {
        for (auto &bus : history)
            std::fill(bus.begin(), bus.end(), 0.f);
        cursor = 0;
        remaining = 0;
    }

    struct Output {
        float direct[2][maximumFrames], early[2][maximumFrames], late[2][maximumFrames];
    };
    // Adds `frames` samples to the sums of all zones. `mid` and `side` are read
    // with the given stride; `used` tells which input samples may differ from
    // zero, and `sounding` receives the samples where this zone may be heard.
    void process(const double *mid, const double *side, std::size_t stride, const bool *used,
                 int frames, bool withReflections, Output &out, bool *sounding) noexcept {
        int last = -1;
        for (int i = 0; i < frames; ++i) {
            if (used[i])
                last = i;
            if ((last >= 0 && i - last <= tail) || i < remaining)
                sounding[i] = true;
        }
        if (last < 0 && remaining <= 0)
            return; // the whole history is zero
        remaining = last >= 0 ? tail - (frames - 1 - last) : remaining - frames;
        for (int i = 0; i < frames; ++i) {
            const std::size_t at = cursor + i < size ? cursor + i : cursor + i - size;
            const float l = float(level * (mid[i * stride] + side[i * stride]));
            const float r = float(level * (mid[i * stride] - side[i * stride]));
            history[0][at] = l;
            history[1][at] = r;
            if (at < std::size_t(maximumFrames)) {
                history[0][size + at] = l;
                history[1][size + at] = r;
            }
        }
        for (int c = 0; c < 2; ++c) {
            add(direct[c], history[c].data(), frames, out.direct[c]);
            add(predelay, history[c].data(), frames, out.late[c]);
        }
        if (withReflections)
            for (int end = 0; end < 2; ++end)
                for (int ear = 0; ear < 2; ++ear)
                    for (const auto &p : reflections[end][ear])
                        add(p, history[end].data(), frames, out.early[ear]);
        cursor = cursor + frames < size ? cursor + frames : cursor + frames - size;
    }

private:
    std::vector<float> history[2];
    std::size_t size = 0, cursor = 0;
    int tail = 0, remaining = 0;

    void addReflection(std::vector<Path> &list, double delay, double gain) {
        // The two ends are uncorrelated once reflected: 1 / sqrt(2) each keeps the
        // energy of a centred pipe. early_gain is part of the path gains.
        if (gain != 0)
            list.push_back(path(delay, .7071067811865476 * parameters[RoomParam::EarlyGain] * gain));
    }
    void add(const Path &p, const float *bus, int frames, float *sum) const noexcept {
        std::size_t start = cursor + size - p.delay - 1;
        if (start >= size)
            start -= size;
        const float *x = bus + start;
        const float a = p.a, b = p.b;
        for (int i = 0; i < frames; ++i)
            sum[i] += a * x[i + 1] + b * x[i];
    }
};

} // namespace organ::detail
