"""Equivalent short reed resonator and research-informed spectral targets."""
import numpy as np
from pipe_geometry import C

def formant_frequency(f):
    return float(np.clip(1800*(f/139.)**.44, 1250., 5500.))

def resonator_controls(f):
    diameter = float(np.clip(15*(440/f)**.32, 2, 38))
    length = max(.006, C/(4*formant_frequency(f))-.6*diameter*.0005)
    return dict(boreDiameter=diameter, boreTaper=1., lengthRatio=float(np.clip(2*f*length/C, .01, 3)), reflection=.82, lossRatio=9., directMix=1., reedGap=.18, aeroGain=1.5, contactDamping=3., windAttack=.04, radiationCutoff=float(np.clip(max(6200., 1.15*f), 200, 18000)))

def vowel_frequency(f):
    """First (vowel) formant, below the radiation formant: an open "o/a" colour."""
    return float(np.clip(520*(f/139.)**.15, 400., 750.))

def spectral_targets(f, h):
    h = np.asarray(h, float)
    hz = h*f
    center = formant_frequency(f)
    vowel = vowel_frequency(f)
    peak = np.exp(-.5*(np.log(hz/center)/.30)**2)
    first = np.exp(-.5*(np.log(hz/vowel)/.22)**2)
    # The trough (0.43 F, as before) now also separates the two formants, as F1 and F2 of a vowel.
    trough = np.exp(-.5*(np.log(hz/(center*.43))/.34)**2)
    return np.minimum(4., -9*np.log2(h)+22*peak+6*first-9*trough)

def style_corrections(f, style):
    hz = np.arange(2, 9)*f
    center = formant_frequency(f)
    band = np.exp(-.5*(np.log(hz/center)/.35)**2)
    if style == 'classical':
        return 2.0*band+.5
    if style == 'romantic':
        return -2.5*band-1.5*np.clip(np.log2(np.maximum(hz/center, 1)), 0, 3)
    raise ValueError(style)
