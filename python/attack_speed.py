"""Hold the tone and the level of the flues while their speech gets slower.

``pipe_character.JET_SPEECH`` slows the jet of each flue family, so that a note builds up over
as many periods as a recorded pipe (docs/FLUE_ATTACK_SPEED.md). The slower jet also makes fewer
partials. This tool brings H1-H8 of every held note back to what they were, in the flue sources
from which the examples are generated (``factory_presets.json``, ``mutation_extensions.json``):

* the H2-H8 trims take the difference between the two jets, measured note by note. They are a
  linear equalizer after the pipe, so they do not touch the speech;
* ``outputLevel`` keeps the level;
* the lowest pipes of the Gambe get a slightly wider bore (``bore_factor``), which speeds up
  their speech: a narrow pipe loses more, and the C2 of the Romantic Gambe took 0.7 s.

The Quintadena copies the rows of the Bourdon but its mouth is lower, so its jet changes in
another way: it gets its own corrections, which ``catalogue_voicing.py`` adds (``corrections``).

Partials more than 45 dB below the fundamental are left alone, and there are no trims above H8.

    python attack_speed.py apply [--workers 8]
    python attack_speed.py revert

``attack_speed.json`` keeps the values before and after, so ``apply`` starts from the originals
when run again. Revert this tool before ``compass_spectrum.py revert`` and
``jet_drive_trims.py fit``, and apply it again after them. Then regenerate the examples.
"""
import argparse
import json
import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

from bank_io import MODELS
from compass_spectrum import load_sources, response_db, save_sources
from harmonic_voicing import HARMONICS, VOICING_NAMES
from json_io import write_json_atomic
from pipe_character import _fade, character_for, offset_trims
from pitch import frequency_status, sounding_freq

ROOT = Path(__file__).resolve().parent
STORE = ROOT / 'attack_speed.json'
SR = 48000
INDEX = MODELS['flue'].PARAM_INDEX
TRIMS = [INDEX[name] for name in VOICING_NAMES]
LEVEL, BORE = INDEX['outputLevel'], INDEX['boreDiameter']
COLUMNS = [*TRIMS, LEVEL, BORE]
FLOOR_DB = -45.     # lower partials keep the level of the new jet: near the noise, a trim adds hiss
LEVEL_MAX = 4.      # outputLevel bound (OrganSchema.h)
TOLERANCE_DB = 1.   # a note further off than this is reported
LOST_DB = 6.        # a pipe whose fundamental stays this far off is mute: it keeps its row
REGIME_DB = 15.     # a larger change of the fundamental is another regime, not a slower speech
OWN_MOUTH = ('Quintadena',)  # derived voices with another mouth than their parent
BASS_KEY, BASS_NOTES, BASS_BORE = 44, 8, .12


def bore_factor(name, frequency):
    """1 above G#2, rising to 1.12 at C2 and below, for the Gambe."""
    if name != 'Gambe':
        return 1.
    key = 69 + 12 * math.log2(frequency / 440)
    return 1 + BASS_BORE * min(1., max(0., (BASS_KEY - key) / BASS_NOTES))


def held(row, frequency, character, order):
    """Level (dB) of the partials of the speaking regime, by harmonic of the pipe."""
    from native_pipe import NativePipe
    pitch = frequency * order
    with NativePipe('flue', row, frequency, seed=3, character=character) as pipe:
        pipe.gate = True
        x = pipe.process(int(max(1.5, 150 / pitch) * SR))
    x = x[-int(max(.4, 40 / pitch) * SR):]
    spectrum = np.abs(np.fft.rfft(x * np.hanning(len(x)), 4 * len(x))) * 4 / len(x)
    out = {}
    for h in range(order, HARMONICS[-1] + 1, order):
        b = round(h * frequency * 4 * len(x) / SR)
        if h * frequency < .45 * SR and b + 13 < len(spectrum):
            out[h] = 20 * math.log10(spectrum[max(b - 12, 0):b + 13].max() + 1e-12)
    return out


def corrections(name):
    """Trim offsets (128 x 7, dB) and level factors (128) of a derived voice, or None."""
    if not STORE.exists():
        return None
    table = json.loads(STORE.read_text(encoding='utf-8')).get('derived', {}).get(name)
    if not table:
        return None
    # Notes outside the table take the nearest note.
    notes = sorted(map(int, table))
    rows = np.array([table[str(min(max(note, notes[0]), notes[-1]))] for note in range(128)])
    return rows[:, :-1], rows[:, -1]


def compensated(job):
    """New [trims, level, bore] of one row and its largest error (dB), or None. The optional
    start is the row to correct, when it is not the reference row itself."""
    name, frequency, row, *start = job
    if frequency_status(frequency) or row[LEVEL] <= 0:
        return None
    # The mouth tone ends before the held note and is fitted after this tool: leave it out.
    old, new = ({k: v for k, v in character_for('flue', name, speech=speech).items()
                 if not k.startswith('mouth_tone_')} for speech in (False, True))
    order = int(new.get('speaking_mode', 1))
    if old == new or frequency * order >= .45 * SR:
        return None
    before = held(row, frequency, old, order)
    row = [float(x) for x in (start[0] if start else row)]
    original = [row[c] for c in COLUMNS]
    row[BORE] = round(row[BORE] * bore_factor(name, frequency), 6)
    active = [h for h in HARMONICS if h > order and h in before and _fade(h * frequency) >= .5
              and before[h] > before[order] + FLOOR_DB]
    # The second pass takes what the first left (noise, limits of the trims).
    for _ in range(2):
        after = held(row, frequency, new, order)
        change = {h: before[h] - after[h] for h in after}
        if abs(change[order]) > REGIME_DB:
            return original, abs(change[order])
        offsets = [change[h] - change[order] if h in active else 0. for h in HARMONICS]
        trims = [row[c] for c in TRIMS]
        fitted = [round(t, 4) for t in offset_trims(trims, new, frequency, offsets)]
        # The skirts of the sections also reach the fundamental.
        skirt = (response_db(fitted, new, 'flue', frequency)
                 - response_db(trims, new, 'flue', frequency))[order - 1]
        for c, value in zip(TRIMS, fitted):
            row[c] = value
        row[LEVEL] = round(min(LEVEL_MAX, row[LEVEL] * 10 ** ((change[order] - skirt) / 20)), 6)
    after = held(row, frequency, new, order)
    if abs(before[order] - after[order]) > LOST_DB:
        return original, abs(before[order] - after[order])
    return [row[c] for c in COLUMNS], max(abs(before[h] - after[h]) for h in (order, *active))


def restore(voices):
    """Put back the originals of the rows this tool wrote and nobody changed since."""
    if not STORE.exists():
        return
    stored = json.loads(STORE.read_text(encoding='utf-8'))['voices']
    for name, kind, *_, rows in voices:
        for note, (before, after) in stored.get(name, {}).items():
            if kind == 'flue' and [rows[note][c] for c in COLUMNS] == after:
                for c, value in zip(COLUMNS, before):
                    rows[note][c] = value


def apply(workers):
    factory, extensions, voices = load_sources()
    restore(voices)
    voices = [v for v in voices if v[1] == 'flue']
    jobs = [((name, note), (name, sounding_freq(int(note), ratio), row))
            for name, _, _, ratio, _, rows in voices for note, row in rows.items()]
    with ProcessPoolExecutor(max_workers=workers) as pool:
        results = dict(zip([key for key, _ in jobs],
                           pool.map(compensated, [job for _, job in jobs], chunksize=8)))
    store = {}
    for name, *_, rows in voices:
        errors = {}
        for note, row in rows.items():
            if results[name, note] is None:
                continue
            after, errors[note] = results[name, note]
            store.setdefault(name, {})[note] = [[row[c] for c in COLUMNS], after]
            for c, value in zip(COLUMNS, after):
                row[c] = value
        if errors:
            far = {n: round(e, 1) for n, e in errors.items() if e > TOLERANCE_DB}
            print(f'{name}: {len(errors)} notes, error median '
                  f'{np.median(list(errors.values())):.2f} dB', f'beyond {TOLERANCE_DB:g} dB: {far}'
                  if far else '', flush=True)
    save_sources(factory, extensions)
    derived = derived_corrections(voices, store, workers)
    write_json_atomic(STORE, {'about': 'H2-H8 trims, outputLevel and boreDiameter [before, after] '
                                       'attack_speed.py; derived: added trims and level factor',
                              'voices': store, 'derived': derived}, final_newline=True)


def derived_corrections(voices, store, workers):
    """Corrections of the voices of OWN_MOUTH: {name: {note: [seven trims, level factor]}}."""
    from catalogue_voicing import DERIVED
    from harmonic_voicing import VOICING_TOOL_DB
    out = {}
    for name, parent, octaves, _, eq in DERIVED:
        if name not in OWN_MOUTH:
            continue
        ratio, rows = next((v[3], v[5]) for v in voices if v[0] == parent)
        jobs, starts = [], []
        for note, (before, after) in store[parent].items():
            old, new = list(rows[note]), list(rows[note])
            for row, values in ((old, before), (new, after)):
                for c, value in zip(COLUMNS, values):
                    row[c] = value
                for c, db in zip(TRIMS, eq):
                    row[c] = float(np.clip(row[c] + db, -VOICING_TOOL_DB, VOICING_TOOL_DB))
            jobs.append((name, sounding_freq(int(note), ratio), old, new))
            starts.append((int(note), new))
        with ProcessPoolExecutor(max_workers=workers) as pool:
            results = list(pool.map(compensated, jobs, chunksize=8))
        assert octaves == 0
        out[name] = {}
        for (note, start), result in zip(starts, results):
            if result is not None:
                fitted = result[0]
                out[name][str(note)] = [round(a - start[c], 4) for a, c in zip(fitted, TRIMS)] + [
                    round(fitted[len(TRIMS)] / start[LEVEL], 6)]
        errors = [r[1] for r in results if r is not None]
        print(f'{name}: {len(errors)} notes, error median {np.median(errors):.2f} dB, '
              f'max {max(errors):.1f} dB', flush=True)
    return out


def revert():
    factory, extensions, voices = load_sources()
    restore(voices)
    save_sources(factory, extensions)
    STORE.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('command', choices=('apply', 'revert'))
    parser.add_argument('--workers', type=int, default=8)
    args = parser.parse_args()
    if args.command == 'apply':
        apply(args.workers)
    else:
        revert()


if __name__ == '__main__':
    main()
