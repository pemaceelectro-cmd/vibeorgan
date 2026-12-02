"""Compiled control and accumulation kernels; no fastmath for DSP stability."""
import math
import numpy as np
from numba import njit

@njit(cache=True, nogil=True)
def wind_block(n, sr, rate, depth, phase, old_rate, old_depth):
    out = np.empty(n, np.float64)
    # Sample-clock LFO: identical state for every block partition.
    smooth = -math.expm1(-1/(.025*sr))
    step = 2*math.pi/sr
    for i in range(n):
        old_rate += (rate-old_rate)*smooth
        old_depth += (depth-old_depth)*smooth
        out[i] = 1+old_depth*math.sin(phase+.5*step*old_rate)
        phase += step*old_rate
        if phase >= 2*math.pi:
            phase -= 2*math.pi
    return out, phase, old_rate, old_depth

@njit(cache=True, nogil=True)
def accumulate(dst, src, gain, left, transition):
    for i in range(len(src)):
        v = src[i]
        if not math.isfinite(v):
            raise FloatingPointError('Non-finite pipe output')
        fade = 1. if left < 0 else min(1., (left-i)/transition)
        dst[i] += v*gain*fade

@njit(cache=True, nogil=True)
def accumulate_stereo(mid, side, src, mid_gain, side_gain, left, transition):
    for i, value in enumerate(src):
        if not math.isfinite(value):
            raise FloatingPointError('Non-finite pipe output')
        fade = 1. if left < 0 else min(1., (left-i)/transition)
        mid[i] += value*mid_gain*fade
        side[i] += value*side_gain*fade


@njit(cache=True, nogil=True)
def wind_idle(n, sr, rate, phase, old_rate):
    # Closed-form advance of the smoothed rate while depth is zero.
    a = math.exp(-1/(.025*sr))
    decay = math.exp(-n/(.025*sr))
    integral = n*rate+(old_rate-rate)*a*(-math.expm1(-n/(.025*sr)))/(1-a)
    return (phase+2*math.pi*integral/sr)%(2*math.pi), rate+(old_rate-rate)*decay

@njit(cache=True, nogil=True)
def pcm24(samples, scale, dither):
    out = np.empty(samples.size*3, np.uint8)
    for i in range(samples.size):
        q = int(min(8388607., max(-8388608., np.rint(samples[i]*scale*8388608+dither[i]))))
        out[3*i] = q&255
        out[3*i+1] = (q>>8)&255
        out[3*i+2] = (q>>16)&255
    return out
