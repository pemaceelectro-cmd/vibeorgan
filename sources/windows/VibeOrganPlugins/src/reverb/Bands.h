#pragma once
// The eight octave bands shared by the late network absorption and output gains.
// They match the room's RT60 and band-gain parameters (63 Hz to 8 kHz).
#include <array>

namespace organ::reverb {

inline constexpr int bandCount = 8;
using BandArray = std::array<double, bandCount>;

// Exact octave centres 1000 * 2^(b - 4); nominally 63, 125, ..., 8000 Hz.
inline constexpr BandArray bandCentres{62.5, 125, 250, 500, 1000, 2000, 4000, 8000};

// Geometric mean of two adjacent centres: the crossover of shelf `index` (0..6).
inline constexpr double bandCrossover(int index) noexcept {
    return bandCentres[index] * 1.4142135623730951;
}

inline constexpr BandArray uniformBands(double value) noexcept {
    return {value, value, value, value, value, value, value, value};
}

} // namespace organ::reverb
