"""Offline diffuse-field calibration of the late gain on mid-frequency C80 targets.

C80 is measured as in church surveys: the mean of the 500 Hz and 1 kHz octave
bands. The targets follow C80 = 3.38 - 6.20 ln(T30), fitted to published church
measurements (docs/REVERB_RESEARCH.md), rounded to 0.5 dB. Design targets, not
measurements of the named buildings.
"""
from dataclasses import replace
from functools import lru_cache
import math
import numpy as np
from room_metrics import MID, octave
from vibeverb_dsp import Engine, make_targets
TARGET_C80 = dict(zip(('01', '02', '03', '04', '05', '06', '07', '08', '09', '10', '11', '12', '13'),
                      (1., -1.5, -3.5, -6., -7.5, -9., -6., -11., -2., -.5, -4.5, -5.5, -7.)))
SR = 48000

@lru_cache(maxsize=8)
def late_impulse(room):
    n = int(SR*(1.4*max(room.rt60_bands)+2))
    x = np.zeros(n)
    x[0] = 1.
    e = Engine(SR, room)
    out = np.empty((n, 2))
    e._process_prevalidated(x, make_targets(room, SR), 4, out)
    return out

def energy_terms(layout):
    """Early and late energy terms (1, gain, gain^2) of the 500 Hz and 1 kHz bands."""
    room = replace(layout.room, late_gain=1.)
    ir = late_impulse(room)
    terms = [(np.zeros(3), np.zeros(3)) for _ in MID]
    # Sum per-source energies, assuming uncorrelated equal-energy sources.
    for z in layout.zones:
        paths, k = make_targets(z.params(room), SR)
        n = max(len(ir)+int(math.ceil(k[5]))+2, int(paths[:, :, 0].max())+2)
        direct = np.zeros((n, 2))
        diffuse = np.zeros_like(direct)
        scale = 10**(z.gain_db/20)*k[10]
        dg, wg = math.cos(k[9]*math.pi/2), math.sin(k[9]*math.pi/2)
        for ch in range(2):
            for j, (d, g) in enumerate(paths[ch]):
                i = int(d)
                f = d-i
                a = scale*g*(dg if j == 0 else wg*k[6])
                direct[i, ch] += a*(1-f)
                direct[i+1, ch] += a*f
        i = int(k[5])
        f = k[5]-i
        diffuse[i:i+len(ir)] += scale*(1-f)*ir
        diffuse[i+1:i+1+len(ir)] += scale*f*ir
        onset = int(paths[:, 0, 0].min())
        cut = round(.08*SR)
        for (early, late), band in zip(terms, MID):
            a, b = octave(direct[onset:], band), octave(diffuse[onset:], band)
            for dest, sl in ((early, slice(None, cut)), (late, slice(cut, None))):
                dest += (np.sum(a[sl]*a[sl]), 2*np.sum(a[sl]*b[sl]), np.sum(b[sl]*b[sl]))
    return terms

def clarity(terms, gain):
    """Mean C80 in dB of the mid bands for a late gain."""
    v = np.array([1., gain, gain*gain])
    return float(np.mean([10*math.log10(max(float(a@v), 1e-30)/max(float(b@v), 1e-30))
                          for a, b in terms]))

def target_c80(layout):
    """Table value of presets 01-13; for the other rooms the same fit on their mid T30."""
    if layout.preset[:2] in TARGET_C80:
        return TARGET_C80[layout.preset[:2]]
    t30 = float(np.mean([layout.room.rt60_bands[3], layout.room.rt60_bands[4]]))
    return round(2 * (3.38 - 6.20 * math.log(t30))) / 2

def calibrate(layout):
    target = target_c80(layout)
    terms = energy_terms(layout)
    grid = np.geomspace(.001, 4., 161)
    idx = min(range(len(grid)), key=lambda i:abs(clarity(terms, grid[i])-target))
    lo, hi = grid[max(0, idx-1)], grid[min(len(grid)-1, idx+1)]
    for _ in range(35):
        a = (2*lo+hi)/3
        b = (lo+2*hi)/3
        if abs(clarity(terms, a)-target) < abs(clarity(terms, b)-target):
            hi = b
        else:
            lo = a
    gain = round(float((lo+hi)/2), 6)
    return replace(layout, room=replace(layout.room, late_gain=gain)), (target, clarity(terms, layout.room.late_gain), clarity(terms, gain), gain)
