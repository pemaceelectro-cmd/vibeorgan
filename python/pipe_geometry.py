"""Reduced-order pipe acoustics (SI internally), shared by flue and reed.
The bore is a circular equivalent area. Taper is outlet/inlet diameter.
This is not a Webster-equation solver: end correction and viscothermal loss
are low-frequency approximations; radiation/formants use stable biquads.
"""
import math
from functools import lru_cache
import numpy as np
from scipy.signal import iirpeak
from numba import njit

C = 343.0
NU = 1.5e-5
PR = .71
GAMMA = 1.4
GEOMETRY_PARAMS = [
    ('boreDiameter', 'Bore inlet diameter (mm)', .1, 1200., .1, 25.),
    ('boreTaper', 'Outlet / inlet diameter (1 = cylinder)', .05, 20., .01, 1.),
]

@lru_cache(maxsize=8192)
# Simplified geometry: end correction and viscothermal losses.
# Inlet diameter is in millimetres; delay correction is in milliseconds.
def bore_effects(freq, diameter, taper, closed, length_ratio, reed=False):
    """Return end-correction delay (ms), wall attenuation and effective length.
    For a taper, integrate 1/r along the straight-sided equivalent bore.
    Closed flues radiate at the mouth only; reeds radiate at the outlet.
    """
    r = max(.00015, diameter*.0005)
    t = max(.05, min(20., taper))
    outlet = r*t
    length = max(.001, C*length_ratio/(2*freq*(2 if closed and not reed else 1)))
    end = .6*(outlet if reed else r if closed else r+outlet)
    inv_r = 1/r if abs(t-1) < 1e-8 else math.log(t)/(r*(t-1))
    # Kirchhoff low-loss approximation, attenuation in nepers/metre.
    alpha = math.sqrt(math.pi*freq*NU)/C*(1+(GAMMA-1)/math.sqrt(PR))*inv_r
    # Bound the approximation outside its slender, thin-boundary-layer regime.
    attenuation = math.exp(-min(.7, 2*length*alpha))
    return 2000*end/C, attenuation, length+end

@lru_cache(maxsize=8192)
def radiation_sections(sr, freq, diameter, taper, closed, length_ratio, reed):
    """Modal colour from an equivalent cylindrical/conical resonator.
    Parallel bandpasses are added to direct radiation, not used as a second
    oscillator. Modes above the output passband are omitted, not folded.
    """
    _, attenuation, length = bore_effects(freq, diameter, taper, closed, length_ratio, reed)
    r = diameter*.0005*taper
    # A cone approaches half-wave spacing; a cylinder driven at one end has
    # quarter-wave spacing. Intermediate tapers interpolate these endpoints.
    cone = min(1., abs(math.log(taper))/math.log(5.))
    # For flues the nominal pitch, rather than the reduced loop's bore length,
    # anchors the output modes. Shape perturbs spacing modestly.
    sections, weights = [], []
    for k in range(1, 7):
        if reed:
            mode = (1-cone)*(2*k-1)*C/(4*length) + cone*k*C/(2*length)
        else:
            mode = freq*((2*k-1) if closed else k)*(1+.035*cone*(k-1))
        if not 10 < mode < .44*sr:
            continue
        ka = 2*math.pi*mode*r/C
        q = float(np.clip(5/(1+2*ka+8*(1-attenuation)), 1.25, 8))
        b, a = iirpeak(mode, q, fs=sr)
        sections.append(np.r_[b, a])
        # Wide outlets radiate more efficiently; short reed bodies exhibit
        # more pronounced formants than open flue pipes.
        weight = (.85 if reed else .25)*(.5+ka/(1+ka))/(k**.35)
        weights.append(weight)
    return np.asarray(sections).reshape(-1, 6), np.asarray(weights)

@njit(cache=True, nogil=True)
def radiation_tick(out, sos, weights, state):
    norm = 1.0 + np.sum(weights)
    for n in range(len(out)):
        x = out[n]
        total = x
        for i in range(len(weights)):
            y = sos[i, 0]*x + state[i, 0, 0]
            state[i, 0, 0] = sos[i, 1]*x - sos[i, 4]*y + state[i, 0, 1]
            state[i, 0, 1] = sos[i, 2]*x - sos[i, 5]*y
            total += weights[i]*y
        out[n] = total/norm


class BoreRadiation:
    def __init__(self):
        self.key = None
        self.sos = np.empty((0, 6))
        self.weights = np.empty(0)
        self.state = np.empty((0, 1, 2))

    def reset(self):
        self.state.fill(0.)

    def process(self, out, sr, freq, diameter, taper, closed, length_ratio, reed=False):
        key = (float(sr), float(freq), float(diameter), float(taper), bool(closed), float(length_ratio), bool(reed))
        if key != self.key:
            self.sos, self.weights = radiation_sections(*key)
            self.state = np.zeros((len(self.weights), 1, 2))
            self.key = key
        if not len(self.weights):
            return
        radiation_tick(out, self.sos, self.weights, self.state)
