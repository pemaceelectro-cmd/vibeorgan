// Jet coupling regression (docs/jet_drive/06_IMPEDANCE_COUPLING.md): the legacy coupling keeps
// the version 7 record; the impedance coupling writes flag 2 with a passive mouth radiation
// impedance that matches compileResonator; the passive loss of the resonator at the
// fundamental is not counted twice; the fixed-pitch variant keeps the legacy bore delay; every
// coupling stays finite and bounded over a range of diameters and the impedance coupling
// speaks in tune.
#include "ScopedDenormals.h"
#include "jet_coupling_common.h"
#include <cstdlib>
#include <iostream>

namespace {
using namespace jet_coupling;
using organ::JetCoupling;
namespace FlueFilter = organ::detail::FlueFilter;

void check(bool ok, const std::string &what) {
    if (!ok)
        throw std::runtime_error("jet coupling: " + what);
}

// Passive round-trip gain at f: wall attenuation, bore loss and mouth reflection, as the
// release estimate of Pipe::read computes it.
double roundTrip(const Pipe &p, double f) {
    const double om = 2 * Pi * f / p.fs;
    const std::complex<double> e = std::polar(1., -om);
    const auto &c = p.filters[FlueFilter::BoreLoss].c;
    const auto loss = (c[0] + c[1] * e + c[2] * e * e) / (1. + c[4] * e + c[5] * e * e);
    auto y = p.jd.mass * (1. - e);
    if (p.jd.radiation > 0)
        y += p.jd.radiation * (1. - e) / (1. - p.jd.radiationPole * e);
    return p.jd.attenuation * std::abs(loss) * std::abs((p.jd.z - y) / (p.jd.z + y));
}

bool consumed(const std::string &text) {
    std::istringstream input(text);
    organ::detail::Reader reader{input};
    Pipe p;
    p.read(reader, Rate, 1, true, false, true, true);
    input >> std::ws;
    return input.peek() == std::char_traits<char>::eof();
}

void records(const char *label, const std::array<double, 36> &row, double f) {
    const std::string at = std::string(label) + " " + std::to_string(int(f)) + " Hz: ";
    const auto legacyText = compile(scaled(row, f, 1), f, JetCoupling::Legacy);
    const auto impedanceText = compile(scaled(row, f, 1), f, JetCoupling::Impedance);
    check(consumed(legacyText) && consumed(impedanceText), at + "records fully read");
    const auto legacy = load(legacyText), impedance = load(impedanceText);
    check(legacy.jd.on && legacy.jd.radiation == 0 && legacy.jd.radiationPole == 0,
          at + "the legacy record has no radiation impedance");
    check(impedance.jd.on && impedance.jd.radiation > 0 &&
              std::abs(impedance.jd.radiationPole) < 1,
          at + "the impedance record has a mouth radiation impedance");
    check(passiveRadiation(impedance), at + "the mouth radiation impedance is passive");
    // The junction itself is unchanged: z = Zc W Lm U0 / P0 in both.
    check(std::abs(legacy.jd.z - impedance.jd.z) <= 1e-12 * legacy.jd.z,
          at + "the same characteristic impedance");
    // The compiled coefficients are those compileResonator reports.
    const auto r = scaled(row, f, 1);
    const auto values = character();
    organ::setJetCoupling(JetCoupling::Impedance);
    const auto resonator = organ::compileResonator("flue", r.data(), int(r.size()), f,
                                                   values.data(), int(values.size()));
    organ::setJetCoupling(JetCoupling::Legacy);
    check(std::abs(resonator.radiation - impedance.jd.radiation) <= 1e-9 * resonator.radiation &&
              std::abs(resonator.radiationPole - impedance.jd.radiationPole) <= 1e-9,
          at + "compileResonator reports the compiled radiation impedance");
    check(resonator.mouthRadius > 0 && resonator.bodyVelocityRatio > 0 &&
              resonator.bodyVelocityRatio < 1,
          at + "the mouth is smaller than the bore cross-section");
    // Low-frequency radiation resistance rho w^2 / (4 pi c) per volume flow: relative to z
    // (both per mouth velocity) it is (k r)^2 / 4, the share of the mouth end that left the
    // bore loss.
    const double om = 2 * Pi * f / impedance.fs;
    const std::complex<double> e = std::polar(1., -om);
    const double real =
        (impedance.jd.radiation * (1. - e) / (1. - impedance.jd.radiationPole * e)).real();
    const double kr = 2 * Pi * f / 343 * resonator.impedance.radius;
    check(std::abs(real / impedance.jd.z / (kr * kr / 4) - 1) < .1,
          at + "the radiation resistance of the mouth at the fundamental");
    // No double counting: moving the mouth radiation from the bore loss to the junction keeps
    // the passive loss per round trip at the fundamental.
    const double gl = roundTrip(legacy, f), gi = roundTrip(impedance, f);
    check(gl > 0 && gl < 1 && gi > 0 && gi < 1, at + "passive resonators");
    check(std::abs(std::log(gi) / std::log(gl) - 1) < .5,
          at + "the same passive loss at the fundamental (" + std::to_string(gl) + ", " +
              std::to_string(gi) + ")");
    // Without recalibration the bore delay is the legacy one.
    const auto fixed = make(row, f, 1, JetCoupling::ImpedanceFixedPitch);
    check(fixed.jd.radiation == impedance.jd.radiation &&
              std::abs(fixed.bore.baseDelay - legacy.bore.baseDelay) <= 1e-9,
          at + "the fixed-pitch variant keeps the legacy bore delay");
}

void sound(const char *label, const std::array<double, 36> &row, double f) {
    for (double scale : {.5, .71, 1., 1.41, 2.})
        for (auto coupling :
             {JetCoupling::Legacy, JetCoupling::Impedance, JetCoupling::ImpedanceFixedPitch}) {
            const std::string at = std::string(label) + " " + std::to_string(int(f)) + " Hz x" +
                                   std::to_string(scale) + " " + name(coupling) + ": ";
            auto p = make(row, f, scale, coupling);
            const auto held = render(p, 1.5, true);
            const auto released = render(p, 1.0, false);
            check(finite(held) && finite(released), at + "finite");
            check(peak(held) < 4 && peak(released) < 4, at + "bounded");
            check(rms(released, .9, 1.0) == 0, at + "silent at the end of the tail");
            if (coupling != JetCoupling::Impedance || scale != 1.)
                continue;
            const double level = rms(held, 1.1, 1.5);
            check(level > 1e-3, at + "self-oscillation starts");
            const double cents = 1200 * std::log2(pitch(held, 1.1, 1.5, f) / f);
            check(std::abs(cents) < 5, at + "in tune (" + std::to_string(cents) + " cents)");
            // Deterministic for a given seed.
            auto a = make(row, f, scale, coupling), b = make(row, f, scale, coupling);
            check(render(a, .3, true) == render(b, .3, true), at + "deterministic");
        }
}
} // namespace

int main() {
    try {
        organ::ScopedDenormals denormals;
        check(organ::jetCoupling() == JetCoupling::Impedance ||
                  std::getenv("VIBEORGAN_JET_COUPLING") != nullptr,
              "the impedance coupling by default");
        organ::setJetCoupling(JetCoupling::Legacy);
        for (double f : {130.8128, 261.6256, 1046.502}) {
            records("open", principal, f);
            sound("open", principal, f);
        }
        for (double f : {65.40639, 261.6256, 1046.502}) {
            records("stopped", bourdon, f);
            sound("stopped", bourdon, f);
        }
        std::cout << "jet coupling regression passed\n";
        return 0;
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
