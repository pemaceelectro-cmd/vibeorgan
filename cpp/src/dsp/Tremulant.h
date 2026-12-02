#pragma once
// Physical wind modulation, one instance per division.
#include "DspMath.h"
#include <cmath>

namespace organ::detail {

// Division tremulant: recursive rotation at a stable frequency,
// periodically resynchronised to limit accumulated numerical error.
struct Trem {
    double phase = 0, rate = 5, depth = 0, targetRate = 5, targetDepth = 0;
    double sine = 0, cosine = 1, stepSin = 0, stepCos = 1, cachedStep = -1;
    unsigned untilSync = 0;
    void reset() noexcept {
        phase = 0;
        rate = targetRate;
        depth = targetDepth;
        untilSync = 0;
        cachedStep = -1;
    }
    double tick(double sr, double a) noexcept {
        rate += a * (targetRate - rate);
        depth += a * (targetDepth - depth);
        if (std::abs(rate - targetRate) < 1e-12)
            rate = targetRate;
        if (std::abs(depth - targetDepth) < 1e-12)
            depth = targetDepth;
        const double step = 2 * pi * rate / sr;
        double value = 1.;
        if (depth == 0) {
            untilSync = 0;
        } else if (rate != targetRate) {
            value += depth * std::sin(phase + .5 * step);
            untilSync = 0;
        } else {
            if (cachedStep != step) {
                cachedStep = step;
                stepSin = std::sin(step);
                stepCos = std::cos(step);
                untilSync = 0;
            }
            if (!untilSync) {
                sine = std::sin(phase + .5 * step);
                cosine = std::cos(phase + .5 * step);
                untilSync = 256;
            }
            value += depth * sine;
            const double next = sine * stepCos + cosine * stepSin;
            cosine = cosine * stepCos - sine * stepSin;
            sine = next;
            --untilSync;
        }
        phase += step;
        if (phase >= 2 * pi)
            phase -= 2 * pi;
        return value;
    }
};

} // namespace organ::detail
