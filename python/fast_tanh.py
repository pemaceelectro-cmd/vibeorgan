"""Scalar rational tanh, shared numerically with sources/windows/VibeOrganPlugins/src/FastTanh.h."""
import math
from numba import njit

# Rational approximation shared with C++ (FastTanh.h).
# Keep coefficients and thresholds synchronised between both engines.
@njit(cache=True, inline="always")
def fast_tanh(x):
    a = abs(x)
    if a >= 12.0:
        return math.copysign(1.0, x)
    z = a * a
    if a <= 1.0:
        return x * ((0.00202020202020202 * z + 0.12121212121212122) * z + 1.0) / (((9.62000962000962e-05 * z + 0.020202020202020204) * z + 0.45454545454545453) * z + 1.0)
    numerator = ((((((1.264885555749117e-13 * z + 5.179706350792634e-10) * z + 3.2286836253274086e-07) * z + 6.625258799171843e-05) * z + 0.0052173913043478265) * z + 0.14666666666666667) * z + 1.0)
    denominator = ((((((1.1510458557316966e-11 * z + 1.5193805295658393e-08) * z + 5.230467473030402e-06) * z + 0.0006625258799171842) * z + 0.03188405797101449) * z + 0.48) * z + 1.0)
    y = a * numerator / denominator
    return math.copysign(1.0 if y > 1.0 else y, x)
