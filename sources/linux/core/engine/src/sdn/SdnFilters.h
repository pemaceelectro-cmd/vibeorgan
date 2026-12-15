#pragma once
// Eight-band magnitude filters for the SDN: a broadband gain followed by seven
// second-order low shelves (RBJ, slope 1) at the crossovers between octave
// bands. The shelf gains are solved by Newton iteration so the cascade meets
// the eight band targets exactly at the band centres; the complete response is
// then checked on a dense grid. Design runs when the network is prepared;
// only SdnBiquad::tick and SdnBandFilter::tick run per sample.
#include "SdnBands.h"
#include <array>
#include <complex>

namespace organ::sdn {

struct SdnBiquadCoefficients {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; // a0 normalised to 1
};

// Transposed direct form II.
struct SdnBiquad {
    SdnBiquadCoefficients c;
    double z1 = 0, z2 = 0;
    double tick(double x) noexcept {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
    void reset() noexcept { z1 = z2 = 0; }
};

// Low shelf: gain 10^(gainDb / 20) at DC, unity at Nyquist.
SdnBiquadCoefficients designLowShelf(double frequency, double gainDb, double sampleRate) noexcept;
std::complex<double> biquadResponse(const SdnBiquadCoefficients &c, double omega) noexcept;
// Both poles strictly inside the unit circle (stability triangle with margin).
bool biquadStable(const SdnBiquadCoefficients &c) noexcept;

inline constexpr int sdnShelfCount = sdnBandCount - 1;

struct SdnBandFilterDesign {
    double gain = 1;
    int sectionCount = 0; // shelves of exactly 0 dB are dropped
    std::array<SdnBiquadCoefficients, sdnShelfCount> sections{};
};

// Targets are linear amplitudes per band (clamped to 1e-6..16). Shelf gains are
// limited to +-30 dB. Returns the design; the band error is in `maximumErrorDb`.
SdnBandFilterDesign designBandFilter(const SdnBandArray &bandGains, double sampleRate,
                                     double *maximumErrorDb = nullptr);
double bandFilterMagnitude(const SdnBandFilterDesign &design, double omega) noexcept;
// Maximum magnitude over DC, Nyquist and 512 log-spaced frequencies from 10 Hz.
double bandFilterPeak(const SdnBandFilterDesign &design, double sampleRate) noexcept;
bool bandFilterStable(const SdnBandFilterDesign &design) noexcept;

struct SdnBandFilter {
    double gain = 1;
    int sectionCount = 0;
    std::array<SdnBiquad, sdnShelfCount> sections{};
    void load(const SdnBandFilterDesign &design) noexcept;
    double tick(double x) noexcept {
        x *= gain;
        for (int s = 0; s < sectionCount; ++s)
            x = sections[s].tick(x);
        return x;
    }
    void reset() noexcept {
        for (auto &s : sections)
            s.reset();
    }
};

} // namespace organ::sdn
