#pragma once
// One 32-line feedback delay network with a frequency-dependent decay.
//
// Once per sample: 32 delays -> a short all-pass in every line -> an eight-band
// attenuation filter per line -> random signs and a 32 x 32 Hadamard matrix ->
// back into the delays with the two inputs. The outputs are two rows of the
// Hadamard product, hence orthogonal: left and right are decorrelated.
//
// Every zone of the organ has its own pair of input vectors (seeded by the zone,
// leaning towards the output on the zone's side): two zones excite different
// combinations of lines, so their tails are uncorrelated and the first passes
// keep a trace of where the sound came from. All input vectors have unit norm,
// so every zone puts the same energy in the network.
//
// The matrix is orthogonal and constant, the all-passes are lossless and every
// attenuation filter stays below 1 over the complete frequency range, so the
// network is stable. It is not modulated: a moving matrix or moving delays make
// held organ notes fluctuate by 5 to 6 dB, against less than 2 dB here.
//
// prepare() designs and allocates. process() and reset() never allocate.
// Filters run in single precision, four lines at a time (Float4.h).
#include "BandFilter.h"
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace organ::reverb {

inline constexpr int fdnLines = 32;

struct FdnSettings {
    double sampleRate = 48000;
    BandArray rt60 = uniformBands(2);
    // Energy of the impulse response of one input at each output, per band,
    // relative to white noise of the same energy.
    BandArray energy = uniformBands(1);
    double meanDelay = .05; // seconds
    std::uint32_t seed = 1; // delays and signs
    // Lateral position of each zone, -1 (right) to 1 (left), from its direct sound.
    std::vector<double> zonePans;
};
inline constexpr int fdnMaximumFrames = 64;

class FeedbackDelayNetwork {
public:
    void prepare(const FdnSettings &settings);
    void reset() noexcept;
    // Adds `frames` stereo samples to the outputs.
    void process(const float *left, const float *right, float *outLeft, float *outRight,
                 int frames) noexcept;
    // Per-zone inputs: samples [offset, offset + frames) of left[z] and right[z],
    // times gain[i], enter on the vectors of zone z. `active[z]` false skips a
    // zone whose input is zero over these samples.
    void processZones(const float (*left)[fdnMaximumFrames], const float (*right)[fdnMaximumFrames],
                      const bool *active, int zones, const float *gain, int offset,
                      float *outLeft, float *outRight, int frames) noexcept;
    int zoneCount() const noexcept { return int(zoneInput_.size() / 2); }
    // Input vector of one end (0 left, 1 right) of a zone, for the tests.
    const float *zoneInput(int zone, int end) const noexcept {
        return zoneInput_[std::size_t(2 * zone + end)].v;
    }

    double totalDelay() const noexcept { return totalDelay_; } // seconds, all lines
    // Longest line, all-pass included, in samples.
    std::size_t longestLine() const noexcept {
        std::size_t longest = 0;
        for (int i = 0; i < fdnLines; ++i)
            longest = std::max<std::size_t>(longest, delay_[i] + allpassDelay_[i]);
        return longest;
    }
    // The output filter of one channel, at rest.
    BandFilter outputFilter() const noexcept {
        auto filter = output_[0];
        filter.reset();
        return filter;
    }
    std::size_t delay(int line) const noexcept { return delay_[line]; }
    double peakGain(int line) const noexcept { return peak_[line]; }

private:
    struct alignas(32) Lines {
        float v[fdnLines]{};
    };
    struct Section {
        Lines b0, b1, b2, a1, a2, z1, z2;
    };
    template <class Inject>
    void run(int frames, float *outLeft, float *outRight, Inject inject) noexcept;
    std::array<Section, shelfCount> sections_;
    std::vector<Lines> zoneInput_; // left end, right end of each zone
    Lines gain_, inputLeft_, inputRight_, sign_;
    std::array<std::uint32_t, fdnLines> delay_{}, allpassDelay_{}, offset_{}, allpassOffset_{},
        mask_{}, allpassMask_{};
    std::array<double, fdnLines> peak_{};
    std::vector<float> memory_, allpassMemory_;
    std::array<BandFilter, 2> output_;
    std::uint32_t position_ = 0;
    double totalDelay_ = 0;
};

} // namespace organ::reverb
