"""Revoice the flue (jet_drive) sources of the examples and the factory catalogue.

Sources are the flue presets of ``factory_presets.json`` and the low extension rows of
``mutation_extensions.json``; every example voice, stop, tonal library and organ is generated
from them. For every playable note of each source voice (derived ranks reuse rows beyond C1-C8):

1. Chiff: the attack noise is raised by 1 dB (``noiseAttack`` x 1.122). ``noiseSustain`` is
   divided by the same factor, so the steady breath noise is unchanged. (A chiff peak 1 dB above
   the steady tone was tried first: the jet saturation limits the peak to +0.1 to +0.8 dB even
   with ``noiseAttack`` at its maximum, so that target is out of reach in this model.)
2. Tuning: ``lengthOffset`` is recalibrated where the steady pitch is more than 0.1 cent off
   (largest error of two noise seeds).
3. Timbre: where the spectral centroid of adjacent notes differs by more than about 9 %, the
   post-pipe harmonic equalizer (``harmonic2Gain``-``harmonic8Gain``) interpolates the partial
   balance over six notes on each side, so a step becomes a ramp. Partials more than 40 dB
   below the fundamental are left alone.
4. Level: ``outputLevel`` (a linear gain after the pipe's non-linearity, so the timbre is
   unchanged) makes the perceived level follow ``flue_level_curve.target_db``: constant up to
   the middle of the C4 octave, then falling 1.5 dB per octave. Perceived level weights the
   first eight partials with the ISO 226:2003 equal-loudness contour at 70 phon. The C4 octave
   keeps its level, and no note rises more than 6 dB above the local trend of its former level,
   so the deepest notes of 16' stops stay somewhat softer than the middle.

Extension rows get steps 1-2 and the level change of the parent's nearest row.

Pipeline (from python/):
    python revoice_flues.py sources     # once: rewrites the two source files
    python export_presets.py; python export_compositions.py
    python revoice_flues.py table       # perceived level of every generated flue voice
    python export_presets.py; python export_compositions.py   # generators apply the curve per stop
    python tune_catalogue.py            # tuning report

``sources`` is relative (chiff +1 dB, level boost) and must not be run twice.
"""
import argparse
import glob
import json
import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

import flue_tuning as model
from native_engine import NativePipe
from pitch import frequency_status, sounding_freq
from pitch_estimator import estimate_pitch
from json_io import write_json_atomic
from flue_level_curve import ANCHOR_KEYS, TABLE, local_fit, target_db, voice_key

ROOT = Path(__file__).resolve().parent.parent
SR = 48000
CHIFF_DB = 1.0
PITCH_TOLERANCE = 0.1  # cents
MAX_BOOST_DB = 6.0     # No note gets more than 6 dB above its former electrical level.

INDEX = model.PARAM_INDEX
P_ATTACK, P_SUSTAIN = INDEX["noiseAttack"], INDEX["noiseSustain"]
P_LEVEL, P_OFFSET = INDEX["outputLevel"], INDEX["lengthOffset"]
ATTACK_MAX, SUSTAIN_MAX, LEVEL_MAX = 2.0, 1.0, 2.0

# ISO 226:2003 parameters at the 29 standard frequencies.
_F = [20, 25, 31.5, 40, 50, 63, 80, 100, 125, 160, 200, 250, 315, 400, 500, 630, 800, 1000,
      1250, 1600, 2000, 2500, 3150, 4000, 5000, 6300, 8000, 10000, 12500]
_AF = [.532, .506, .480, .455, .432, .409, .387, .367, .349, .330, .315, .301, .288, .276, .267,
       .259, .253, .250, .246, .244, .243, .243, .243, .242, .242, .245, .254, .271, .301]
_LU = [-31.6, -27.2, -23.0, -19.1, -15.9, -13.0, -10.3, -8.1, -6.2, -4.5, -3.1, -2.0, -1.1, -.4,
       0., .3, .5, 0., -2.7, -4.1, -1., 1.7, 2.5, 1.2, -2.1, -7.1, -11.2, -10.7, -3.1]
_TF = [78.5, 68.7, 59.5, 51.1, 44.0, 37.5, 31.5, 26.5, 22.1, 17.9, 14.4, 11.4, 8.6, 6.2, 4.4,
       3.0, 2.2, 2.4, 3.5, 1.7, -1.3, -4.2, -6.0, -5.4, -1.5, 6.0, 12.6, 13.9, 12.3]


def _spl(i, phon=70.):
    a = 4.47e-3 * (10 ** (.025 * phon) - 1.15) + (.4 * 10 ** ((_TF[i] + _LU[i]) / 10 - 9)) ** _AF[i]
    return 10 / _AF[i] * math.log10(a) - _LU[i] + 94


_WEIGHT = [_spl(17) - _spl(i) for i in range(len(_F))]


def loudness_weight(f):
    """dB to add to a partial at f so that it counts as much as an equally loud 1 kHz tone."""
    if f <= _F[0]:
        return _WEIGHT[0]
    if f >= _F[-1]:
        return _WEIGHT[-1]
    i = int(np.searchsorted(_F, f)) - 1
    t = math.log(f / _F[i]) / math.log(_F[i + 1] / _F[i])
    return _WEIGHT[i] + t * (_WEIGHT[i + 1] - _WEIGHT[i])


def boost_ceiling(levels):
    """Local trend of the former level plus MAX_BOOST_DB (the cap does not copy former steps)."""
    return {k: v + MAX_BOOST_DB for k, v in local_fit(levels).items()}


def _windowed_peak(x, f):
    n = max(int(SR * 2 / f), int(SR * .004))
    c = np.concatenate([[0.], np.cumsum(x * x)])
    starts = np.arange(0, max(1, len(x) - n), max(1, n // 2))
    return float(np.sqrt(np.max(c[starts + n] - c[starts]) / n))


def render(row, f, seed=1729, character=None):
    """Attack (first part) and steady state of one pipe (with its voice character)."""
    with NativePipe("flue", tuple(row), f, seed, character=character) as pipe:
        pipe.gate = True
        attack = pipe.process(int(SR * max(.35, 8 / f)))
        pipe.process(int(SR * max(.4, 30 / f)))
        steady = pipe.process(int(SR * max(.3, 16 / f)))
    return attack, steady


def analyse(row, f, seed=1729, character=None):
    attack, steady = render(row, f, seed, character)
    if not (np.isfinite(attack).all() and np.isfinite(steady).all()):
        return None
    rms = float(np.sqrt(np.mean(steady * steady)))
    if rms <= 0:
        return None
    chiff = 20 * math.log10(max(_windowed_peak(attack, f), 1e-12) / _windowed_peak(steady, f))
    spectrum = np.abs(np.fft.rfft(steady * np.hanning(len(steady))))
    partials = []
    for k in range(1, 9):
        b = round(k * f * len(steady) / SR)
        partials.append(float(spectrum[b - 1:b + 2].max()) ** 2 if b + 1 < len(spectrum) else 0.)
    total = sum(partials) or 1e-30
    weighted = sum(p * 10 ** (loudness_weight((k + 1) * f) / 10) for k, p in enumerate(partials))
    pitch = estimate_pitch(steady, SR, f > 2000)
    return {"rms": rms, "chiff": chiff, "loudness": 10 * math.log10(rms * rms * weighted / total),
            "partials": partials,
            "cents": None if pitch is None else 1200 * math.log2(pitch / f)}


def set_chiff(row, f):
    """Raise the attack noise by 1 dB; noiseAttack * noiseSustain (steady breath) is kept."""
    row = list(row)
    attack, sustain = row[P_ATTACK], row[P_SUSTAIN]
    if attack <= 0:
        return row, None
    scale = min(10 ** (CHIFF_DB / 20), ATTACK_MAX / attack)
    row[P_ATTACK] = attack * scale
    row[P_SUSTAIN] = sustain / scale
    return row, 20 * math.log10(scale)


def robust_cents(row, f):
    values = []
    for seed in (42, 7391):
        r = analyse(row, f, seed)
        if r is None or r["cents"] is None:
            return None
        values.append(r["cents"])
    return max(values, key=abs)


def retune(row, f):
    row = list(row)
    error = robust_cents(row, f)
    if error is None or abs(error) <= PITCH_TOLERANCE:
        return row, error
    period = model.pipe_period(f, np.array(row))
    slope = -1200 / (math.log(2) * period * 1000 / SR)  # cents per ms of lengthOffset
    lo, hi = model.PARAMS[P_OFFSET][2:4]
    best = (abs(error), row[P_OFFSET], error)
    for _ in range(6):
        row[P_OFFSET] = float(np.clip(row[P_OFFSET] - error / slope, lo, hi))
        error = robust_cents(row, f)
        if error is None:
            break
        if abs(error) < best[0]:
            best = (abs(error), row[P_OFFSET], error)
        if abs(error) <= PITCH_TOLERANCE:
            break
    row[P_OFFSET] = best[1]
    return row, best[2]


TIMBRE_JUMP = 1.5   # 12 * log2 of the adjacent-note change in spectral centroid (about 9 %).
TIMBRE_WINDOW = 6   # notes on each side of a jump over which the spectrum is interpolated.
H_INDEX = [INDEX[f"harmonic{h}Gain"] for h in range(2, 9)]


def centroid(partials):
    return sum((k + 1) * p for k, p in enumerate(partials)) / max(sum(partials), 1e-30)


def eq_reach(h, f):
    """Share of a harmonicNGain that reaches the partial (the compiler fades it near Nyquist)."""
    x = min(max(math.log(.45 * SR / (h * f)) / math.log(.45 / .14), 0.), 1.)
    return x * x * (3 - 2 * x)


def smooth_timbre(values, multiplier, notes):
    """Turn adjacent-note spectral steps into ramps with the post-pipe harmonic equalizer."""
    keys = sorted(notes)
    fixed = 0
    for _ in range(2):
        spectra = {}
        for k in keys:
            r = analyse(values[k], sounding_freq(k, multiplier))
            if r and r["partials"][0] > 0:
                spectra[k] = r["partials"]
        jumps = [k for a, k in zip(keys, keys[1:]) if a in spectra and k in spectra and k == a + 1
                 and abs(12 * math.log2(centroid(spectra[k]) / centroid(spectra[a]))) > TIMBRE_JUMP]
        if not jumps:
            break
        for n in jumps:
            a, b = n - TIMBRE_WINDOW - 1, n + TIMBRE_WINDOW
            if a not in spectra or b not in spectra:
                continue
            fixed += 1
            rel = {m: [10 * math.log10(max(p, 1e-30) / spectra[m][0]) for p in spectra[m][1:]]
                   for m in range(a, b + 1) if m in spectra}
            for m in range(a + 1, b):
                if m not in rel:
                    continue
                t = (m - a) / (b - a)
                f = sounding_freq(m, multiplier)
                for i, j in enumerate(H_INDEX):
                    want = rel[a][i] + t * (rel[b][i] - rel[a][i])
                    if min(want, rel[m][i]) < -40:
                        continue  # Partials too weak to measure reliably are left alone.
                    reach = eq_reach(i + 2, f)
                    if reach < .2:
                        continue
                    delta = max(-6., min(6., want - rel[m][i])) / reach
                    values[m][j] = max(-36., min(36., values[m][j] + delta))
    return fixed


def voice_job(job):
    """Chiff and tuning for every playable note of one voice, then the level curve."""
    key, multiplier, values = job
    values = [list(r) for r in values]
    notes = {}
    for note, row in enumerate(values):
        f = sounding_freq(note, multiplier)
        if frequency_status(f) or row[P_LEVEL] <= 0:
            continue
        row, chiff = set_chiff(row, f)
        row, cents = retune(row, f)
        result = analyse(row, f)
        if result is None:
            continue
        values[note] = row
        notes[note] = {"chiff": chiff, "cents": cents}
    timbre_fixes = smooth_timbre(values, multiplier, notes) if notes else 0
    for note in list(notes):
        result = analyse(values[note], sounding_freq(note, multiplier))
        if result is None:
            del notes[note]
            continue
        notes[note]["loudness"] = result["loudness"]
        notes[note]["timbre_fixes"] = timbre_fixes
    if notes:
        keys = sorted(notes)
        anchor = [k for k in keys if k in ANCHOR_KEYS] or keys
        offset = np.mean([notes[k]["loudness"] - target_db(k) for k in anchor])
        ceiling = boost_ceiling({k: notes[k]["loudness"] for k in keys})
        for k in keys:
            want = min(offset + target_db(k), ceiling[k]) - notes[k]["loudness"]
            old = values[k][P_LEVEL]
            new = min(old * 10 ** (want / 20), LEVEL_MAX)
            values[k][P_LEVEL] = new
            notes[k]["clipped"] = bool(new < old * 10 ** (want / 20) - 1e-12)
            notes[k]["level_db"] = float(want)
            notes[k]["applied_db"] = float(20 * math.log10(new / old))
        # Notes outside the used range follow the nearest corrected note.
        for note in range(128):
            if note in notes or not (keys[0] > note or note > keys[-1]):
                continue
            edge = keys[0] if note < keys[0] else keys[-1]
            if values[note][P_LEVEL] > 0:
                values[note][P_LEVEL] = min(values[note][P_LEVEL] * 10 ** (notes[edge]["applied_db"] / 20), LEVEL_MAX)
    return key, values, notes


def revoice_sources(workers):
    factory_path = ROOT / 'python/factory_presets.json'
    factory = json.loads(factory_path.read_text(encoding='utf-8'))
    names = [p[0] for p in model.PARAMS]
    flues = [p for p in factory['presets'] if p['type'] == 'flue']
    assert all(p['parameters'] == names for p in flues)
    jobs = [(p['register'], p['frequency_multiplier'], p['values']) for p in flues]
    report, old = {}, {p['register']: [list(r) for r in p['values']] for p in flues}
    with ProcessPoolExecutor(max_workers=workers) as pool:
        for preset, (name, values, notes) in zip(flues, pool.map(voice_job, jobs)):
            preset['values'] = values
            report[name] = notes
            print(f'{name}: {len(notes)} notes', flush=True)
    write_json_atomic(factory_path, factory, final_newline=factory_path.read_text().endswith('\n'))

    # Low extensions of derived ranks: chiff and tuning, and the parent's level change.
    from mutation_ranks import RANKS
    ext_path = ROOT / 'python/mutation_extensions.json'
    extensions = json.loads(ext_path.read_text(encoding='utf-8'))
    parents = {p['register']: p for p in flues}
    for recipe in RANKS:
        rows = extensions.get(recipe.name)
        if not rows or recipe.parent not in parents:
            continue
        parent = parents[recipe.parent]
        ratio = parent['frequency_multiplier'] * 2. ** recipe.octaves
        edge = 0 if recipe.octaves < 0 else 127
        scale = parent['values'][edge][P_LEVEL] / old[recipe.parent][edge][P_LEVEL]
        for midi, row in rows.items():
            f = sounding_freq(int(midi), ratio)
            row, _ = set_chiff(row, f)
            row, cents = retune(row, f)
            row[P_LEVEL] = min(LEVEL_MAX, row[P_LEVEL] * scale)
            rows[midi] = row
            print(f'{recipe.name} extension {midi}: {cents} cents', flush=True)
    write_json_atomic(ext_path, extensions, final_newline=ext_path.read_text().endswith('\n'))

    flat = [n for notes in report.values() for n in notes.values()]
    cents = [abs(n['cents']) for n in flat if n['cents'] is not None]
    return {
        'voices': len(report), 'notes': len(flat),
        'pitch_cents_max': max(cents), 'pitch_over_tolerance': sum(c > PITCH_TOLERANCE for c in cents),
        'level_change_db': [min(n['applied_db'] for n in flat), max(n['applied_db'] for n in flat)],
        'timbre_steps_smoothed': {k: next(iter(v.values()))['timbre_fixes'] for k, v in report.items()
                                  if v and next(iter(v.values()))['timbre_fixes']},
    }


def walk(node, found):
    if isinstance(node, dict):
        if node.get('type') == 'flue' and 'values' in node and 'frequency_multiplier' in node:
            found.append(node)
        for value in node.values():
            walk(value, found)
    elif isinstance(node, list):
        for value in node:
            walk(value, found)


def table_job(job):
    key, multiplier, values, character = job
    levels = {}
    for note in range(128):
        f = sounding_freq(note, multiplier)
        if frequency_status(f) or values[note][P_LEVEL] <= 0:
            continue
        result = analyse(values[note], f, character=character)
        if result is not None:
            levels[str(note)] = round(result['loudness'], 3)
    return key, levels


def measure_table(workers):
    patterns = ['examples/**/*.organ.json', 'examples/**/*.stop.json', 'examples/**/*.voice.organ']
    unique = {}
    for pattern in patterns:
        for path in glob.glob(str(ROOT / pattern), recursive=True):
            found = []
            walk(json.loads(Path(path).read_text(encoding='utf-8-sig')), found)
            for voice in found:
                character = voice.get('character')
                key = voice_key(voice['frequency_multiplier'], voice['values'], character)
                # Jet-drive voices are measured with their character (the jet model);
                # other voices as before, on the bank alone.
                unique.setdefault(key, (key, voice['frequency_multiplier'], voice['values'],
                                        character if character and character.get('jet_drive') else None))
    table = {}
    with ProcessPoolExecutor(max_workers=workers) as pool:
        for key, levels in pool.map(table_job, unique.values()):
            table[key] = levels
    write_json_atomic(TABLE, dict(sorted(table.items())), final_newline=True)
    return {'voices': len(table)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('command', choices=('sources', 'table'))
    ap.add_argument('--workers', type=int, default=6)
    args = ap.parse_args()
    if args.command == 'sources':
        print(json.dumps(revoice_sources(args.workers), indent=2))
    else:
        print(json.dumps(measure_table(args.workers), indent=2))


if __name__ == '__main__':
    main()
