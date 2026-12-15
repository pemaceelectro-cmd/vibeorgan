// Characteristic impedance of the flue resonators (docs/jet_drive/05_RESONATOR_IMPEDANCE.md):
// Zc = rho c / S scales as 1 / d^2; the coefficients stay finite over the whole schema range;
// open and stopped pipes are initialised; the jet-drive mouth impedance is Zc in normalised
// units; the legacy compiled pipe record is unchanged; an organ document still compiles and
// loads.
// Usage: resonator_impedance_test [instrument.organ.json] (an empty path skips the instrument)
#include "OrganDocument.h"
#include "OrganEngine.h"
#include "ResonatorImpedance.h"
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
constexpr double Pi = 3.14159265358979323846;

// Rows of examples/voices "01 Principal" and "02 Bourdon" at MIDI 60 (as jet_drive_test).
const std::array<double, 36> principal{
    .475, -.042924, .65, .42, 2.399021, 654.063913, 2.5, 5.895689, .199065, 0, .2, .1,
    5000, .448807, .062388, 1, 1, 7800, .85, 1, 1, .1, 1, .33, .33, 0, 20, 35.443828, 1,
    20.069213, -2.400942, 12.086459, 1.598532, 10.654665, 3.401763, 13.181067};
const std::array<double, 36> bourdon{
    .4, -.162866, .62, .32, 1.45, 654.063913, 1.8, 7.628071, .195341, 0, 0, .1, 5000, .448807,
    .062388, 1, 1, 3900, .85, 1, 1, .1, 1, .33, .33, 1, 20, 67.934003, 1, -.106125, 2.738158,
    -2.49836, .27076, -.158336, .984278, -.092726};
// Flue schema indices (OrganSchema.h).
constexpr int Closed = 25, BoreDiameter = 27, BoreTaper = 28;
// Schema range of boreDiameter (mm) and boreTaper.
constexpr double DiameterMin = .1, DiameterMax = 1200, TaperMin = .05, TaperMax = 20;

void check(bool ok, const std::string &what) {
    if (!ok)
        throw std::runtime_error("resonator impedance: " + what);
}
bool near(double a, double b, double tolerance = 1e-12) {
    return std::abs(a - b) <= tolerance * std::max(std::abs(a), std::abs(b));
}
bool positive(double x) {
    return std::isfinite(x) && x > 0;
}

// The 21 character values of jet_drive_test: bypass defaults, then the jet drive.
std::vector<double> character(double jet) {
    return {0, 0, 0, 4, 0, 1.5, 1, 0, 0, 0, 0, 1, jet, .35, .7, .1, .5, .3, 4, 2.8, .1};
}

organ::PipeResonator resonator(std::array<double, 36> row, double f, double diameter,
                               double taper, double jet = 0) {
    row[BoreDiameter] = diameter;
    row[BoreTaper] = taper;
    const auto values = character(jet);
    return organ::compileResonator("flue", row.data(), int(row.size()), f, values.data(),
                                   int(values.size()));
}

void checkFinite(const organ::ResonatorImpedance &z, const std::string &what) {
    check(z.valid, what + " is valid");
    for (double x : {z.radius, z.outletRadius, z.area, z.outletArea, z.zc, z.yc, z.outletZc,
                     z.outletYc, z.meanZc, z.meanYc})
        check(positive(x), what + " has finite positive coefficients");
    check(near(z.zc * z.yc, 1) && near(z.outletZc * z.outletYc, 1) && near(z.meanZc * z.meanYc, 1),
          what + ": Yc = 1 / Zc");
}

// Zc = rho c / S: doubling the diameter divides Zc by four, halving it multiplies Zc by four.
void scaling() {
    // Above the 0.3 mm diameter floor of the compiler (see range) and within 1200 mm.
    for (double d : {.6, 2., 27., 100., 600.}) {
        const auto base = resonator(principal, 261.6256, d, 1).impedance;
        const auto wide = resonator(principal, 261.6256, 2 * d, 1).impedance;
        const auto narrow = resonator(principal, 261.6256, d / 2, 1).impedance;
        check(near(wide.zc, base.zc / 4) && near(wide.yc, base.yc * 4),
              "doubling the diameter divides Zc by four");
        check(near(narrow.zc, base.zc * 4) && near(narrow.yc, base.yc / 4),
              "halving the diameter multiplies Zc by four");
    }
    // The same law on the radii given directly.
    const auto a = organ::resonatorImpedance(.01, .01, false),
               b = organ::resonatorImpedance(.02, .02, false);
    check(near(b.zc, a.zc / 4) && near(a.zc, 1.2 * 343 / (Pi * 1e-4)), "Zc = rho c / (pi r^2)");
    check(near(a.rho, organ::air::density) && near(a.c, organ::air::soundSpeed),
          "the air constants of the model");
}

// Every diameter and taper of the schema, open and stopped, at the bottom, middle and top of
// the compass, with and without the jet drive.
void range() {
    std::vector<double> diameters, tapers;
    for (int i = 0; i <= 24; ++i)
        diameters.push_back(DiameterMin * std::pow(DiameterMax / DiameterMin, i / 24.));
    for (int i = 0; i <= 8; ++i)
        tapers.push_back(TaperMin * std::pow(TaperMax / TaperMin, i / 8.));
    for (const auto &row : {principal, bourdon})
        for (double f : {32.7032, 261.6256, 4186.009})
            for (double d : diameters)
                for (double t : tapers)
                    for (double jet : {0., 1.}) {
                        const auto r = resonator(row, f, d, t, jet);
                        checkFinite(r.impedance, "a resonator of the schema range");
                        check(r.jetDrive == (jet == 1), "the jet drive flag");
                        if (r.jetDrive)
                            check(positive(r.mouthArea) && positive(r.jetImpedance),
                                  "a finite jet-drive impedance");
                    }
    // Below 0.3 mm the compiler keeps the 0.15 mm radius floor of the bore.
    const auto smallest = resonator(principal, 261.6256, DiameterMin, 1).impedance;
    check(near(smallest.radius, .00015), "the 0.15 mm radius floor");
    // Invalid radii give an invalid result instead of infinite coefficients.
    check(!organ::resonatorImpedance(0, .01, false).valid &&
              !organ::resonatorImpedance(.01, -1, false).valid &&
              !organ::resonatorImpedance(std::nan(""), .01, false).valid,
          "invalid radii are refused");
}

// Open and stopped pipes; the taper sets the outlet radius and the local cone average.
void initialisation() {
    const auto open = resonator(principal, 261.6256, 40, 1).impedance;
    const auto stopped = resonator(bourdon, 261.6256, 40, 1).impedance;
    check(open.valid && !open.closed, "an open pipe is initialised open");
    check(stopped.valid && stopped.closed, "a stopped pipe is initialised closed");
    check(near(open.radius, .02) && near(stopped.radius, .02), "radius = boreDiameter / 2");
    check(near(open.zc, stopped.zc), "the cross-section impedance does not depend on the stopper");
    check(near(open.outletRadius, open.radius) && near(open.outletZc, open.zc) &&
              near(open.meanZc, open.zc),
          "a cylinder has one impedance");
    const auto cone = resonator(principal, 261.6256, 40, 2).impedance;
    check(near(cone.outletRadius, 2 * cone.radius) && near(cone.outletZc, cone.zc / 4),
          "the taper widens the outlet");
    check(near(cone.meanZc, cone.zc / 2) && near(cone.meanZc, std::sqrt(cone.zc * cone.outletZc)),
          "the cone average is the geometric mean of its ends");
    // Without a character the record has no jet drive.
    const auto plain = organ::compileResonator("flue", principal.data(), int(principal.size()),
                                               261.6256, nullptr, 0);
    check(plain.impedance.valid && !plain.jetDrive, "a pipe without a character");
}

// The jet-drive mouth impedance of the kernel is Zc in normalised units, and the legacy
// coupling keeps the compiled record of step 5: Pipe::read consumes it entirely with the
// version 7 layout (the impedance coupling adds its own fields, jet_coupling_test).
void jetDriveAndRecord() {
    organ::setJetCoupling(organ::JetCoupling::Legacy);
    for (const auto &row : {principal, bourdon})
        for (double f : {65.40639, 261.6256, 1046.502}) {
            const auto values = character(1);
            const auto r = organ::compileResonator("flue", row.data(), int(row.size()), f,
                                                   values.data(), int(values.size()));
            std::istringstream input(organ::compilePipe("flue", row.data(), int(row.size()), f,
                                                        values.data(), int(values.size())));
            organ::detail::Reader reader{input};
            Pipe p;
            p.read(reader, Rate, 1, true, false, true, true);
            check(p.jd.on && r.jetDrive, "a jet-drive pipe");
            check(near(p.jd.z, r.jetImpedance, 1e-9),
                  "the compiled mouth impedance z is Zc W Lm U0 / P0");
            input >> std::ws;
            check(input.peek() == std::char_traits<char>::eof(),
                  "the compiled record has no new field");
        }
    organ::setJetCoupling(organ::JetCoupling::Impedance);
}

// An instrument document still compiles to a bank that the engine loads.
void instrument(const char *path) {
    organ::StopRanks ranks;
    std::istringstream bank(organ::compileDocument(path, Rate, ranks), std::ios::binary);
    const auto engine = organ::Engine::load(bank);
    check(engine && !engine->stops().empty(), "the instrument loads");
}
} // namespace

int main(int argc, char **argv) {
    try {
        scaling();
        range();
        initialisation();
        jetDriveAndRecord();
        if (argc > 1 && *argv[1])
            instrument(argv[1]);
        std::cout << "resonator impedance regression passed\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
