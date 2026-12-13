"""Fit bounded radiation trims to measured uncoloured pipe spectra.

The baseline must contain measurements made with zero harmonic trims on
exactly the same physical bank. An older factory is accepted only as an
explicit offline migration input, never as a runtime compatibility path.
"""
import argparse
import math
from pathlib import Path
import numpy as np
from scipy.optimize import least_squares
from bank_io import MODELS, validate_bank
from character_profiles import PROFILES
from vox_humana_profile import spectral_targets
from harmonic_voicing import HARMONICS, VOICING_TOOL_DB, Q_PER_HARMONIC, VOICING_NAMES, band_weight, response_db
from json_io import read_json, write_json_atomic
from pitch import sounding_freq, playable_notes

ROOT = Path(__file__).resolve().parent
SR = 48000


def fit(f, measured, target, stopped=False):
    n = len(measured)
    hs = np.arange(1, n+1)
    if n < 2:
        return np.zeros(len(HARMONICS))
    weight = np.array([band_weight(h*f, SR) for h in hs[1:]])
    wanted = target[:n-1]
    # Very weak partials are dominated by noise. Do not boost them just to
    # force a numerical target; keep the corresponding upper bound small.
    upper = np.minimum(32., np.maximum(0., (measured[1:]+85)*1.5))
    if stopped:
        upper[::2] = 0.
    upper = np.maximum(upper, .00001)
    # Vectorized frequency response for the fit (same RBJ equations as DSP).
    w = 2*np.pi*hs*f/SR
    z = np.exp(-1j*w)[:, None]
    centers = 2*np.pi*hs[1:]*f/SR
    alpha = np.sin(centers)/(2*Q_PER_HARMONIC*hs[1:])
    cos = -2*np.cos(centers)
    def error(g):
        A = 10**(g*weight/40)
        num = 1+alpha*A+cos*z+(1-alpha*A)*z*z
        den = 1+alpha/A+cos*z+(1-alpha/A)*z*z
        db = 20*np.log10(np.maximum(np.abs(num/den), 1e-15)).sum(axis=1)
        priority = 1./np.sqrt(hs[1:]/2)
        return np.r_[priority*(measured[1:]+db[1:]-db[0]-wanted), .045*g]
    initial = np.clip(wanted-measured[1:], -VOICING_TOOL_DB, upper)
    sol = least_squares(error, initial, bounds=(-VOICING_TOOL_DB, upper), max_nfev=40, ftol=1e-5).x
    return np.pad(sol, (0, len(HARMONICS)-len(sol)))


def apply_profiles(data, report):
    """Apply profiles to a raw factory and matching per-note measurement rows."""
    from copy import deepcopy
    data = deepcopy(data)
    for rec in data['presets']:
        name = rec['register']
        model = MODELS[rec['type']]
        parameters = [s[0] for s in model.PARAMS]
        old_names = rec['parameters']
        old = np.asarray(rec['values'])
        core = [k for k in parameters if k not in VOICING_NAMES]
        if [k for k in old_names if k not in VOICING_NAMES] != core:
            raise ValueError(f'Unexpected input schema: {name}')
        bank = np.zeros((128, len(parameters)))
        for k in core:
            bank[:, model.PARAM_INDEX[k]] = old[:, old_names.index(k)]
        j = model.PARAM_INDEX['outputLevel']
        idx = [model.PARAM_INDEX[k] for k in VOICING_NAMES]
        rows = report[name].get('rows', report[name].get('after_rows'))
        notes = np.array([r['midi'] for r in rows])
        if list(notes) != list(playable_notes(rec['frequency_multiplier'])):
            raise ValueError(f'Incomplete or mismatched measurement notes: {name}')
        if any(r['error_cents'] is None or abs(r['error_cents']) > 2 for r in rows):
            raise ValueError(f'Unstable baseline measurements: {name}')
        profile = np.asarray(PROFILES[name], float)
        # Set continuous *audible* targets, rather than smoothing filter gains
        # over a source with real note-dependent harmonic cancellations.
        targets = np.full((len(rows), len(HARMONICS)), np.nan)
        for i, r in enumerate(rows):
            f = sounding_freq(r['midi'], rec['frequency_multiplier'])
            raw = np.asarray(r['harmonics'][1:])
            n = len(raw)
            desired = (spectral_targets(f, np.arange(2, n+2)) if name == "Vox humana" else
                     profile[:n]-max(-1., math.log2(f/440))*np.linspace(.8, 2.2, len(profile))[:n])
            # Keep boosts feasible even at a local notch or noise floor.
            weights = np.array([band_weight(h*f, SR) for h in HARMONICS[:n]])
            cap = np.minimum(28., np.maximum(0., (raw+83)*1.35))
            delta = np.minimum(desired-raw, cap)
            targets[i, :n] = raw+weights*delta
        # Greatest slope-limited lower envelope of attainable targets.
        # Do not constrain an inaudible partial below the analysis floor.
        for h in range(len(HARMONICS)):
            y = targets[:, h]
            valid = np.flatnonzero(np.isfinite(y))
            if len(valid):
                values = y[valid]
                y[valid] = np.minimum.reduce(values[None, :]+3.0*np.abs(valid[:, None]-valid[None, :]), axis=1)
        stopped = rec['type'] == 'flue' and bool(bank[69, model.PARAM_INDEX['closed']])
        corrections = []
        for i, r in enumerate(rows):
            f = sounding_freq(r['midi'], rec['frequency_multiplier'])
            corrections.append(fit(f, np.asarray(r['harmonics']), targets[i], stopped))
        corrections = np.array(corrections)
        for i, k in enumerate(idx):
            bank[:, k] = np.interp(np.arange(128), notes, corrections[:, i])
        for r in rows:
            m = r['midi']
            f = sounding_freq(m, rec['frequency_multiplier'])
            amps = np.asarray(r['harmonics'])
            if not len(amps):
                continue  # Highest fundamentals can exceed the analysis band.
            hs = np.arange(1, len(amps)+1)
            gains = bank[m, idx]
            response = response_db(SR, f, gains, hs)
            before = np.sum(10**(amps/10))
            after = np.sum(10**((amps+response)/10))
            bank[m, j] *= math.sqrt(before/max(after, 1e-30))
        bank[:, j] = np.clip(bank[:, j], 0, 2)
        rec['parameters'] = parameters
        rec['values'] = validate_bank(rec['type'], bank).tolist()
        print(name, 'maximum trim', round(np.max(np.abs(corrections)), 2), flush=True)
    data['version'] = 5
    return data


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--source', type=Path, required=True)
    p.add_argument('--baseline', type=Path, required=True)
    p.add_argument('--output', type=Path, default=ROOT/'factory_presets.json')
    a = p.parse_args()
    write_json_atomic(a.output, apply_profiles(read_json(a.source), read_json(a.baseline)['presets']))
