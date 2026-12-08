#pragma once
// Biquads, fractional delays and ADSR envelopes.
#include "NativeBankReader.h"
#include <vector>
#include <algorithm>
#include <cmath>

namespace organ::detail {

// Second-order IIR section, transposed direct form II.
// c = [b0, b1, b2, a0=1, a1, a2]; z1/z2 are the recursive states.
struct Biquad {
    std::array<double, 6> c{1, 0, 0, 1, 0, 0};
    double z1 = 0, z2 = 0;
    double tick(double x) noexcept {
        double y = c[0] * x + z1;
        z1 = c[1] * x - c[4] * y + z2;
        z2 = c[2] * x - c[5] * y;
        return y;
    }
    void read(Reader &r) {
        r.array(c);
        if (std::abs(c[3] - 1) > 1e-8 || std::abs(c[5]) >= 1.00000001 || 1 + c[4] + c[5] < -1e-10 ||
            1 - c[4] + c[5] < -1e-10)
            r.fail();
    }
    void reset() {
        z1 = z2 = 0;
    }
};
using Filters = std::vector<Biquad>;
inline Filters readFilters(Reader &r, int max) {
    Filters f(r.integer(0, max));
    for (auto &b : f)
        b.read(r);
    // Exact identity sections have zero state and can be eliminated at load.
    // Do not remove radiation sections: their parallel weights are indexed.
    return f;
}
inline double cascade(Filters &f, double x) noexcept {
    // The eighth-order decimator is always four second-order sections.
    // Unroll that common case without changing the recursive filter arithmetic.
    if (f.size() == 4) {
        x = f[0].tick(x); x = f[1].tick(x);
        x = f[2].tick(x); return f[3].tick(x);
    }
    for (auto &b : f) x = b.tick(x);
    return x;
}
inline void removeIdentitySections(Filters &f) {
    const std::array<double, 6> identity{1, 0, 0, 1, 0, 0};
    f.erase(std::remove_if(f.begin(), f.end(), [&](const auto &b) { return b.c == identity; }), f.end());
}
// Waveguide: five-point Lagrange interpolation. The buffer size is
// a power of two; pos denotes the next write location.
// tap() reads without advancing, tick() writes then reads; do not interchange them.
struct Delay {
    std::vector<double> buf;
    std::size_t pos = 0, mask = 0;
    int k = 0, baseK = 0;
    std::array<double, 5> c{}, baseC{};
    // Authored delay in samples: the Lagrange weights reproduce linear
    // functions exactly, so sum(i * c[i]) recovers the fractional part.
    double baseDelay = 0;
    void read(Reader &r, int n) {
        r.allocate(n * sizeof(double));
        buf.assign(n, 0);
        mask = n - 1;
        k = r.integer(0, n - 5);
        r.array(c);
        for (auto a : c)
            if (std::abs(a) > 3)
                r.fail();
        baseK = k;
        baseC = c;
        baseDelay = k;
        for (int i = 0; i < 5; ++i)
            baseDelay += i * c[i];
    }
    // Retune the read position (wind-dependent pitch); restore() returns to
    // the exact authored coefficients.
    void setDelay(double d) noexcept {
        d = std::clamp(d, 2., double(mask) - 4.);
        k = int(d) - 2;
        const double u = d - k;
        const double a = u, b = u - 1, e = u - 2, f = u - 3, g = u - 4;
        c = {b * e * f * g / 24, -a * e * f * g / 6, a * b * f * g / 4, -a * b * e * g / 6,
             a * b * e * f / 24};
    }
    void restore() noexcept {
        k = baseK;
        c = baseC;
    }
    double tap() const noexcept {
        double y = 0;
        for (int i = 0; i < 5; ++i)
            y += c[i] * buf[(pos - k - i) & mask];
        return y;
    }
    void write(double x) noexcept {
        buf[pos] = x;
        pos = (pos + 1) & mask;
    }
    double tick(double x) noexcept {
        buf[pos] = x;
        double y = tap();
        pos = (pos + 1) & mask;
        return y;
    }
    void reset() {
        std::fill(buf.begin(), buf.end(), 0);
        pos = 0;
    }
};
// Increments per internal sample, prepared outside the DSP loop.
struct EnvelopeRates {
    double attack = 0, decay = 0, sustain = 0, releaseSamples = 1;
    static EnvelopeRates prepare(double fs, double a, double d, double s, double r) noexcept {
        return {1 / std::max(1., a * fs), (1 - s) / std::max(1., d * fs), s, std::max(1., r * fs)};
    }
};
// ADSR states: 0 idle, 1 attack, 2 decay, 3 sustain, 4 release.
// Release starts from the current level, even during an unfinished attack.
struct Env {
    double v = 0, step = 0;
    int stage = 0;
    bool old = false;
    double tick(bool gate, const EnvelopeRates &rates) noexcept {
        if (gate && !old)
            stage = 1;
        if (!gate && old) {
            stage = 4;
            step = v / rates.releaseSamples;
        }
        old = gate;
        if (stage == 1) {
            v = std::min(1., v + rates.attack);
            if (v >= 1)
                stage = 2;
        } else if (stage == 2) {
            v = std::max(rates.sustain, v - rates.decay);
            if (v <= rates.sustain)
                stage = 3;
        } else if (stage == 3)
            v = rates.sustain;
        else if (stage == 4) {
            v = std::max(0., v - step);
            if (v <= 0)
                stage = 0;
        }
        return v;
    }
};

} // namespace organ::detail
