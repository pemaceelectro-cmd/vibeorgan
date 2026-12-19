"""Shared fourth-order Lagrange fractional delay coefficients."""
import numpy as np
from numba import njit

# In place, for a delay that moves while the pipe sounds.
@njit(cache=True)
def set_delay(c, delay, size):
    d = min(max(delay, 2.0), size-5.0)
    k = int(d)-2
    t = d-k
    for i in range(5):
        c[i] = 1.0
        for j in range(5):
            if i != j:
                c[i] *= (t-j)/(i-j)
    return k


# Prepare the integer index and five Lagrange weights; delay is in samples.
@njit(cache=True, inline='always')
def delay_coefficients(delay, size):
    c = np.empty(5, dtype=np.float64)
    return set_delay(c, delay, size), c
