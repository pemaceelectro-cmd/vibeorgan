"""Residual harmonic trims of the jet-drive flue sources (docs/jet_drive/04_VOICING.md, section 4).

The flue banks carry a post-pipe equalizer (``harmonic2Gain``-``harmonic8Gain``) fitted to
the original loop, whose raw tone is almost a sine: +20 dB on H2 of a Principal, +30 dB on
the upper partials of a Gamba. The jet drive makes its own partials, so these trims would
count them twice. This tool replaces them, in the flue sources from which every example is
generated (``factory_presets.json`` and the low extension rows of ``mutation_extensions.json``),
by residual trims: for every note, the steady partials H2-H8 of the jet-drive pipe (family
character of ``pipe_character.JET_FAMILIES``, no trims) are brought to those of the voice as
it was voiced on the original loop. Partials of that reference more than 40 dB below the
fundamental keep the jet's own level (the near-zero even partials of the original stopped
pipes, for example, are not imposed). The tone of every stop and tonal style is kept; the
transients and the partial dynamics come from the jet model. The size of the residual trims
measures what the physical model alone does not give (report: ``--report``). The output
level of each note (``outputLevel``, a linear gain after the pipe) is then set so that the
jet-drive pipe keeps the perceived level of the original voicing (revoice_flues weighting), so
the relative levels of notes, stops and registrations, and the generators' level curve
(flue_level_curve), are unchanged.

The original trims and levels are stored once in ``jet_drive_trims.json``; ``fit`` always starts from
them (idempotent) and ``revert`` restores them, for a return to the original loop
(together with ``pipe_character.JET_ENABLED = False``).

Pipeline (from python/), then regenerate the examples (docs/jet_drive/04_VOICING.md):
    python jet_drive_trims.py fit [--workers 8]
    python jet_drive_trims.py revert
"""
import argparse
import json
import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

from bank_io import MODELS
from jet_drive_voicing import loudness
from json_io import write_json_atomic
from native_pipe import NativePipe
from pipe_character import HARMONICS, _fade, character_for, voicing_db
from pitch import frequency_status, sounding_freq

ROOT = Path(__file__).resolve().parent
FACTORY = ROOT / 'factory_presets.json'
EXTENSIONS = ROOT / 'mutation_extensions.json'
STORE = ROOT / 'jet_drive_trims.json'
SR = 48000
IX = MODELS['flue'].PARAM_INDEX
COLUMNS = [IX[f'harmonic{h}Gain'] for h in HARMONICS]
FLOOR_DB = -40.     # reference partials below this keep the jet's own level
LIMIT_DB = 36.      # VOICING_TOOL_DB
LEVEL_MAX = 4.      # outputLevel bound (OrganSchema.h)
P_LEVEL = IX['outputLevel']
# Timbre along the compass (docs/FLUE_COMPASS_VOICING.md): bass pipes give more harmonics
# than treble pipes (Pykett, Silbermann principals: the upper spectral slope steepens from
# about -17 dB/octave in the bass to -22 dB/octave in the treble; the second harmonic grows
# towards the bass). The reference spectrum is tilted by TILT_DB x log2(k) on the k-th
# partial, TILT_DB = 1.5 dB per keyboard octave below C4 (positive) or above (negative),
# at most +/-6 dB: C2 +3 dB on H2, +6 dB on H4; C6 -3 dB on H2, -6 dB on H4. Open pipes
# only: the bass of stopped pipes stays dominated by its fundamental (a tilted Rohrflute C2
# had its twelfth 6 dB above the fundamental).
TILT_DB_PER_OCTAVE = 1.5
TILT_LIMIT_DB = 6.
TILT_CENTRE = 60


def compass_tilt_db(frequency, k):
    key = 69 + 12 * math.log2(frequency / 440)
    s = max(-TILT_LIMIT_DB, min(TILT_LIMIT_DB, TILT_DB_PER_OCTAVE * (TILT_CENTRE - key) / 12))
    return s * math.log2(k)


def partials(row, f, character, target):
    """Steady H1-H8 of the speaking regime (dB relative to H1) and perceived level."""
    seconds = max(1.5, 150 / target)
    with NativePipe('flue', row, f, seed=3, character=character) as pipe:
        pipe.gate = True
        x = pipe.process(int(seconds * SR))
    seg = x[-int(max(.4, 40 / target) * SR):]
    if not np.isfinite(seg).all() or np.sqrt(np.mean(seg * seg)) < 1e-6:
        return None
    spectrum = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
    out = []
    for k in range(1, 9):
        b = round(k * target * len(seg) / SR)
        out.append(spectrum[max(b - 2, 0):b + 3].max() if b + 2 < len(spectrum) else 0.)
    out = np.array(out)
    if out[0] <= 0:
        return None
    return 20 * np.log10(np.maximum(out, 1e-12) / out[0]), loudness(seg, target)


def residual(job):
    """Residual trims of one row: (register, note, trims or None, detail)."""
    register, multiplier, note, row, original, level = job
    f = sounding_freq(note, multiplier)
    if frequency_status(f):
        return register, note, None, None
    character = character_for('flue', register, speech=False)
    order = int(character.get('speaking_mode', 1))
    order = 2 * order - 1 if row[IX['closed']] > .5 else order
    target = f * order
    if target >= .45 * SR:
        return register, note, None, None
    reference_row = np.array(row, dtype=float)
    reference_row[COLUMNS] = original
    reference_row[P_LEVEL] = level
    reference = partials(reference_row, f, dict(character, jet_drive=0.), target)
    raw_row = reference_row.copy()
    raw_row[COLUMNS] = 0.
    raw = partials(raw_row, f, character, target)
    if reference is None or raw is None:
        return register, note, None, None
    (reference, reference_level), (raw, _) = reference, raw
    # Wanted equalizer response at each partial of the speaking regime. The trims act on
    # the harmonics of the pipe frequency f (the regime is f times the order).
    want = {}
    for k in range(2, 9):
        h = k * order
        if h in HARMONICS and _fade(h * f) >= .5:
            tilt = 0. if row[IX['closed']] > .5 else compass_tilt_db(target, k)
            want[h] = (float(reference[k - 1] - raw[k - 1]) + tilt
                       if reference[k - 1] > FLOOR_DB else 0.)
    trims = [0.] * len(HARMONICS)
    for _ in range(16):
        error = {h: want[h] - voicing_db(trims, {}, f, h) for h in want}
        trims = [min(max(t + error[h] / _fade(h * f), -LIMIT_DB), LIMIT_DB) if h in error else 0.
                 for t, h in zip(trims, HARMONICS)]
    trims = [round(t, 4) for t in trims]
    voiced_row = raw_row.copy()
    voiced_row[COLUMNS] = trims
    voiced = partials(voiced_row, f, character, target)
    if voiced is None:
        return register, note, None, None
    factor = 10 ** ((reference_level - voiced[1]) / 20)
    new_level = round(float(min(LEVEL_MAX, level * factor)), 6)
    return register, note, (trims, new_level), dict(
        reference=[round(float(x), 2) for x in reference[1:]],
        raw=[round(float(x), 2) for x in raw[1:]],
        voiced=[round(float(x), 2) for x in voiced[0][1:]],
        level_change_db=round(20 * math.log10(new_level / level), 2) if level > 0 else None)


def sources():
    """Flue source rows: (register, multiplier, rows, container, key)."""
    factory = json.loads(FACTORY.read_text(encoding='utf-8'))
    extensions = json.loads(EXTENSIONS.read_text(encoding='utf-8'))
    from mutation_ranks import RANKS
    parents = {p['register']: p for p in factory['presets'] if p['type'] == 'flue'}
    out = []
    for preset in parents.values():
        out.append(('presets', preset['register'], preset['frequency_multiplier'],
                    {str(m): row for m, row in enumerate(preset['values'])}))
    for recipe in RANKS:
        rows = extensions.get(recipe.name)
        if rows and recipe.parent in parents:
            ratio = parents[recipe.parent]['frequency_multiplier'] * 2. ** recipe.octaves
            out.append(('extensions', recipe.name, ratio, rows))
    return factory, extensions, out


def store_originals(found):
    if STORE.exists():
        return json.loads(STORE.read_text(encoding='utf-8'))
    data = {'about': __doc__.split('\n\n')[0], 'presets': {}, 'extensions': {}}
    for where, register, _, rows in found:
        data[where][register] = {m: [float(row[c]) for c in COLUMNS] + [float(row[P_LEVEL])]
                                 for m, row in rows.items()}
    write_json_atomic(STORE, data, final_newline=True)
    return data


def fit(workers, report_path=None):
    factory, extensions, found = sources()
    originals = store_originals(found)
    jobs = []
    for where, register, multiplier, rows in found:
        for m, row in rows.items():
            stored = originals[where][register][m]
            jobs.append((register, multiplier, int(m), row, stored[:-1], stored[-1]))
    results = {}
    with ProcessPoolExecutor(max_workers=workers) as pool:
        for register, note, trims, detail in pool.map(residual, jobs, chunksize=4):
            results[(register, note)] = (trims, detail)
    report = {}
    for where, register, multiplier, rows in found:
        sizes = []
        for m, row in rows.items():
            fitted, detail = results[(register, int(m))]
            stored = originals[where][register][m]
            # Rows outside the audible range or that do not speak keep their values.
            trims, level = fitted if fitted is not None else (stored[:-1], stored[-1])
            for c, t in zip(COLUMNS, trims):
                row[c] = t
            row[P_LEVEL] = level
            if fitted is not None:
                sizes.append(max(abs(t) for t in trims))
                report.setdefault(register, {})[m] = dict(detail, trims=trims, original=stored[:-1])
        print(f'{register}: residual |trim| median {np.median(sizes):.1f} dB, max {max(sizes):.1f} dB '
              f'(original median {np.median([max(abs(t) for t in originals[where][register][m][:-1]) for m in rows]):.1f} dB)',
              flush=True)
    write_json_atomic(FACTORY, factory, final_newline=FACTORY.read_text().endswith('\n'))
    write_json_atomic(EXTENSIONS, extensions, final_newline=EXTENSIONS.read_text().endswith('\n'))
    if report_path:
        Path(report_path).write_text(json.dumps(report, indent=1), encoding='utf-8')


def revert():
    factory, extensions, found = sources()
    originals = json.loads(STORE.read_text(encoding='utf-8'))
    for where, register, _, rows in found:
        for m, row in rows.items():
            stored = originals[where][register][m]
            for c, t in zip(COLUMNS, stored[:-1]):
                row[c] = t
            row[P_LEVEL] = stored[-1]
    write_json_atomic(FACTORY, factory, final_newline=FACTORY.read_text().endswith('\n'))
    write_json_atomic(EXTENSIONS, extensions, final_newline=EXTENSIONS.read_text().endswith('\n'))


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('command', choices=('fit', 'revert'))
    ap.add_argument('--workers', type=int, default=8)
    ap.add_argument('--report', type=Path)
    args = ap.parse_args()
    if args.command == 'fit':
        fit(args.workers, args.report)
    else:
        revert()


if __name__ == '__main__':
    main()
