// Jet drive regression (docs/jet_drive/02_JET_MODEL.md): an open and a stopped
// flue start, hold and stop; the held pitch is in tune; zero wind is silent,
// strong wind and fast re-attacks stay finite; jet_drive = 0 keeps the original
// loop sample for sample; the output is deterministic; invalid flags are refused.
// Mouth tone (docs/ATTACK_TRANSIENTS.md): absent by default, it whistles above the
// fundamental for a number of periods, then leaves the held note alone.
#include "OrganDocument.h"
#include "ScopedDenormals.h"
#include "dsp/PipeModel.h"
#include <array>
#include <cmath>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using organ::detail::Pipe;
constexpr int Rate = 48000;

// Rows of examples/voices "01 Principal" and "02 Bourdon" at MIDI 60.
const std::array<double, 36> principal{
    .475, -.042924, .65, .42, 2.399021, 654.063913, 2.5, 5.895689, .199065, 0, .2, .1,
    5000, .448807, .062388, 1, 1, 7800, .85, 1, 1, .1, 1, .33, .33, 0, 20, 35.443828, 1,
    20.069213, -2.400942, 12.086459, 1.598532, 10.654665, 3.401763, 13.181067};
const std::array<double, 36> bourdon{
    .4, -.162866, .62, .32, 1.45, 654.063913, 1.8, 7.628071, .195341, 0, 0, .1, 5000, .448807,
    .062388, 1, 1, 3900, .85, 1, 1, .1, 1, .33, .33, 1, 20, 67.934003, 1, -.106125, 2.738158,
    -2.49836, .27076, -.158336, .984278, -.092726};
constexpr int BoreDiameter = 27;

void check(bool ok, const std::string &what) {
    if (!ok)
        throw std::runtime_error("jet drive: " + what);
}

// The 21 character values in schema order: bypass defaults, then the jet drive.
std::vector<double> character(double jet) {
    return {0, 0, 0, 4, 0, 1.5, 1, 0, 0, 0, 0, 1, jet, .35, .7, .1, .5, .3, 4, 2.8, .1};
}

std::string compile(std::array<double, 36> row, double f, const std::vector<double> &values,
                    int count) {
    // A narrower bore for higher notes (scale of the example voices).
    row[BoreDiameter] *= std::pow(261.6256 / f, .75);
    return organ::compilePipe("flue", row.data(), int(row.size()), f, values.data(), count);
}

Pipe open(const std::string &bank) {
    std::istringstream input(bank);
    organ::detail::Reader reader{input};
    Pipe p;
    p.read(reader, Rate, 1, true, false, true, true);
    p.rng = 12345;
    p.seedWander();
    return p;
}

Pipe make(const std::array<double, 36> &row, double f, double jet, int count = 21) {
    return open(compile(row, f, character(jet), count));
}

// Gate handling of vo_pipe_render: a silent pipe is reset at the note-on, a
// sounding one keeps its state.
std::vector<double> render(Pipe &p, double seconds, bool gate, double wind = 1) {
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

double rms(const std::vector<double> &x, double from, double to) {
    double sum = 0;
    const auto a = std::size_t(from * Rate), b = std::size_t(to * Rate);
    for (auto i = a; i < b; ++i)
        sum += x[i] * x[i];
    return std::sqrt(sum / double(b - a));
}

bool finite(const std::vector<double> &x) {
    for (double v : x)
        if (!std::isfinite(v))
            return false;
    return true;
}

// Frequency from the normalised autocorrelation peak near the expected period.
double pitch(const std::vector<double> &x, double from, double to, double f) {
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

void pipeCase(const char *name, const std::array<double, 36> &row, double f) {
    const std::string label = std::string(name) + " " + std::to_string(int(f)) + " Hz: ";
    // Start and hold.
    auto p = make(row, f, 1);
    check(p.jd.on, label + "jet drive selected");
    const auto held = render(p, 2.0, true);
    check(finite(held), label + "finite while held");
    const double level = rms(held, 1.6, 2.0);
    check(level > 1e-3, label + "self-oscillation starts");
    const double drift = 20 * std::log10(rms(held, 1.6, 1.8) / rms(held, 1.8, 2.0));
    check(std::abs(drift) < .5, label + "steady level");
    const double cents = 1200 * std::log2(pitch(held, 1.6, 2.0, f) / f);
    check(std::abs(cents) < 1, label + "in tune (" + std::to_string(cents) + " cents)");
    // Release: the tone decays, then the pipe falls silent.
    const auto released = render(p, 1.0, false);
    check(finite(released), label + "finite in release");
    check(rms(released, .1, .2) < .7 * level, label + "decays after release");
    check(rms(released, .9, 1.0) == 0, label + "silent at the end of the tail");
    // A quick re-attack keeps the state and speaks at once.
    auto q = make(row, f, 1);
    render(q, 1.0, true);
    render(q, .02, false);
    const auto again = render(q, .3, true);
    check(finite(again), label + "finite after a re-attack");
    check(rms(again, .05, .1) > .3 * level, label + "re-attack keeps sounding");
    // Zero wind is silent; strong wind and wind steps stay finite and bounded.
    auto calm = make(row, f, 1);
    const auto none = render(calm, .5, true, 0);
    check(rms(none, 0, .5) < 1e-4, label + "silent without wind");
    for (double wind : {.25, .5, 2., 4.}) {
        auto strong = make(row, f, 1);
        const auto y = render(strong, .5, true, wind);
        double peak = 0;
        for (double v : y)
            peak = std::max(peak, std::abs(v));
        check(finite(y) && peak < 4, label + "bounded at wind " + std::to_string(wind));
    }
    // The radiated level follows the wind like the original loop (amplitude about
    // wind^0.7 to wind^1): a tremulant must still swing the level, not only the pitch.
    {
        auto low = make(row, f, 1), high = make(row, f, 1);
        const auto yl = render(low, 1.5, true, .8), yh = render(high, 1.5, true, 1.2);
        const double k = std::log(rms(yh, 1.1, 1.5) / rms(yl, 1.1, 1.5)) / std::log(1.2 / .8);
        check(k > .5 && k < 1.5, label + "level follows the wind (exponent " + std::to_string(k) + ")");
    }
    // Deterministic for a given seed.
    auto r1 = make(row, f, 1), r2 = make(row, f, 1);
    check(render(r1, .3, true) == render(r2, .3, true), label + "deterministic");
    // jet_drive = 0: the original loop, identical to a twelve-field character.
    auto a = make(row, f, 0), b = make(row, f, 0, 12);
    check(!a.jd.on && render(a, .3, true) == render(b, .3, true), label + "original loop kept");
    std::cout << label << "level " << 20 * std::log10(level) << " dB, " << cents << " cents\n";
}
// A bank with a mouth tone as version 0.7.5 wrote it: flag 3 or 4, without the last two values.
std::string regular(const std::string &bank) {
    const auto line = bank.rfind('\n', bank.size() - 2) + 1;
    std::istringstream input(bank.substr(line));
    std::vector<std::string> values;
    for (std::string x; input >> x;)
        values.push_back(x);
    values.resize(values.size() - 2);
    values[0] = std::to_string(std::stoi(values[0]) - 2);
    std::string out = bank.substr(0, line);
    for (const auto &x : values)
        out += x + ' ';
    return out + '\n';
}
// Mouth tone: an open pipe with and without the whistle of the attack.
void mouthTone(double f, double strength) {
    const std::string label = "mouth tone " + std::to_string(int(f)) + " Hz: ";
    constexpr double periods = 20;
    auto values = character(1);
    const std::string plain = compile(principal, f, values, 21);
    values.insert(values.end(), {.25, 1, 0, 0}); // mouth_width to node_hole, defaults
    values.insert(values.end(), {0, strength, 3});
    check(compile(principal, f, values, 28) == plain, label + "0 periods leaves the bank alone");
    check(compile(principal, f, values, 25) == plain, label + "older callers");
    values[25] = periods;
    const std::string toned = compile(principal, f, values, 28);
    check(toned != plain, label + "written in the bank");
    auto a = open(plain), b = open(toned);
    check(a.jd.toneLength == 0 && b.jd.toneLength > 0, label + "read from the bank");
    const auto x = render(a, 1.5, true), y = render(b, 1.5, true);
    check(finite(y), label + "finite");
    // The irregular tone has its own noise source; a bank of version 0.7.5 whistles evenly.
    check(a.rng == b.rng, label + "noise of the note kept");
    check(b.jd.toneFlutter > 0, label + "irregular");
    auto even = open(regular(toned));
    check(even.jd.toneLength == b.jd.toneLength && even.jd.toneFlutter == 0 &&
              even.jd.tonePhase == 0,
          label + "older banks");
    const auto z = render(even, .1, true);
    check(finite(z) && even.jd.toneHit == 1, label + "older banks play");
    auto odd = open(toned);
    check(z != render(odd, .1, true), label + "irregularity heard");
    const double hit = b.jd.toneHit;
    // The added sound: present during the attack, gone from the held note.
    std::vector<double> added(x.size());
    for (std::size_t i = 0; i < x.size(); ++i)
        added[i] = y[i] - x[i];
    const double held = rms(x, 1.1, 1.5), during = rms(added, 2 / f, periods / f);
    check(during > .003 * held, label + "heard in the attack");
    check(during < held, label + "below the note");
    check(std::abs(20 * std::log10(rms(y, 1.1, 1.5) / held)) < .1, label + "held level kept");
    const double cents = 1200 * std::log2(pitch(y, 1.1, 1.5, f) / pitch(x, 1.1, 1.5, f));
    check(std::abs(cents) < .2, label + "held pitch kept");
    check(b.jd.toneLeft <= 0, label + "off after its length");
    // A quick re-attack whistles again and stays finite.
    render(b, .02, false);
    const auto again = render(b, .3, true);
    check(finite(again) && rms(again, .2, .3) > .3 * held, label + "re-attack");
    check(b.jd.toneHit != hit, label + "attacks differ");
    std::cout << label << "attack " << 20 * std::log10(during / held) << " dB\n";
}

// Growth slope (docs/FLUE_ATTACK_SPEED.md): the jet grows faster below C4 only, up to 1.
void growthSlope() {
    auto values = character(1);
    values.insert(values.end(), {.25, 1, 0, 0, 0, -20, 0}); // mouth width to mouth tone, defaults
    values.push_back(0);
    const double growth = values[17], height = values[13], c4 = 261.6255653;
    const auto bank = [&](double f, double slope, int count = 29) {
        values[28] = slope;
        return compile(principal, f, values, count);
    };
    check(bank(65.40639, 0) == bank(65.40639, .5, 28), "growth slope: 0 is the older pipe");
    check(bank(c4, .5) == bank(c4, 0) && bank(1046.502, .5) == bank(1046.502, 0),
          "growth slope: nothing changes from C4 up");
    auto slow = open(bank(65.40639, 0)), fast = open(bank(65.40639, .5));
    const double expected =
        2.5 * std::exp(std::min(1., growth * std::sqrt(c4 / 65.40639)) / height);
    check(std::abs(fast.jd.amp / expected - 1) < 1e-6, "growth slope: law");
    auto capped = open(bank(65.40639, 1));
    check(std::abs(capped.jd.amp / (2.5 * std::exp(1 / height)) - 1) < 1e-6, "growth slope: cap");
    const auto x = render(slow, .2, true), y = render(fast, .2, true);
    check(finite(y) && rms(y, .05, .15) > rms(x, .05, .15), "growth slope: earlier speech");
}

// Bass chiff (docs/ATTACK_TRANSIENTS.md): stronger mouth tone and attack noise in the bass only.
void bassChiff() {
    auto values = character(1);
    values.insert(values.end(), {.25, 1, 0, 0, 20, -50, 0, 0, 0, 0}); // mouth width to chiff bass
    const auto bank = [&](double f, double tone, double noise, int count = 31) {
        values[29] = tone;
        values[30] = noise;
        return compile(principal, f, values, count);
    };
    const double c4 = 261.6255653;
    check(bank(c4 / 4, 0, 0) == bank(c4 / 4, 24, 6, 29), "bass chiff: 0 is the older pipe");
    check(bank(2 * c4, 24, 6) == bank(2 * c4, 0, 0), "bass chiff: nothing changes from C5 up");
    for (const auto &[ratio, share] : {std::pair{.25, 1.}, {.5, 1.}, {1., 1. / 3}}) {
        const auto plain = open(bank(c4 * ratio, 0, 0)), loud = open(bank(c4 * ratio, 24, 0));
        check(std::abs(20 * std::log10(loud.jd.toneLimit / plain.jd.toneLimit) - 24 * share) < 1e-3,
              "bass chiff: law");
    }
    auto plain = open(bank(c4 / 4, 0, 0)), noisy = open(bank(c4 / 4, 0, 6));
    check(render(plain, .2, true) != render(noisy, .2, true),
          "bass chiff: attack noise");
}
} // namespace

int main() {
    try {
        organ::ScopedDenormals denormals;
        for (double f : {130.8128, 261.6256, 1046.502, 2093.005})
            pipeCase("open", principal, f);
        for (double f : {65.40639, 261.6256, 1046.502})
            pipeCase("stopped", bourdon, f);
        for (double f : {130.8128, 261.6256, 1046.502})
            mouthTone(f, -45);
        growthSlope();
        bassChiff();
        // The flag is 0 or 1.
        bool refused = false;
        try {
            make(principal, 261.6256, .5);
        } catch (const std::exception &) {
            refused = true;
        }
        check(refused, "a jet_drive flag of 0.5 is refused");
        std::cout << "jet drive regression passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
