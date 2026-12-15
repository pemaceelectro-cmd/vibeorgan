#pragma once
#include <cmath>
namespace organ {
// Lambert continued fraction, 13 terms, evaluated as a rational polynomial.
// Clamp the positive overshoot to preserve bounded monotone saturation.
inline double fastTanh(double x) noexcept {
    const double a = std::abs(x);
    if (a >= 12.0)
        return std::copysign(1.0, x);
    const double z = a * a;
    if (a <= 1.0)
        return x * ((0.00202020202020202 * z + 0.12121212121212122) * z + 1.0) /
               (((9.62000962000962e-05 * z + 0.020202020202020204) * z + 0.45454545454545453) * z +
                1.0);
    const double numerator =
        ((((((1.264885555749117e-13 * z + 5.179706350792634e-10) * z + 3.2286836253274086e-07) * z +
            6.625258799171843e-05) *
               z +
           0.0052173913043478265) *
              z +
          0.14666666666666667) *
             z +
         1.0);
    const double denominator =
        ((((((1.1510458557316966e-11 * z + 1.5193805295658393e-08) * z + 5.230467473030402e-06) *
                z +
            0.0006625258799171842) *
               z +
           0.03188405797101449) *
              z +
          0.48) *
             z +
         1.0);
    const double y = a * numerator / denominator;
    return std::copysign(y > 1.0 ? 1.0 : y, x);
}
} // namespace organ
