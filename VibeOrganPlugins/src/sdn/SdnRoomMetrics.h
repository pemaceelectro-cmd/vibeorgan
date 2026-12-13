#pragma once
// Offline room-acoustic analysis of impulse responses (never real-time):
// octave-band energy decay curves and the ISO 3382-1 parameters EDT, T20, T30,
// C80 and D50; normalised echo density (Abel and Huang) and a mixing-time
// estimate; interaural cross-correlation of the two microphones; a two-slope
// fit of the decay for coupled volumes. Also Barron's revised theory of the
// direct, early and late energies, used as the calibration target.
// See docs/SDN_ACOUSTIC_RESEARCH.md for the definitions and sources.
#include "SdnBands.h"
#include <vector>

namespace organ::sdn {

// Least-squares line through the decay curve (dB against seconds) between two
// levels below its start. seconds = -60 / slope.
struct SdnRegression {
    bool valid = false;
    double seconds = 0, slope = 0, intercept = 0, r2 = 0;
    // Non-linearity xi = 1000 (1 - r^2), per mille: the formula commonly quoted for
    // the non-linearity measure of ISO 3382-2 Annex B (standard text not checked).
    double nonLinearity = 0;
};

// Two independent lines on either side of the best breakpoint, from -10 dB
// (past the direct sound and early reflections) to the usable end of the decay.
// `detected` when the later slope is at least 15 %
// longer and the two lines halve the squared residual of a single line.
struct SdnMultiSlope {
    bool evaluated = false, detected = false;
    double earlySeconds = 0, lateSeconds = 0, breakDb = 0;
    double singleResidual = 0, doubleResidual = 0;
};

struct SdnBandMetrics {
    // Level of the decay curve at the end of the response (truncation), dB
    // below its start; it bounds the usable decay range.
    double dynamicRangeDb = 0;
    SdnRegression edt, t20, t30; // 0..-10, -5..-25, -5..-35 dB
    double c80 = 0, d50 = 0;   // dB, fraction
    SdnMultiSlope multiSlope;
};

struct SdnImpulseMetrics {
    std::size_t onset = 0; // sample of the direct sound (first sample within 20 dB of the peak)
    std::array<SdnBandMetrics, sdnBandCount> bands;
    SdnBandMetrics broadband;
    // Normalised echo density, 20 ms Hann window, every millisecond after the
    // onset; mixingTime: first time it reaches 1 (seconds after the onset,
    // negative if never), with the maximum reached.
    std::vector<double> echoDensity;
    double mixingTime = -1, echoDensityMaximum = 0;
    // Normalised cross-correlation of the two microphones, broadband: at zero
    // lag and the largest magnitude within +-1 ms, over 0..80 ms and after 80 ms.
    double earlyCorrelation = 0, earlyCorrelationMaximum = 0;
    double lateCorrelation = 0, lateCorrelationMaximum = 0;
    double peak = 0, energy = 0; // largest sample magnitude; sum of squares, both microphones
};

// Two cascaded RBJ band-pass sections (one octave), as in measureBandDecay.
std::vector<double> sdnOctaveBand(const std::vector<double> &response, double sampleRate,
                                  double centre);

// Analyse a two-microphone impulse response. The two energies are summed
// (spatial average of the pair). onset < 0 detects the direct sound.
SdnImpulseMetrics analyseImpulseResponse(const std::vector<double> &left,
                                         const std::vector<double> &right, double sampleRate,
                                         long onset = -1);

// Bass ratio (T125 + T250) / (T500 + T1000) and treble ratio
// (T2000 + T4000) / (T500 + T1000) of an eight-band array (63 Hz first).
double sdnBassRatio(const SdnBandArray &t) noexcept;
double sdnTrebleRatio(const SdnBandArray &t) noexcept;

// Barron's revised theory (Barron and Lee 1988; Barron 2015, equations 9-10),
// energies relative to the direct sound at 10 m: d = 100 / r^2,
// er = 31200 T / V e^(-0.04 r / T) (1 - e^(-1.11 / T)),
// l = 31200 T / V e^(-0.04 r / T) e^(-1.11 / T); C80 = 10 log((d + er) / l).
struct SdnBarronEnergies {
    double direct = 0, early = 0, late = 0;
    double c80() const noexcept;
    double strength() const noexcept; // G = 10 log(d + er + l)
};
SdnBarronEnergies barronEnergies(double distance, double reverberationTime, double volume) noexcept;

} // namespace organ::sdn
