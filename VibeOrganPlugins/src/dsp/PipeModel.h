#pragma once
// Individual flue and reed pipe synthesis.
#include "DspMath.h"
#include "DspPrimitives.h"
#include "NativeParameters.h"
#include "../FastTanh.h"
#include "../PipeStereo.h"
#include <cmath>
#include <cstdint>
#include <numeric>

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
    double noise() noexcept {
        rng ^= rng << 13;
        rng ^= rng >> 17;
        rng ^= rng << 5;
        return 2. * rng / 4294967295. - 1.;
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
              bool character = false) {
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
                bound(period * 8, 30, 200) * .001 * parameters[FlueParam::WindRelease]);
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
        voicing = readFilters(r, 8);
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
        removeIdentitySections(decimator);
        removeIdentitySections(voicing);
        const double envelope = reed ? 1. / (relStep * fs)
            : std::max(windRates.releaseSamples, chiffRates.releaseSamples) / fs;
        releaseMin = int(std::ceil(envelope * sr));
        releaseMax = releaseMin + int(.30 * sr);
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
    template <int Factor, bool Reed, bool Closed> double synthesize(double windFactor) noexcept {
        double y = 0;
        for (int i = 0; i < Factor; ++i) {
            double n = noise();
            if constexpr (Reed)
                y = cascade(decimator, reedTick(n, windFactor));
            else
                y = cascade(decimator, flue<Closed>(n, windFactor));
        }
        return y;
    }
    template <bool Reed, bool Closed> double synthesizeFactor(double windFactor) noexcept {
        switch (factor) {
        case 1:
            return synthesize<1, Reed, Closed>(windFactor);
        case 4:
            return synthesize<4, Reed, Closed>(windFactor);
        case 8:
            return synthesize<8, Reed, Closed>(windFactor);
        default:
            return synthesize<16, Reed, Closed>(windFactor);
        }
    }
    double tick(double windFactor, int sr) noexcept {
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
        double y = reed ? synthesizeFactor<true, false>(windFactor)
                   : parameters[FlueParam::Closed] > .5
                       ? synthesizeFactor<false, true>(windFactor)
                       : synthesizeFactor<false, false>(windFactor);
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
};

} // namespace organ::detail
