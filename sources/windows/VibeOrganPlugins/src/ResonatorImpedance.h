#pragma once
// Characteristic impedance of a flue pipe resonator (docs/jet_drive/05_RESONATOR_IMPEDANCE.md).
// Prepared off the audio thread by the compiler (PipeCompiler.cpp): no geometry is computed
// per sample.
#include <cmath>

namespace organ {
// Air of the physical pipe model, at about 20 degrees C: the values of the jet drive
// (PipeCompiler.cpp, namespace jet) and of the bore delays and losses (343 m/s).
namespace air {
inline constexpr double density = 1.2;    // rho, kg/m^3
inline constexpr double soundSpeed = 343; // c, m/s
} // namespace air

// Plane-wave characteristic impedance Zc = rho c / S of the resonator and its inverse
// Yc = 1 / Zc, in acoustic units (Zc in Pa s/m^3, Yc in m^3/(Pa s)). It belongs to one
// cross-section of the bore. It is not the input impedance of the resonator, which depends
// on the frequency, the length and the end conditions.
struct ResonatorImpedance {
    // False for a reed pipe (its model is not concerned) or an invalid radius.
    bool valid = false;
    // Stopped pipe (closed top). The impedance of the cross-sections does not depend on it.
    bool closed = false;
    // Inner radius (m) at the mouth and at the top of the bore (open end or stopper):
    // boreDiameter / 2, and that radius times boreTaper.
    double radius = 0, outletRadius = 0;
    // Inner cross-sections pi r^2 (m^2).
    double area = 0, outletArea = 0;
    double rho = air::density, c = air::soundSpeed;
    // At the mouth: the impedance the jet and the mouth flow meet.
    double zc = 0, yc = 0;
    // At the top of the bore.
    double outletZc = 0, outletYc = 0;
    // Local approximation of a tapered bore. The model has no conical propagation: the radius
    // grows linearly from the mouth to the top, and the length average of 1 / S(x) is then
    // exactly 1 / (pi r0 r1). meanZc = rho c / (pi r0 r1), the geometric mean of the two ends.
    // Equal to zc for a cylinder.
    double meanZc = 0, meanYc = 0;
};

// Zc and Yc of a bore of the given radii (m). Invalid unless both radii are finite and
// positive.
inline ResonatorImpedance resonatorImpedance(double radius, double outletRadius,
                                             bool closed) noexcept {
    ResonatorImpedance z;
    z.closed = closed;
    if (!(std::isfinite(radius) && std::isfinite(outletRadius) && radius > 0 &&
          outletRadius > 0))
        return z;
    constexpr double pi = 3.14159265358979323846;
    z.valid = true;
    z.radius = radius;
    z.outletRadius = outletRadius;
    z.area = pi * radius * radius;
    z.outletArea = pi * outletRadius * outletRadius;
    const double rc = z.rho * z.c;
    z.zc = rc / z.area;
    z.yc = z.area / rc;
    z.outletZc = rc / z.outletArea;
    z.outletYc = z.outletArea / rc;
    z.meanZc = rc / (pi * radius * outletRadius);
    z.meanYc = pi * radius * outletRadius / rc;
    return z;
}
} // namespace organ
