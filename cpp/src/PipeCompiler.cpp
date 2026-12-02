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
}
// Offline preparation: geometry, delays, filters and per-pipe coefficients.
// The write order is the contract consumed by Pipe::read in dsp/PipeModel.h.
void pipe(std::ostream &out, const Voice &v, int note, double f, double gain, int zone, int sr,
          int rank, bool windModel) {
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
        std::ceil(reed ? sr * 3. / 2 + sr * .03125 * 8 : sr / 2. * 5.02 + sr * .0625) + 8, 1 << 14);
    int size = std::min(capacity, bitCapacity(std::ceil(std::max({3., bore, jet}) + 5), 16));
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
        for (int i = 0; i < 17; ++i)
            out << p(keys[i]) * (i == detail::FlueParam::LoopBoost ? attenuation : 1) << ' ';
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
        array(out,
              design::peak(f, std::clamp(3.8 / (1 + 2 * ka + .4 * std::abs(std::log(t))), 1.8, 4.),
                           rate));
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
    sos(out, voicing);
}
} // namespace organ::document

namespace organ {
using namespace document;
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency) {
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
    Voice voice(root);
    std::ostringstream out; out.imbue(std::locale::classic()); out << std::setprecision(17);
    pipe(out, voice, 0, frequency, 1., 0, 48000, 0);
    return out.str();
}
} // namespace organ
