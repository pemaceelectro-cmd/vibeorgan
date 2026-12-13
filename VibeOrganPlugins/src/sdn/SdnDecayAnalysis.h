#pragma once
// Decay measurement used to refine the SDN decay fit when the network is
// prepared (never in the audio callback).
#include <vector>

namespace organ::sdn {

// Octave-band T20 of an impulse response: two cascaded RBJ band-pass sections
// (one octave), Schroeder backward integration, least-squares slope between
// -5 and -25 dB, extrapolated to 60 dB. Returns 0 if the band holds no energy.
double measureBandDecay(const std::vector<double> &response, double sampleRate, double centre);

} // namespace organ::sdn
