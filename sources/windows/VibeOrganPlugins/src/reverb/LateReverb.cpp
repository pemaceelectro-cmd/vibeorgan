#include "LateReverb.h"
#include <algorithm>
#include <cmath>

namespace organ::reverb {

namespace {
constexpr double decayRate = 13.815510557964274; // 6 ln 10
// Late energy at one omnidirectional microphone for a unit impulse of one input
// and a decay of 1 s: the level that late_gain has had since version 0.3.
constexpr double referenceEnergy = .232;
constexpr double diffuserDelay[2][3] = {{.0053, .0089, .0031}, {.0047, .0097, .0037}};
constexpr float diffuserGain = .6f;

// Reverberation time of air absorption alone.
double airDecay(double frequency, const Atmosphere &atmosphere) noexcept {
    return 60 / (std::max(1e-9, airAttenuationDbPerMetre(frequency, atmosphere)) *
                 speedOfSound(atmosphere.temperatureCelsius));
}
} // namespace

double doubleSlopeT30(double fast, double slow, double energyRatio) noexcept {
    // Backward-integrated decay, fitted by a line between -5 and -35 dB.
    const auto level = [&](double t) {
        return 10 * std::log10((fast * std::exp(-decayRate * t / fast) +
                                energyRatio * slow * std::exp(-decayRate * t / slow)) /
                               (fast + energyRatio * slow));
    };
    const auto time = [&](double target) {
        double low = 0, high = std::max(fast, slow);
        for (int i = 0; i < 50; ++i) {
            const double middle = .5 * (low + high);
            (level(middle) > target ? low : high) = middle;
        }
        return .5 * (low + high);
    };
    const double start = time(-5), end = time(-35);
    double st = 0, sl = 0, stt = 0, stl = 0;
    constexpr int points = 64;
    for (int i = 0; i < points; ++i) {
        const double t = start + (end - start) * i / (points - 1.), l = level(t);
        st += t;
        sl += l;
        stt += t * t;
        stl += t * l;
    }
    return -60 * (points * stt - st * st) / (points * stl - st * sl);
}

CoupledDecay coupledDecay(const BandArray &rt60, double decayRatio, double levelDb,
                          const Atmosphere &atmosphere) noexcept {
    CoupledDecay result;
    const double energyRatio = std::pow(10., levelDb / 10);
    for (int b = 0; b < bandCount; ++b) {
        const double air = airDecay(bandCentres[b], atmosphere);
        const auto slower = [&](double fast) {
            const double surface = std::max(0., 1 / fast - 1 / air);
            return std::max(fast, 1 / (surface / decayRatio + 1 / air));
        };
        double low = .2 * rt60[b], high = rt60[b];
        for (int i = 0; i < 40; ++i) {
            const double middle = .5 * (low + high);
            (doubleSlopeT30(middle, slower(middle), energyRatio) < rt60[b] ? low : high) = middle;
        }
        const double fast = .5 * (low + high), slow = slower(fast);
        result.fast[b] = fast;
        result.slow[b] = slow;
        result.fastShare[b] = fast / (fast + energyRatio * slow);
        result.slowShare[b] = 1 - result.fastShare[b];
    }
    return result;
}

void LateReverb::prepare(const LateReverbSettings &s) {
    sampleRate_ = s.sampleRate;
    smooth_ = 1 - std::exp(-1 / (.025 * s.sampleRate));
    decay_ = coupledDecay(s.rt60, s.decayRatio, s.coupledLevelDb, s.atmosphere);
    // The mean line is the mean free path of the room, lengthened if needed so
    // that resonances overlap: 32 lines hold D seconds, hence D modes per hertz,
    // each 2.2 / T wide.
    const double flight = s.meanFreePath / speedOfSound(s.atmosphere.temperatureCelsius);
    const auto setup = [&](int index, const BandArray &rt60, const BandArray *share,
                           double scale, std::uint32_t seed) {
        FdnSettings f;
        f.sampleRate = s.sampleRate;
        f.rt60 = rt60;
        f.seed = seed;
        f.zonePans = s.zonePans;
        const double mid = .5 * (rt60[3] + rt60[4]);
        f.meanDelay = std::clamp(std::max(scale * flight, .6 * mid / fdnLines), .004, .15);
        for (int b = 0; b < bandCount; ++b)
            f.energy[b] = referenceEnergy * s.level * s.rt60[b] * s.bandGains[b] * s.bandGains[b] *
                          (share ? (*share)[b] : 1.);
        networks_[index].prepare(f);
    };
    setup(Single, s.rt60, nullptr, 1.1, 11);
    setup(Fast, decay_.fast, &decay_.fastShare, 1., 23);
    setup(Slow, decay_.slow, &decay_.slowShare, 1.4, 37);
    const double longest = std::max(*std::max_element(s.rt60.begin(), s.rt60.end()),
                                    *std::max_element(decay_.slow.begin(), decay_.slow.end()));
    tail_ = int(s.sampleRate * (1.4 * longest + 1));
    for (int bus = 0; bus < 2; ++bus)
        for (int k = 0; k < 3; ++k)
            diffusers_[bus][k].memory.assign(
                std::size_t(std::lround(diffuserDelay[bus][k] * s.sampleRate)), 0.f);
    diffuserTail_ = int(.25 * s.sampleRate);
    zoneDiffusers_.assign(std::min<std::size_t>(s.zonePans.size(), maximumZones), {});
    for (auto &zone : zoneDiffusers_)
        for (int bus = 0; bus < 2; ++bus)
            for (int k = 0; k < 3; ++k)
                zone.bus[bus][k].memory.assign(
                    std::size_t(std::lround(diffuserDelay[bus][k] * s.sampleRate)), 0.f);
    // Left and right arrive with equal energy and no correlation. Below the
    // coherence frequency, mid and side get sqrt(1 + c) and sqrt(1 - c).
    const double c = std::clamp(s.coherence, -1., 1.);
    midBoost_ = std::sqrt(1 + c) - 1;
    sideBoost_ = std::sqrt(1 - c) - 1;
    pole_ = s.coherenceFrequency >= .45 * s.sampleRate
                ? 1.
                : 1 - std::exp(-2 * 3.14159265358979323846 * s.coherenceFrequency / s.sampleRate);
    width_ = s.width;
    gain_[0] = s.microphoneGain[0];
    gain_[1] = s.microphoneGain[1];
    reset();
}

void LateReverb::reset() noexcept {
    for (auto &network : networks_)
        network.reset();
    for (auto &bus : diffusers_)
        for (auto &d : bus) {
            std::fill(d.memory.begin(), d.memory.end(), 0.f);
            d.cursor = 0;
        }
    remaining_.fill(0);
    diffuserRemaining_ = 0;
    for (auto &zone : zoneDiffusers_) {
        for (auto &bus : zone.bus)
            for (auto &d : bus) {
                std::fill(d.memory.begin(), d.memory.end(), 0.f);
                d.cursor = 0;
            }
        zone.remaining = 0;
    }
    midState_ = sideState_ = 0;
    settled_ = false;
}

inline float LateReverb::diffuse(int bus, float x) noexcept { return diffuse(diffusers_[bus], x); }

inline float LateReverb::diffuse(std::array<Diffuser, 3> &chain, float x) noexcept {
    for (auto &d : chain) { // Schroeder all-pass
        const float stored = d.memory[d.cursor];
        const float fed = x + diffuserGain * stored;
        x = stored - diffuserGain * fed;
        d.memory[d.cursor] = fed;
        if (++d.cursor == d.memory.size())
            d.cursor = 0;
    }
    return x;
}

template <class Process>
void LateReverb::runSpans(int index, const bool *sounding, int frames, Process process) noexcept {
    // Stop and restart on exact samples, whatever the block boundaries.
    int &remaining = remaining_[index];
    int i = 0;
    while (i < frames) {
        while (i < frames && !sounding[i] && remaining == 0)
            ++i;
        const int begin = i;
        for (; i < frames && (sounding[i] || remaining > 0); ++i)
            remaining = sounding[i] ? tail_ : remaining - 1;
        if (i > begin)
            process(begin, i - begin);
    }
}

void LateReverb::run(int index, const float *left, const float *right, const bool *sounding,
                     float *outLeft, float *outRight, int frames) noexcept {
    runSpans(index, sounding, frames, [&](int begin, int count) noexcept {
        networks_[index].process(left + begin, right + begin, outLeft + begin, outRight + begin,
                                 count);
    });
}

void LateReverb::processZones(const float (*in)[2][maximumFrames],
                              const bool (*sounding)[maximumFrames], int zones, float *outLeft,
                              float *outRight, int frames) noexcept {
    zones = std::min(zones, int(zoneDiffusers_.size()));
    const double target = coupled() ? 1. : 0.;
    if (!settled_) {
        mix_ = target;
        settled_ = true;
    }
    float a[maximumZones][maximumFrames]{}, b[maximumZones][maximumFrames]{};
    bool active[maximumZones]{};
    float narrow[maximumFrames]{}, wide[maximumFrames]{};
    bool toSingle[maximumFrames]{}, toPair[maximumFrames]{};
    float l[maximumFrames]{}, r[maximumFrames]{};
    for (int i = 0; i < frames; ++i) {
        mix_ = std::abs(target - mix_) < 1e-6 ? target : mix_ + smooth_ * (target - mix_);
        bool any = false;
        for (int z = 0; z < zones; ++z) {
            auto &zone = zoneDiffusers_[std::size_t(z)];
            if (sounding[z][i])
                zone.remaining = diffuserTail_;
            else if (zone.remaining == 0)
                continue;
            else
                --zone.remaining;
            // Each input carries half the energy of a centred pipe.
            a[z][i] = diffuse(zone.bus[0], .70710678f * in[z][0][i]);
            b[z][i] = diffuse(zone.bus[1], .70710678f * in[z][1][i]);
            active[z] = any = true;
        }
        if (!any)
            continue;
        wide[i] = float(mix_);
        narrow[i] = float(1 - mix_);
        toSingle[i] = narrow[i] > 0;
        toPair[i] = wide[i] > 0;
    }
    runSpans(Single, toSingle, frames, [&](int begin, int count) noexcept {
        networks_[Single].processZones(a, b, active, zones, narrow + begin, begin, l + begin,
                                       r + begin, count);
    });
    for (int index : {int(Fast), int(Slow)})
        runSpans(index, toPair, frames, [&](int begin, int count) noexcept {
            networks_[index].processZones(a, b, active, zones, wide + begin, begin, l + begin,
                                          r + begin, count);
        });
    output(l, r, outLeft, outRight, frames);
}

void LateReverb::output(const float *l, const float *r, float *outLeft, float *outRight,
                        int frames) noexcept {
    for (int i = 0; i < frames; ++i) {
        double mid = .5 * (double(l[i]) + r[i]), side = .5 * (double(l[i]) - r[i]);
        midState_ += pole_ * (mid - midState_);
        sideState_ += pole_ * (side - sideState_);
        mid += midBoost_ * midState_;
        side = width_ * (side + sideBoost_ * sideState_);
        outLeft[i] = float(gain_[0] * (mid + side));
        outRight[i] = float(gain_[1] * (mid - side));
    }
}

void LateReverb::process(const float *left, const float *right, const bool *sounding,
                         float *outLeft, float *outRight, int frames) noexcept {
    const double target = coupled() ? 1. : 0.;
    if (!settled_) { // first block after prepare or reset: no fade
        mix_ = target;
        settled_ = true;
    }
    float single[2][maximumFrames]{}, pair[2][maximumFrames]{};
    bool toSingle[maximumFrames]{}, toPair[maximumFrames]{};
    float l[maximumFrames]{}, r[maximumFrames]{};
    for (int i = 0; i < frames; ++i) {
        mix_ = std::abs(target - mix_) < 1e-6 ? target : mix_ + smooth_ * (target - mix_);
        if (sounding[i])
            diffuserRemaining_ = diffuserTail_;
        else if (diffuserRemaining_ == 0)
            continue;
        else
            --diffuserRemaining_;
        // Each input carries half the energy of a centred pipe.
        const float a = diffuse(0, .70710678f * left[i]), b = diffuse(1, .70710678f * right[i]);
        const float wide = float(mix_), narrow = float(1 - mix_);
        toSingle[i] = narrow > 0;
        toPair[i] = wide > 0;
        single[0][i] = narrow * a;
        single[1][i] = narrow * b;
        pair[0][i] = wide * a;
        pair[1][i] = wide * b;
    }
    run(Single, single[0], single[1], toSingle, l, r, frames);
    run(Fast, pair[0], pair[1], toPair, l, r, frames);
    run(Slow, pair[0], pair[1], toPair, l, r, frames);
    output(l, r, outLeft, outRight, frames);
}

} // namespace organ::reverb
