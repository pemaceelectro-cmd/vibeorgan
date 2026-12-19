#pragma once
#include <algorithm>
#include <cmath>
namespace organ::detail {
// Physical wind system of one reservoir: blower, weighted bellows with a
// curtain valve, wind trunk and windchest (docs/upgrade/WIND_SUPPLY_MODEL.md).
// Pressures are relative to the nominal pressure P0 and flows to the capacity
// flow Qc, the flow of capacity_cm2 of aperture at P0. The geometry is
// converted to time constants once, in prepare().
struct Bellows {
    // Geometry, as in the JSON document.
    double volumeL = 3000., plateAreaM2 = 2.5, damping = .2, trunkLengthM = 1.5, trunkDiameterCm = 40.,
           chestVolumeL = 1000.;
    // Plate travel (m) between the closed valve and its full opening.
    static constexpr double Travel = .05, Gravity = 9.81, Density = 1.2, Bulk = 1.4e5, Discharge = .61;
    // Blower pressure (relative) and full-valve flow (relative to Qc).
    static constexpr double Head = 1.6, ValveFlow = 2.;
    // Time constants of the pallets (load ramp) and of the trunk's AC losses.
    static constexpr double PalletSeconds = .015, LossSeconds = .04, LossDamping = .35;
    // Normalized coefficients.
    double dt = 0., gain = 0., alpha = 0., beta = 0., plateDamping = 0., droop = 0., inertance = 1., compliance = 1.,
           quadratic = 0., acLoss = 0., ramp = 0., loss = 0.;
    // State: plate position (0 = valve closed, -1 = fully open) and velocity,
    // reservoir pressure, trunk flow and its slow part, chest pressure, ramped load.
    double y = 0., v = 0., reservoir = 1., flow = 0., slowFlow = 0., chest = 1., demand = 0.;

    void prepare(double rate, double nominalPa, double capacityCm2, double droopValue) noexcept {
        dt = 1. / rate;
        droop = droopValue;
        const double flowCapacity = Discharge * capacityCm2 * 1e-4 * std::sqrt(2. * nominalPa / Density);
        // Plate: v' = K (p - 1 - droop y) - D v; the weight sets P0, the springs the droop.
        gain = Gravity / Travel;
        // Seconds of capacity flow stored by the plate travel.
        beta = plateAreaM2 * Travel / flowCapacity;
        // Gas spring of the reservoir air under the plate.
        const double springSquared = Gravity * Bulk * plateAreaM2 / (volumeL * 1e-3 * nominalPa);
        alpha = springSquared / (gain * beta);
        // Regulator loop (plate, gas, valve gain ValveFlow): the Routh bound
        // D (droop + alpha beta) > ValveFlow alpha, kept with a margin of 2.
        plateDamping = std::max(2. * damping * std::sqrt(springSquared + gain * droop),
                                2. * ValveFlow * alpha / (droop + alpha * beta));
        const double radius = trunkDiameterCm * .005, section = 3.14159265358979323846 * radius * radius;
        inertance = Density * trunkLengthM / section * flowCapacity / nominalPa;
        compliance = chestVolumeL * 1e-3 * nominalPa / (Bulk * flowCapacity);
        // Characteristic impedance of trunk and chest bounded to 0.6: a pallet
        // closing on a long, narrow trunk cannot hammer the chest without limit.
        compliance = std::max(compliance, inertance / .36);
        quadratic = .5 * Density / (section * section) * flowCapacity * flowCapacity / nominalPa;
        acLoss = 2. * LossDamping * std::sqrt(inertance / compliance);
        ramp = -std::expm1(-dt / PalletSeconds);
        loss = -std::expm1(-dt / LossSeconds);
    }
    // loadRatio: held aperture divided by capacity_cm2. Returns the chest pressure.
    double tick(double loadRatio) noexcept {
        demand += ramp * (loadRatio - demand);
        const double opening = std::clamp(-y, 0., 1.);
        const double supply = ValveFlow * opening * std::sqrt(std::max(0., Head - reservoir) / (Head - 1.));
        const double drawn = demand * std::sqrt(std::max(0., chest));
        v += dt * (gain * (reservoir - 1. - droop * y) - plateDamping * v);
        y += dt * v;
        // Plate on its top stop (the relief valve vents) or on the floor.
        const bool top = y >= .5;
        if (top) { y = .5; v = std::min(v, 0.); }
        else if (y <= -3.) { y = -3.; v = std::max(v, 0.); }
        slowFlow += loss * (flow - slowFlow);
        flow += dt * (reservoir - chest - quadratic * std::abs(flow) * flow - acLoss * (flow - slowFlow)) / inertance;
        reservoir = std::max(0., reservoir + dt * alpha * (supply - flow - beta * v));
        if (top) reservoir = std::min(reservoir, 1. + .5 * droop + .02);
        chest = std::max(0., chest + dt * (flow - drawn) / compliance);
        return chest;
    }
    void reset() noexcept { y = v = flow = slowFlow = demand = 0.; reservoir = chest = 1.; }
};

// Load is estimated effective aperture in cm²; pressure is relative to the
// configured nominal pressure. Without bellows a lumped, quasi-static
// first-order regulator restores the reservoir towards the load-dependent
// equilibrium; with bellows the physical model above is used.
struct WindSupply {
    double nominalPa = 750., capacity = 40., droop = .04, recovery = .18;
    double load = 0., pressure = 1., coefficient = 0., flowScale = 1.;
    bool physical = false;
    Bellows bellows{};
    void prepare(double rate) noexcept {
        coefficient = -std::expm1(-1. / (rate * recovery));
        flowScale = std::sqrt(nominalPa / 750.);
        if (physical) bellows.prepare(rate, nominalPa, capacity, droop);
    }
    double tick() noexcept {
        if (physical) return pressure = bellows.tick(load / capacity);
        const double flow = load * flowScale * (.5 + .5 * pressure);
        const double target = 1. - std::min(.15, droop * flow / (capacity + flow));
        pressure += coefficient * (target - pressure);
        return pressure;
    }
    void reset() noexcept { load = 0.; pressure = 1.; bellows.reset(); }
};
}
