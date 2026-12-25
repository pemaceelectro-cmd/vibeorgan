#pragma once
// Individual flue and reed pipe synthesis.
#include "DspMath.h"
#include "DspPrimitives.h"
#include "NativeParameters.h"
#include "../FastTanh.h"
#include "../PipeStereo.h"
#include <cmath>
#include <complex>
#include <cstdint>
#include <numeric>
#include <type_traits>

namespace organ::detail {

// One object per physical pipe, not per MIDI event. Parameters
// are fixed after loading; the audio thread owns the DSP states.
struct Pipe {
    // Bank identifiers; MIDI note, tail in samples at 48 kHz.
    int stop = 0, note = 0, division = 0, zone = 0, factor = 1, tail = 0;
    int rank = 0;
    int releaseMin = 0, releaseMax = 0, releaseAge = 0, quietSamples = 0;
    double releaseEnergy = 0., aperture = .1;
    bool releaseFading = false;
    void beginRelease() noexcept {
        gate = false;
        tail = releaseMax;
        releaseAge = quietSamples = 0;
        releaseFading = false;
        releaseEnergy = 1.;
    }
    PipeLayout panLayout = PipeLayout::Centered;
    double layoutAngle = 0;
    double midGain = 1, sideGain = 0;
    double targetAngle = 0, angleStep = 0;
    double targetMid = 1, targetSide = 0, stepCos = 1, stepSin = 0;
    int panFrames = 0;
    bool reed = false, gate = false, listed = false;
    // freq and fs in Hz; fs = calibration rate * oversampling factor.
    double freq = 440, gain = 1, fs = 48000, feedback = 0, edgeGain = 0;
    // 24 reed coefficients, or a prefix of 17 Jet Drive coefficients.
    std::array<double, 24> parameters{};
    Delay bore, jet;
    std::array<Biquad, 6> filters;
    Filters decimator, radiation, voicing;
    std::vector<double> weights;
    double inverseNorm = 1, edgeStep = 0, tailScale = 0, reedAttackStep = 0;
    Env windEnv, chiffEnv;
    EnvelopeRates windRates, chiffRates;
    double bias = 0;
    int substeps = 4;
    // h: normalised mechanical substep; A coefficients: first-order smoothing.
    double h = 0, lossA = 0, radA = 0, dcA = 0, windA = 0, windOffA = 0, relStep = 0;
    // Reed states: displacement, velocity, wind, filtered acoustic feedback,
    // DC flow component, radiation and output envelope.
    double x = .001, v = 0, wind = 0, lp = 0, dc = 0, rad = 0, rel = 0;
    uint32_t rng = 1;
    // Optional character (bank version 5). Defaults bypass both stages exactly.
    // The wander is smooth value noise: a new random target every 1/rate
    // seconds, joined by a smoothstep, from its own generator so that the
    // excitation noise sequence is unchanged.
    double wanderDepth = 0, wanderStep = 0, windSensitivity = 1;
    // Flue only: exponent of the jet delay versus wind pressure. A faster jet
    // (higher pressure) shortens the delay and sharpens the pipe, the physical
    // origin of tremulant vibrato. lastWind tracks the applied deviation.
    double windPitch = 0, lastWind = 0;
    // Jet drive: last wind deviation and its level gain (see JetWindLevel).
    double levelWind = 0, levelGain = 1;
    // Tilt weight per unit of jet length in periods (flue_dsp.JET_TILT_SCALE).
    static constexpr double JetTiltScale = 10;
    // Stopped pipes: band-pass at the twelfth instead of the high-pass.
    static constexpr double JetStoppedScale = 15, JetStoppedQ = 4;
    // Flue jet instability: the jet velocity follows the foot pressure (sqrt).
    // While the wind is above its held level (the overshoot after the pallet
    // opens), the faster jet amplifies higher frequencies more, which favours
    // the next mode: the octave of an open pipe, the twelfth of a stopped one.
    // jetTilt (open pipes: a high-pass at 1.5 f; stopped pipes: a band-pass at
    // the twelfth, see read) is added to the jet signal with the weight
    // jetTiltGain * (sqrt(w / sustain) - 1); jetTiltGain grows with the jet
    // length in periods. At the held pressure the weight is zero.
    Biquad jetTilt;
    double jetTiltGain = 0;
    // Jet drive (bank version 7, voice character jet_drive = 1), selected per pipe
    // instead of the loop above; docs/jet_drive/02_JET_MODEL.md. Normalised units:
    // pressure / nominal foot pressure, velocity / nominal jet velocity.
    struct JetDrive {
        bool on = false;
        // Compiled by PipeCompiler.cpp (jetDrive): convection phase per sample at
        // the nominal jet speed, (5/2) e^(alpha_i W), y0 / b, source gain (kappa * fs),
        // mouth impedance, mouth inertance * fs, vena contracta loss, jet band
        // (rad per sample at the nominal speed), foot filling rate, turbulence,
        // output gain and resonator attenuation.
        double crossing = 0, amp = 0, offset = 0, source = 0, z = 0, mass = 0, loss = 0,
               band = 0, foot = 0, turbulence = 0, output = 0, attenuation = 1;
        // Impedance coupling only (record flag 2, docs/jet_drive/06_IMPEDANCE_COUPLING.md):
        // radiation impedance of the mouth opening, a resistance in parallel with the
        // radiation inertance, discretised by the bilinear transform in mouth-velocity units:
        // p_rad[n] = radiation * (v[n] - v[n - 1]) + radiationPole * p_rad[n - 1].
        // Zero for the legacy coupling, which keeps the mouth radiation in BoreLoss.
        double radiation = 0, radiationPole = 0;
        // Mouth tone of the attack (docs/ATTACK_TRANSIENTS.md): feedback gain, amplitude limit
        // and length in internal samples (0 = off), high-pass coefficients (one cycle per
        // mouth crossing), then its state: samples left, key state, filter memory.
        double toneGain = 0, toneLimit = 0, toneLength = 0, toneA1 = 0, toneA2 = 0, toneA3 = 0;
        double toneLeft = 0, tone1 = 0, tone2 = 0;
        bool toneGate = false;
        // Irregularity of the tone (record flags 5 and 6): the pipe's own loop phase (rad) and
        // the share of the jet's turbulence (0 = a pure, repeatable whistle), the smoothing of
        // its slow part; then the state: loop phase and strength of this attack, slow parts.
        double tonePhase = 0, toneFlutter = 0, toneSlow = 0, toneUnit = 0;
        double toneCos = 1, toneSin = 0, toneHit = 1, tonePush = 0, toneSway = 0;
        std::uint32_t toneRng = 1;
        // Chest pressure scale: the wind envelope divided by its held level.
        double chest = 1;
        // Per internal sample: accumulated convection phase (mouth crossings) and
        // transverse jet deflection at the flue exit (units of h), side by side so
        // that one interpolation reads one cache line.
        struct Slot {
            double phase = 0, eta = 0;
        };
        std::vector<Slot> slots;
        std::size_t mask = 0;
        // count: samples written; emitted: newest sample at most one crossing old.
        std::uint64_t count = 0, emitted = 0;
        // entering: last flow into the pipe u (1 + profile), normalised.
        double pressure = 0, crossed = 0, lowpass = 0, entering = 0, velocity = 0;
        // Radiation pressure of the mouth opening (impedance coupling), normalised by P0.
        double radiated = 0;
        // Last convection delay (internal samples) and labium deflection ((eta - y0) / b),
        // kept for the analysis probe (vo_pipe_render_probe).
        double delay = 0, deflection = 0;
        // Near equilibrium (held note, tremulant, slow wind changes) the foot is a slow
        // variable: it is then integrated every footStep internal samples (about 1/16
        // of its time constant, at most 8) and the jet speed is interpolated linearly
        // in between. Outside the sustain of the wind envelope, or while the pressure
        // moves faster than FootQuiet per sample, it is integrated at every sample,
        // exactly as with footStep 1: the orifice law is stiff near zero pressure. footNext: the span
        // of the next step. speed: the jet speed used by the current sample.
        int footStep = 1, footLeft = 0, footNext = 1;
        double speed = 0, speedStep = 0, speedTarget = 0;
        // Mid-length hole (node_hole): share drained, delay line of half a round trip.
        double hole = 0, holeFrac = 0, releaseDamp = 1;
        std::vector<double> holeBuf;
        std::size_t holeMask = 0, holePos = 0;
        int holeK = 0;
        void reset() noexcept {
            std::fill(slots.begin(), slots.end(), Slot{});
            std::fill(holeBuf.begin(), holeBuf.end(), 0.);
            holePos = 0;
            count = emitted = 0;
            pressure = crossed = lowpass = entering = velocity = delay = deflection = 0;
            radiated = 0;
            footLeft = 0;
            footNext = 1;
            speed = speedStep = speedTarget = 0;
            toneLeft = tone1 = tone2 = 0;
            toneGate = false;
        }
    } jd;
    // Foot model: toe loss (A_jet / A_toe)^2, its square root, and the smoothing
    // of sign(x) sqrt(|x|) near zero (normalised pressure).
    static constexpr double JetToe = .5, JetToeRoot = .70710678118654752, JetSmooth = 1e-4;
    // Damping of the mouth-tone high-pass (Butterworth).
    static constexpr double ToneDamping = 1.41421356237309505;
    // Turbulence of the mouth tone [voiced, docs/ATTACK_TRANSIENTS.md]: bandwidth of the slow part
    // in cycles per mouth crossing, its action on the loop phase (rms) and strength (rms), the
    // broad-band part, and the spread from one attack to the next (dB, rad).
    static constexpr double ToneWidth = .2, ToneSway = 1.2, TonePush = .8, ToneHiss = .8,
                            ToneHitDb = 2.25, ToneHitPhase = .3;
    // Share of the irregular tone's length over which it swells, then fades into the note.
    static constexpr double ToneSwell = .5;
    // Lowest jet velocity used to convert the mouth velocity into a deflection.
    static constexpr double JetFloor = .05;
    // Largest foot pressure change per internal sample (normalised) still integrated
    // with the long step (see JetDrive::footStep).
    static constexpr double FootQuiet = 2e-4;
    // Longest ring-down kept after the wind release (s) and the fade that ends a
    // longer one (s).
    static constexpr double JetRing = .6, JetRingFade = .15;
    // Jet drive only: radiated level versus the wind deviation (tremulant, reservoir,
    // wander), amplitude ~ wind^JetWindLevel on top of the jet's own response. The
    // saturated jet alone follows the wind as p^0.1 to p^0.35, the original loop as
    // p^0.7 to p^0.9; together they give that level slope back (a tremulant of
    // depth 0.5 swings about 9.6 dB again instead of 3 dB).
    // docs/jet_drive/JET_DRIVE_REPORT.md, tremulant.
    static constexpr double JetWindLevel = .7;
    double wanderPhase = 0, wanderFrom = 0, wanderTo = 0;
    uint32_t wanderRng = 1;
    void seedWander() noexcept {
        wanderRng = rng * 747796405u + 2891336453u;
        if (!wanderRng)
            wanderRng = 1;
        wanderFrom = wanderValue();
        wanderTo = wanderValue();
    }
    double wanderValue() noexcept {
        wanderRng ^= wanderRng << 13;
        wanderRng ^= wanderRng >> 17;
        wanderRng ^= wanderRng << 5;
        return 2. * wanderRng / 4294967295. - 1.;
    }
    double windFor(double windFactor) noexcept {
        double w = 1 + windSensitivity * (windFactor - 1);
        if (wanderDepth > 0) {
            wanderPhase += wanderStep;
            if (wanderPhase >= 1) {
                wanderPhase -= 1;
                wanderFrom = wanderTo;
                wanderTo = wanderValue();
            }
            const double t = wanderPhase * wanderPhase * (3 - 2 * wanderPhase);
            w *= 1 + wanderDepth * (wanderFrom + (wanderTo - wanderFrom) * t);
        }
        return std::max(0., w);
    }
    // Strength of the mouth tone against the share of its length still left. The irregular tone
    // swells and fades (smoothsteps), so that it blends with the note; the regular tone of
    // version 0.7.5 starts at once and fades over its second half.
    static double toneWindow(double left, bool irregular) noexcept {
        if (!irregular)
            return std::min(1., 2 * left);
        const double x = left > 1 - ToneSwell ? (1 - left) / ToneSwell : left / (1 - ToneSwell);
        return x * x * (3 - 2 * x);
    }
    static double uniform(std::uint32_t &state) noexcept {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return 2. * state / 4294967295. - 1.;
    }
    double noise() noexcept {
        return uniform(rng);
    }
    void setPan(double angle, const PipePanTable &table, int frames) noexcept {
        if (angle == targetAngle && (frames || !panFrames))
            return;
        const double current = targetAngle - panFrames * angleStep;
        targetAngle = angle;
        const auto [mid, side] = table.gains(angle);
        targetMid = mid;
        targetSide = side;
        panFrames = frames;
        if (!frames) {
            midGain = mid;
            sideGain = side;
            return;
        }
        angleStep = (angle - current) / frames;
        // The largest step is below 0.002 rad at any supported source speed.
        // Rotate the gains instead of linearly crossfading their amplitudes.
        const double square = angleStep * angleStep;
        stepCos = 1 - .5 * square;
        stepSin = angleStep * (1 - square / 6);
    }
    void advancePan() noexcept {
        if (--panFrames == 0) {
            midGain = targetMid;
            sideGain = targetSide;
        } else {
            const double mid = midGain;
            midGain = stepCos * mid + stepSin * sideGain;
            sideGain = stepCos * sideGain - stepSin * mid;
        }
    }

    // Validate parameters and prepare filters/delays before audio publication.
    void read(Reader &r, int sr, int zones, bool spatial, bool windModel = false,
              bool character = false, bool jetDriveRecord = false) {
        reed = r.integer(0, 1) != 0;
        factor = r.integer(1, 16);
        if (factor != 1 && factor != 4 && factor != 8 && factor != 16)
            r.fail();
        int size = r.integer(16, 1 << 22);
        if (size & (size - 1))
            r.fail();
        zone = r.integer(0, zones - 1);
        freq = r.real(20, .45 * sr);
        gain = r.real(0, 65536);
        if (spatial)
            rank = r.integer(0, 31);
        if (windModel) aperture = r.real(0, 1000);
        fs = sr * factor;
        for (int i = 0; i < (reed ? 24 : 17); ++i)
            parameters[i] = r.real(-100000, 100000);
        bore.read(r, size);
        if (reed) {
            // Parameter bounds mirror the Python reed model after geometry correction.
            // The length offset includes the end correction (at most 42 ms for the
            // widest, most flared bore of the schema).
            const double lo[24] = {.25, -2400, 0, .002, 0, .01, 0, 0, 0, .01, -63, 0,
                                   .1,  0,     0, 0,    .0005, .001, 50, 0, 0, .1, .05, 0};
            const double hi[24] = {3,  2400, 4, 1, 4, 4,  4,     20, 5, 6,    110, .99,
                                   24, 1,    4, .6, 2, 1, 24000, 1,  4, 1200, 20,  1};
            for (int i = 0; i < 24; ++i)
                if (parameters[i] < lo[i] - 1e-9 || parameters[i] > hi[i] + 1e-9)
                    r.fail();
            double rf = freq * parameters[ReedParam::FrequencyRatio] *
                        std::pow(2., parameters[ReedParam::TuningCents] / 1200.);
            substeps =
                std::max(4, int(std::ceil(2 * pi * rf / fs *
                                          std::sqrt(1 + parameters[ReedParam::ContactStiffness] +
                                                    12 * parameters[ReedParam::Stiffness]) /
                                          .12)));
            h = 2 * pi * rf / (substeps * fs);
            lossA = 1 - std::exp(-2 * pi *
                                 std::min(.45 * fs, freq * parameters[ReedParam::LossRatio]) / fs);
            radA = 1 - std::exp(-2 * pi *
                                std::min(.45 * fs, parameters[ReedParam::RadiationCutoff]) / fs);
            dcA = 1 - std::exp(-2 * pi * std::min(12., .25 * freq) / fs);
            windA = 1 - std::exp(-1 / (fs * parameters[ReedParam::WindAttack]));
            windOffA =
                1 - std::exp(-1 / (fs * std::max(.001, parameters[ReedParam::WindRelease] / 5)));
            relStep = 1 / std::max(1., fs * bound(parameters[ReedParam::WindRelease], .001, 1.));
        } else {
            const double lo[17] = {0, .01, 0, 0, 0, 0, .02, .02, -3, 0, .02, .02, .001, .02, 0, 0, 0};
            const double hi[17] = {4, 20, 50, 4, 4, 1, 50, 50, 3, 1, 50, 50, 2, 50, 2, 2, 1};
            for (int i = 0; i < 17; ++i)
                if (parameters[i] < lo[i] - 1e-9 || parameters[i] > hi[i] + 1e-9)
                    r.fail();
            if (parameters[FlueParam::Closed] != 0 && parameters[FlueParam::Closed] != 1)
                r.fail();
            jet.read(r, size);
            for (auto &f : filters)
                f.read(r);
            const double period = 1000 / freq;
            windRates = EnvelopeRates::prepare(
                fs, bound(period * 2, 3, 30) * .001 * parameters[FlueParam::WindAttack],
                bound(period * 3, 5, 60) * .001 * parameters[FlueParam::WindDecay],
                parameters[FlueParam::WindSustain],
                // The groove empties in tens of milliseconds after the pallet closes
                // (Pykett, "Touch sensitivity"): four periods, 12 to 80 ms.
                bound(period * 4, 12, 80) * .001 * parameters[FlueParam::WindRelease]);
            chiffRates = EnvelopeRates::prepare(
                fs, bound(period * 1.5, 2, 20) * .001 * parameters[FlueParam::ChiffAttack],
                parameters[FlueParam::ChiffDecay], parameters[FlueParam::NoiseSustain],
                bound(period * 2, 10, 50) * .001 * parameters[FlueParam::ChiffRelease]);
            bias = fastTanh(parameters[FlueParam::JetBias]);
            {
                // RBJ high-pass, Q = 1/sqrt(2), at 1.5 times the sounding pitch.
                const double w0 = 2 * pi * std::min(1.5 * freq, .45 * fs) / fs,
                             alpha = std::sin(w0) / std::sqrt(2.), c = std::cos(w0),
                             a0 = 1 + alpha;
                jetTilt.c = {(1 + c) / 2 / a0, -(1 + c) / a0, (1 + c) / 2 / a0, 1,
                             -2 * c / a0, (1 - alpha) / a0};
                jetTiltGain = JetTiltScale * jet.baseDelay * freq / fs;
                if (parameters[FlueParam::Closed] == 1) {
                    // Stopped pipe: the jet answers the twelfth with its own phase.
                    // RBJ band-pass (0 dB peak, Q 4) at 3 f: zero phase at its centre,
                    // so the added part returns in phase with the third mode only.
                    const double w3 = 2 * pi * std::min(3 * freq, .45 * fs) / fs,
                                 al = std::sin(w3) / (2 * JetStoppedQ), c3 = std::cos(w3),
                                 b0 = 1 + al;
                    jetTilt.c = {al / b0, 0, -al / b0, 1, -2 * c3 / b0, (1 - al) / b0};
                    jetTiltGain = JetStoppedScale * jet.baseDelay * freq / fs;
                }
            }
        }
        decimator = readFilters(r, 4);
        radiation = readFilters(r, 6);
        for (std::size_t i = 0; i < radiation.size(); ++i)
            weights.push_back(r.real(0, 2));
        inverseNorm = 1 / (1 + std::accumulate(weights.begin(), weights.end(), 0.));
        edgeStep = 1 / std::max(1., .002 * sr);
        tailScale = 1 / std::max(1., .008 * sr);
        reedAttackStep = 1 / std::max(1., .003 * fs);
        // H2-H8 trims plus the optional fixed-frequency formant.
        voicing = readFilters(r, 16);
        if (character) {
            wanderDepth = r.real(0, .05);
            wanderStep = r.real(.05, 20) / sr;
            windSensitivity = r.real(0, 2);
            // Cents per 1 % of pressure -> jet-delay exponent. The full jet law
            // (exponent 1/2, jet speed ~ sqrt(p)) measured about 2.1 cents per
            // 1 % across flue families of this model (spread about +/-25 %).
            const double cents = r.real(-5, 5);
            windPitch = reed ? 0. : .5 * cents / 2.1;
        }
        // Jet record: 0 none, 1 jet drive, 2 jet drive with the impedance coupling; 3 and 4
        // the same with a mouth tone, 5 and 6 with an irregular one.
        const int jetFlag = jetDriveRecord ? r.integer(0, 6) : 0;
        const bool mouthTone = jetFlag > 2;
        const int jetRecord = mouthTone ? (jetFlag - 1) % 2 + 1 : jetFlag;
        if (jetRecord) {
            if (reed)
                r.fail();
            jd.on = true;
            jd.crossing = r.real(1e-7, .5);
            jd.amp = r.real(1, 2e9);
            jd.offset = r.real(-10, 10);
            jd.source = r.real(0, 1e9);
            jd.z = r.real(1e-6, 1e6);
            jd.mass = r.real(0, 1e9);
            jd.loss = r.real(0, 100);
            jd.band = r.real(0, 1e9);
            jd.foot = r.real(1e-9, 1);
            jd.turbulence = r.real(0, 1);
            jd.output = r.real(0, 2e9);
            jd.attenuation = r.real(0, 1);
            jd.hole = r.real(0, .5);
            const int n = r.integer(16, 1 << 22);
            if ((n & (n - 1)) || bore.k < 1)
                r.fail();
            if (jetRecord == 2) {
                // Passive by construction: a positive gain and a stable pole.
                jd.radiation = r.real(1e-12, 1e9);
                jd.radiationPole = r.real(-.999999, .999999);
            }
            if (mouthTone) {
                jd.toneGain = r.real(0, 1e9);
                jd.toneLimit = r.real(1e-12, 1e9);
                jd.toneLength = r.real(0, 1e9);
                const double g = std::tan(3.14159265358979323846 * std::min(.45, jd.crossing));
                jd.toneA1 = 1 / (1 + g * (g + ToneDamping));
                jd.toneA2 = g * jd.toneA1;
                jd.toneA3 = g * jd.toneA2;
                if (jetFlag > 4) {
                    jd.tonePhase = r.real(-10, 10);
                    jd.toneFlutter = r.real(0, 4);
                }
                // Slow noise of unit rms: a one-pole low-pass of the uniform noise.
                jd.toneSlow = std::min(.5, 2 * 3.14159265358979323846 * ToneWidth * jd.crossing);
                jd.toneUnit = std::sqrt(3 * (2 - jd.toneSlow) / jd.toneSlow);
            }
            r.allocate(std::size_t(n) * sizeof(JetDrive::Slot));
            jd.slots.assign(n, JetDrive::Slot{});
            jd.mask = std::size_t(n) - 1;
            jd.chest = 1 / std::max(.05, windRates.sustain);
            if (jd.hole > 0) {
                // Mid-length hole: the drained wave is the incoming one half a round
                // trip earlier (a node for the even modes, an antinode for the odd ones).
                // Half a period of the pipe's fundamental exactly, so the response is 1 at
                // the even harmonics of f (no pitch shift) and 1 - 2 g at the odd ones.
                const double half = .5 * fs / freq;
                std::size_t m = 8;
                while (m < std::size_t(half) + 4)
                    m <<= 1;
                r.allocate(m * sizeof(double));
                jd.holeBuf.assign(m, 0.);
                jd.holeMask = m - 1;
                jd.holeK = int(half);
                jd.holeFrac = half - jd.holeK;
            }
            // After the pallet closes, the mouth without its jet radiates and damps the
            // resonator: the remaining ring is held to a few periods (6 periods, 12 to
            // 60 ms time constant), so the free resonance, slightly sharp of the speaking
            // pitch, does not linger.
            const double tauRelease = std::clamp(6 / freq, .012, .06) * fs;
            jd.releaseDamp = std::exp(-bore.baseDelay / tauRelease);
            // Foot time constant in internal samples: foot = 2 toe / ((1 + toe) rise).
            const double rise = 2 * JetToe / ((1 + JetToe) * jd.foot);
            jd.footStep = std::clamp(int(rise / 16), 1, 8);
            // The jet replaces the jet delay line and the wind-pitch emulation.
            std::vector<double>().swap(jet.buf);
            windPitch = 0;
        }
        removeIdentitySections(decimator);
        removeIdentitySections(voicing);
        const double envelope = reed ? 1. / (relStep * fs)
            : std::max(windRates.releaseSamples, chiffRates.releaseSamples) / fs;
        releaseMin = int(std::ceil(envelope * sr));
        releaseMax = releaseMin + int(.30 * sr);
        if (jd.on) {
            // Without wind the jet stops and the resonator rings down on its own losses
            // (bore loss, wall attenuation, passive mouth: inertance and radiation
            // impedance), much more slowly than the original loop, whose resonance passes
            // through the wind gain. Keep the voice until that free decay is 60 dB down,
            // at most 0.6 s more than the wind release (voices released in fast playing
            // stay bounded); when the limit cuts the decay, the end of the tail fades out
            // over 150 ms instead of 8 ms. The quiet detector in tick() still frees the
            // voice earlier.
            const double om = 2 * pi * freq / fs;
            const std::complex<double> e = std::polar(1., -om);
            const auto &c = filters[FlueFilter::BoreLoss].c;
            const auto loss = (c[0] + c[1] * e + c[2] * e * e) / (1. + c[4] * e + c[5] * e * e);
            auto y = jd.mass * (1. - e);
            if (jd.radiation > 0)
                y += jd.radiation * (1. - e) / (1. - jd.radiationPole * e);
            const double g = jd.attenuation * std::abs(loss) * std::abs((jd.z - y) / (jd.z + y));
            if (g > 0 && g < 1 && bore.baseDelay > 0) {
                const double dbPerSample = -20 * std::log10(g) / bore.baseDelay;
                const double ring = 60 / dbPerSample / factor;
                if (ring > .30 * sr) {
                    releaseMax = releaseMin + int(std::ceil(std::min(ring, JetRing * sr)));
                    if (ring > JetRing * sr)
                        tailScale = 1 / std::max(1., JetRingFade * sr);
                }
            }
        }
    }
    void resetReedState() noexcept {
        bore.reset();
        x = .001;
        v = wind = lp = dc = rad = rel = 0;
    }
    void reset() noexcept {
        edgeGain = 0;
        bore.reset();
        jet.restore();
        lastWind = 0;
        jet.reset();
        jetTilt.reset();
        for (auto &f : filters)
            f.reset();
        for (auto *a : {&decimator, &radiation, &voicing})
            for (auto &f : *a)
                f.reset();
        windEnv = {};
        chiffEnv = {};
        jd.reset();
        feedback = 0;
        x = .001;
        v = wind = lp = dc = rad = rel = 0;
    }
    // Jet Drive: attack noise + acoustic feedback, jet delay,
    // saturation, resonator, losses and feedback. The sign depends on closure.
    template <bool Closed> double flue(double n, double windFactor) noexcept {
        double w = windEnv.tick(gate, windRates), e = chiffEnv.tick(gate, chiffRates);
        double breath = filters[FlueFilter::Excitation].tick(n) *
                        parameters[FlueParam::NoiseAttack] * e *
                        parameters[FlueParam::ExcitationScale],
               input = breath + feedback;
        double d = jet.tick(input);
        const double tilt = jetTilt.tick(d);
        if (gate && windEnv.stage < 3 && w > windRates.sustain && windRates.sustain > 0)
            d += jetTiltGain * (std::sqrt(w / windRates.sustain) - 1) * tilt;
        double j = filters[FlueFilter::JetHighpass].tick(
                   fastTanh(parameters[FlueParam::Drive] * d +
                            parameters[FlueParam::JetBias]) -
                   bias),
               y = bore.tick(j);
        double raw = (Closed ? -1. : 1.) * filters[FlueFilter::BoreLoss].tick(y) *
                     parameters[FlueParam::LoopBoost] * parameters[FlueParam::Pressure] *
                     windFactor * w * parameters[FlueParam::FeedbackScale];
        double source = input;
        // Open pipe: favour the fundamental mode in feedback
        // without removing partials from the radiated signal.
        if constexpr (!Closed) {
            feedback = .1 * raw + .9 * filters[FlueFilter::FundamentalMode].tick(raw);
            source = breath + raw;
        } else
            feedback = raw;
        return fastTanh(filters[FlueFilter::RadiationLowpass].tick(
                   filters[FlueFilter::OutputHighpass].tick(source))) *
               parameters[FlueParam::OutputLevel];
    }
    // Jet drive (docs/jet_drive/02_JET_MODEL.md): foot pressure, jet velocity
    // (Bernoulli), convected and amplified jet deflection, jet-drive source at the
    // labium and nonlinear mouth losses, coupled to the resonator at the mouth.
    template <bool Closed> double jetFlue(double n, double windFactor) noexcept {
        const double w = windEnv.tick(gate, windRates), e = chiffEnv.tick(gate, chiffRates);
        // Foot: the chest pressure behind the pallet (the voice's wind envelope over
        // its held level, times the wind supply) fills the foot through the toe hole
        // and the flue empties it, both as orifices (sign(x) sqrt(|x|)). Linearly
        // implicit Euler: stable for any foot time constant.
        // With footStep > 1 one step covers footStep samples (chest pressure held over
        // the step) and the speed ramps to the new value over the following samples.
        // Long steps only while the wind envelope holds (stage 3, sustain): any other
        // stage (attack, decay, release, idle) cuts a long step short.
        const bool held = windEnv.stage == 3;
        if (jd.footLeft == 0 || !held) {
            const int span = held ? jd.footNext : 1;
            const double step = jd.foot * span, before = jd.pressure;
            const double gap = (1 + JetToe) * w * jd.chest * windFactor - jd.pressure;
            const double a = std::abs(gap) + JetSmooth, q = jd.pressure + JetSmooth;
            const double sa = std::sqrt(a), sq = std::sqrt(q);
            const double flow = gap / (sa * JetToeRoot) - jd.pressure / sq;
            const double slope = (.5 * std::abs(gap) + JetSmooth) / (a * sa * JetToeRoot) +
                                 (.5 * jd.pressure + JetSmooth) / (q * sq);
            jd.pressure = std::max(0., jd.pressure + step * flow / (1 + step * slope));
            jd.footNext = held && std::abs(jd.pressure - before) < FootQuiet * span ? jd.footStep : 1;
            // Jet velocity (Bernoulli), normalised by its nominal value.
            jd.speedTarget = std::sqrt(jd.pressure);
            jd.speedStep = (jd.speedTarget - jd.speed) / span;
            jd.footLeft = span;
        }
        // The ramp ends exactly on the target (footStep 1: the target itself).
        jd.speed = --jd.footLeft ? jd.speed + jd.speedStep : jd.speedTarget;
        const double u = jd.speed;
        // Attack noise (chiff and breath): jet turbulence, proportional to its speed.
        const double breath = filters[FlueFilter::Excitation].tick(n) *
                              parameters[FlueParam::NoiseAttack] * e *
                              parameters[FlueParam::ExcitationScale] * u;
        // Convection: a deflection reaches the labium after one mouth crossing,
        // integrated over the varying jet speed. The emission index only moves
        // forward; between two samples the phase is linear.
        jd.crossed += u * jd.crossing;
        const std::size_t at = jd.count & jd.mask;
        auto *slot = jd.slots.data();
        slot[at].phase = jd.crossed;
        const double target = jd.crossed - 1;
        const std::uint64_t newest = jd.count >= 3 ? jd.count - 3 : 0;
        const std::uint64_t oldest = jd.count > jd.mask - 4 ? jd.count - (jd.mask - 4) : 0;
        if (jd.emitted < oldest)
            jd.emitted = oldest;
        while (jd.emitted < newest && slot[(jd.emitted + 1) & jd.mask].phase <= target)
            ++jd.emitted;
        const double p0 = slot[jd.emitted & jd.mask].phase,
                     p1 = slot[(jd.emitted + 1) & jd.mask].phase;
        const double t = p1 > p0 ? std::clamp((target - p0) / (p1 - p0), 0., 1.) : 0.;
        // Third-order Lagrange interpolation between emitted - 1 and emitted + 2.
        const double em = slot[(jd.emitted - 1) & jd.mask].eta, e0 = slot[jd.emitted & jd.mask].eta,
                     e1 = slot[(jd.emitted + 1) & jd.mask].eta,
                     e2 = slot[(jd.emitted + 2) & jd.mask].eta;
        const double tm = t + 1, t1 = t - 1, t2 = t - 2;
        const double deflection = -t * t1 * t2 / 6 * em + tm * t1 * t2 / 2 * e0 -
                                  tm * t * t2 / 2 * e1 + tm * t * t1 / 6 * e2;
        // The jet amplifies only below k b ~ 1: one-pole low-pass at U_j / h.
        const double wc = jd.band * u;
        jd.lowpass += wc / (1 + wc) * (deflection - jd.lowpass);
        // Flow split at the labium (integrated Bickley profile): the flow into the pipe
        // is u (1 + profile), and its time derivative the jet-drive pressure source,
        // including the pulse of the arriving (or vanishing) jet when u changes. The
        // attack noise deflects the jet.
        jd.delay = double(jd.count - jd.emitted) - t;
        jd.deflection = jd.amp * jd.lowpass - jd.offset + breath;
        const double split = fastTanh(jd.deflection);
        const double entering = u * (1 + split);
        // Mouth tone: while the pipe starts to speak, the flow split at the lip pushes the jet
        // back at the flue exit (edge tone), limited in amplitude. It is
        // gone after its length (toneWindow): the held note is that of the pipe alone.
        if (gate != jd.toneGate) {
            jd.toneGate = gate;
            if (gate) {
                jd.toneLeft = jd.toneLength;
                jd.tone1 = jd.tone2 = jd.tonePush = jd.toneSway = 0;
                if (jd.toneLeft > 0) {
                    // Its own noise source, so that the held note keeps the same noise.
                    jd.toneRng = rng ^ 0x9e3779b9u;
                    jd.toneRng += jd.toneRng == 0;
                    jd.toneHit =
                        std::pow(10., ToneHitDb * jd.toneFlutter * uniform(jd.toneRng) / 20);
                    const double phase =
                        jd.tonePhase + ToneHitPhase * jd.toneFlutter * uniform(jd.toneRng);
                    jd.toneCos = std::cos(phase);
                    jd.toneSin = std::sin(phase);
                }
            }
        }
        double tone = 0;
        if (jd.toneLeft > 0) {
            const double x = split - jd.tone2, low = jd.toneA1 * jd.tone1 + jd.toneA2 * x,
                         base = jd.tone2 + jd.toneA2 * jd.tone1 + jd.toneA3 * x;
            jd.tone1 = 2 * low - jd.tone1;
            jd.tone2 = 2 * base - jd.tone2;
            // Turbulence of the jet: the convection time of the loop (phase) and its strength
            // wander, and a broad-band part is amplified with the tone.
            jd.toneSway += jd.toneSlow * (uniform(jd.toneRng) - jd.toneSway);
            jd.tonePush += jd.toneSlow * (uniform(jd.toneRng) - jd.tonePush);
            const double high = split - ToneDamping * low - base, band = ToneDamping * low;
            const double sway = ToneSway * jd.toneFlutter * jd.toneUnit * jd.toneSway;
            const double turned = high * jd.toneCos + band * jd.toneSin +
                                  sway * (band * jd.toneCos - high * jd.toneSin);
            const double push =
                std::max(0., 1 + TonePush * jd.toneFlutter * jd.toneUnit * jd.tonePush);
            tone = toneWindow(jd.toneLeft / jd.toneLength, jd.toneFlutter > 0) * std::min(u, 1.) *
                   jd.toneLimit * jd.toneHit *
                   (push * fastTanh(jd.toneGain / jd.toneLimit * turned) +
                    ToneHiss * jd.toneFlutter * uniform(jd.toneRng));
            jd.toneLeft -= 1;
        }
        const double source = jd.source * (entering - jd.entering);
        jd.entering = entering;
        // Mouth junction: p+ + p- = p_mouth, v = (p+ - p-) / z, with the mouth
        // inertance and the vena contracta loss solved in closed form.
        double returning = jd.attenuation * filters[FlueFilter::BoreLoss].tick(bore.tap());
        if (jd.hole > 0) {
            // (1 - g) + g z^-D/2: 1 on the even modes, 1 - 2 g on the odd ones.
            jd.holeBuf[jd.holePos] = returning;
            const double a = jd.holeBuf[(jd.holePos - jd.holeK) & jd.holeMask],
                         b = jd.holeBuf[(jd.holePos - jd.holeK - 1) & jd.holeMask];
            jd.holePos = (jd.holePos + 1) & jd.holeMask;
            returning = (1 - jd.hole) * returning + jd.hole * (a + jd.holeFrac * (b - a));
        }
        if (!gate && jd.releaseDamp < 1) {
            // Damping grows as the foot empties (full below 20 % of the held pressure).
            const double w = std::clamp(1 - jd.pressure * 5, 0., 1.);
            returning *= 1 - w * (1 - jd.releaseDamp);
        }
        const double incoming = (Closed ? 1. : -1.) * returning;
        double zt = jd.z + jd.mass;
        double drive = source - 2 * incoming + jd.mass * jd.velocity;
        if (jd.radiation > 0) {
            // Impedance coupling: the radiation impedance of the mouth in series with the
            // window inertance, implicit in v like it (no algebraic loop).
            zt += jd.radiation;
            drive += jd.radiation * jd.velocity - jd.radiationPole * jd.radiated;
        }
        const double mouth = 2 * drive / (zt + std::sqrt(zt * zt + 4 * jd.loss * std::abs(drive)));
        if (jd.radiation > 0)
            jd.radiated = jd.radiation * (mouth - jd.velocity) + jd.radiationPole * jd.radiated;
        jd.velocity = mouth;
        bore.write(jd.z * mouth + incoming);
        // Deflection at the flue exit for the next crossings, with jet turbulence.
        slot[at].eta = mouth / std::max(u, JetFloor) + tone + jd.turbulence * std::min(u, 1.) * noise();
        ++jd.count;
        // The attack noise is heard through the jet only (deflection above): adding it
        // to the output as well would count it twice.
        return fastTanh(filters[FlueFilter::RadiationLowpass].tick(
                   filters[FlueFilter::OutputHighpass].tick(jd.output * mouth))) *
               parameters[FlueParam::OutputLevel];
    }
    // Beating reed: smoothed pressure, normalised mechanical oscillator
    // (semi-implicit Euler), Bernoulli-like flow and resonator coupling.
    double reedTick(double n, double windFactor) noexcept {
        if (!gate && rel <= 0)
            return 0;
        wind += (gate ? windA : windOffA) *
                ((gate ? parameters[ReedParam::Pressure] * windFactor : 0) - wind);
        lp += lossA * (bore.tap() - lp);
        double ac = fastTanh(lp);
        // Mechanical substeps: velocity before position. Acoustic pressure
        // is held constant during these substeps; contact adds stiffness and loss.
        // These terms are constant for the entire mechanical integration step.
        const double aero = parameters[ReedParam::AeroGain] * wind;
        const double curvature = (.06 + .04 * parameters[ReedParam::Curvature]) * wind;
        const double coupling = parameters[ReedParam::Coupling] * ac;
        const double turbulence = n * parameters[ReedParam::NoiseLevel] * wind;
        for (int j = 0; j < substeps; ++j) {
            double penetration = std::max(0., x - parameters[ReedParam::Gap]);
            double acc = -x - parameters[ReedParam::Stiffness] * x * x * x +
                         (aero * (1 - x * x) -
                          parameters[ReedParam::Damping]) *
                             v +
                         curvature - coupling -
                         parameters[ReedParam::ContactStiffness] * penetration;
            if (penetration > 0)
                acc -= parameters[ReedParam::ContactDamping] * v;
            acc += turbulence;
            v += h * acc;
            x += h * v;
        }
        if (!std::isfinite(x) || !std::isfinite(v) || std::abs(x) > 20 || std::abs(v) > 100) {
            resetReedState();
            return 0;
        }
        // Positive opening only; a negative differential pressure
        // is clamped to zero before taking the square root.
        double opening = std::max(0., parameters[ReedParam::Gap] - x);
        opening *= 1 + .12 * (parameters[ReedParam::Curvature] - .5) * std::min(1., opening);
        double flow = parameters[ReedParam::FlowGain] * opening *
                          std::sqrt(std::max(0., wind - parameters[ReedParam::Coupling] * ac)) +
                      parameters[ReedParam::NoiseLevel] * n * wind * std::min(1., opening);
        // Remove the quasi-DC component before exciting the resonator.
        dc += dcA * (flow - dc);
        double source = flow - dc;
        bore.write(source + parameters[ReedParam::Reflection] * lp);
        rad += radA * (parameters[ReedParam::DirectMix] * source +
                       (1 - parameters[ReedParam::DirectMix]) * lp - rad);
        rel = gate ? std::min(1., rel + reedAttackStep) : std::max(0., rel - relStep);
        double out = parameters[ReedParam::OutputLevel] * fastTanh(rad) * rel * rel * (3 - 2 * rel);
        if (!gate && rel <= 1e-12)
            resetReedState();
        return out;
    }
    // Specialised oversampling: anti-aliasing filter at every subsample,
    // then keep the last filtered sample.
    template <int Factor, bool Reed, bool Closed, bool Jet> double synthesize(double windFactor) noexcept {
        double y = 0;
        for (int i = 0; i < Factor; ++i) {
            double n = noise();
            if constexpr (Reed)
                y = cascade(decimator, reedTick(n, windFactor));
            else if constexpr (Jet)
                y = cascade(decimator, jetFlue<Closed>(n, windFactor));
            else
                y = cascade(decimator, flue<Closed>(n, windFactor));
        }
        return y;
    }
    // Calls f.template run<Factor, Reed, Closed, Jet>() for this pipe's model:
    // the choice is made once per call (per sample in tick, per block in render).
    template <class F> decltype(auto) dispatch(F &&f) noexcept {
        auto byFactor = [&](auto reed, auto closed, auto jet) -> decltype(auto) {
            constexpr bool R = decltype(reed)::value, C = decltype(closed)::value,
                           J = decltype(jet)::value;
            switch (factor) {
            case 1:
                return f.template run<1, R, C, J>();
            case 4:
                return f.template run<4, R, C, J>();
            case 8:
                return f.template run<8, R, C, J>();
            default:
                return f.template run<16, R, C, J>();
            }
        };
        using T = std::true_type;
        using N = std::false_type;
        if (reed)
            return byFactor(T{}, N{}, N{});
        const bool closed = parameters[FlueParam::Closed] > .5;
        if (jd.on)
            return closed ? byFactor(N{}, T{}, T{}) : byFactor(N{}, N{}, T{});
        return closed ? byFactor(N{}, T{}, N{}) : byFactor(N{}, N{}, N{});
    }
    template <int Factor, bool Reed, bool Closed, bool Jet>
    double tickModel(double windFactor, int sr) noexcept {
        if (!gate && tail <= 0) return 0.;
        if (wanderDepth > 0 || windSensitivity != 1)
            windFactor = windFor(windFactor);
        if (windPitch != 0) {
            const double deviation = windFactor - 1;
            if (deviation != lastWind) {
                lastWind = deviation;
                if (deviation == 0) {
                    jet.restore();
                } else {
                    // Jet delay ~ p^-windPitch (second-order expansion; the
                    // deviation is bounded so the error stays below 0.1 %).
                    const double d = std::clamp(deviation, -.5, .5), e = windPitch;
                    jet.setDelay(jet.baseDelay * (1 - e * d + .5 * e * (e + 1) * d * d));
                }
            }
        }
        double y = synthesize<Factor, Reed, Closed, Jet>(windFactor);
        if (Jet && windFactor != 1) {
            const double deviation = windFactor - 1;
            if (deviation != levelWind) {
                // wind^m, second-order expansion (within 0.1 dB for |deviation| <= 0.5).
                const double d = std::clamp(deviation, -.5, .5), m = JetWindLevel;
                levelWind = deviation;
                levelGain = 1 + m * d + .5 * m * (m - 1) * d * d;
            }
            y *= levelGain;
        }
        // Radiation modes are parallel; the voicing filters are cascaded.
        double a = y;
        for (std::size_t i = 0; i < radiation.size(); ++i)
            a += weights[i] * radiation[i].tick(y);
        y = cascade(voicing, a * inverseNorm);
        if (!std::isfinite(y)) {
            reset();
            if (!gate && tail > 0) --tail;
            return 0;
        }
        // Preserve the output envelope when reopening a pipe during release.
        if (!gate && !releaseFading) {
            ++releaseAge;
            releaseEnergy = std::max(std::abs(y), releaseEnergy * .995);
            quietSamples = releaseAge >= releaseMin && releaseEnergy < 1e-6 ? quietSamples + 1 : 0;
            if (quietSamples >= sr / 100) {
                tail = std::min(tail, std::max(1, int(.008 * sr)));
                releaseFading = true;
            }
        }
        const double target = gate ? 1. : std::min(1., tail * tailScale);
        edgeGain += std::clamp(target - edgeGain, -edgeStep, edgeStep);
        if (!gate && tail > 0)
            --tail;
        return gain * y * edgeGain;
    }
    struct TickCall {
        Pipe &pipe;
        double windFactor;
        int sr;
        template <int Factor, bool Reed, bool Closed, bool Jet> double run() noexcept {
            return pipe.tickModel<Factor, Reed, Closed, Jet>(windFactor, sr);
        }
    };
    template <class Out> struct RenderCall {
        Pipe &pipe;
        const double *wind;
        std::size_t stride;
        int count, sr;
        Out &out;
        template <int Factor, bool Reed, bool Closed, bool Jet> void run() noexcept {
            for (int i = 0; i < count; ++i)
                out(i, pipe.tickModel<Factor, Reed, Closed, Jet>(wind[i * stride], sr));
        }
    };
    double tick(double windFactor, int sr) noexcept {
        return dispatch(TickCall{*this, windFactor, sr});
    }
    // count samples; wind[i * stride] is the wind of sample i and out(i, sample)
    // receives the output. Same arithmetic as count calls of tick, with the model
    // chosen once per block instead of once per sample.
    template <class Out>
    void render(const double *wind, std::size_t stride, int count, int sr, Out &&out) noexcept {
        dispatch(RenderCall<std::remove_reference_t<Out>>{*this, wind, stride, count, sr, out});
    }

};

} // namespace organ::detail
