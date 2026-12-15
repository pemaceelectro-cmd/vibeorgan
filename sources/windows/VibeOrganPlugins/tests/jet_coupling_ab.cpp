// A/B measurement of the jet-drive mouth couplings (docs/jet_drive/06_IMPEDANCE_COUPLING.md):
// legacy, impedance (pitch recalibrated) and impedance with the legacy bore delay, for several
// bore diameters at the same fundamental. Per pipe: RMS level, fundamental, H1-H12 below
// Nyquist, harmonic centroid, onset times, attack time of H1-H4, steadiness of the held note
// and release time. A development tool, not a regression: it asserts nothing.
// Usage: jet_coupling_ab [results.csv]
#include "ScopedDenormals.h"
#include "jet_coupling_common.h"
#include <cstdio>
#include <fstream>
#include <iostream>
#include <limits>

namespace {
using namespace jet_coupling;
using organ::JetCoupling;

constexpr double Held = 2.0, Release = 1.5, From = 1.5;
constexpr int Harmonics = 12, Attack = 4;
const double None = std::numeric_limits<double>::quiet_NaN();

double db(double x) {
    return x > 0 ? 20 * std::log10(x) : None;
}

struct Result {
    double level = None, cents = None, centroid = None, onset10 = None, onset90 = None,
           pitchSpread = None, levelSpread = None, release40 = None;
    std::array<double, Harmonics> harmonic{};
    std::array<double, Attack> attack{};
};

// First time (s) the 5 ms RMS envelope of x reaches `target`, from `start`.
double reach(const std::vector<double> &x, double target, double start = 0) {
    const std::size_t frame = Rate / 200;
    for (std::size_t a = std::size_t(start * Rate); a + frame <= x.size(); a += frame / 2) {
        double s = 0;
        for (std::size_t i = a; i < a + frame; ++i)
            s += x[i] * x[i];
        if (std::sqrt(s / double(frame)) >= target)
            return double(a + frame) / Rate;
    }
    return None;
}

// First time (s) the 5 ms RMS envelope of x falls below `target`.
double fall(const std::vector<double> &x, double target) {
    const std::size_t frame = Rate / 200;
    for (std::size_t a = 0; a + frame <= x.size(); a += frame / 2) {
        double s = 0;
        for (std::size_t i = a; i < a + frame; ++i)
            s += x[i] * x[i];
        if (std::sqrt(s / double(frame)) < target)
            return double(a) / Rate;
    }
    return None;
}

Result measure(Pipe p, double f) {
    Result r;
    const auto held = render(p, Held, true);
    const auto released = render(p, Release, false);
    const double steady = rms(held, From, Held);
    r.level = db(steady);
    for (auto &h : r.harmonic)
        h = None;
    for (auto &a : r.attack)
        a = None;
    if (!(steady > 1e-5) || !finite(held))
        return r;
    const double f0 = pitch(held, From, Held, f);
    r.cents = 1200 * std::log2(f0 / f);
    // Harmonics of the held note (Hann window over [From, Held)), dB re full scale.
    const auto a = std::size_t(From * Rate), n = std::size_t((Held - From) * Rate);
    double weighted = 0, total = 0;
    for (int k = 1; k <= Harmonics && k * f0 < .5 * Rate; ++k) {
        const double amplitude = component(held, a, n, k * f0);
        r.harmonic[k - 1] = db(amplitude);
        weighted += k * f0 * amplitude;
        total += amplitude;
    }
    r.centroid = total > 0 ? weighted / total : None;
    // Onset: the envelope at -20 dB and -1 dB (about 90 %) of the held level.
    r.onset10 = reach(held, .1 * steady);
    r.onset90 = reach(held, std::pow(10., -1. / 20) * steady);
    // Attack of each of H1-H4: the first time its sliding amplitude (two periods, at least
    // 10 ms, every 2 ms) is within 3 dB of its held amplitude.
    const std::size_t window = std::max<std::size_t>(std::size_t(2 * Rate / f0), Rate / 100);
    for (int k = 1; k <= Attack && k * f0 < .5 * Rate; ++k) {
        const double target = std::pow(10., -3. / 20) * component(held, a, n, k * f0);
        for (std::size_t s = 0; s + window <= std::size_t(From * Rate); s += Rate / 500)
            if (component(held, s, window, k * f0) >= target) {
                r.attack[k - 1] = double(s + window) / Rate;
                break;
            }
    }
    // Held note: spread of the pitch over four 0.25 s windows and of the level over ten
    // 0.1 s windows of [1.0, 2.0).
    double lo = 1e9, hi = -1e9;
    for (int i = 0; i < 4; ++i) {
        const double c = 1200 * std::log2(pitch(held, 1 + .25 * i, 1.25 + .25 * i, f) / f);
        lo = std::min(lo, c);
        hi = std::max(hi, c);
    }
    r.pitchSpread = hi - lo;
    lo = 1e9, hi = -1e9;
    for (int i = 0; i < 10; ++i) {
        const double l = db(rms(held, 1 + .1 * i, 1.1 + .1 * i));
        lo = std::min(lo, l);
        hi = std::max(hi, l);
    }
    r.levelSpread = hi - lo;
    // Release: time from the note-off until the envelope is 40 dB below the held level.
    r.release40 = finite(released) ? fall(released, .01 * steady) : None;
    return r;
}

std::string cell(double x, int digits = 1) {
    if (!std::isfinite(x))
        return "-";
    char text[32];
    std::snprintf(text, sizeof text, "%.*f", digits, x);
    return text;
}
} // namespace

int main(int argc, char **argv) {
    organ::ScopedDenormals denormals;
    std::ofstream csv;
    if (argc > 1)
        csv.open(argv[1]);
    if (csv) {
        csv << "voice,f,diameter_scale,coupling,level_db,cents,centroid_hz,onset_m20db_ms,"
               "onset_m1db_ms,pitch_spread_cents,level_spread_db,release_m40db_ms";
        for (int k = 1; k <= Harmonics; ++k)
            csv << ",h" << k << "_db";
        for (int k = 1; k <= Attack; ++k)
            csv << ",h" << k << "_attack_ms";
        csv << '\n';
    }
    struct Voice {
        const char *name;
        const std::array<double, 36> *row;
        std::array<double, 3> pitches;
    };
    const Voice voices[] = {{"principal", &principal, {130.8128, 261.6256, 1046.502}},
                            {"bourdon", &bourdon, {65.40639, 261.6256, 1046.502}}};
    const JetCoupling couplings[] = {JetCoupling::Legacy, JetCoupling::Impedance,
                                     JetCoupling::ImpedanceFixedPitch};
    std::cout << "voice f scale coupling | dB cents centroid | on-20 on-1 ms | H1..H4 attack ms"
                 " | spread c dB | rel-40 ms | H2..H6 re H1 dB\n";
    for (const auto &voice : voices)
        for (double f : voice.pitches)
            for (double scale : {.5, .71, 1., 1.41, 2.})
                for (auto coupling : couplings) {
                    const auto r = measure(make(*voice.row, f, scale, coupling), f);
                    std::cout << voice.name << ' ' << cell(f) << " x" << cell(scale, 2) << ' '
                              << name(coupling) << " | " << cell(r.level) << ' '
                              << cell(r.cents, 2) << ' ' << cell(r.centroid, 0) << " | "
                              << cell(1000 * r.onset10, 0) << ' ' << cell(1000 * r.onset90, 0)
                              << " |";
                    for (double t : r.attack)
                        std::cout << ' ' << cell(1000 * t, 0);
                    std::cout << " | " << cell(r.pitchSpread, 2) << ' ' << cell(r.levelSpread, 2)
                              << " | " << cell(1000 * r.release40, 0) << " |";
                    for (int k = 1; k < 6; ++k)
                        std::cout << ' ' << cell(r.harmonic[k] - r.harmonic[0]);
                    std::cout << '\n';
                    if (csv) {
                        csv << voice.name << ',' << f << ',' << scale << ',' << name(coupling)
                            << ',' << r.level << ',' << r.cents << ',' << r.centroid << ','
                            << 1000 * r.onset10 << ',' << 1000 * r.onset90 << ','
                            << r.pitchSpread << ',' << r.levelSpread << ','
                            << 1000 * r.release40;
                        for (double h : r.harmonic)
                            csv << ',' << h;
                        for (double t : r.attack)
                            csv << ',' << 1000 * t;
                        csv << '\n';
                    }
                }
    return 0;
}
