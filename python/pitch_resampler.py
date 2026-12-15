"""Bandlimited source-clock conversion, shared by offline rendering and preview.

The physical models always run with their calibrated coefficients. Only their
output clock changes; room acoustics retain the original sampling rate.
"""
import math
import numpy as np
from numba import njit

TEMPERAMENTS = ('Equal', 'Quarter-comma meantone', 'Werckmeister III', 'Vallotti',
                'Pythagorean', 'Fifth-comma meantone', 'Sixth-comma meantone', 'Kirnberger III',
                'Kellner', 'Young II', 'Lehman Bach')
CENTS = ((0,)*12,
         (10.265, -13.686, 3.422, 20.530, -3.422, 13.686, -10.265, 6.843, -17.108, 0, 17.108, -6.843),
         (11.730, 1.955, 3.910, 5.865, 1.955, 9.775, 0, 7.820, 3.910, 0, 7.820, 3.910),
         (5.865, 0, 1.955, 3.910, -1.955, 7.820, -1.955, 3.910, 1.955, 0, 5.865, -3.910),
         (-5.865, 7.820, -1.955, -11.730, 1.955, -7.820, 5.865, -3.910, 9.775, 0, -9.775, 3.910),
         (7.039, -9.385, 2.346, 14.078, -2.346, 9.385, -7.039, 4.693, -11.731, 0, 11.731, -4.693),
         (4.888, -6.518, 1.629, 9.776, -1.629, 6.518, -4.888, 3.259, -8.147, 0, 8.147, -3.259),
         (10.265, 0.489, 3.422, 4.399, -3.422, 8.309, -1.466, 6.843, 2.444, 0, 6.354, -1.467),
         (8.211, -1.564, 2.737, 2.346, -2.737, 6.256, -3.519, 5.474, 0.391, 0, 4.301, -0.782),
         (5.865, -3.910, 1.955, 0, -1.955, 3.910, -5.865, 3.910, -1.955, 0, 1.955, -3.910),
         (5.865, 3.910, 1.955, 3.910, -1.955, 7.820, 1.955, 3.910, 3.910, 0, 3.910, 0))
TAPS = 64
PHASES = 1024
CAPACITY = 128


def ratios(a4, temperament):
    if not math.isfinite(a4) or not 392 <= a4 <= 470:
        raise ValueError('Reference pitch: 392–470 Hz')
    if temperament not in TEMPERAMENTS:
        raise ValueError('Unknown temperament')
    offsets = CENTS[TEMPERAMENTS.index(temperament)]
    return tuple(a4 / 440 * 2**(c/1200) for c in offsets)


def coefficients():
    x = np.arange(TAPS)[None, :] - 32 + np.arange(PHASES)[:, None]/PHASES
    w = .42 + .5*np.cos(np.pi*x/32) + .08*np.cos(2*np.pi*x/32)
    table = np.where(np.abs(x) <= 32, .88*np.sinc(.88*x)*w, 0.)
    return table/table.sum(axis=1, keepdims=True)

TABLE = coefficients()


@njit(cache=True, nogil=True)
def _required(n, phase, pending, ratio):
    count = pending
    for _ in range(1, n):
        phase += ratio
        step = int(phase)
        count += step
        phase -= step
    return count if n else 0


@njit(cache=True, nogil=True)
def _mix(source, out, history, remaining, phase, pending, newest, ratio, table):
    cursor = 0
    for i in range(out.shape[1]):
        for _ in range(pending):
            newest = (newest+1) & (CAPACITY-1)
            for z in range(out.shape[0]):
                x = source[z, cursor]
                history[z, newest] = x
                remaining[z] = TAPS if x != 0 else max(0, remaining[z]-1)
            cursor += 1
        row = table[min(PHASES-1, int(phase*PHASES))]
        for z in range(out.shape[0]):
            if remaining[z]:
                for j in range(TAPS):
                    out[z, i] += history[z, (newest-j)&(CAPACITY-1)]*row[j]
        phase += ratio
        pending = int(phase)
        phase -= pending
    return phase, pending, newest


class PitchBus:
    def __init__(self, ratio, zones):
        self.ratio = ratio
        self.zones = tuple(zones)
        self.history = np.zeros((len(self.zones), CAPACITY))
        self.remaining = np.zeros(len(self.zones), dtype=np.int64)
        self.phase, self.pending, self.newest = 0., 1, 0

    def source_count(self, frames):
        return _required(frames, self.phase, self.pending, self.ratio)

    def mix(self, signals, frames):
        source = np.zeros((len(self.zones), self.source_count(frames)))
        for z, samples in signals.items():
            source[self.zones.index(z)] = samples
        out = np.zeros((len(self.zones), frames))
        self.phase, self.pending, self.newest = _mix(source, out, self.history, self.remaining,
            self.phase, self.pending, self.newest, self.ratio, TABLE)
        return {z: out[i] for i, z in enumerate(self.zones) if np.any(out[i])}
