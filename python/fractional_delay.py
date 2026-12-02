"""Shared fourth-order Lagrange fractional delay coefficients."""
import numpy as np
from numba import njit

# Prepare the integer index and five Lagrange weights; delay is in samples.
@njit(cache=True, inline='always')
def delay_coefficients(delay, size):
    d = min(max(delay, 2.0), size-5.0)
    k = int(d)-2
    t = d-k
    c = np.empty(5, dtype=np.float64)
    for i in range(5):
        c[i] = 1.0
        for j in range(5):
            if i != j:
                c[i] *= (t-j)/(i-j)
    return k, c

