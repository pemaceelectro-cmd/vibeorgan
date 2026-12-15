#pragma once
#include <array>
#include <vector>
namespace organ::design {
using Biquad = std::array<double, 6>;
using Sos = std::vector<Biquad>;
inline constexpr double pi = 3.1415926535897932384626433832795;
// Butterworth analog prototype, prewarping and bilinear transform.
Sos butter(int order, double low, double high, double fs); // low=0: LP; high=0: HP; otherwise BP
Biquad peak(double frequency, double q, double fs);
}
