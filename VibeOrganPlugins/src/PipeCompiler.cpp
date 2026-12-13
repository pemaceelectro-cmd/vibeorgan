#include "OrganDocumentInternal.h"
#include "dsp/NativeParameters.h"
#include <iomanip>
#include <locale>
#include <sstream>

namespace organ::document {
namespace {
void sos(std::ostream &out, const Sos &a) {
    out << a.size() << '\n';
    for (auto &r : a)
        array(out, r);
}
void delay(std::ostream &out, double d, int size) {
    d = std::clamp(d, 2., double(size - 5));
    int k = int(d) - 2;
    out << k << '\n';
    std::array<double, 5> c{};
    for (int i = 0; i < 5; ++i) {
        c[i] = 1;
        for (int j = 0; j < 5; ++j)
            if (i != j)
                c[i] *= (d - k - j) / (i - j);
    }
    array(out, c);
}
int bitCapacity(double x, int minimum) {
    int s = minimum;
    while (s <= x && s < (1 << 22))
        s *= 2;
    return s;
}
struct ChiffShape {
    double attack, sustain, decay;
};
// Compiled chiff of one flue pipe (docs/PIPE_CHARACTER.md), mirrored by
// bank_io.chiff_shape. chiff_db scales the attack noise peak. With chiff_periods
// the chiff decays in that many periods of the sounding pitch, at least 30 ms and
// at most the voice's chiffDecay; the peak then rises by 15 log10 of the
// shortening, which keeps the measured attack noise of the longer chiff.
// chiff_spread_db adds a fixed per-pipe increase in [0, spread) drawn from the
// register name and the note. The steady breath noise (attack * sustain) is kept.
ChiffShape chiffShape(const Voice &v, int note, double f, double attack, double sustain,
                      double decay) {
    const auto &c = v.character;
    double db = c.chiffDb, d = decay;
    if (c.chiffPeriods > 0) {
        d = std::min(decay, std::max(.03, c.chiffPeriods / f));
        db += 15 * std::log10(decay / d);
    }
    if (c.chiffSpreadDb > 0 && v.hasRegister) {
        std::uint32_t h = (v.registerHash ^ std::uint32_t(note)) * 16777619u;
        h ^= h >> 16;
        h *= 0x85ebca6bu;
        h ^= h >> 13;
        h *= 0xc2b2ae35u;
        h ^= h >> 16;
        db += c.chiffSpreadDb * (h / 4294967296.);
    }
    // Capped at 2, or at the voice's own attack when the voice sets it higher.
    const double a = std::min(std::max(2., attack), attack * std::pow(10., db / 20));
    return {a, a > 0 ? std::min(1., attack * sustain / a) : sustain, d};
}
}
// Offline preparation: geometry, delays, filters and per-pipe coefficients.
// The write order is the contract consumed by Pipe::read in dsp/PipeModel.h.
void pipe(std::ostream &out, const Voice &v, int note, double f, double gain, int zone, int sr,
          int rank, bool windModel, bool character) {
    auto p = [&](const char *k) { return v.get(note, k); };
    bool reed = v.reed, closed = !reed && p("closed") != 0;
    double scaled = f * 48000 / sr;
    int factor = reed ? 4 : scaled <= 2000 ? 1 : scaled <= 7000 ? 4 : scaled <= 12544 ? 8 : 16;
    double rate = double(sr) * factor;
    double r = std::max(.00015, p("boreDiameter") * .0005), t = p("boreTaper"), outlet = r * t;
    double length = std::max(.001, 343 * p("lengthRatio") / (2 * f * (closed ? 2 : 1)));
    double end = .6 * (reed     ? outlet
                       : closed ? r
                                : r + outlet),
           inv = std::abs(t - 1) < 1e-8 ? 1 / r : std::log(t) / (r * (t - 1));
    double alpha = std::sqrt(pi * f * 1.5e-5) / 343 * (1 + .4 / std::sqrt(.71)) * inv;
    double attenuation = std::exp(-std::min(.7, 2 * length * alpha)), correction = 2000 * end / 343;
    double period = rate / (f * (closed ? 2 : 1)),
           bore = period * p("lengthRatio") + (p("lengthOffset") + correction) * rate / 1000;
    double jet = reed ? 0 : period * p("jetRatio") + p("jetOffset") * rate / 1000;
    int capacity = bitCapacity(
        std::ceil(reed ? sr * 6. / 2 + sr * .0625 * 8 : sr / 2. * 10 + sr * .125) + 8, 1 << 14);
    // Room for a wind-dependent jet delay (tremulant vibrato) when enabled.
    const double headroom = !reed && v.character.windPitchCents != 0 ? 1.5 : 1.;
    int size = std::min(capacity,
                        bitCapacity(std::ceil(std::max({3., bore, jet * headroom}) + 5), 16));
    out << reed << ' ' << factor << ' ' << size << ' ' << zone << '\n' << f << ' ' << gain << ' ' << rank << '\n';
    if (windModel) {
        // Effective mouth/valve area estimate, not the radiating output level.
        const double area = pi * r * r * 10000.;
        const double aperture = reed ? area * .025 * p("reedGap") : area * .035;
        out << std::clamp(aperture, 0., 1000.) << '\n';
    }
    if (reed) {
        for (int i = 0; i < 24; ++i) {
            double x = p(schema::reed[i].name);
            if (i == detail::ReedParam::LengthOffset)
                x += correction;
            if (i == detail::ReedParam::Reflection)
                x *= attenuation;
            out << x << ' ';
        }
        out << '\n';
        delay(out, std::max(3., bore), size);
    } else {
        const char *keys[] = {"pressure",    "driveAmt",     "loopBoost",     "outputLevel",
                              "noiseAttack", "noiseSustain", "windAttack",    "windRelease",
                              "jetBias",     "windSustain",  "windDecay",     "chiffAttack",
                              "chiffDecay",  "chiffRelease", "feedbackScale", "excitationScale",
                              "closed"};
        const auto chiff =
            chiffShape(v, note, f, p("noiseAttack"), p("noiseSustain"), p("chiffDecay"));
        for (int i = 0; i < 17; ++i)
            out << (i == detail::FlueParam::NoiseAttack    ? chiff.attack
                    : i == detail::FlueParam::NoiseSustain ? chiff.sustain
                    : i == detail::FlueParam::ChiffDecay   ? chiff.decay
                                                           : p(keys[i]) *
                                                                 (i == detail::FlueParam::LoopBoost
                                                                      ? attenuation
                                                                      : 1))
                << ' ';
        out << '\n';
        delay(out, bore, size);
        delay(out, jet, size);
        auto filter = [&](int n, double c, bool hp) {
            c = std::clamp(c, 1., .499 * rate);
            array(out, design::butter(n, hp ? c : 0, hp ? 0 : c, rate).front());
        };
        filter(1, p("excCutoff"), false);
        filter(2, std::min(p("lossMaxCutoff"), f * p("lossRatio")), false);
        filter(2, std::max(std::min(20., std::max(1., .625 * f)), f * p("feedbackHighpassRatio")),
               true);
        filter(2, p("outputHighpass"), true);
        filter(1, p("radiationCutoff"), false);
        double ka = 2 * pi * f * p("boreDiameter") * .0005 / 343;
        auto mode =
            design::peak(f, std::clamp(3.8 / (1 + 2 * ka + .4 * std::abs(std::log(t))), 1.8, 4.),
                         rate);
        // Fundamental lock m: the loop filter is (1 - m) + m * peak, still one
        // biquad. m = 1 is the exact peak; lower values free the upper modes and
        // let the pipe overblow.
        if (const double m = v.character.fundamentalLock; m != 1)
            for (int i = 0; i < 3; ++i)
                mode[i] = (1 - m) * mode[i + 3] + m * mode[i];
        array(out, mode);
    }
    sos(out, factor > 1 ? design::butter(8, 0, .45 * sr, rate) : Sos{});
    double cone = std::min(1., std::abs(std::log(t)) / std::log(5.));
    Sos radiation;
    std::vector<double> weights;
    for (int k = 1; k <= 6; ++k) {
        double mode = reed ? (1 - cone) * (2 * k - 1) * 343 / (4 * (length + end)) +
                                 cone * k * 343 / (2 * (length + end))
                           : f * (closed ? 2 * k - 1 : k) * (1 + .035 * cone * (k - 1));
        if (mode <= 10 || mode >= .44 * sr)
            continue;
        double ka = 2 * pi * mode * outlet / 343;
        double q = std::clamp(5 / (1 + 2 * ka + 8 * (1 - attenuation)), 1.25, 8.);
        radiation.push_back(design::peak(mode, q, sr));
        weights.push_back((reed ? .85 : .25) * (.5 + ka / (1 + ka)) / std::pow(k, .35));
    }
    sos(out, radiation);
    array(out, weights);
    Sos voicing;
    for (int h = 2; h <= 8; ++h) {
        double center = h * f, db = p(("harmonic" + std::to_string(h) + "Gain").c_str());
        double x = std::clamp(std::log(.45 * sr / center) / std::log(.45 / .14), 0., 1.);
        db *= x * x * (3 - 2 * x);
        if (std::abs(db) < 1e-10)
            continue;
        double w = 2 * pi * center / sr, a = std::pow(10., db / 40), al = std::sin(w) / (5 * h),
               co = -2 * std::cos(w), a0 = 1 + al / a;
        voicing.push_back(
            {(1 + al * a) / a0, co / a0, (1 - al * a) / a0, 1, co / a0, (1 - al / a) / a0});
    }
    const auto &c = v.character;
    if (c.formantHz > 0 && c.formantGainDb != 0) {
        // Fixed-frequency radiation formant (vox humana and other short
        // resonators): it moves slowly in absolute frequency while the
        // harmonic trims above follow the pitch. Same Nyquist fade as H2-H8.
        double center = c.formantHz * std::pow(f / 139, c.formantSlope);
        double x = std::clamp(std::log(.45 * sr / center) / std::log(.45 / .14), 0., 1.);
        // A formant lies above the fundamental: fade it out between 3 f and 1.5 f.
        double above = std::clamp((center / f - 1.5) / 1.5, 0., 1.);
        double db = c.formantGainDb * x * x * (3 - 2 * x) * above * above * (3 - 2 * above);
        if (std::abs(db) >= 1e-10) {
            double w = 2 * pi * center / sr, a = std::pow(10., db / 40),
                   al = std::sin(w) / (2 * c.formantQ), co = -2 * std::cos(w), a0 = 1 + al / a;
            voicing.push_back(
                {(1 + al * a) / a0, co / a0, (1 - al * a) / a0, 1, co / a0, (1 - al / a) / a0});
        }
    }
    sos(out, voicing);
    if (character) {
        // Runtime character: wind wander depth and rate, wind sensitivity and
        // wind-dependent pitch.
        out << c.wanderDepth << ' ' << c.wanderRate << ' ' << c.windSensitivity << ' '
            << c.windPitchCents << '\n';
    }
}
} // namespace organ::document

namespace organ {
using namespace document;
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency) {
    return compilePipe(kind, values, count, frequency, nullptr, 0);
}
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency,
                        const double *character, int characterCount) {
    // Callers built before chiff_db pass the first eight fields, before
    // chiff_periods the first nine, before fundamental_lock the first eleven.
    if (characterCount != 0 &&
        (!character || (characterCount != 8 && characterCount != 9 && characterCount != 11 &&
                        characterCount != int(std::size(schema::character)))))
        fail("invalid pipe character");
    const bool reed = kind == "reed";
    if (!reed && kind != "flue") fail("unknown pipe type");
    const auto *bounds = reed ? schema::reed : schema::flue;
    const int n = int(reed ? std::size(schema::reed) : std::size(schema::flue));
    if (!values || count != n || !std::isfinite(frequency) || frequency < 20 || frequency > .45 * 48000)
        fail("invalid pipe parameters or frequency");
    J names = J::array(), row = J::array(), rows = J::array();
    for (int i = 0; i < n; ++i) { names.push_back(bounds[i].name); row.push_back(values[i]); }
    for (int i = 0; i < 128; ++i) rows.push_back(row);
    J root = {{"format", "organ-studio-bank"}, {"version", 7}, {"type", kind},
              {"model", reed ? "organ_reed" : "jet_drive"}, {"offset_unit", "ms"},
              {"frequency_multiplier", 1.}, {"parameters", names}, {"values", rows}};
    if (characterCount) {
        J object = J::object();
        for (int i = 0; i < characterCount; ++i)
            object[schema::character[i].name] = character[i];
        root["character"] = object;
    }
    Voice voice(root);
    std::ostringstream out; out.imbue(std::locale::classic()); out << std::setprecision(17);
    // With a character the record ends with the runtime character fields.
    pipe(out, voice, 0, frequency, 1., 0, 48000, 0, false, characterCount != 0);
    return out.str();
}
} // namespace organ
