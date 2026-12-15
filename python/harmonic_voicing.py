"""Bounded linear radiation equalizer, shared by both pipe engines.

The oscillator remains the sole source of harmonics. Peaking sections are
centred on actual sounding pitch, including fine detune. This empirical
voicing layer is not a physical solution of the bore radiation impedance.
"""
from functools import lru_cache
import math
import numpy as np
from scipy.signal import sosfilt, sosfreqz

HARMONICS = tuple(range(2, 9))
TAIL_HARMONICS = tuple(range(9, 17))   # reeds: continued at the mean of the H7 and H8 trims
# Editable bound of the H2-H8 trims (schema, editors).
MAX_GAIN_DB = 48.
# Range used by the factory voicing tools (tonal styles, character fits); kept at
# the former bound so that the delivered examples regenerate unchanged.
VOICING_TOOL_DB = 36.
Q_PER_HARMONIC = 2.5
VOICING_PARAMS = tuple((f'harmonic{h}Gain', f'H{h} radiation trim (dB)',
                        -MAX_GAIN_DB, MAX_GAIN_DB, .1, 0.) for h in HARMONICS)
VOICING_NAMES = tuple(p[0] for p in VOICING_PARAMS)


def band_weight(frequency, sr):
    """Smoothly return to unity before Nyquist; never fold a harmonic."""
    x = float(np.clip(math.log(.45*sr/max(frequency, 1e-12))/math.log(.45/.14), 0., 1.))
    return x*x*(3.-2.*x)


def formant_of(character):
    """(Hz at 139 Hz, slope, gain dB, Q) of a voice character, or () when absent."""
    character = character or {}
    hz, gain = character.get('formant_hz', 0.), character.get('formant_gain_db', 0.)
    if hz <= 0 or gain == 0:
        return ()
    return (float(hz), float(character.get('formant_slope', 0.)), float(gain),
            float(character.get('formant_q', 4.)))


@lru_cache(maxsize=16384)
def sections(sr, frequency, gains, formant=(), tail=False):
    """RBJ peaking biquads, unity at DC and Nyquist; the optional fixed-frequency
    formant follows the H2-H8 trims, as in PipeCompiler.cpp. With tail (reeds without a
    formant), H9-H16 receive the mean of the H7 and H8 trims."""
    rows = []
    pairs = list(zip(HARMONICS, gains))
    if tail and not formant:
        pairs += [(h, .5 * (gains[5] + gains[6])) for h in TAIL_HARMONICS]
    for h, db in pairs:
        center = h*frequency
        db *= band_weight(center, sr)
        if abs(db) < 1e-10:
            continue
        w = 2*math.pi*center/sr
        a = 10**(db/40)
        alpha = math.sin(w)/(2*Q_PER_HARMONIC*h)
        cos = -2*math.cos(w)
        a0 = 1+alpha/a
        rows.append(np.array([1+alpha*a, cos, 1-alpha*a, a0, cos, 1-alpha/a])/a0)
    if formant:
        hz, slope, gain, q = formant
        center = hz*(frequency/139.)**slope
        above = min(max((center/frequency-1.5)/1.5, 0.), 1.)  # stay above the fundamental
        db = gain*band_weight(center, sr)*above*above*(3.-2.*above)
        if abs(db) >= 1e-10:
            w = 2*math.pi*center/sr
            a = 10**(db/40)
            alpha = math.sin(w)/(2*q)
            cos = -2*math.cos(w)
            a0 = 1+alpha/a
            rows.append(np.array([1+alpha*a, cos, 1-alpha*a, a0, cos, 1-alpha/a])/a0)
    return np.asarray(rows, dtype=float).reshape(-1, 6)


def response_db(sr, frequency, gains, harmonics):
    sos = sections(float(sr), float(frequency), tuple(map(float, gains)))
    if not len(sos):
        return np.zeros(len(harmonics))
    _, response = sosfreqz(sos, worN=np.asarray(harmonics)*frequency, fs=sr)
    return 20*np.log10(np.maximum(np.abs(response), 1e-15))


class HarmonicVoicing:
    def __init__(self, tail=False):
        self.tail = tail
        self.key = None
        self.sos = np.empty((0, 6))
        self.state = np.empty((0, 2))

    def reset(self):
        self.state.fill(0.)

    def process(self, out, engine):
        # engine.formant is set by callers that model the voice character.
        key = (float(engine.sr), float(engine.freq),
               tuple(float(getattr(engine, name)) for name in VOICING_NAMES),
               tuple(getattr(engine, 'formant', ())))
        if key != self.key:
            self.sos = sections(*key, tail=self.tail)
            self.state = np.zeros((len(self.sos), 2))
            self.key = key
        if len(out) and len(self.sos):
            out[:], self.state = sosfilt(self.sos, out, zi=self.state)
