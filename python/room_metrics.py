"""ISO 3382-style metrics of impulse responses. Rendering uses the Python reference DSP;
see late_calibration.py for the native engine.

T30 is the -5 to -35 dB slope of the octave-band Schroeder curve, extrapolated
to 60 dB. EDT uses 0 to -10 dB. C80 is the early-to-late energy ratio at 80 ms
after the direct sound; the mid value averages the 500 Hz and 1 kHz bands, as
in the church surveys quoted in docs/REVERB_RESEARCH.md.
"""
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
