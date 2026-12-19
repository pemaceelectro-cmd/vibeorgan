"""Compiled control and accumulation kernels; no fastmath for DSP stability."""
import math
import numpy as np
from numba import njit

@njit(cache=True, nogil=True)
def accumulate(dst, src, gain):
    for i in range(len(src)):
        v = src[i]
        if not math.isfinite(v):
            raise FloatingPointError('Non-finite pipe output')
        dst[i] += v*gain

@njit(cache=True, nogil=True)
def accumulate_stereo(mid, side, src, mid_gain, side_gain):
    for i, value in enumerate(src):
        if not math.isfinite(value):
            raise FloatingPointError('Non-finite pipe output')
        mid[i] += value*mid_gain
        side[i] += value*side_gain


@njit(cache=True, nogil=True)
def pcm24(samples, scale, dither):
    out = np.empty(samples.size*3, np.uint8)
    for i in range(samples.size):
        q = int(min(8388607., max(-8388608., np.rint(samples[i]*scale*8388608+dither[i]))))
        out[3*i] = q&255
        out[3*i+1] = (q>>8)&255
        out[3*i+2] = (q>>16)&255
    return out
