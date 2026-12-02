"""Run from the python directory: python -m pytest tests/test_fast_tanh.py."""
import math
import numpy as np
from numba import njit
from fast_tanh import fast_tanh

@njit
def evaluate(x):
    out = np.empty_like(x)
    for i in range(len(x)):
        out[i] = fast_tanh(x[i])
    return out

def test_approximation():
    x = np.linspace(-20., 20., 400001)
    y = evaluate(x)
    assert np.max(np.abs(y - np.tanh(x))) < 3.5e-8
    assert np.all(np.diff(y) >= -1e-14)
    assert np.max(np.abs(y + evaluate(-x))) == 0
    assert np.max(np.abs(y)) <= 1
    assert math.isnan(fast_tanh(float('nan')))
    assert math.copysign(1., fast_tanh(-0.)) == -1.
