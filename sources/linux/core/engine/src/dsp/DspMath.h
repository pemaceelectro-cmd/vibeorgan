#pragma once
// Shared mathematical constants and operations.
#include <algorithm>

namespace organ::detail {

inline constexpr double pi = 3.14159265358979323846;
inline double bound(double x, double lo, double hi) {
    return std::clamp(x, lo, hi);
}

} // namespace organ::detail
