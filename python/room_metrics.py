"""ISO 3382-style metrics of VibeVerb impulse responses, and decay fitting.

T30 is the -5 to -35 dB slope of the octave-band Schroeder curve, extrapolated
to 60 dB. EDT uses 0 to -10 dB. C80 is the early-to-late energy ratio at 80 ms
after the direct sound; the mid value averages the 500 Hz and 1 kHz bands, as
in the church surveys quoted in docs/REVERB_RESEARCH.md.
"""
from dataclasses import replace
import numpy as np
from scipy.signal import butter, sosfilt
from vibeverb_dsp import BANDS, Engine, make_targets

SR = 48000
MID = (3, 4)  # 500 Hz and 1 kHz
_SOS = {f: butter(3, [f/2**.5, f*2**.5], btype='bandpass', fs=SR, output='sos') for f in BANDS}


def octave(x, band):
    return sosfilt(_SOS[BANDS[band]], x, axis=0)


def render(p, mode=0, seconds=None):
    n = int(SR*(seconds or 1.4*max(p.rt60_bands)+1.5))
    x = np.zeros(n)
    x[0] = 1.
    return Engine(SR, p).process(x, make_targets(p, SR), mode=mode)


def decay_slope(energy, top, bottom):
    curve = np.cumsum(energy[::-1])[::-1]
    db = 10*np.log10(np.maximum(curve/curve[0], 1e-30))
    start = int(np.argmax(db <= top))
    idx = np.flatnonzero((db <= top) & (db >= bottom))
    idx = idx[idx >= start]
    if len(idx) < 50:
        return float('nan')
    return float(-60/np.polyfit(idx/SR, db[idx], 1)[0])


def band_decays(ir, top=-5., bottom=-35.):
    """T30 (or EDT with top=0, bottom=-10) per octave band of a stereo IR."""
    return tuple(decay_slope(np.sum(octave(ir, b)**2, axis=1), top, bottom) for b in range(len(BANDS)))


def late_t30(room):
    """T30 per band of the late field alone, which the rt60 targets drive."""
    # T30 needs the decay down to -35 dB: 0.8 RT reaches -48 dB.
    return band_decays(render(room, mode=3, seconds=.8*max(room.rt60_bands)+1.))


HIGH = (5, 6, 7)  # 2, 4 and 8 kHz
FACTORS = np.round(np.arange(.4, 1.31, .1), 2)


def fit_decay(room, targets, iterations=3, passes=2):
    """Adjust the nominal FDN decay until the rendered late T30 meets the targets.

    Below 2 kHz each band is corrected by the measured ratio. Above, the band
    filters overlap: the slower decay of the band below leaks into a band that
    falls faster, and a too short band gives a two-slope decay whose T30 grows
    again. The 2, 4 and 8 kHz values are therefore searched together, band by
    band among 0.4 to 1.3 times the target, minimising the summed squared log
    error of the three bands plus a small penalty on the nominal change. Steep
    spectra cannot be met exactly; see docs/REVERB_RESEARCH.md for the residual
    errors.
    """
    goal = np.asarray(targets, dtype=float)
    rt = goal.copy()
    def measure(values):
        return np.array(late_t30(replace(room, rt60_bands=tuple(np.clip(values, .15, 12.)))))
    high = list(HIGH)
    def error(values, measured):
        # The penalty keeps each nominal decay near its target: otherwise a band
        # can be nearly removed and measured on the tail of the band below.
        return float(np.sum(np.log(measured[high]/goal[high])**2)
                     + .1*np.sum(np.log(values[high]/goal[high])**2))
    for _ in range(iterations):
        measured = measure(rt)
        rt[:HIGH[0]] = rt[:HIGH[0]]*goal[:HIGH[0]]/measured[:HIGH[0]]
    best = error(rt, measure(rt)), rt
    for _ in range(passes):
        for b in HIGH:
            for factor in FACTORS:
                trial = best[1].copy()
                trial[b] = goal[b]*factor
                e = error(trial, measure(trial))
                if e < best[0]:
                    best = e, trial
    return replace(room, rt60_bands=tuple(round(float(v), 3) for v in np.clip(best[1], .15, 12.)))


def full_metrics(zone_params):
    """T30, EDT and C80 per band of the full direct, early and late response."""
    ir = render(zone_params)
    onset = int(np.argmax(np.max(np.abs(ir), axis=1) > 0))
    ir = ir[onset:]
    cut = round(.08*SR)
    c80 = []
    for b in range(len(BANDS)):
        e = np.sum(octave(ir, b)**2, axis=1)
        c80.append(float(10*np.log10(np.sum(e[:cut])/np.sum(e[cut:]))))
    return dict(t30=band_decays(ir), edt=band_decays(ir, 0., -10.), c80=tuple(c80),
                c80_mid=float(np.mean([c80[b] for b in MID])))
