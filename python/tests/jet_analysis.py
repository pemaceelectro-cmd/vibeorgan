"""Rendering and measurements shared by the jet-drive geometry study and the calibration scan
(docs/jet_drive/07_GEOMETRY.md).

The mouth coupling is chosen per process by VIBEORGAN_JET_COUPLING (legacy, impedance or
impedance-fixed-pitch), which the native compiler reads once: set it before the first pipe is
compiled, as ``run_worker`` does.
"""
import json
import os
import subprocess
import sys
from pathlib import Path

import numpy as np

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent.parent
sys.path.insert(0, str(HERE.parent))

RATE = 48000
VOICES = ROOT / 'examples' / 'voices'


def load_voice(name):
    with open(VOICES / (name + '.voice.organ'), encoding='utf-8') as f:
        return json.load(f)


def frequency(voice, midi):
    return 440 * 2 ** ((midi - 69) / 12) * voice.get('frequency_multiplier', 1)


def render(voice, midi, row=None, character=None, held=2.0, release=1.5, reattack=False):
    """Held note then release (and optionally a quick re-attack), from a silent pipe."""
    from native_pipe import NativePipe
    row = list(voice['values'][midi]) if row is None else row
    character = dict(voice.get('character', {})) if character is None else character
    pipe = NativePipe(voice['type'], row, frequency(voice, midi), seed=12345, character=character)
    try:
        pipe.gate = True
        y_held = pipe.process(int(held * RATE))
        pipe.gate = False
        y_release = pipe.process(int(release * RATE))
        y_again = None
        if reattack:
            # A note held again after 30 ms of release (fast repetition).
            pipe.gate = True
            pipe.process(int(.5 * RATE))
            pipe.gate = False
            pipe.process(int(.03 * RATE))
            pipe.gate = True
            y_again = pipe.process(int(.5 * RATE))
        return y_held, y_release, y_again
    finally:
        pipe.close()


def rms(x):
    return float(np.sqrt(np.mean(np.square(x)))) if len(x) else 0.


def db(x):
    return float(20 * np.log10(x)) if x > 0 else float('nan')


def pitch(x, f, spread=.03):
    """Fundamental from the normalised autocorrelation peak within `spread` of 1 / f."""
    n = len(x) // 2
    lo, hi = int(RATE / f * (1 - spread)), int(RATE / f * (1 + spread)) + 1
    if hi + 2 >= len(x) - n or lo < 2:
        return float('nan')
    a = x[:n]
    e0 = float(np.dot(a, a))
    r = {}
    for lag in range(lo - 1, hi + 2):
        b = x[lag:lag + n]
        r[lag] = float(np.dot(a, b)) / np.sqrt(e0 * float(np.dot(b, b)) + 1e-300)
    best = max(range(lo, hi + 1), key=lambda k: r[k])
    d = r[best - 1] - 2 * r[best] + r[best + 1]
    offset = .5 * (r[best - 1] - r[best + 1]) / d if d < 0 else 0
    return RATE / (best + offset)


def refine(x, f, spread=.03):
    """Frequency of the largest spectral peak within `spread` of f (Hann window, golden-section
    search on the DFT magnitude): precise to a small fraction of a cent on a held note, also
    at a few samples per period where the autocorrelation peak is coarse."""
    n = len(x)
    w = (.5 - .5 * np.cos(2 * np.pi * (np.arange(n) + .5) / n)) * x
    t = np.arange(n)

    def magnitude(g):
        return abs(np.dot(w, np.exp(-2j * np.pi * g / RATE * t)))

    grid = np.linspace(f * (1 - spread), f * (1 + spread), 61)
    values = [magnitude(g) for g in grid]
    i = int(np.argmax(values))
    lo, hi = grid[max(i - 1, 0)], grid[min(i + 1, len(grid) - 1)]
    ratio = (np.sqrt(5) - 1) / 2
    a, b = hi - ratio * (hi - lo), lo + ratio * (hi - lo)
    fa, fb = magnitude(a), magnitude(b)
    for _ in range(40):
        if fa > fb:
            hi, b, fb = b, a, fa
            a = hi - ratio * (hi - lo)
            fa = magnitude(a)
        else:
            lo, a, fa = a, b, fb
            b = lo + ratio * (hi - lo)
            fb = magnitude(b)
    return float((lo + hi) / 2)


def correlation(x, lag):
    n = len(x) - lag
    if n <= 0 or lag < 1:
        return 0.
    a, b = x[:n], x[lag:lag + n]
    return float(np.dot(a, b) / np.sqrt(np.dot(a, a) * np.dot(b, b) + 1e-300))


def regime(x, f):
    """Sounding regime: the largest m in 1..3 for which the signal repeats every 1 / (m f)
    (normalised autocorrelation above 0.8), 0 when it does not repeat at 1 / f."""
    period = RATE / f
    found = 0
    for m in (1, 2, 3):
        lag = period / m
        # A regime above 0.45 of the rate cannot be told from the samples (and is not heard).
        if lag < 2.3 or m * f > .45 * RATE:
            break
        best = max(correlation(x, int(lag) + k) for k in (-1, 0, 1, 2))
        if best > .8:
            found = m
    return found


def harmonics(x, f0, count=16):
    """Amplitudes of H1..H`count` below Nyquist (Hann window); NaN above Nyquist."""
    n = len(x)
    w = .5 - .5 * np.cos(2 * np.pi * (np.arange(n) + .5) / n)
    t = np.arange(n)
    out = []
    for k in range(1, count + 1):
        if k * f0 >= RATE / 2:
            out.append(float('nan'))
            continue
        c = np.dot(w * x, np.exp(-2j * np.pi * k * f0 / RATE * t))
        out.append(float(2 * abs(c) / w.sum()))
    return out


def envelope(x, frame=RATE // 200):
    m = len(x) // (frame // 2) - 1
    return np.array([rms(x[i * frame // 2:i * frame // 2 + frame]) for i in range(max(m, 0))])


def first_time(env, target, frame=RATE // 200, above=True):
    for i, e in enumerate(env):
        if (e >= target) if above else (e < target):
            return (i * frame / 2 + (frame if above else 0)) / RATE
    return float('nan')


def measure(y_held, y_release, f, held=2.0):
    """Spectral and temporal measurements of a held note (steady part [held - 0.5, held))."""
    a = int((held - .5) * RATE)
    steady = y_held[a:]
    level = rms(steady)
    out = {'finite': bool(np.all(np.isfinite(y_held)) and np.all(np.isfinite(y_release))),
           'peak': float(np.max(np.abs(np.concatenate([y_held, y_release])))),
           'rms_db': db(level), 'f': f}
    if not out['finite'] or not level > 1e-5:
        out['mute'] = True
        return out
    out['mute'] = False
    out['regime'] = regime(steady, f)
    m = max(out['regime'], 1)
    estimate = pitch(steady, m * f)
    f0 = refine(steady, estimate if np.isfinite(estimate) else m * f) / m
    out['f0'] = f0
    if not np.isfinite(f0) or f0 <= 0:
        # No periodicity near the expected pitch (or a multiple of it): not a pitched regime.
        out['regime'] = 0
        out['cents'] = float('nan')
        return out
    out['cents'] = float(1200 * np.log2(f0 / f)) if f0 > 0 else float('nan')
    sounding = f0 * max(out['regime'], 1)
    h = harmonics(steady, sounding)
    out['harmonics_db'] = [db(v) if np.isfinite(v) else float('nan') for v in h]
    hv = np.array([v for v in h if np.isfinite(v)])
    k = np.arange(1, len(hv) + 1)
    energy = hv ** 2
    out['fundamental_to_rest_db'] = float(10 * np.log10(energy[0] / max(energy[1:].sum(), 1e-30)))
    even, odd = energy[1::2].sum(), energy[2::2].sum()
    out['even_to_odd_db'] = float(10 * np.log10(max(even, 1e-30) / max(odd, 1e-30)))
    out['centroid_hz'] = float((k * sounding * hv).sum() / hv.sum())
    out['centroid_harmonic'] = float((k * hv).sum() / hv.sum())
    valid = hv > hv[0] * 1e-5
    if valid.sum() >= 3:
        out['slope_db_octave'] = float(np.polyfit(np.log2(k[valid]), 20 * np.log10(hv[valid]), 1)[0])
    else:
        out['slope_db_octave'] = float('nan')
    # Attack: from the start to 90 % (-1 dB) of the held level, in ms and periods.
    env = envelope(y_held)
    t = first_time(env, level * 10 ** (-1 / 20))
    out['attack_ms'] = 1000 * t
    out['attack_periods'] = t * f
    # Release: from the note-off to 40 dB below the held level.
    out['release_ms'] = 1000 * first_time(envelope(y_release), level * .01, above=False)
    # Held note: spread of pitch (4 windows) and level (10 windows) over [held - 1, held).
    b = int((held - 1) * RATE)
    quarter = RATE // 4
    cents = [1200 * np.log2(refine(y_held[b + i * quarter:b + (i + 1) * quarter], m * f0,
                                   .01) / (m * f)) for i in range(4)]
    out['pitch_spread_cents'] = float(np.nanmax(cents) - np.nanmin(cents))
    tenth = RATE // 10
    levels = [db(rms(y_held[b + i * tenth:b + (i + 1) * tenth])) for i in range(10)]
    out['level_spread_db'] = float(max(levels) - min(levels))
    # Regimes during the attack (40 ms windows over the first second): a transient octave
    # that settles on the fundamental is natural; one that stays is an octaviation.
    w = int(.04 * RATE)
    out['attack_regimes'] = [regime(y_held[i:i + w], f) if rms(y_held[i:i + w]) > .05 * level
                             else 0 for i in range(0, RATE, w)]
    return out


def run_worker(script, coupling, *args, cwd=None):
    """Run `script worker <coupling> args...` with the coupling selected; returns its JSON."""
    env = dict(os.environ, VIBEORGAN_JET_COUPLING=coupling)
    done = subprocess.run([sys.executable, str(script), 'worker', coupling, *map(str, args)],
                          env=env, cwd=cwd, capture_output=True, text=True)
    if done.returncode:
        raise RuntimeError(f'{script} worker {coupling} failed:\n{done.stderr}')
    return json.loads(done.stdout)


def write_wav(path, x, rate=RATE):
    import wave
    path.parent.mkdir(parents=True, exist_ok=True)
    data = np.clip(np.asarray(x) * 32767, -32768, 32767).astype('<i2')
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(data.tobytes())
