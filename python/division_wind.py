"""Wind of the divisions: tremulants and reservoirs, in Numba.

Port of Tremulant.h and WindSupply.h. A mechanical tremulant never beats twice alike: the
swing of each cycle varies by up to +/-12 %, in a fixed sequence. A reservoir sags with the
aperture of the pipes it feeds (estimates, not historical measurements).
"""
import math

import numpy as np
from numba import njit

from pipe_runtime import xorshift

IRREGULARITY = .12
SMOOTH = 1 - math.exp(-1/(.025*48000))     # control smoothing of the native engine
NO_LOAD = {}
# Tremulant state.
PHASE, RATE, DEPTH, SWING_FROM, SWING_TO = range(5)


@njit(cache=True, nogil=True)
def tremulant_block(n, sr, rate, depth, s, rng):
    """Pressure factor of n samples; s and rng continue across blocks of any size."""
    out = np.empty(n, np.float64)
    two_pi = 2*math.pi
    for i in range(n):
        s[RATE] += SMOOTH*(rate - s[RATE])
        s[DEPTH] += SMOOTH*(depth - s[DEPTH])
        if abs(s[RATE] - rate) < 1e-12:
            s[RATE] = rate
        if abs(s[DEPTH] - depth) < 1e-12:
            s[DEPTH] = depth
        step = two_pi*s[RATE]/sr
        if s[DEPTH] == 0:
            out[i] = 1.
        else:
            swing = s[SWING_FROM] + (s[SWING_TO] - s[SWING_FROM])*(s[PHASE]/two_pi)
            out[i] = 1 + s[DEPTH]*swing*math.sin(s[PHASE] + .5*step)
        s[PHASE] += step
        if s[PHASE] >= two_pi:
            s[PHASE] -= two_pi
            s[SWING_FROM] = s[SWING_TO]
            s[SWING_TO] = 1 + IRREGULARITY*xorshift(rng, 0)
    return out


@njit(cache=True, nogil=True)
def reservoir_block(n, pressure, load, coefficient, flow_scale, capacity, droop):
    out = np.empty(n, np.float64)
    for i in range(n):
        flow = load*flow_scale*(.5 + .5*pressure)
        pressure += coefficient*(1 - min(.15, droop*flow/(capacity + flow)) - pressure)
        out[i] = pressure
    return out, pressure


def aperture(kind, engine):
    """Effective mouth or valve area of a pipe in cm2, as PipeCompiler.cpp."""
    radius = max(.00015, engine.boreDiameter*.0005)
    area = math.pi*radius*radius*10000
    return min(1000., area*(.025*engine.reedGap if kind == 'reed' else .035))


class DivisionWind:
    """Pressure of every division on one source clock (one per pitch bus)."""

    def __init__(self, divisions, supply=None, rate=48000.):
        self.rate = float(rate)
        self.supply = supply if supply and supply['enabled'] else None
        self.tremulants = {d: np.array([0., 5., 0., 1., 1.]) for d in divisions}
        self.rng = {d: np.array([0x9e3779b9], dtype=np.int64) for d in divisions}
        self.pressure = [1.]*len(self.supply['reservoirs']) if self.supply else []

    def loads(self, pipes):
        """Aperture on each reservoir from (pipe, division) pairs of the held pipes."""
        if not self.supply:
            return NO_LOAD
        total = dict.fromkeys(range(len(self.pressure)), 0.)
        for pipe, division in pipes:
            total[self.supply['division_reservoirs'][division]] += getattr(pipe, 'aperture', 0.)
        return total

    def block(self, n, settings=None, loads=NO_LOAD):
        """{division: pressure factors, or None at the nominal pressure}. settings holds the
        tremulant (rate, depth) of the divisions that have one."""
        curves = []
        for j, pressure in enumerate(self.pressure):
            r = self.supply['reservoirs'][j]
            curve, self.pressure[j] = reservoir_block(
                n, pressure, loads.get(j, 0.), -math.expm1(-1/(self.rate*r['recovery_seconds'])),
                math.sqrt(r['nominal_pa']/750), r['capacity_cm2'], r['droop'])
            curves.append(curve)
        result = {}
        for division, state in self.tremulants.items():
            rate, depth = (settings or {}).get(division, (5., 0.))
            idle = depth == 0 and state[DEPTH] == 0
            # An idle tremulant keeps turning, so that it starts where the native one does.
            factors = tremulant_block(n, self.rate, float(rate), float(depth), state,
                                      self.rng[division])
            if self.supply:
                curve = curves[self.supply['division_reservoirs'][division]]
                factors = curve if idle else factors*curve
            elif idle:
                factors = None
            result[division] = factors
        return result
