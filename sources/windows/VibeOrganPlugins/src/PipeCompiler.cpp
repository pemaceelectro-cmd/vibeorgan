#include "OrganDocumentInternal.h"
#include "ResonatorImpedance.h"
#include "dsp/NativeParameters.h"
#include <atomic>
#include <complex>
#include <cstdlib>
#include <string>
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
// register name and the note. chiff_bass raises the peak by that many dB per octave below
// C4. The steady breath noise (attack * sustain) is kept.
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
    if (c.chiffBass > 0)
        db += c.chiffBass * std::max(0., std::log2(261.6255653 / f));
    // Capped at 2, or at the voice's own attack when the voice sets it higher.
    const double a = std::min(std::max(2., attack), attack * std::pow(10., db / 20));
    return {a, a > 0 ? std::min(1., attack * sustain / a) : sustain, d};
}
// Jet drive (docs/jet_drive/02_JET_MODEL.md). The physical quantities are computed
// in SI units; the kernel works in normalised units: pressure / nominal foot
// pressure P0, velocity / nominal jet velocity U0 = Cd sqrt(2 P0 / rho).
struct JetDrive {
    bool on = false;
    double crossing = 0, amp = 0, offset = 0, source = 0, z = 0, mass = 0, loss = 0, band = 0,
           foot = 0, turbulence = 0, output = 0, attenuation = 1, bore = 0, hole = 0;
    int size = 16;
    // Compile side only, not written to the bank (docs/jet_drive/05_RESONATOR_IMPEDANCE.md):
    // the resonator's characteristic impedance at the mouth, the mouth area W Lm (m^2) and the
    // nominal foot pressure P0 (Pa) and jet velocity U0 (m/s). z above equals
    // Zc W Lm U0 / P0: the mouth impedance is Zc in the kernel's normalised units.
    ResonatorImpedance resonator;
    double mouthArea = 0, p0 = 0, u0 = 0;
    // Impedance coupling (docs/jet_drive/06_IMPEDANCE_COUPLING.md): record flag 2 and the
    // mouth radiation impedance, written after the delay capacity. Legacy: flag 1, zeros.
    int record = 1;
    double radiation = 0, radiationPole = 0;
    // Mouth tone (docs/ATTACK_TRANSIENTS.md), written after the rest when toneLength > 0 (record
    // flag + 4): feedback gain, amplitude limit (jet deflection at the flue), length in
    // internal samples, loop phase of the pipe (rad) and share of the turbulence.
    double toneGain = 0, toneLimit = 0, toneLength = 0, tonePhase = 0, toneFlutter = 0;
};
namespace jet {
constexpr double rho = air::density, c0 = air::soundSpeed, cd = .9;
// Reference convection ratio of the authored jet length, reference wind pressure
// (WindSupply nominal, Pa) and toe loss (A_jet / A_toe)^2 of the foot model.
constexpr double cRef = .4, pRef = 750, toe = .5;
// Scales of the turbulence in the jet deflection (units of h) and of the output.
constexpr double turbulenceScale = .05, outputPa = 500;
// Effective length of the window inertance, in mouth heights W [hypothesis].
constexpr double mouthInertia = 1;
// Resonator losses of the jet-drive pipe relative to theory: wall losses (smooth-wall
// viscothermal) and radiation ((k r)^2 / 2 per open end). Open pipes: calibrated so that
// the passive Q of a Principal 8' C4 is about 50 / 38 / 31 / 27 for modes 1-4, the
// smallest losses that keep the fourth mode below the fundamental at nominal pressure.
// Stopped pipes: the theoretical radiation of the mouth. [Hypothesis: mouth edges, wall
// roughness, the wide mouth aperture; docs/jet_drive/03_TRANSIENTS.md.]
constexpr double wallLoss = 2, radiationLoss = 3, stoppedRadiationLoss = 1;
// Impedance coupling: the mouth opening radiates as an unflanged piston of its own area,
// end correction mouthEnd a for the equivalent radius a = sqrt(W Lm / pi), low-frequency
// radiation resistance rho w^2 / (4 pi c) per volume flow (the (k r)^2 / 2 per round trip
// of the mouth end in the legacy bore loss).
constexpr double mouthEnd = .6133;
// Loop gain of the mouth tone: above 1 the jet whistles by itself [voiced].
constexpr double toneLoop = 1.5;
// Fixed irregularity of each mouth [voiced]: largest deviation of the loop phase (rad), level
// (dB) and length (octaves). Share of the turbulence for open and stopped pipes, whose recorded
// whistles are purer.
constexpr double tonePhaseSpread = .9, toneDbSpread = 5, toneLengthSpread = .42;
// The tone swells and fades over mouthTonePeriods times this factor [voiced].
constexpr double toneStretch = 1.4;
constexpr double toneFlutterOpen = 1, toneFlutterStopped = .5;
} // namespace jet
// Harmonic balance of the held jet-drive regime: the round trip D (samples) that makes
// the period exactly 1 / f, with the mouth velocity as a Fourier series of K harmonics
// (and its mean). It refines the describing-function tuning, which misses the pitch
// shift from the harmonics through the quadratic mouth loss (stopped pipes: several
// cents). Unknowns: X0, X1 (real, phase reference), X2..XK, D. The equations are those of
// Pipe::jetFlue at u = 1 per harmonic, with the nonlinear terms (jet profile, mouth loss)
// sampled N times per period. Returns 0 when Newton does not converge.
namespace balance {
constexpr int K = 6, N = 64, M = 2 * K + 1;
} // namespace balance
double harmonicBalance(const JetDrive &j, double f, double rate, bool closed, double tau,
                       const std::array<double, 6> &boreLoss, double amplitude, double bore) {
    using C = std::complex<double>;
    using balance::K, balance::M, balance::N;
    const double om = 2 * pi * f / rate, lp = j.band / (1 + j.band), sign = closed ? 1 : -1;
    std::array<C, K + 1> loss{}, path{}, diff{}, mass{}, radiation{};
    for (int k = 0; k <= K; ++k) {
        const C e = std::polar(1., -om * k);
        loss[k] = (boreLoss[0] + boreLoss[1] * e + boreLoss[2] * e * e) /
                  (1. + boreLoss[4] * e + boreLoss[5] * e * e);
        path[k] = lp / (1. - (1 - lp) * e) * std::polar(1., -om * k * tau * rate);
        diff[k] = j.source * (1. - e);
        mass[k] = j.mass * e;
        // Mouth radiation impedance of the impedance coupling (zero for the legacy one).
        radiation[k] = j.radiation * (1. - e) / (1. - j.radiationPole * e);
    }
    std::array<std::array<C, K + 1>, N> basis{};
    for (int n = 0; n < N; ++n)
        for (int k = 0; k <= K; ++k)
            basis[n][k] = std::polar(1., 2 * pi * k * n / N);
    auto unpack = [&](const std::array<double, M> &q) {
        std::array<C, K + 1> x{};
        x[0] = q[0];
        x[1] = q[1];
        for (int k = 2; k <= K; ++k)
            x[k] = C(q[2 * k - 2], q[2 * k - 1]);
        return x;
    };
    auto synth = [&](const std::array<C, K + 1> &x, int n) {
        double v = x[0].real();
        for (int k = 1; k <= K; ++k)
            v += 2 * (x[k] * basis[n][k]).real();
        return v;
    };
    auto residual = [&](const std::array<double, M> &q) {
        const auto x = unpack(q);
        std::array<C, K + 1> jet{}, profile{}, drag{};
        for (int k = 0; k <= K; ++k)
            jet[k] = path[k] * x[k];
        for (int n = 0; n < N; ++n) {
            const double m = synth(x, n), t = std::tanh(j.amp * synth(jet, n) - j.offset),
                         l = j.loss * std::abs(m) * m;
            for (int k = 0; k <= K; ++k) {
                profile[k] += t * std::conj(basis[n][k]) / double(N);
                drag[k] += l * std::conj(basis[n][k]) / double(N);
            }
        }
        std::array<double, M> r{};
        for (int k = 0; k <= K; ++k) {
            const C b = sign * j.attenuation * loss[k] * std::polar(1., -om * k * q[M - 1]);
            const C incoming = b * j.z * x[k] / (1. - b);
            const C e = (j.z + j.mass + radiation[k]) * x[k] + drag[k] -
                        (diff[k] * profile[k] - 2. * incoming + mass[k] * x[k]);
            if (k == 0) {
                r[0] = e.real();
            } else {
                r[2 * k - 1] = e.real();
                r[2 * k] = e.imag();
            }
        }
        return r;
    };
    auto norm = [](const std::array<double, M> &r) {
        double s = 0;
        for (double v : r)
            s += v * v;
        return std::sqrt(s);
    };
    std::array<double, M> q{};
    q[1] = amplitude / 2;
    q[M - 1] = bore;
    const double floor = .1 * amplitude;
    for (int iteration = 0; iteration < 40; ++iteration) {
        const auto r = residual(q);
        const double r0 = norm(r);
        if (!std::isfinite(r0))
            return 0;
        if (r0 < 1e-12)
            return q[M - 1];
        std::array<std::array<double, M + 1>, M> a{};
        for (int i = 0; i < M; ++i) {
            auto p = q;
            const double h = 1e-7 * std::max(1., std::abs(q[i]));
            p[i] += h;
            const auto rp = residual(p);
            for (int row = 0; row < M; ++row)
                a[row][i] = (rp[row] - r[row]) / h;
        }
        for (int row = 0; row < M; ++row)
            a[row][M] = -r[row];
        for (int col = 0; col < M; ++col) {
            int pivot = col;
            for (int row = col + 1; row < M; ++row)
                if (std::abs(a[row][col]) > std::abs(a[pivot][col]))
                    pivot = row;
            if (std::abs(a[pivot][col]) < 1e-300)
                return 0;
            std::swap(a[col], a[pivot]);
            for (int row = col + 1; row < M; ++row) {
                const double factor = a[row][col] / a[col][col];
                for (int c = col; c <= M; ++c)
                    a[row][c] -= factor * a[col][c];
            }
        }
        std::array<double, M> step{};
        for (int row = M - 1; row >= 0; --row) {
            double v = a[row][M];
            for (int c = row + 1; c < M; ++c)
                v -= a[row][c] * step[c];
            step[row] = v / a[row][row];
        }
        // At most a quarter sample of D and a fifth of the amplitude per step, then
        // halve until the residual falls (the trivial solution X = 0 stays out of reach).
        double largest = 0;
        for (int i = 0; i < M - 1; ++i)
            largest = std::max(largest, std::abs(step[i]));
        const double scale = std::max({1., std::abs(step[M - 1]) / .25, largest / (.1 * amplitude)});
        double size = 1 / scale, best = r0;
        std::array<double, M> next = q;
        for (int tries = 0; tries < 12; ++tries, size /= 2) {
            auto trial = q;
            for (int i = 0; i < M; ++i)
                trial[i] += size * step[i];
            trial[1] = std::max(trial[1], floor);
            const double rn = norm(residual(trial));
            if (rn < best) {
                best = rn;
                next = trial;
                break;
            }
        }
        if (best >= r0)
            return 0;
        double change = 0;
        for (int i = 0; i < M; ++i)
            change = std::max(change, std::abs(next[i] - q[i]));
        q = next;
        if (change < 1e-11)
            return q[M - 1];
    }
    return norm(residual(q)) < 1e-9 ? q[M - 1] : 0;
}
// A jet-drive flue: character jet_drive = 1 and a positive pressure.
bool usesJetDrive(const Voice &v, int note) {
    return !v.reed && v.character.jetDrive == 1 && v.get(note, "pressure") > 0;
}
// Nominal foot pressure P0 (Pa) and jet velocity U0 (m/s), sounding pitch of the regime fr
// (Hz), mouth height W (m) and convection delay tau (s) of a jet-drive flue.
struct JetMouth {
    double p0, u0, fr, w, tau;
};
JetMouth jetMouth(const Voice &v, int note, double f, double rate, bool closed) {
    const auto &c = v.character;
    auto p = [&](const char *k) { return v.get(note, k); };
    using namespace jet;
    const double p0 = pRef * p("pressure"), u0 = cd * std::sqrt(2 * p0 / rho);
    // Mouth height W from the authored jet length (seconds at the reference
    // convection speed), then the transit time at the voice's convection speed. Above C4
    // the cut-up may fall along the compass (voicers cut the treble lower, which keeps the
    // jet gain above the growing losses of small pipes): cut_up_slope, at the sounding
    // pitch of the regime. Below C4 it keeps the voice's value.
    const int mode = int(c.speakingMode), order = closed ? 2 * mode - 1 : mode;
    const double fr = f * order,
                 cutUp = c.cutUp * std::pow(std::max(1., fr / 261.6255653), -c.cutUpSlope);
    const double transit = cutUp * std::max(p("jetRatio") / f + p("jetOffset") / 1000, 2 / rate);
    // The convection delay is at least three internal samples (interpolation window).
    const double w = cRef * u0 * transit, tau = std::max(w / (c.jetConvection * u0), 3 / rate);
    return {p0, u0, fr, w, tau};
}
// Mouth area W Lm (m^2) of a cylindrical pipe of radius r: Lm = mouthWidth * pi d.
double mouthArea(const Voice &v, double radius, double w) {
    return v.character.mouthWidth * pi * (2 * radius) * w;
}
// Radiation impedance of the mouth opening (impedance coupling), seen by the mouth flow: the
// inertance L = rho delta / A of the end correction delta = mouthEnd a in parallel with the
// resistance R = 4 pi c L^2 / rho, so that Re Z = w^2 L^2 / R = rho w^2 / (4 pi c) at low
// frequency and Z tends to R ~ 1.5 rho c / A (piston) at high frequency. In the kernel's
// units (pressure / P0 per mouth velocity / U0, i.e. Z A U0 / P0, rho U0 / P0 = 2 Cd^2 / U0),
// discretised by the bilinear transform at the internal rate (backward Euler would add a
// numerical resistance of the order of the radiation resistance itself):
// Z(z) = g (1 - z^-1) / (1 - a z^-1), g = R K / (R + K), a = (K - R) / (K + R), K = 2 L f_s.
// Passive (positive real) for every rate; Z = R exactly at Nyquist.
struct MouthRadiation {
    double radius, end, gain, pole;
};
MouthRadiation mouthRadiation(double area, double u0, double rate) {
    using namespace jet;
    const double a = std::sqrt(area / pi), delta = mouthEnd * a, scale = 2 * cd * cd / u0;
    const double k = 2 * scale * delta * rate,
                 resistance = scale * 4 * pi * c0 * delta * delta / area;
    return {a, delta, resistance * k / (resistance + k),
            std::clamp((k - resistance) / (k + resistance), -.999, .999)};
}
// Fixed deviation (-1 to 1) of a mouth, drawn from the semitone and the bore of the pipe, so that
// the voice editor and the organ play the same pipe. Mirrored by jet_drive._mouth_spread.
double mouthSpread(double f, double diameter, std::uint32_t draw) {
    const auto semitone = std::uint32_t(std::floor(12 * std::log2(f / 440) + 1000.5));
    const auto bore = std::uint32_t(std::floor(diameter * 100 + .5));
    std::uint32_t h = (semitone * 16777619u ^ bore) + draw * 0x9e3779b9u;
    h ^= h >> 16;
    h *= 0x85ebca6bu;
    h ^= h >> 13;
    h *= 0xc2b2ae35u;
    h ^= h >> 16;
    return 2 * (h / 4294967296.) - 1;
}
// Mouth tone (docs/ATTACK_TRANSIENTS.md): the flow that the jet sends to either side of the
// upper lip pushes the jet back at the flue exit, one crossing earlier in the loop (edge
// tone). The loop is the feedback high-pass (one cycle per crossing), the convection delay and
// the jet band; it closes on the frequency where its phase is one turn. The gain is set for a
// loop gain of toneLoop there, and the limit so that the free mouth (without the resonator)
// moves mouthToneDb below the held fundamental, whose velocity amplitude is `held`.
void mouthTone(JetDrive &j, const PipeCharacter &c, double f, double rate, double held,
               double diameter, bool closed) {
    if (c.mouthTonePeriods <= 0 || held <= 0)
        return;
    using C = std::complex<double>;
    const double lp = j.band / (1 + j.band), corner = std::tan(pi * std::min(.45, j.crossing));
    auto path = [&](double om) {
        const C e = std::polar(1., -om);
        return lp / (1. - (1 - lp) * e) * std::polar(1., -om / j.crossing);
    };
    auto highpass = [&](double om) {
        const C s(0, std::tan(om / 2) / corner);
        return s * s / (s * s + std::sqrt(2.) * s + 1.);
    };
    // Phase of the loop plus one turn: decreasing between half a cycle and two per crossing.
    auto phase = [&](double x) {
        const double om = 2 * pi * x * j.crossing;
        return std::arg(highpass(om)) - 2 * pi * (x - 1) +
               std::arg(path(om) * std::polar(1., om / j.crossing));
    };
    double lo = .5, hi = 2;
    if (hi * j.crossing > .45)
        return; // the tone would lie above the range of the internal rate
    for (int i = 0; i < 40; ++i)
        (phase(.5 * (lo + hi)) > 0 ? lo : hi) = .5 * (lo + hi);
    const double om = pi * (lo + hi) * j.crossing;
    const C e = std::polar(1., -om);
    const double slope = 1 - std::pow(std::tanh(j.offset), 2),
                 jet = j.amp * slope * std::abs(path(om));
    const C y = j.mass * (1. - e) + j.radiation * (1. - e) / (1. - j.radiationPole * e);
    const double mouth = jet * j.source * std::abs((1. - e) / (j.z + y));
    // mouth_tone_bass: in full from C3 down, a third at C4, none from C5 up.
    const double octaves = std::log2(f / 261.6255653),
                 bass = octaves < 0 ? std::min(1., (1 - 2 * octaves) / 3)
                                    : std::max(0., (1 - octaves) / 3),
                 db = std::clamp(c.mouthToneDb + c.mouthToneSlope * octaves +
                                     c.mouthToneBass * bass, -80., 20.);
    j.toneGain = jet::toneLoop / (jet * std::abs(highpass(om)));
    j.toneLimit = std::pow(10., (db + jet::toneDbSpread * mouthSpread(f, diameter, 1)) / 20) *
                  held / mouth;
    j.toneLength = jet::toneStretch * c.mouthTonePeriods * rate / f *
                   std::pow(2., jet::toneLengthSpread * mouthSpread(f, diameter, 2));
    j.tonePhase = jet::tonePhaseSpread * mouthSpread(f, diameter, 3);
    j.toneFlutter = closed ? jet::toneFlutterStopped : jet::toneFlutterOpen;
}
JetDrive jetDrive(const Voice &v, int note, double f, double rate, bool closed,
                  const ResonatorImpedance &resonator, double attenuation, bool impedance,
                  const std::array<double, 6> &boreLoss, int capacity) {
    JetDrive j;
    const auto &c = v.character;
    if (!usesJetDrive(v, note))
        return j;
    using namespace jet;
    j.on = true;
    const auto jm = jetMouth(v, note, f, rate, closed);
    const double p0 = jm.p0, u0 = jm.u0, fr = jm.fr, w = jm.w, tau = jm.tau;
    const double h = c.jetHeight * w, b = .4 * h, y0 = c.labiumOffset * h;
    // Cylindrical pipe of diameter d; mouth width Lm = mouthWidth * pi d (a quarter of the
    // circumference for a Principal).
    const double d = 2 * resonator.radius, width = c.mouthWidth;
    j.resonator = resonator;
    j.mouthArea = mouthArea(v, resonator.radius, w);
    j.p0 = p0;
    j.u0 = u0;
    const double dipole = 4 / pi * std::sqrt(2 * h * w);
    j.crossing = 1 / (tau * rate);
    // Growth of the jet waves, larger below C4 when jet_growth_slope is set (at most 1).
    const double growth =
        std::min(1., c.jetGrowth * std::pow(std::max(1., 261.6255653 / fr), c.jetGrowthSlope));
    j.amp = 2.5 * std::exp(growth / c.jetHeight);
    j.offset = y0 / b;
    j.source = 2 * cd * cd * dipole * b / (w * u0) * rate;
    // Mouth velocity per pressure wave: pipe area / mouth area = (pi d^2 / 4) / (W Lm).
    j.z = 2 * cd * cd * c0 * 4 * width * w / (u0 * d);
    // Inertance of the window: the flow between the flue and the labium, effective
    // length mouthInertia * W. The rest of the mouth correction is in the bore delay.
    j.mass = 2 * cd * cd * mouthInertia * w / u0 * rate;
    if (impedance) {
        // The radiation of the mouth opening on the mouth flow, in series with the window
        // inertance (Pipe::jetFlue); the bore loss then leaves out the mouth's radiation.
        const auto radiation = mouthRadiation(j.mouthArea, u0, rate);
        j.record = 2;
        j.radiation = radiation.gain;
        j.radiationPole = radiation.pole;
    }
    j.loss = cd * cd * c.mouthLoss;
    j.band = u0 / h / rate;
    j.foot = 2 * toe / ((1 + toe) * c.footPressureRise * .001 * rate);
    j.turbulence = turbulenceScale * c.turbulence;
    // Radiated level: the mouth velocity times the jet gain, in proportion to P0 and to
    // the mouth width (the radiated flow), 1 for a quarter of the circumference.
    j.output = j.amp * p0 / outputPa * 4 * width;
    j.attenuation = attenuation;
    // A hole at mid-length leaves the even modes (node there) and the speaking regime of a
    // harmonic flute untouched, so the tuning below does not depend on it.
    j.hole = c.nodeHole;
    // Tuning: the round trip that gives a loop phase of zero at f, for the held
    // regime (u = 1) in the describing-function approximation. The loop is the bore
    // (delay, losses, end reflection) and the mouth reflection
    // -(z - Y - R + N G) / (z + Y + R - N G): Y the inertance (backward Euler), G the
    // linear jet (difference, jet low-pass, convection delay), N the fundamental gain
    // of the tanh around the labium offset for a deflection of amplitude A, and
    // R = 8 K V / (3 pi) the equivalent resistance of the vena contracta loss for a
    // mouth velocity of amplitude V. V is the smallest amplitude with |loop| = 1. The
    // harmonic balance then refines the round trip (harmonicBalance).
    // The regime is the resonance the pipe is voiced to speak on: the fundamental f, or
    // for a harmonic flute (speakingMode 2) its octave 2 f, so that the round trip holds
    // two wavelengths of the sounding pitch (three for a stopped pipe on its twelfth).
    using C = std::complex<double>;
    const double om = 2 * pi * fr / rate;
    const C e = std::polar(1., -om);
    const C loss = (boreLoss[0] + boreLoss[1] * e + boreLoss[2] * e * e) /
                   (1. + boreLoss[4] * e + boreLoss[5] * e * e);
    const C y = j.mass * (1. - e) + j.radiation * (1. - e) / (1. - j.radiationPole * e);
    const double lp = j.band / (1 + j.band);
    const C band = lp / (1. - (1 - lp) * e);
    const C g = j.source * j.amp * (1. - e) * band * std::polar(1., -om * tau * rate);
    auto gain = [&](double a) {
        // (1 / (pi A)) * integral over a period of tanh(A sin t - offset) sin t.
        if (a < 1e-9)
            return 1 - std::pow(std::tanh(j.offset), 2);
        double sum = 0;
        for (int i = 0; i < 256; ++i) {
            const double t = 2 * pi * (i + .5) / 256;
            sum += std::tanh(a * std::sin(t) - j.offset) * std::sin(t);
        }
        return sum * 2 / (256 * a);
    };
    auto mouth = [&](double amplitude) {
        const double n = gain(j.amp * std::abs(band) * amplitude),
                     resistance = 8 * j.loss * amplitude / (3 * pi);
        return (j.z - y - resistance + n * g) / (j.z + y + resistance - n * g);
    };
    auto excess = [&](double amplitude) {
        return attenuation * std::abs(loss * mouth(amplitude)) - 1;
    };
    double amplitude = 0;
    if (excess(0) > 0) {
        double lo = 0, hi = 1e-4;
        while (hi < 1e3 && excess(hi) > 0)
            lo = hi, hi *= 1.25;
        for (int i = 0; i < 60; ++i)
            (excess(.5 * (lo + hi)) > 0 ? lo : hi) = .5 * (lo + hi);
        amplitude = .5 * (lo + hi);
    }
    const double nominal = rate / (f * (closed ? 2 : 1));
    j.bore = std::max(3., nominal + (std::arg(loss) + std::arg(mouth(amplitude))) / om);
    if (amplitude > 0) {
        const double balanced = harmonicBalance(j, fr, rate, closed, tau, boreLoss, amplitude, j.bore);
        if (balanced >= 3 && std::abs(balanced - j.bore) < .05 * nominal)
            j.bore = balanced;
    }
    int size = 16;
    while (size < 8 * tau * rate + 8 && size < capacity)
        size *= 2;
    j.size = size;
    mouthTone(j, c, fr, rate, amplitude, v.get(note, "boreDiameter"), closed);
    return j;
}
}
namespace {
// Inner radius at the mouth (m; boreDiameter is in mm, at least 0.15 mm), taper and radius
// at the top of the bore.
struct BoreShape {
    double radius, taper, outlet;
};
BoreShape boreShape(const Voice &v, int note) {
    const double r = std::max(.00015, v.get(note, "boreDiameter") * .0005),
                 t = v.get(note, "boreTaper");
    return {r, t, r * t};
}
// Oversampling factor of a pipe at the bank rate sr.
int oversampling(bool reed, double f, int sr) {
    const double scaled = f * 48000 / sr;
    return reed ? 4 : scaled <= 2000 ? 1 : scaled <= 7000 ? 4 : scaled <= 12544 ? 8 : 16;
}
// Characteristic impedance of a flue resonator; invalid for a reed, whose model it does not
// concern.
ResonatorImpedance resonator(const Voice &v, int note) {
    if (v.reed)
        return {};
    const auto bore = boreShape(v, note);
    return resonatorImpedance(bore.radius, bore.outlet, v.get(note, "closed") != 0);
}
} // namespace
// Offline preparation: geometry, delays, filters and per-pipe coefficients.
// The write order is the contract consumed by Pipe::read in dsp/PipeModel.h.
void pipe(std::ostream &out, const Voice &v, int note, double f, double gain, int zone, int sr,
          int rank, bool windModel, bool character) {
    auto p = [&](const char *k) { return v.get(note, k); };
    bool reed = v.reed, closed = !reed && p("closed") != 0;
    int factor = oversampling(reed, f, sr);
    double rate = double(sr) * factor;
    const auto shape = boreShape(v, note);
    double r = shape.radius, t = shape.taper, outlet = shape.outlet;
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
    // Flue resonator losses. Original loop: the authored Butterworth low-pass. Jet-drive:
    // physical losses per round trip, wall (viscothermal, growing as sqrt(f)) and
    // radiation of the open ends ((k r)^2 / 2 per end: the open end and the mouth, the
    // mouth only for a stopped pipe), scaled by jet::wallLoss and jet::radiationLoss.
    // `attenuation` keeps the theoretical wall loss at f; the filter adds the rest. It
    // is a bilinear one-pole low-pass fitted on the fundamental and on the third harmonic
    // (the next mode of a stopped pipe); its phase lag falls with frequency faster than a
    // delay, so the upper modes are slightly sharp, as with a real end correction.
    // The impedance coupling (docs/jet_drive/06_IMPEDANCE_COUPLING.md) moves the theoretical
    // radiation of the mouth, one open end of radius r ((k r)^2 / 2), from the bore loss to
    // the mouth junction (mouthRadiation), so that it is never counted twice; the calibrated
    // excess of jet::radiationLoss (mouth edges, wall roughness) stays in the bore loss.
    const bool physical = character && !reed && v.character.jetDrive == 1 && p("pressure") > 0;
    const auto coupling = physical ? jetCoupling() : JetCoupling::Legacy;
    auto physicalLoss = [&](bool impedance) {
        design::Biquad boreLoss{};
        const double wall = -std::log(attenuation), ends = closed ? 1 : 2,
                     radiation = (closed ? jet::stoppedRadiationLoss : jet::radiationLoss) * ends -
                                 (impedance ? 1 : 0);
        auto target = [&](double n) {
            const double kr = 2 * pi * n * f / 343 * r;
            return std::exp(-wall * (jet::wallLoss * std::sqrt(n) - 1) - radiation * kr * kr / 2);
        };
        double upper = 3;
        while (upper > 2 && upper * f > .4 * rate)
            --upper;
        const double h1 = target(1), h2 = target(upper), t1 = std::tan(pi * f / rate),
                     t2 = std::tan(pi * upper * f / rate), ratio = h1 * h1 / (h2 * h2);
        // One-pole low-pass |H|^2 = L^2 / (1 + (t / k)^2), fitted on both modes.
        const bool slope = ratio > 1 + 1e-9;
        const double k2 = slope && t2 * t2 > ratio * t1 * t1
                              ? (t2 * t2 - ratio * t1 * t1) / (ratio - 1)
                              : slope ? 0 : 1e6;
        const double k = std::min(std::sqrt(k2), std::tan(.45 * pi)),
                     level = k > 0 ? h1 * std::sqrt(1 + t1 * t1 / (k * k)) : 2;
        if (level <= 1) {
            boreLoss = {level * k / (1 + k), level * k / (1 + k), 0, 1, (k - 1) / (1 + k), 0};
        } else {
            // Wide scales (flutes) and high notes: the radiation loss grows as (k r)^2,
            // faster than a one-pole roll-off can follow from the fundamental to the
            // third harmonic with a gain of at most one. A second-order Butterworth
            // low-pass |H|^2 = L^2 / (1 + (t / K)^4) matches both. Where that would need a
            // gain above one (the cut-off falling towards zero as the wanted slope nears
            // the filter's), it keeps the loss at the fundamental with L = 1 and the lowest
            // cut-off that allows it, so the filter changes continuously along the compass
            // and never delays the fundamental by more than a Butterworth at its cut-off.
            const double t14 = std::pow(t1, 4), t24 = std::pow(t2, 4);
            double kb = std::tan(.45 * pi), lb = std::min(1., h1);
            const double kMin = h1 < 1 ? t1 * std::pow(1 / (h1 * h1) - 1, -.25) : 0;
            if (t24 > ratio * t14) {
                kb = std::min(std::max(std::pow((t24 - ratio * t14) / (ratio - 1), .25), kMin), kb);
                lb = std::min(1., h1 * std::sqrt(1 + t14 / std::pow(kb, 4)));
            } else if (h1 < 1) {
                kb = std::min(kMin, kb);
                lb = 1;
            }
            const double n = 1 / (1 + std::sqrt(2.) * kb + kb * kb), b = lb * kb * kb * n;
            boreLoss = {b, 2 * b, b, 1, 2 * (kb * kb - 1) * n, (1 - std::sqrt(2.) * kb + kb * kb) * n};
        }
        return boreLoss;
    };
    design::Biquad boreLoss{};
    if (physical) {
        boreLoss = physicalLoss(coupling != JetCoupling::Legacy);
    } else if (!reed) {
        boreLoss = design::butter(2, 0,
                                  std::clamp(std::min(p("lossMaxCutoff"), f * p("lossRatio")), 1.,
                                             .499 * rate),
                                  rate)
                       .front();
    }
    auto jd = character && !reed
                  ? jetDrive(v, note, f, rate, closed, resonator(v, note), attenuation,
                             coupling != JetCoupling::Legacy, boreLoss, capacity)
                  : JetDrive{};
    // Without pitch recalibration: the bore delay the legacy coupling tunes.
    if (jd.on && coupling == JetCoupling::ImpedanceFixedPitch)
        jd.bore = jetDrive(v, note, f, rate, closed, resonator(v, note), attenuation, false,
                           physicalLoss(false), capacity)
                      .bore;
    if (jd.on)
        bore = jd.bore;
    // Room for a wind-dependent jet delay (tremulant vibrato) when enabled.
    const double headroom = !reed && !jd.on && v.character.windPitchCents != 0 ? 1.5 : 1.;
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
        array(out, boreLoss);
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
    // Reeds: the beating reed of this model is nearly sinusoidal and its voicing rests on the
    // H2-H8 trims, so without more the spectrum fell by 20-30 dB at H9. Real reed stops keep
    // a rich upper spectrum (Pykett, "The tonal structure of organ reeds"): H9-H16 receive
    // the mean of the H7 and H8 trims (docs/REED_LEVELS.md). Not with a formant (Vox
    // humana): there the H7-H8 trims shape the formant, which covers the upper partials.
    const bool tailed = reed && !(v.character.formantHz > 0 && v.character.formantGainDb != 0);
    const double tail = tailed ? .5 * (p("harmonic7Gain") + p("harmonic8Gain")) : 0.;
    for (int h = 2; h <= (tailed ? 16 : 8); ++h) {
        double center = h * f,
               db = h <= 8 ? p(("harmonic" + std::to_string(h) + "Gain").c_str()) : tail;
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
        // Version 7: jet drive flag (1, or 2 with the impedance coupling), then its
        // coefficients (see Pipe::read). Flags 5 and 6: 1 and 2 with a mouth tone
        // (3 and 4: the regular tone of version 0.7.5, still read).
        if (jd.on) {
            const bool tone = jd.toneLength > 0;
            out << jd.record + (tone ? 4 : 0) << ' ' << jd.crossing << ' ' << jd.amp << ' ' << jd.offset << ' ' << jd.source
                << ' ' << jd.z << ' ' << jd.mass << ' ' << jd.loss << ' ' << jd.band << ' '
                << jd.foot << ' ' << jd.turbulence << ' ' << jd.output << ' ' << jd.attenuation
                << ' ' << jd.hole << ' ' << jd.size;
            if (jd.record == 2)
                out << ' ' << jd.radiation << ' ' << jd.radiationPole;
            if (tone)
                out << ' ' << jd.toneGain << ' ' << jd.toneLimit << ' ' << jd.toneLength << ' '
                    << jd.tonePhase << ' ' << jd.toneFlutter;
            out << '\n';
        } else {
            out << "0\n";
        }
    }
}
} // namespace organ::document

namespace organ {
using namespace document;
namespace {
int couplingFromEnvironment() {
    std::string name;
#ifdef _MSC_VER
    char *value = nullptr;
    std::size_t length = 0;
    if (!_dupenv_s(&value, &length, "VIBEORGAN_JET_COUPLING") && value)
        name = value;
    std::free(value);
#else
    if (const char *value = std::getenv("VIBEORGAN_JET_COUPLING"))
        name = value;
#endif
    if (name == "legacy")
        return int(JetCoupling::Legacy);
    if (name == "impedance-fixed-pitch")
        return int(JetCoupling::ImpedanceFixedPitch);
    return int(JetCoupling::Impedance);
}
std::atomic<int> &couplingState() {
    static std::atomic<int> state{couplingFromEnvironment()};
    return state;
}
} // namespace
void setJetCoupling(JetCoupling coupling) noexcept {
    couplingState().store(int(coupling));
}
JetCoupling jetCoupling() noexcept {
    return JetCoupling(couplingState().load());
}
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency) {
    return compilePipe(kind, values, count, frequency, nullptr, 0);
}
namespace {
// The one-row voice document of compilePipe and compileResonator (version 7 bank, all 128
// rows equal). Voice keeps pointers into it: keep the document alive while the voice is used.
J pipeDocument(const std::string &kind, const double *values, int count, double frequency,
                const double *character, int characterCount) {
    // Callers built before chiff_db pass the first eight fields, before
    // chiff_periods the first nine, before fundamental_lock the first eleven,
    // before the jet drive the first twelve, before mouth_width the first 21, before
    // node_hole the first 24, before the mouth tone the first 25,
    // before jet_growth_slope the first 28, before the bass chiff the first 29.
    if (characterCount != 0 &&
        (!character || (characterCount != 8 && characterCount != 9 && characterCount != 11 &&
                        characterCount != 12 && characterCount != 21 && characterCount != 24 &&
                        characterCount != 25 && characterCount != 28 && characterCount != 29 &&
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
    return root;
}
} // namespace
std::string compilePipe(const std::string &kind, const double *values, int count, double frequency,
                        const double *character, int characterCount) {
    const J document = pipeDocument(kind, values, count, frequency, character, characterCount);
    const Voice voice(document);
    std::ostringstream out; out.imbue(std::locale::classic()); out << std::setprecision(17);
    // With a character the record ends with the runtime character fields.
    pipe(out, voice, 0, frequency, 1., 0, 48000, 0, false, characterCount != 0);
    return out.str();
}
PipeResonator compileResonator(const std::string &kind, const double *values, int count,
                               double frequency, const double *character, int characterCount) {
    const J document = pipeDocument(kind, values, count, frequency, character, characterCount);
    const Voice voice(document);
    PipeResonator result;
    result.impedance = resonator(voice, 0);
    // As pipe(): the jet drive needs a character, at the internal rate of the pipe.
    if (characterCount != 0 && usesJetDrive(voice, 0)) {
        const bool closed = voice.get(0, "closed") != 0;
        const double rate = 48000. * oversampling(false, frequency, 48000);
        const auto mouth = jetMouth(voice, 0, frequency, rate, closed);
        result.jetDrive = true;
        result.mouthArea = mouthArea(voice, result.impedance.radius, mouth.w);
        result.jetImpedance = result.impedance.zc * result.mouthArea * mouth.u0 / mouth.p0;
        const auto radiation = mouthRadiation(result.mouthArea, mouth.u0, rate);
        result.mouthRadius = radiation.radius;
        result.mouthEndCorrection = radiation.end;
        result.bodyVelocityRatio = result.mouthArea / result.impedance.area;
        if (jetCoupling() != JetCoupling::Legacy) {
            result.radiation = radiation.gain;
            result.radiationPole = radiation.pole;
        }
    }
    return result;
}
} // namespace organ
