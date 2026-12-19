"""Behaviour common to every sounding pipe, in Numba: wind of the pipe and output envelope.

Port of Pipe::windFor, beginRelease and the end of Pipe::tick (PipeModel.h). The wind of one
pipe is the division's pressure seen through its sensitivity, with a slow random wander. The
output opens in 2 ms; after the key is released the pipe rings down until it is silent.
"""
import math

import numpy as np
from numba import njit

PHASE, FROM, TO, EDGE, ENERGY = range(5)
WANDER_RNG, GATE, TAIL, AGE, QUIET, FADING = range(6)
RELEASE_SECONDS = .30      # longest usual ring-down after the wind envelope


@njit(cache=True, inline='always')
def xorshift(state, index):
    """xorshift32 in state[index]; uniform in [-1, 1]."""
    r = state[index]
    r ^= (r << 13) & 0xffffffff
    r ^= r >> 17
    r ^= (r << 5) & 0xffffffff
    state[index] = r
    return 2.*r/4294967295. - 1.


@njit(cache=True, nogil=True)
def _uniform(state, out):
    for n in range(len(out)):
        xorshift(state, 0)
        out[n] = state[0]/4294967295.


class XorShift:
    """Noise generator of the native engine, usable as engine.rng: with the same seed the
    Python pipe then gives the samples of the C++ pipe, up to rounding."""

    def __init__(self, seed):
        self.seed = int(seed) & 0xffffffff or 1
        self.state = np.array([self.seed], dtype=np.int64)

    def random(self, out):
        _uniform(self.state, out)
        return out

    def integers(self, low, high):
        return self.seed


@njit(cache=True, nogil=True)
def _pipe_wind(out, wind, sensitivity, depth, step, s, i):
    for n in range(len(out)):
        w = 1. if wind is None else 1 + sensitivity*(wind[n] - 1)
        if depth > 0:
            s[PHASE] += step
            if s[PHASE] >= 1:
                s[PHASE] -= 1
                s[FROM] = s[TO]
                s[TO] = xorshift(i, WANDER_RNG)
            t = s[PHASE]*s[PHASE]*(3 - 2*s[PHASE])
            w *= 1 + depth*(s[FROM] + (s[TO] - s[FROM])*t)
        out[n] = max(0., w)


@njit(cache=True, nogil=True)
def _edges(out, sr, gate, s, i, release_min, tail_scale):
    """2 ms opening, quiet detector and final fade of the release."""
    step = 1/max(1., .002*sr)
    for n in range(len(out)):
        if not gate and i[TAIL] <= 0:
            out[n] = 0.
            continue
        y = out[n]
        if not gate and not i[FADING]:
            i[AGE] += 1
            s[ENERGY] = max(abs(y), s[ENERGY]*.995)
            i[QUIET] = i[QUIET]+1 if i[AGE] >= release_min and s[ENERGY] < 1e-6 else 0
            if i[QUIET] >= int(sr)//100:
                i[TAIL] = min(i[TAIL], max(1, int(.008*sr)))
                i[FADING] = 1
        target = 1. if gate else min(1., i[TAIL]*tail_scale)
        s[EDGE] += min(max(target - s[EDGE], -step), step)
        if not gate:
            i[TAIL] -= 1
        out[n] = y*s[EDGE]


def release_limits(envelope_seconds, sr):
    """(shortest, longest) release in samples and the slope of its final fade."""
    shortest = math.ceil(envelope_seconds*sr)
    return shortest, shortest + int(RELEASE_SECONDS*sr), 1/max(1., .008*sr)


class PipeRuntime:
    """Gate, wander and envelope state of one pipe. Owned by the thread that renders it."""

    def __init__(self):
        self.s, self.i = np.zeros(5), np.zeros(6, dtype=np.int64)
        self.factors = np.empty(0)
        self.limits = (0, 0, 1.)
        self.seed = None
        self.pending = True

    def reset(self):
        self.pending = True

    @property
    def tail(self):
        return int(self.i[TAIL])

    @property
    def finished(self):
        """The released pipe is silent: nothing more will sound before the next attack."""
        return not self.pending and not self.i[GATE] and self.i[TAIL] <= 0

    def restarts(self, gate):
        """An attack after the end of the ring-down starts from rest."""
        return bool(gate) and self.finished

    def begin(self, gate, limits, rng, seeded):
        """Follow the key. seeded: the pipe needs a seed (wander, jet turbulence); otherwise
        the generator of the excitation noise is left untouched."""
        i = self.i
        self.limits = limits
        if self.pending:
            self.s.fill(0.)
            i.fill(0)
            self.seed = None
            self.pending = False
        if seeded and self.seed is None:
            self.seed = int(rng.integers(1, 1 << 32))
            i[WANDER_RNG] = (self.seed*747796405 + 2891336453) & 0xffffffff or 1
            self.s[FROM] = xorshift(i, WANDER_RNG)
            self.s[TO] = xorshift(i, WANDER_RNG)
        if gate and not i[GATE]:
            i[GATE], i[TAIL] = 1, 0
        elif not gate and i[GATE]:
            i[GATE], i[TAIL] = 0, limits[1]
            i[AGE] = i[QUIET] = i[FADING] = 0
            self.s[ENERGY] = 1.

    def wind(self, character, sr, frames, wind_factors):
        """Pressure factor of each output frame, or None at the nominal pressure."""
        depth = character.get('wander_depth', 0.)
        sensitivity = character.get('wind_sensitivity', 1.)
        if depth <= 0 and (wind_factors is None or sensitivity == 1):
            return wind_factors
        if len(self.factors) < frames:
            self.factors = np.empty(frames)
        out = self.factors[:frames]
        _pipe_wind(out, wind_factors, float(sensitivity), float(depth),
                   character.get('wander_rate_hz', 1.5)/sr, self.s, self.i)
        return out

    def finish(self, out, sr):
        shortest, _, slope = self.limits
        _edges(out, float(sr), bool(self.i[GATE]), self.s, self.i, shortest, slope)
