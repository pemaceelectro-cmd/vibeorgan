#pragma once
// Shared pipes and analysis of the jet coupling regression and A/B measurement
// (docs/jet_drive/06_IMPEDANCE_COUPLING.md).
#include "OrganDocument.h"
#include "dsp/PipeModel.h"
#include <array>
#include <cmath>
#include <complex>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace jet_coupling {
using organ::detail::Pipe;
constexpr int Rate = 48000;
constexpr double Pi = 3.14159265358979323846;

// Rows of examples/voices "01 Principal" and "02 Bourdon" at MIDI 60 (as jet_drive_test).
inline const std::array<double, 36> principal{
    .475, -.042924, .65, .42, 2.399021, 654.063913, 2.5, 5.895689, .199065, 0, .2, .1,
    5000, .448807, .062388, 1, 1, 7800, .85, 1, 1, .1, 1, .33, .33, 0, 20, 35.443828, 1,
    20.069213, -2.400942, 12.086459, 1.598532, 10.654665, 3.401763, 13.181067};
inline const std::array<double, 36> bourdon{
    .4, -.162866, .62, .32, 1.45, 654.063913, 1.8, 7.628071, .195341, 0, 0, .1, 5000, .448807,
    .062388, 1, 1, 3900, .85, 1, 1, .1, 1, .33, .33, 1, 20, 67.934003, 1, -.106125, 2.738158,
    -2.49836, .27076, -.158336, .984278, -.092726};
constexpr int BoreDiameter = 27;

// The 21 character values of jet_drive_test: bypass defaults, then the jet drive.
inline std::vector<double> character() {
    return {0, 0, 0, 4, 0, 1.5, 1, 0, 0, 0, 0, 1, 1, .35, .7, .1, .5, .3, 4, 2.8, .1};
}

inline const char *name(organ::JetCoupling c) {
    switch (c) {
    case organ::JetCoupling::Legacy:
        return "legacy";
    case organ::JetCoupling::Impedance:
        return "impedance";
    default:
        return "impedance-fixed-pitch";
    }
}

// The bore of the example voices narrows with the pitch (d ~ f^-0.75); `scale` multiplies
// that diameter at the same fundamental.
inline std::array<double, 36> scaled(std::array<double, 36> row, double f, double scale) {
    row[BoreDiameter] *= std::pow(261.6256 / f, .75) * scale;
    return row;
}

inline std::string compile(const std::array<double, 36> &row, double f,
                           organ::JetCoupling coupling) {
    organ::setJetCoupling(coupling);
    const auto values = character();
    auto text = organ::compilePipe("flue", row.data(), int(row.size()), f, values.data(),
                                   int(values.size()));
    organ::setJetCoupling(organ::JetCoupling::Legacy);
    return text;
}

inline Pipe load(const std::string &text) {
    std::istringstream input(text);
    organ::detail::Reader reader{input};
    Pipe p;
    p.read(reader, Rate, 1, true, false, true, true);
    p.rng = 12345;
    p.seedWander();
    return p;
}

inline Pipe make(const std::array<double, 36> &row, double f, double scale,
                 organ::JetCoupling coupling) {
    return load(compile(scaled(row, f, scale), f, coupling));
}

// Gate handling of vo_pipe_render: a silent pipe is reset at the note-on, a sounding one
// keeps its state.
inline std::vector<double> render(Pipe &p, double seconds, bool gate, double wind = 1) {
    if (gate && !p.gate) {
        if (!p.tail)
            p.reset();
        p.gate = true;
        p.tail = 0;
    } else if (!gate && p.gate)
        p.beginRelease();
    std::vector<double> y(std::size_t(seconds * Rate));
    for (auto &x : y)
        x = p.tick(wind, Rate);
    return y;
}

inline double rms(const std::vector<double> &x, double from, double to) {
    double sum = 0;
    const auto a = std::size_t(from * Rate), b = std::size_t(to * Rate);
    for (auto i = a; i < b; ++i)
        sum += x[i] * x[i];
    return b > a ? std::sqrt(sum / double(b - a)) : 0;
}

inline bool finite(const std::vector<double> &x) {
    for (double v : x)
        if (!std::isfinite(v))
            return false;
    return true;
}

inline double peak(const std::vector<double> &x) {
    double m = 0;
    for (double v : x)
        m = std::max(m, std::abs(v));
    return m;
}

// Frequency from the normalised autocorrelation peak within 3 % of the expected period.
inline double pitch(const std::vector<double> &x, double from, double to, double f) {
    const auto a = std::size_t(from * Rate), n = std::size_t((to - from) * Rate) / 2;
    const int lo = int(Rate / f * .97), hi = int(Rate / f * 1.03) + 1;
    std::vector<double> r(hi + 2);
    for (int lag = lo - 1; lag <= hi + 1; ++lag) {
        double s = 0, e0 = 0, e1 = 0;
        for (std::size_t i = a; i < a + n; ++i) {
            s += x[i] * x[i + lag];
            e0 += x[i] * x[i];
            e1 += x[i + lag] * x[i + lag];
        }
        r[lag] = s / std::sqrt(e0 * e1 + 1e-300);
    }
    int best = lo;
    for (int lag = lo; lag <= hi; ++lag)
        if (r[lag] > r[best])
            best = lag;
    const double d = r[best - 1] - 2 * r[best] + r[best + 1];
    const double offset = d < 0 ? .5 * (r[best - 1] - r[best + 1]) / d : 0;
    return Rate / (best + offset);
}

// Amplitude of the component at `frequency` in x[a, a + n), Hann window.
inline double component(const std::vector<double> &x, std::size_t a, std::size_t n,
                        double frequency) {
    std::complex<double> sum = 0;
    double weight = 0;
    const double om = 2 * Pi * frequency / Rate;
    for (std::size_t i = 0; i < n; ++i) {
        const double w = .5 - .5 * std::cos(2 * Pi * (double(i) + .5) / double(n));
        sum += w * x[a + i] * std::polar(1., -om * double(i));
        weight += w;
    }
    return 2 * std::abs(sum) / weight;
}

// Positive real part of the mouth radiation impedance of a compiled pipe on a frequency
// grid: the bilinear R || L load g (1 - e) / (1 - a e) is passive.
inline bool passiveRadiation(const Pipe &p) {
    for (int i = 1; i < 512; ++i) {
        const std::complex<double> e = std::polar(1., -Pi * i / 512);
        const auto z = p.jd.radiation * (1. - e) / (1. - p.jd.radiationPole * e);
        if (!(z.real() >= -1e-15 * p.jd.radiation))
            return false;
    }
    return true;
}
} // namespace jet_coupling
