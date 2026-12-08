#pragma once
#include <algorithm>
#include <cmath>
namespace organ::detail {
// Lumped, quasi-static flow model. Load is estimated effective aperture in cm²;
// pressure is relative to the configured nominal pressure. A first-order
// regulator restores the reservoir towards the load-dependent equilibrium.
struct WindSupply {
    double nominalPa = 750., capacity = 40., droop = .04, recovery = .18;
    double load = 0., pressure = 1., coefficient = 0., flowScale = 1.;
    void prepare(double rate) noexcept { coefficient = -std::expm1(-1. / (rate * recovery)); flowScale = std::sqrt(nominalPa / 750.); }
    double tick() noexcept {
        const double flow = load * flowScale * (.5 + .5 * pressure);
        const double target = 1. - std::min(.15, droop * flow / (capacity + flow));
        pressure += coefficient * (target - pressure);
        return pressure;
    }
    void reset() noexcept { load = 0.; pressure = 1.; }
};
}
