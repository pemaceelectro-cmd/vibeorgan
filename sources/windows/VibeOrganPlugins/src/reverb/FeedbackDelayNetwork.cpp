#include "FeedbackDelayNetwork.h"
#include "Float4.h"
#include <algorithm>
#include <cmath>

namespace organ::reverb {

namespace {
constexpr float allpassGain = .3f;
constexpr int outputRow[2] = {5, 26}; // Hadamard rows of the two outputs
constexpr double shortest = .5, longest = 1.75; // line delays relative to their mean

bool prime(std::size_t n) noexcept {
    if (n < 4)
        return n > 1;
    if (n % 2 == 0)
        return false;
    for (std::size_t d = 3; d * d <= n; d += 2)
        if (n % d == 0)
            return false;
    return true;
}

std::uint32_t nextRandom(std::uint32_t &state) noexcept {
    state = state * 1664525u + 1013904223u;
    return state >> 8;
}

std::uint32_t powerOfTwo(std::size_t size) noexcept {
    std::uint32_t n = 1;
    while (n < size)
        n *= 2;
    return n;
}

double parity(unsigned n) noexcept {
    int bits = 0;
    for (; n; n &= n - 1)
        ++bits;
    return bits % 2 ? -1. : 1.;
}

// In-place Walsh-Hadamard transform, normalised by 1 / sqrt(32).
inline void hadamard(float *v) noexcept {
    for (int half = fdnLines / 2; half >= 4; half /= 2)
        for (int start = 0; start < fdnLines; start += 2 * half)
            for (float *a = v + start, *end = a + half; a < end; a += 4) {
                const auto x = Float4::load(a), y = Float4::load(a + half);
                (x + y).store(a);
                (x - y).store(a + half);
            }
    constexpr float scale = .17677669529663688f;
    for (int i = 0; i < fdnLines; i += 4) {
        const float a = scale * (v[i] + v[i + 2]), b = scale * (v[i + 1] + v[i + 3]);
        const float c = scale * (v[i] - v[i + 2]), d = scale * (v[i + 1] - v[i + 3]);
        v[i] = a + b;
        v[i + 1] = a - b;
        v[i + 2] = c + d;
        v[i + 3] = c - d;
    }
}
} // namespace

void FeedbackDelayNetwork::prepare(const FdnSettings &settings) {
    const double rate = settings.sampleRate;
    auto random = settings.seed * 2654435761u + 1;
    // Distinct prime delays, spread evenly on a logarithmic scale with a little
    // jitter, and shuffled so that neighbours in the matrix differ in length.
    const double ratio = std::log(longest / shortest);
    const double mean = (longest - shortest) / ratio; // mean of the distribution below
    std::vector<std::size_t> used;
    std::size_t memory = 0, allpassMemory = 0;
    totalDelay_ = 0;
    for (int k = 0; k < fdnLines; ++k) {
        const int line = (11 * k + 7) % fdnLines;
        const double jitter = (nextRandom(random) % 1000) / 1000. - .5;
        const double spread = shortest * std::exp(ratio * (k + .5 + .6 * jitter) / fdnLines) / mean;
        const auto total = std::max<std::size_t>(
            64, std::size_t(std::lround(spread * settings.meanDelay * rate)));
        // A fifth of the shorter lines' length would be audible as an echo: 2 to 6 ms.
        std::size_t allpass = std::size_t(std::lround(
            std::clamp(.08 * double(total), 5., rate * (.002 + .004 * k / fdnLines))));
        while (!prime(allpass))
            ++allpass;
        std::size_t delay = total - std::min(allpass, total / 2);
        while (!prime(delay) || std::find(used.begin(), used.end(), delay) != used.end())
            ++delay;
        used.push_back(delay);
        delay_[line] = std::uint32_t(delay);
        allpassDelay_[line] = std::uint32_t(allpass);
        mask_[line] = powerOfTwo(delay + 1) - 1;
        allpassMask_[line] = powerOfTwo(allpass + 1) - 1;
        offset_[line] = std::uint32_t(memory);
        allpassOffset_[line] = std::uint32_t(allpassMemory);
        memory += mask_[line] + 1;
        allpassMemory += allpassMask_[line] + 1;
        totalDelay_ += double(delay + allpass) / rate;
    }
    memory_.assign(memory, 0.f);
    allpassMemory_.assign(allpassMemory, 0.f);

    for (auto &section : sections_)
        section = {};
    for (int line = 0; line < fdnLines; ++line) {
        const double seconds = double(delay_[line] + allpassDelay_[line]) / rate;
        BandArray target{};
        for (int b = 0; b < bandCount; ++b)
            target[b] = std::pow(10., -3 * seconds / settings.rt60[b]);
        auto design = designBandFilter(target, rate);
        double peak = bandFilterPeak(design, rate);
        constexpr double limit = .99995;
        if (peak > limit) {
            design.gain *= limit / peak;
            peak = limit;
        }
        peak_[line] = peak;
        gain_.v[line] = float(design.gain);
        for (int s = 0; s < shelfCount; ++s) {
            const auto &c = design.sections[s]; // identity beyond sectionCount
            auto &section = sections_[s];
            section.b0.v[line] = float(c.b0);
            section.b1.v[line] = float(c.b1);
            section.b2.v[line] = float(c.b2);
            section.a1.v[line] = float(c.a1);
            section.a2.v[line] = float(c.a2);
        }
        sign_.v[line] = nextRandom(random) & 1 ? 1.f : -1.f;
        // Two orthogonal unit vectors: random signs, and the same signs times a
        // Hadamard row.
        const double first = (nextRandom(random) & 1 ? 1. : -1.) / std::sqrt(double(fdnLines));
        inputLeft_.v[line] = float(first);
        inputRight_.v[line] = float(first * parity(unsigned(line) & 19u));
    }
    // Zone vectors: random signs of the zone, its orthogonal partner (as above),
    // plus a lean towards the first pass to the output on the zone's side: the
    // lines that reach that output through the next Hadamard product.
    zoneInput_.assign(2 * settings.zonePans.size(), Lines{});
    for (std::size_t z = 0; z < settings.zonePans.size(); ++z) {
        auto state = (settings.seed + 977u * std::uint32_t(z + 1)) * 2654435761u + 7;
        const double lean = .5 * std::clamp(settings.zonePans[z], -1., 1.);
        for (int end = 0; end < 2; ++end) {
            double v[fdnLines], norm = 0;
            for (int line = 0; line < fdnLines; ++line) {
                const double random = nextRandom(state) & 1 ? 1. : -1.;
                const double partner = end ? parity(unsigned(line) & 19u) : 1.;
                const double towards = sign_.v[line] * (parity(unsigned(line) & unsigned(outputRow[0])) -
                                                        parity(unsigned(line) & unsigned(outputRow[1])));
                v[line] = random * partner + lean * towards / std::sqrt(2.);
                norm += v[line] * v[line];
            }
            for (int line = 0; line < fdnLines; ++line)
                zoneInput_[2 * z + std::size_t(end)].v[line] = float(v[line] / std::sqrt(norm));
        }
    }
    // A unit impulse spreads evenly over the total delay D and decays with T:
    // each output receives T / (6 ln 10 D) of its energy.
    BandArray level{};
    for (int b = 0; b < bandCount; ++b)
        level[b] = std::sqrt(settings.energy[b] * 13.815510557964274 * totalDelay_ /
                             settings.rt60[b]);
    const auto design = designBandFilter(level, rate);
    for (auto &filter : output_)
        filter.load(design);
    reset();
}

void FeedbackDelayNetwork::reset() noexcept {
    std::fill(memory_.begin(), memory_.end(), 0.f);
    std::fill(allpassMemory_.begin(), allpassMemory_.end(), 0.f);
    for (auto &section : sections_)
        section.z1 = section.z2 = {};
    for (auto &filter : output_)
        filter.reset();
    position_ = 0;
}

void FeedbackDelayNetwork::process(const float *left, const float *right, float *outLeft,
                                   float *outRight, int frames) noexcept {
    run(frames, outLeft, outRight, [&](int n, float *x) noexcept {
        const auto l = Float4::all(left[n]), r = Float4::all(right[n]);
        for (int i = 0; i < fdnLines; i += 4)
            (Float4::load(x + i) + l * Float4::load(inputLeft_.v + i) +
             r * Float4::load(inputRight_.v + i))
                .store(x + i);
    });
}

void FeedbackDelayNetwork::processZones(const float (*left)[fdnMaximumFrames],
                                        const float (*right)[fdnMaximumFrames], const bool *active,
                                        int zones, const float *gain, int offset, float *outLeft,
                                        float *outRight, int frames) noexcept {
    zones = std::min(zones, zoneCount());
    run(frames, outLeft, outRight, [&](int n, float *x) noexcept {
        for (int z = 0; z < zones; ++z) {
            if (!active[z])
                continue;
            const auto l = Float4::all(gain[n] * left[z][offset + n]),
                       r = Float4::all(gain[n] * right[z][offset + n]);
            const float *a = zoneInput_[std::size_t(2 * z)].v,
                        *b = zoneInput_[std::size_t(2 * z + 1)].v;
            for (int i = 0; i < fdnLines; i += 4)
                (Float4::load(x + i) + l * Float4::load(a + i) + r * Float4::load(b + i))
                    .store(x + i);
        }
    });
}

template <class Inject>
void FeedbackDelayNetwork::run(int frames, float *outLeft, float *outRight,
                               Inject inject) noexcept {
    float *const memory = memory_.data(), *const allpassMemory = allpassMemory_.data();
    const auto g = Float4::all(allpassGain);
    for (int n = 0; n < frames; ++n) {
        alignas(16) float x[fdnLines], stored[fdnLines], fed[fdnLines];
        const std::uint32_t at = position_++;
        for (int i = 0; i < fdnLines; ++i) {
            x[i] = memory[offset_[i] + ((at - delay_[i]) & mask_[i])];
            stored[i] = allpassMemory[allpassOffset_[i] + ((at - allpassDelay_[i]) & allpassMask_[i])];
        }
        // Four lines at a time: all-pass, attenuation (transposed direct form II), sign.
        for (int i = 0; i < fdnLines; i += 4) {
            const auto old = Float4::load(stored + i);
            const auto in = Float4::load(x + i) + g * old;
            in.store(fed + i);
            auto v = (old - g * in) * Float4::load(gain_.v + i);
            for (auto &s : sections_) {
                const auto y = Float4::load(s.b0.v + i) * v + Float4::load(s.z1.v + i);
                (Float4::load(s.b1.v + i) * v - Float4::load(s.a1.v + i) * y +
                 Float4::load(s.z2.v + i))
                    .store(s.z1.v + i);
                (Float4::load(s.b2.v + i) * v - Float4::load(s.a2.v + i) * y).store(s.z2.v + i);
                v = y;
            }
            (v * Float4::load(sign_.v + i)).store(x + i);
        }
        hadamard(x);
        outLeft[n] += float(output_[0].tick(x[outputRow[0]]));
        outRight[n] += float(output_[1].tick(x[outputRow[1]]));
        inject(n, x);
        for (int i = 0; i < fdnLines; ++i) {
            allpassMemory[allpassOffset_[i] + (at & allpassMask_[i])] = fed[i];
            memory[offset_[i] + (at & mask_[i])] = x[i];
        }
    }
}

} // namespace organ::reverb
