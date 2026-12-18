"""Brighter string flues: re-voice the Gambe and Salicional sources for a new string character.

The jet-drive strings were dark (docs/jet_drive/07_GEOMETRY.md, section 3.3): their raw tone
was almost a sine, the H2-H8 trims lifted H2-H6 by up to 36 dB, and nothing above H6 was left
(about -55 dB at H7 and -65 dB at H8 in C4, against -19 and -24 dB in the family profile). The
string character of ``pipe_character.JET_FAMILIES`` now gives a richer jet (lower mouth loss
and convection speed, docs/STRING_VOICING.md). This tool keeps the delivered tone and moves
the trims onto that jet, note by note, in the flue sources (``factory_presets.json``):

1. reference: the source row as delivered, with the character stored in the source;
2. raw: the same row without trims, with the new family character;
3. target: the reference partials H2-H8; from H7 up, a partial of the reference that falls
   more steeply than the family profile (``character_profiles.PROFILES``) is raised to the
   previous partial plus the profile's step, so the spectrum no longer stops after H6;
4. trims = target - raw (bounded to +/-36 dB), then ``outputLevel`` keeps the perceived
   level of the reference (jet_drive_voicing.loudness).

Run it before ``pipe_character.py`` writes the new character into the sources; once the
sources carry the new character, a second run moves the trims by 0.13 dB at most. Then
regenerate the examples as described in docs/STRING_VOICING.md.

    python string_voicing.py [--workers 4] [--report report.json]
"""
import argparse
import json
import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

from character_profiles import PROFILES
from jet_drive_trims import COLUMNS, FACTORY, LEVEL_MAX, LIMIT_DB, P_LEVEL, SR, partials
from json_io import write_json_atomic
from pipe_character import HARMONICS, _fade, character_for, voicing_db
from pitch import frequency_status, sounding_freq

# String sources and the profile that gives their upper slope.
STRING_SOURCES = ('Gambe', 'Salicional')
# First partial continued along the profile (H2-H6 keep the delivered tone).
CONTINUE_FROM = 7


def profile_steps(register):
    """Profile step (dB) from partial k - 1 to k, for k = 3..8."""
    p = PROFILES[register]
    return {k: p[k - 2] - p[k - 3] for k in range(3, 9)}


def solve_trims(want, f):
    trims = [0.] * len(HARMONICS)
    for _ in range(16):
        error = {h: want[h] - voicing_db(trims, {}, f, h) for h in want}
        trims = [min(max(t + error[h] / _fade(h * f), -LIMIT_DB), LIMIT_DB) if h in error else 0.
                 for t, h in zip(trims, HARMONICS)]
    return [round(t, 4) for t in trims]


def revoice(job):
    """New trims and level of one row: (register, note, (trims, level) or None, detail)."""
    register, multiplier, note, row, stored_character = job
    f = sounding_freq(note, multiplier)
    if frequency_status(f) or f >= .45 * SR:
        return register, note, None, None
    row = np.array(row, dtype=float)
    reference = partials(row, f, stored_character, f)
    raw_row = row.copy()
    raw_row[COLUMNS] = 0.
    character = character_for('flue', register)
    raw = partials(raw_row, f, character, f)
    if reference is None or raw is None:
        return register, note, None, None
    (reference, reference_level), (raw, _) = reference, raw
    steps = profile_steps(register)
    target, want = {}, {}
    for k in range(2, 9):
        value = float(reference[k - 1])
        if k >= CONTINUE_FROM and k - 1 in target:
            value = max(value, target[k - 1] + steps[k])
        target[k] = value
        if _fade(k * f) >= .5:
            want[k] = value - float(raw[k - 1])
    # The trims also move H1 a little (skirt of the H2 section) and the jet answers the
    # equalised partials: a second pass corrects the measured error of the first.
    voiced_row = raw_row.copy()
    for _ in range(2):
        trims = solve_trims(want, f)
        voiced_row[COLUMNS] = trims
        voiced = partials(voiced_row, f, character, f)
        if voiced is None:
            return register, note, None, None
        for k in want:
            want[k] += target[k] - float(voiced[0][k - 1])
    level = float(row[P_LEVEL])
    new_level = round(float(min(LEVEL_MAX, level * 10 ** ((reference_level - voiced[1]) / 20))), 6)
    return register, note, (trims, new_level), dict(
        reference=[round(float(x), 2) for x in reference[1:]],
        raw=[round(float(x), 2) for x in raw[1:]],
        voiced=[round(float(x), 2) for x in voiced[0][1:]],
        level_change_db=round(20 * math.log10(new_level / level), 2) if level > 0 else None)


def run(workers, report_path=None):
    factory = json.loads(FACTORY.read_text(encoding='utf-8'))
    presets = [p for p in factory['presets'] if p['type'] == 'flue' and p['register'] in STRING_SOURCES]
    jobs = [(p['register'], p['frequency_multiplier'], m, row, dict(p.get('character', {})))
            for p in presets for m, row in enumerate(p['values'])]
    report = {}
    with ProcessPoolExecutor(max_workers=workers) as pool:
        results = list(pool.map(revoice, jobs, chunksize=4))
    by_register = {p['register']: p for p in presets}
    for register, note, fitted, detail in results:
        if fitted is None:
            continue  # rows outside the audible range or that do not speak keep their values
        row = by_register[register]['values'][note]
        trims, level = fitted
        for c, t in zip(COLUMNS, trims):
            row[c] = t
        row[P_LEVEL] = level
        report.setdefault(register, {})[str(note)] = dict(detail, trims=trims)
    for register, notes in report.items():
        h7 = [n['voiced'][5] for n in notes.values() if len(n['voiced']) > 5]
        print(f'{register}: {len(notes)} notes, voiced H7 median {np.median(h7):.1f} dB, '
              f'max |trim| median {np.median([max(map(abs, n["trims"])) for n in notes.values()]):.1f} dB',
              flush=True)
    write_json_atomic(FACTORY, factory, final_newline=FACTORY.read_text().endswith('\n'))
    if report_path:
        Path(report_path).write_text(json.dumps(report, indent=1), encoding='utf-8')


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--workers', type=int, default=4)
    ap.add_argument('--report', type=Path)
    args = ap.parse_args()
    run(args.workers, args.report)


if __name__ == '__main__':
    main()
