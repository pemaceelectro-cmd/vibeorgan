"""Wind of the divisions: tremulants and reservoirs, in Numba.

Port of Tremulant.h and WindSupply.h. A mechanical tremulant never beats twice alike: the
swing of each cycle varies by up to +/-12 %, in a fixed sequence. A reservoir sags with the
aperture of the pipes it feeds (estimates, not historical measurements). A reservoir with a
'bellows' record is the physical wind system of WindSupply.h (Bellows): weighted bellows and
curtain valve, wind trunk and windchest.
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


# Bellows constants, as WindSupply.h.
TRAVEL, GRAVITY, DENSITY, BULK, DISCHARGE = .05, 9.81, 1.2, 1.4e5, .61
HEAD, VALVE_FLOW = 1.6, 2.
PALLET_SECONDS, LOSS_SECONDS, LOSS_DAMPING = .015, .04, .35
# Coefficients and state of a bellows.
(B_DT, B_GAIN, B_ALPHA, B_BETA, B_DAMP, B_DROOP, B_INERTANCE, B_COMPLIANCE, B_QUADRATIC, B_AC,
 B_RAMP, B_LOSS) = range(12)
(S_Y, S_V, S_RESERVOIR, S_FLOW, S_SLOW, S_CHEST, S_DEMAND) = range(7)


def bellows_coefficients(rate, reservoir):
    """Bellows::prepare of WindSupply.h, in the same order of operations."""
    b = reservoir['bellows']
    nominal, droop = reservoir['nominal_pa'], reservoir['droop']
    c = np.zeros(12)
    c[B_DT] = dt = 1./rate
    c[B_DROOP] = droop
    flow_capacity = DISCHARGE*reservoir['capacity_cm2']*1e-4*math.sqrt(2.*nominal/DENSITY)
    gain = c[B_GAIN] = GRAVITY/TRAVEL
    beta = c[B_BETA] = b['plate_area_m2']*TRAVEL/flow_capacity
    spring_squared = GRAVITY*BULK*b['plate_area_m2']/(b['volume_l']*1e-3*nominal)
    alpha = c[B_ALPHA] = spring_squared/(gain*beta)
    c[B_DAMP] = max(2.*b['damping']*math.sqrt(spring_squared + gain*droop),
                    2.*VALVE_FLOW*alpha/(droop + alpha*beta))
    radius = b['trunk_diameter_cm']*.005
    section = 3.14159265358979323846*radius*radius
    inertance = c[B_INERTANCE] = DENSITY*b['trunk_length_m']/section*flow_capacity/nominal
    compliance = b['chest_volume_l']*1e-3*nominal/(BULK*flow_capacity)
    compliance = c[B_COMPLIANCE] = max(compliance, inertance/.36)
    c[B_QUADRATIC] = .5*DENSITY/(section*section)*flow_capacity*flow_capacity/nominal
    c[B_AC] = 2.*LOSS_DAMPING*math.sqrt(inertance/compliance)
    c[B_RAMP] = -math.expm1(-dt/PALLET_SECONDS)
    c[B_LOSS] = -math.expm1(-dt/LOSS_SECONDS)
    return c


def bellows_state():
    return np.array([0., 0., 1., 0., 0., 1., 0.])


@njit(cache=True, nogil=True)
def bellows_block(n, ratio, c, s):
    """Chest pressure of n samples (Bellows::tick); ratio = held aperture / capacity."""
    out = np.empty(n, np.float64)
    dt = c[B_DT]
    for i in range(n):
        s[S_DEMAND] += c[B_RAMP]*(ratio - s[S_DEMAND])
        opening = min(max(-s[S_Y], 0.), 1.)
        supply = VALVE_FLOW*opening*math.sqrt(max(0., HEAD - s[S_RESERVOIR])/(HEAD - 1.))
        drawn = s[S_DEMAND]*math.sqrt(max(0., s[S_CHEST]))
        s[S_V] += dt*(c[B_GAIN]*(s[S_RESERVOIR] - 1. - c[B_DROOP]*s[S_Y]) - c[B_DAMP]*s[S_V])
        s[S_Y] += dt*s[S_V]
        top = s[S_Y] >= .5
        if top:
            s[S_Y] = .5
            s[S_V] = min(s[S_V], 0.)
        elif s[S_Y] <= -3.:
            s[S_Y] = -3.
            s[S_V] = max(s[S_V], 0.)
        s[S_SLOW] += c[B_LOSS]*(s[S_FLOW] - s[S_SLOW])
        s[S_FLOW] += dt*(s[S_RESERVOIR] - s[S_CHEST] - c[B_QUADRATIC]*abs(s[S_FLOW])*s[S_FLOW]
                         - c[B_AC]*(s[S_FLOW] - s[S_SLOW]))/c[B_INERTANCE]
        s[S_RESERVOIR] = max(0., s[S_RESERVOIR] + dt*c[B_ALPHA]*(supply - s[S_FLOW] - c[B_BETA]*s[S_V]))
        if top:
            s[S_RESERVOIR] = min(s[S_RESERVOIR], 1. + .5*c[B_DROOP] + .02)
        s[S_CHEST] = max(0., s[S_CHEST] + dt*(s[S_FLOW] - drawn)/c[B_COMPLIANCE])
        out[i] = s[S_CHEST]
    return out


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
        # Native banks prepare the bellows at 48 kHz on every source clock.
        self.bellows = [(bellows_coefficients(48000., r), bellows_state()) if 'bellows' in r else None
                        for r in (self.supply['reservoirs'] if self.supply else [])]

    def loads(self, pipes):
        """Aperture on each reservoir from (pipe, division) pairs of the held pipes."""
        if not self.supply:
            return NO_LOAD
        total = dict.fromkeys(range(len(self.pressure)), 0.)
        for pipe, division in pipes:
            total[self.supply['division_reservoirs'][division]] += getattr(pipe, 'aperture', 0.)
        return total

    def reservoir_curves(self, n, loads=NO_LOAD):
        """Pressure of n samples of every reservoir, advancing them."""
        curves = []
        for j, pressure in enumerate(self.pressure):
            r = self.supply['reservoirs'][j]
            if self.bellows[j] is not None:
                curve = bellows_block(n, loads.get(j, 0.)/r['capacity_cm2'], *self.bellows[j])
                self.pressure[j] = curve[-1] if n else pressure
                curves.append(curve)
                continue
            curve, self.pressure[j] = reservoir_block(
                n, pressure, loads.get(j, 0.), -math.expm1(-1/(self.rate*r['recovery_seconds'])),
                math.sqrt(r['nominal_pa']/750), r['capacity_cm2'], r['droop'])
            curves.append(curve)
        return curves

    def block(self, n, settings=None, loads=NO_LOAD, reservoirs=None):
        """{division: pressure factors, or None at the nominal pressure}. settings holds the
        tremulant (rate, depth) of the divisions that have one. reservoirs: the curves of n
        samples shared from the master clock (shared_curves); otherwise this wind advances
        its own reservoirs."""
        curves = self.reservoir_curves(n, loads) if reservoirs is None else reservoirs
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



class WindHistory:
    """Pressure history of the reservoirs on the output clock, read by the source clocks as
    fillPitchWind in OrganEngineRender.cpp: source sample s of a clock of speed r, started at
    output sample 'origin', reads the output time origin + s/r - DELAY, interpolated. The
    result does not depend on the block sizes."""
    DELAY, KEEP = 128, 2048

    def __init__(self, count):
        self.clock = 0                      # output samples pushed
        self.base = 0                       # output index of data[:, 0]
        self.data = np.ones((count, 0))

    def push(self, curves):
        """Append the reservoir curves of one block (shared by every source clock)."""
        n = len(curves[0]) if curves else 0
        drop = max(0, self.data.shape[1] - self.KEEP)
        self.data = np.concatenate((self.data[:, drop:], np.array(curves).reshape(len(self.data), n)), axis=1)
        self.base += drop
        self.clock += n

    def read(self, origin, count, ratio, needed):
        """Reservoir curves of 'needed' source samples from source sample 'count'."""
        x = float(origin) + np.arange(count, count + needed, dtype=np.float64)/ratio - self.DELAY
        j = np.floor(x).astype(np.int64)
        f = x - j
        j = np.minimum(j, self.clock - 2)
        valid = j >= 0
        a = self.data[:, np.clip(j - self.base, 0, None)]
        b = self.data[:, np.clip(j + 1 - self.base, 0, None)]
        return [np.where(valid, a[w] + f*(b[w] - a[w]), 1.) for w in range(len(self.data))]
