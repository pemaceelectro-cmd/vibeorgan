#pragma once
// The eight octave bands shared by SDN absorption, decay fitting and output gains.
// They match the room's RT60 and band-gain parameters (63 Hz to 8 kHz).
#include <array>

namespace organ::sdn {

inline constexpr int sdnBandCount = 8;
using SdnBandArray = std::array<double, sdnBandCount>;

// Exact octave centres 1000 * 2^(b - 4); nominally 63, 125, ..., 8000 Hz.
inline constexpr SdnBandArray sdnBandCentres{62.5, 125, 250, 500, 1000, 2000, 4000, 8000};

// Geometric mean of two adjacent centres: the crossover of shelf `index` (0..6).
inline constexpr double sdnBandCrossover(int index) noexcept {
    return sdnBandCentres[index] * 1.4142135623730951;
}

inline constexpr SdnBandArray uniformBands(double value) noexcept {
    return {value, value, value, value, value, value, value, value};
}

} // namespace organ::sdn
