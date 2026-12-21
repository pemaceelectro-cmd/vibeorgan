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
    earlyFilterTail_ = int(.1 * s.sampleRate);
    prepareEarlyField(0, networks_[Single], s.rt60, nullptr, s.rt60, 101);
    prepareEarlyField(1, networks_[Fast], decay_.fast, &networks_[Slow], decay_.slow, 211);
    {
        const int longestField = std::max(early_[0].length, early_[1].length);
        std::size_t size = 1;
        while (size < std::size_t(longestField + maximumFrames + 1))
            size *= 2;
        for (auto &history : earlyHistory_)
            history.assign(size, 0.f);
        earlyMask_ = size - 1;
    }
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

// Energy the network has not built yet, for the response to `left` and `right`
// (the diffused unit impulse of a centred source). In each octave band the
// response is compared with the exponential of the band's own decay, fitted
// where the network is mixed; the bands decay at different rates, so a single
// broadband fit would misjudge the start. `length` is where the network reaches
// 95 % of its asymptote.
static std::vector<double> networkDeficit(const FeedbackDelayNetwork &model,
                                          const BandArray &rt60,
                                          const std::vector<float> &left,
                                          const std::vector<float> &right, double rate,
                                          int &length) {
    const int span = int(left.size());
    const std::size_t size = left.size();
    FeedbackDelayNetwork network = model;
    network.reset();
    std::vector<double> outLeft(size), outRight(size);
    for (int at = 0; at < span; at += fdnMaximumFrames) {
        const int n = std::min(fdnMaximumFrames, span - at);
        float l[fdnMaximumFrames]{}, r[fdnMaximumFrames]{};
        network.process(left.data() + at, right.data() + at, l, r, n);
        for (int i = 0; i < n; ++i) {
            outLeft[std::size_t(at + i)] = l[i];
            outRight[std::size_t(at + i)] = r[i];
        }
    }
    // Centred moving average.
    const auto average = [span](const std::vector<double> &energy, int window) {
        std::vector<double> out(std::size_t(span), 0.);
        double sum = 0;
        for (int i = 0; i < span + window / 2; ++i) {
            if (i < span)
                sum += energy[std::size_t(i)];
            if (i >= window)
                sum -= energy[std::size_t(i - window)];
            if (i >= window / 2)
                out[std::size_t(i - window / 2)] = sum / window;
        }
        return out;
    };
    const int shortWindow = int(.005 * rate), longWindow = int(.01 * rate);
    const int from = int(2 * network.longestLine());
    const int to = std::min(span - longWindow, from + int(.3 * rate));
    std::vector<double> broadband(size), missing(size, 0.), target(size, 0.),
        missingSlow(size, 0.), targetSlow(size, 0.), bandSum(size, 0.);
    for (int i = 0; i < span; ++i)
        broadband[std::size_t(i)] = .5 * (outLeft[std::size_t(i)] * outLeft[std::size_t(i)] +
                                          outRight[std::size_t(i)] * outRight[std::size_t(i)]);
    for (int b = 0; b < bandCount; ++b) {
        // Two band-passes an octave wide (RBJ, 0 dB peak).
        const double w = 2 * 3.14159265358979323846 * bandCentres[b] / rate;
        const double alpha = std::sin(w) / (2 * 1.4142135623730951), norm = 1 + alpha;
        const double b0 = alpha / norm, a1 = -2 * std::cos(w) / norm, a2 = (1 - alpha) / norm;
        std::vector<double> energy(size, 0.);
        for (const auto *channel : {&outLeft, &outRight}) {
            double x1[2]{}, x2[2]{}, y1[2]{}, y2[2]{};
            for (int i = 0; i < span; ++i) {
                double v = (*channel)[std::size_t(i)];
                for (int k = 0; k < 2; ++k) {
                    const double y = b0 * (v - x2[k]) - a1 * y1[k] - a2 * y2[k];
                    x2[k] = x1[k];
                    x1[k] = v;
                    y2[k] = y1[k];
                    y1[k] = v = y;
                }
                energy[std::size_t(i)] += .5 * v * v;
            }
        }
        const auto smooth = average(energy, shortWindow), slow = average(energy, longWindow);
        const double k = decayRate / (std::max(.05, rt60[b]) * rate); // per sample
        double level = 0;
        for (int i = from; i < to; ++i)
            level += smooth[std::size_t(i)] * std::exp(k * i);
        level = to > from ? level / (to - from) : 0;
        for (int i = 0; i < span; ++i) {
            const double t = level * std::exp(-k * i);
            target[std::size_t(i)] += t;
            missing[std::size_t(i)] += std::max(0., t - smooth[std::size_t(i)]);
            targetSlow[std::size_t(i)] += t;
            missingSlow[std::size_t(i)] += std::max(0., t - slow[std::size_t(i)]);
            bandSum[std::size_t(i)] += energy[std::size_t(i)];
        }
    }
    // The bands overlap: scale their sum to the broadband energy where mixed.
    double whole = 0, parts = 0;
    for (int i = from; i < to; ++i) {
        whole += broadband[std::size_t(i)];
        parts += bandSum[std::size_t(i)];
    }
    const double scale = parts > 0 ? whole / parts : 0;
    std::vector<double> deficit(std::size_t(span), 0.);
    length = 0;
    for (int i = 0; i < to; ++i) {
        if (i > int(.001 * rate) && missingSlow[std::size_t(i)] <= .05 * targetSlow[std::size_t(i)])
            break;
        deficit[std::size_t(i)] = scale * missing[std::size_t(i)];
        length = i + 1;
    }
    return deficit;
}

void LateReverb::prepareEarlyField(int index, const FeedbackDelayNetwork &first,
                                   const BandArray &rt60, const FeedbackDelayNetwork *second,
                                   const BandArray &secondRt60, std::uint32_t seed) {
    auto &field = early_[std::size_t(index)];
    const double rate = sampleRate_;
    std::size_t longest = first.longestLine();
    if (second)
        longest = std::max(longest, second->longestLine());
    const int span = int(std::min(2.5 * double(longest) + .2 * rate, 1.2 * rate));
    // A unit impulse on each input, through the input diffusers.
    std::vector<float> diffused[2];
    for (int bus = 0; bus < 2; ++bus) {
        auto chain = diffusers_[bus];
        for (auto &d : chain) {
            std::fill(d.memory.begin(), d.memory.end(), 0.f);
            d.cursor = 0;
        }
        diffused[bus].resize(std::size_t(span));
        for (int i = 0; i < span; ++i)
            diffused[bus][std::size_t(i)] = diffuse(chain, i == 0 ? 1.f : 0.f);
    }
    int length = 0;
    auto deficit = networkDeficit(first, rt60, diffused[0], diffused[1], rate, length);
    if (second) {
        int more = 0;
        const auto other = networkDeficit(*second, secondRt60, diffused[0], diffused[1], rate, more);
        for (std::size_t i = 0; i < deficit.size(); ++i)
            deficit[i] += other[i];
        length = std::max(length, more);
    }
    field.length = length;
    // Velvet noise through the output filter of the network: for a white input of
    // unit energy per sample, the filter returns `power`.
    auto filter = first.outputFilter();
    double power = 0;
    {
        auto probe = filter;
        for (int i = 0; i < int(rate); ++i) {
            const double y = probe.tick(i == 0 ? 1. : 0.);
            power += y * y;
        }
    }
    // Each pulse reads one input, chosen at random: a centred source (two unit
    // impulses) then gives the energy of the network's response, and so does a
    // source on one side, the inputs of the network adding in energy. One pulse
    // in each 0.5 ms for the first 10 ms, then sparser in proportion to time, at
    // most 2 ms apart: by then the network's own echoes keep the sum dense.
    const double dense = .0005 * rate, onset = .01 * rate;
    auto state = seed * 2654435761u + 12345u;
    const auto next = [&state] {
        state = state * 1664525u + 1013904223u;
        return state >> 8;
    };
    for (int c = 0; c < 2; ++c) {
        field.position[c].clear();
        field.amplitude[c].clear();
        field.input[c].clear();
        for (int start = 0, spacing = 0; start < length; start += spacing) {
            spacing = std::max(1, int(std::lround(dense * std::clamp(start / onset, 1., 4.))));
            const int at = std::min(length - 1, start + int(next() % unsigned(spacing)));
            const double sign = next() & 1 ? 1. : -1.;
            const unsigned char input = (next() >> 3) & 1;
            const double a = std::sqrt(earlyFieldShare * deficit[std::size_t(at)] * spacing / power);
            if (a > 0) {
                field.position[c].push_back(at);
                field.amplitude[c].push_back(float(sign * a));
                field.input[c].push_back(input);
            }
        }
        field.filter[c] = filter;
    }
}

void LateReverb::addEarlyField(const float *a, const float *b, const float *mix,
                               const bool *sounding, float *l, float *r, int frames) noexcept {
    const std::size_t lengthOf = std::size_t(std::max(early_[0].length, early_[1].length));
    if (lengthOf == 0)
        return;
    for (int i = 0; i < frames; ++i) {
        if (sounding[i])
            earlyRemaining_ = int(lengthOf) + earlyFilterTail_;
        else if (earlyRemaining_ == 0)
            continue;
        else
            --earlyRemaining_;
        earlyHistory_[0][earlyCursor_] = a[i];
        earlyHistory_[1][earlyCursor_] = b[i];
        const float weight[2] = {1 - mix[i], mix[i]};
        for (int f = 0; f < 2; ++f) {
            auto &field = early_[std::size_t(f)];
            if (weight[f] <= 0 || field.length == 0)
                continue;
            for (int c = 0; c < 2; ++c) {
                const auto &position = field.position[c];
                const auto &amplitude = field.amplitude[c];
                const auto &input = field.input[c];
                float y = 0;
                for (std::size_t t = 0; t < position.size(); ++t)
                    y += amplitude[t] *
                         earlyHistory_[input[t]][(earlyCursor_ - std::size_t(position[t])) &
                                                 earlyMask_];
                (c ? r : l)[i] += weight[f] * float(field.filter[c].tick(y));
            }
        }
        earlyCursor_ = (earlyCursor_ + 1) & earlyMask_;
    }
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
    for (auto &history : earlyHistory_)
        std::fill(history.begin(), history.end(), 0.f);
    earlyCursor_ = 0;
    earlyRemaining_ = 0;
    for (auto &field : early_)
        for (auto &f : field.filter)
            f.reset();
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
    bool toSingle[maximumFrames]{}, toPair[maximumFrames]{}, anyZone[maximumFrames]{};
    float sumA[maximumFrames]{}, sumB[maximumFrames]{};
    float l[maximumFrames]{}, r[maximumFrames]{}, mixes[maximumFrames]{};
    for (int i = 0; i < frames; ++i) {
        mix_ = std::abs(target - mix_) < 1e-6 ? target : mix_ + smooth_ * (target - mix_);
        mixes[i] = float(mix_);
        bool any = false;
        for (int z = 0; z < zones; ++z) {
            auto &zone = zoneDiffusers_[std::size_t(z)];
            if (sounding[z][i]) {
                zone.remaining = diffuserTail_;
                anyZone[i] = true;
            }
            else if (zone.remaining == 0)
                continue;
            else
                --zone.remaining;
            // Each input carries half the energy of a centred pipe.
            a[z][i] = diffuse(zone.bus[0], .70710678f * in[z][0][i]);
            b[z][i] = diffuse(zone.bus[1], .70710678f * in[z][1][i]);
            sumA[i] += .70710678f * in[z][0][i];
            sumB[i] += .70710678f * in[z][1][i];
            active[z] = any = true;
        }
        if (!any)
            continue;

        wide[i] = float(mix_);
        narrow[i] = float(1 - mix_);
        toSingle[i] = narrow[i] > 0;
        toPair[i] = wide[i] > 0;
    }
    addEarlyField(sumA, sumB, mixes, anyZone, l, r, frames);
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
    float single[2][maximumFrames]{}, pair[2][maximumFrames]{}, raw[2][maximumFrames]{};
    bool toSingle[maximumFrames]{}, toPair[maximumFrames]{}, active[maximumFrames]{};
    float l[maximumFrames]{}, r[maximumFrames]{}, mixes[maximumFrames]{};
    for (int i = 0; i < frames; ++i) {
        mix_ = std::abs(target - mix_) < 1e-6 ? target : mix_ + smooth_ * (target - mix_);
        mixes[i] = float(mix_);
        if (sounding[i])
            diffuserRemaining_ = diffuserTail_;
        else if (diffuserRemaining_ == 0)
            continue;
        else
            --diffuserRemaining_;
        // Each input carries half the energy of a centred pipe.
        const float a = diffuse(0, .70710678f * left[i]), b = diffuse(1, .70710678f * right[i]);
        raw[0][i] = .70710678f * left[i];
        raw[1][i] = .70710678f * right[i];
        active[i] = sounding[i];
        const float wide = float(mix_), narrow = float(1 - mix_);
        toSingle[i] = narrow > 0;
        toPair[i] = wide > 0;
        single[0][i] = narrow * a;
        single[1][i] = narrow * b;
        pair[0][i] = wide * a;
        pair[1][i] = wide * b;
    }
    addEarlyField(raw[0], raw[1], mixes, active, l, r, frames);
    run(Single, single[0], single[1], toSingle, l, r, frames);
    run(Fast, pair[0], pair[1], toPair, l, r, frames);
    run(Slow, pair[0], pair[1], toPair, l, r, frames);
    output(l, r, outLeft, outRight, frames);
}

} // namespace organ::reverb
