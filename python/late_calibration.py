"""Room measurements on the native engine, and calibration of the late gain on C80 targets.

C80 is measured as in church surveys: the mean of the 500 Hz and 1 kHz octave
bands. The targets follow C80 = 3.38 - 6.20 ln(T30), fitted to published church
measurements (docs/REVERB_RESEARCH.md), rounded to 0.5 dB.
"""
from dataclasses import replace
import math
import numpy as np
from native_organ import NativeEngine
from room_metrics import MID, decay_slope, octave
from scipy.signal import butter, sosfilt
from vibeverb_dsp import BANDS

SR = 48000


def impulse_responses(layout, seconds=None, zones=None, balances=((0., 0., 0.),)):
    """Impulse responses of each zone in the native engine: {zone id: [stereo array per balance]}.

    Each balance is a (direct, early, late) trim in dB, -80 = off. The zones use their
    authored wet fraction and gain, and the impulse feeds the middle of the windchest.
    """
    from organ_model import Organ
    n = int(SR * (seconds or 1.2 * max(layout.room.rt60_bands) + .6))
    engine = NativeEngine(Organ('Room', layout), workers=1)
    out = {}
    try:
        count = len(engine.zones)
        for trims in balances:
            engine.set_balance(*trims)
            for zone in zones or [z.id for z in layout.zones]:
                engine.call('reset')
                source = np.zeros((n, 2 * count))
                response = np.empty((n, 2))
                engine.monitor(np.zeros((SR // 2, 2 * count)), np.empty((SR // 2, 2)))
                source[0, engine.zones[zone]] = 1.
                engine.monitor(source, response)
                out.setdefault(zone, []).append(response)
    finally:
        engine.close()
    return out


def late_t30(layout):
    """T30 at each band centre of the late field alone, from the summed energy of the zones.

    Third-octave filters: octave ones let the longer decay of the band below leak
    in the 4 and 8 kHz bands, whose decays fall steeply. A low band of a small room
    holds few modes, which one zone excites unevenly: the sum averages them.
    """
    responses = impulse_responses(layout, balances=((-80., -80., 0.),))
    out = []
    for f in BANDS:
        sos = butter(4, [f*2**(-1/6), f*2**(1/6)], btype='bandpass', fs=SR, output='sos')
        energy = sum(np.sum(sosfilt(sos, ir, axis=0)**2, axis=1) for ir, in responses.values())
        out.append(decay_slope(energy, -5., -35.))
    return tuple(out)


def energy_terms(layout):
    """Early and late energy terms (1, gain, gain^2) of the 500 Hz and 1 kHz bands."""
    layout = replace(layout, room=replace(layout.room, late_gain=1.))
    terms = [(np.zeros(3), np.zeros(3)) for _ in MID]
    responses = impulse_responses(layout, balances=((0., 0., -80.), (-80., -80., 0.)))
    # Sum per-source energies, assuming uncorrelated equal-energy sources.
    for direct, diffuse in responses.values():
        onset = int(np.argmax(np.max(np.abs(direct), axis=1) > 0))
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


def target_c80(room):
    """Published trend at the mid T30 (500 Hz and 1 kHz), rounded to 0.5 dB."""
    t30 = float(np.mean([room.rt60_bands[3], room.rt60_bands[4]]))
    return round(2 * (3.38 - 6.20 * math.log(t30))) / 2


def calibrate(layout):
    """Layout with the late gain that meets the C80 target, and (target, before, after, gain)."""
    target = target_c80(layout.room)
    terms = energy_terms(layout)
    lo, hi = .001, 4.  # C80 falls as the late gain grows
    for _ in range(50):
        middle = math.sqrt(lo*hi)
        lo, hi = (middle, hi) if clarity(terms, middle) > target else (lo, middle)
    gain = round(math.sqrt(lo*hi), 4)
    return (replace(layout, room=replace(layout.room, late_gain=gain)),
            (target, clarity(terms, layout.room.late_gain), clarity(terms, gain), gain))
