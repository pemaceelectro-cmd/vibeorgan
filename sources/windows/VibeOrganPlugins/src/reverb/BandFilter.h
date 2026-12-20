#pragma once
// Eight-band magnitude filters for the late reverberation: a broadband gain followed by seven
// second-order low shelves (RBJ, slope 1) at the crossovers between octave
// bands. The shelf gains are solved by Newton iteration so the cascade meets
// the eight band targets exactly at the band centres; the complete response is
// then checked on a dense grid. Design runs when the network is prepared;
// only Biquad::tick and BandFilter::tick run per sample.
#include "Bands.h"
#include <array>
#include <complex>

namespace organ::reverb {

struct BiquadCoefficients {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; // a0 normalised to 1
};

// Transposed direct form II.
struct Biquad {
    BiquadCoefficients c;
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
BiquadCoefficients designLowShelf(double frequency, double gainDb, double sampleRate) noexcept;
std::complex<double> biquadResponse(const BiquadCoefficients &c, double omega) noexcept;
// Both poles strictly inside the unit circle (stability triangle with margin).
bool biquadStable(const BiquadCoefficients &c) noexcept;

inline constexpr int shelfCount = bandCount - 1;

struct BandFilterDesign {
    double gain = 1;
    int sectionCount = 0; // shelves of exactly 0 dB are dropped
    std::array<BiquadCoefficients, shelfCount> sections{};
};

// Targets are linear amplitudes per band (clamped to 1e-6..16). Shelf gains are
// limited to +-30 dB. Returns the design; the band error is in `maximumErrorDb`.
BandFilterDesign designBandFilter(const BandArray &bandGains, double sampleRate,
                                     double *maximumErrorDb = nullptr);
double bandFilterMagnitude(const BandFilterDesign &design, double omega) noexcept;
// Maximum magnitude over DC, Nyquist and 512 log-spaced frequencies from 10 Hz.
double bandFilterPeak(const BandFilterDesign &design, double sampleRate) noexcept;
bool bandFilterStable(const BandFilterDesign &design) noexcept;

struct BandFilter {
    double gain = 1;
    int sectionCount = 0;
    std::array<Biquad, shelfCount> sections{};
    void load(const BandFilterDesign &design) noexcept;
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

} // namespace organ::reverb
