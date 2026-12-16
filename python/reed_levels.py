"""Level of the reed stops of the example organs relative to their principals.

Reed stops are raised (never lowered) so that, in the middle of the compass (C3-C5), their
perceived level relative to the Principal/Montre 8 of their division (of the great when the
division has none) reaches ``target_db``. Perceived level: dry engine output, every partial
weighted with the ISO 226:2003 equal-loudness contour at 70 phon (``revoice_flues``).

Targets come from the per-stop levels that the BYU Organ Stop Library measured from one
audience position in two organs (docs/REED_LEVELS.md): Schnitger, St. Jacobi Hamburg (North
German, levels in dB) and Cavaille-Coll, Santa Maria del Coro (French Romantic). The North
German chorus reeds there are 1 to 3 dB above the principals; the French Romantic chorus
reeds are about 4 to 8 dB above. In both organs the solo reeds sit close to the principals
and the Vox humana about 3 to 5 dB below them.

Along the compass the reed keeps a slope relative to the principal (``SLOPES``, dB per octave,
positive = stronger in the bass): in the Cavaille-Coll organ the Trompette is 7 to 13 dB above
the Montre at C1-G2, about 6 dB in the middle and 0 to 4 dB in the top octave, and Pykett notes
that reeds tend to be loud in the bass and weak in the treble unless their resonators are
graded. The slope is applied per note through the pipe curves; the middle gain is only raised.

Pipeline (from python/):
    python reed_levels.py fit [--workers 6]   # measures the example organs, updates reed_levels.json
    python export_presets.py; python export_compositions.py   # build_organ applies the table
``fit`` accounts for the gains already applied, so it can be run again after any change.
"""
import argparse
import json
import math
import re
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

from json_io import write_json_atomic

ROOT = Path(__file__).resolve().parent
STORE = ROOT / 'reed_levels.json'
ORGANS = ROOT.parent / 'bonus' / 'organs'
SR = 48000
NOTES = (36, 43, 48, 55, 60, 67, 72, 79, 84)
MID = (48, 55, 60, 67, 72)          # C3-C5
LOW = (36, 43)                      # used when the reed has no note in MID (short pedals)
MAX_DB = 12.

# Target level (dB) relative to the principal 8, by school and reed family.
TARGETS = {
    'french': {'trumpet': 4., 'bombarde': 5., 'clairon': 2., 'oboe': 0., 'clarinet': -1.,
               'bassoon': -1., 'vox': -4.},
    'baroque': {'trumpet': 1., 'bombarde': 2., 'clairon': 0., 'oboe': 0., 'clarinet': -1.,
                'bassoon': -1., 'vox': -4.},
    # Spanish chorus reeds stand above the French ones (docs/GENERIC_ORGANS.md, Iberian organ).
    'iberian': {'trumpet': 5., 'bombarde': 6., 'clairon': 3., 'oboe': 0., 'clarinet': -1.,
                'bassoon': -1., 'vox': -4.},
    # German romantic reeds colour the foundations rather than dominate them (Sauer, Walcker).
    'german_romantic': {'trumpet': 2., 'bombarde': 3., 'clairon': 1., 'oboe': -1.,
                        'clarinet': -2., 'bassoon': -2., 'vox': -5.},
}
# School of an organ by a part of its name; the others are French.
SCHOOLS = (('Iberian', 'iberian'), ('German Romantic', 'german_romantic'))
PEDAL_EXTRA_DB = 2.   # pedal chorus reeds carry the bass line of the full organ
# The French classical Echo stands in a closed box low in the case: its reeds answer the
# Grand-Orgue as a distant echo (docs/GENERIC_ORGANS.md).
DIVISION_OFFSET_DB = {'echo': -6.}
# Divisions of one organ type placed further back or played as accompaniment (dB).
ORGAN_DIVISION_OFFSET_DB = {
    'German Romantic': {'positive': -3., 'swell': -4.},
    'Iberian': {'positive': -2.},
    'English Romantic': {'positive': -3.},
}
# Stops voiced louder or softer than their family, by a pattern of their name (dB): the
# high-pressure English Tuba, the horizontal Spanish reeds en chamade, and the Cornopean,
# softer than a Trumpet.
NAME_OFFSET_DB = ((r'\btuba\b', 7.), (r'batalla|bajoncillo', 3.), (r'cornopean', -1.5))
# Wanted level change relative to the principal, dB per octave downwards (C4 = 0).
SLOPES = {'trumpet': 2., 'bombarde': 2., 'clairon': 2., 'oboe': 1., 'clarinet': 1.,
          'bassoon': 1., 'vox': 0.}
MAX_SLOPE_DB = 4.
FAMILIES = (
    (r'^(vox humana|chamber regal)', 'vox'),
    (r'hautbois', 'oboe'),
    (r'^(clarinette|cromorne)', 'clarinet'),
    (r'^basson', 'bassoon'),
    (r'^(bombarde|german trombone)', 'bombarde'),
    (r'clairon', 'clairon'),
    (r'trompette|trumpet', 'trumpet'),
)
BAROQUE_ORGANS = ('German Baroque', 'Dutch', 'English Chamber', 'Neo-Baroque')
REFERENCE = re.compile(r'^(montre|principale?|prestant|open diapason|diapason|praestant|prinzipal'
                       r'|flautado)\b'
                       r'(?!.*\b(4|2|16|32|bass)\b).*\b8\b', re.I)
_store = None


def _load():
    global _store
    if _store is None:
        _store = json.loads(STORE.read_text(encoding='utf-8')) if STORE.exists() else {}
    return _store


def stop_key(name, division):
    """Table key of a stop whose name occurs in several divisions of its organ."""
    return f'{name} [{division}]'


def _entry(table, organ_name, stop_name, division):
    stops = _load().get(table, {}).get(organ_name, {})
    if division is not None and stop_key(stop_name, division) in stops:
        return float(stops[stop_key(stop_name, division)])
    return float(stops.get(stop_name, 0.))


def correction_db(organ_name, stop_name, division=None):
    """Gain (dB) added to a reed stop of an example organ, 0 when none."""
    return _entry('gain_db', organ_name, stop_name, division)


def slope_db(organ_name, stop_name, division=None):
    """Level change in dB per octave downwards (C4 unchanged) of a reed stop, 0 when none."""
    return _entry('slope_db', organ_name, stop_name, division)


def apply(stop, organ_name, stop_name):
    """Master gain and compass slope of a reed stop of an example organ (in place)."""
    from gain_ui import db_to_gain
    stop.master *= db_to_gain(correction_db(organ_name, stop_name, stop.division_id))
    slope = slope_db(organ_name, stop_name, stop.division_id)
    if slope:
        for section in stop.sections.values():
            for pipe in section.pipes:
                for note in range(128):
                    if pipe.curve[note] > 0:
                        factor = 10 ** (slope * (60 - note) / 12 / 20)
                        pipe.curve[note] = min(16., round(float(pipe.curve[note] * factor), 6))
    return stop


def reed_family(stop):
    """Family of a reed stop from the register of its first reed voice, or None."""
    for voice in stop.library.values():
        if voice.kind != 'reed':
            continue
        name = re.sub(r'\s*\[.*\]$', '', voice.name).lower()
        for pattern, family in FAMILIES:
            if re.search(pattern, name):
                return family
    return None


def target_db(organ_name, stop):
    family = reed_family(stop)
    if family is None:
        return None
    school = next((school for part, school in SCHOOLS if part in organ_name), None)
    if school is None:
        school = 'baroque' if any(s in organ_name for s in BAROQUE_ORGANS) else 'french'
    target = TARGETS[school][family]
    if stop.division_id == 'pedal' and family in ('trumpet', 'bombarde', 'clairon'):
        target += PEDAL_EXTRA_DB
    for part, offsets in ORGAN_DIVISION_OFFSET_DB.items():
        if part in organ_name:
            target += offsets.get(stop.division_id, 0.)
    for pattern, offset in NAME_OFFSET_DB:
        if re.search(pattern, stop.name, re.I):
            target += offset
    return target + DIVISION_OFFSET_DB.get(stop.division_id, 0.)


_weights = {}


def perceived_db(x):
    from revoice_flues import loudness_weight
    spectrum = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    if len(x) not in _weights:
        freqs = np.fft.rfftfreq(len(x), 1 / SR)
        _weights[len(x)] = np.array([10 ** (loudness_weight(max(f, 20.)) / 10) for f in freqs])
    return 10 * math.log10(max(float(np.sum(spectrum * _weights[len(x)])), 1e-30))


def measure(path):
    """Perceived level of every reed stop and of the reference principals of one organ."""
    from organ_model import Organ
    from native_engine import NativeEngine
    organ = Organ.load(Path(path))
    reeds = [i for i, e in enumerate(organ.registration) if reed_family(e.stop)]
    refs = {}
    for i, e in enumerate(organ.registration):
        if (e.stop.division_id not in refs and REFERENCE.search(e.stop.name)
                and all(v.kind != 'reed' for v in e.stop.library.values())):
            refs[e.stop.division_id] = i
    if not reeds or 'great' not in refs and not refs:
        return organ.name, {}
    engine = NativeEngine(organ, workers=1)
    engine.set_balance(0., -80., -80.)
    levels = {}
    try:
        for i in range(len(organ.registration)):
            engine.call('stop', i, 0)
        for i in set(reeds) | set(refs.values()):
            stop = organ.registration[i].stop
            low, high = organ.compass(stop.division_id)
            division = engine.divisions[stop.division_id]
            engine.call('stop', i, 1)
            levels[i] = {}
            for note in NOTES:
                if low <= note <= high:
                    engine.call('all_off')
                    engine.render(SR // 2)
                    engine.call('note', division, note, 1)
                    engine.render(int(SR * .8))
                    y = engine.render(SR // 2)
                    s = y[:, 0] + y[:, 1]
                    if np.max(np.abs(s)) > 1e-7:
                        levels[i][note] = perceived_db(s)
            engine.call('stop', i, 0)
    finally:
        engine.close()
    result = {}
    names = [e.stop.name for e in organ.registration]
    for i in reeds:
        stop = organ.registration[i].stop
        key = stop_key(stop.name, stop.division_id) if names.count(stop.name) > 1 else stop.name
        ref = refs.get(stop.division_id, refs.get('great'))
        if ref is None:
            continue
        a, b = levels[i], levels[ref]
        keys = [k for k in MID if k in a and k in b] or [k for k in LOW if k in a and k in b]
        common = [k for k in NOTES if k in a and k in b]
        if keys:
            gap = float(np.mean([a[k] - b[k] for k in keys]))
            # Present slope of the gap, dB per octave downwards.
            slope = (float(-np.polyfit(np.array(common) / 12, [a[k] - b[k] for k in common], 1)[0])
                     if len(common) >= 3 else None)
            result[key] = {'gap_db': gap, 'target_db': target_db(organ.name, stop),
                                 'slope_db': slope, 'target_slope_db': SLOPES[reed_family(stop)],
                                 'reference': organ.registration[ref].stop.name}
    return organ.name, result


def fit(workers, organs=ORGANS):
    """Fit the organs of one folder; entries of other organs are kept."""
    store = _load()
    gains = store.get('gain_db', {})
    slopes = store.get('slope_db', {})
    report = store.get('measured', {})
    paths = sorted(str(p) for p in Path(organs).glob('*.organ.json'))
    with ProcessPoolExecutor(workers) as pool:
        for organ_name, stops in pool.map(measure, paths):
            report[organ_name] = {}
            for name, m in stops.items():
                applied = gains.get(organ_name, {}).get(name, 0.)
                base = m['gap_db'] - applied
                gain = min(MAX_DB, max(0., m['target_db'] - base))
                gains.setdefault(organ_name, {})[name] = round(gain, 2)
                slope = slopes.get(organ_name, {}).get(name, 0.)
                base_slope = None
                if m['slope_db'] is not None:
                    base_slope = m['slope_db'] - slope
                    slope = max(-MAX_SLOPE_DB, min(MAX_SLOPE_DB, m['target_slope_db'] - base_slope))
                slopes.setdefault(organ_name, {})[name] = round(slope, 2)
                report.setdefault(organ_name, {})[name] = {
                    'reference': m['reference'], 'before_db': round(base, 2),
                    'target_db': m['target_db'], 'gain_db': round(gain, 2),
                    'before_slope_db': None if base_slope is None else round(base_slope, 2),
                    'slope_db': round(slope, 2)}
                # Shortfall at the gain cap: lower the flues of the organ by this much.
                short = m['target_db'] - base - gain
                print(f'{organ_name[:40]:40s} {name:28s} {base:+6.1f} -> {m["target_db"]:+5.1f}'
                      f'  gain {gain:+5.1f} dB' + (f'  SHORT {short:.1f} dB' if short > .05 else ''),
                      flush=True)
    gains = {o: {s: g for s, g in v.items() if g > 0} for o, v in gains.items()}
    slopes = {o: {s: g for s, g in v.items() if g} for o, v in slopes.items()}
    write_json_atomic(STORE, {'gain_db': {o: v for o, v in sorted(gains.items()) if v},
                              'slope_db': {o: v for o, v in sorted(slopes.items()) if v},
                              'measured': dict(sorted(report.items()))})


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('command', choices=('fit',))
    parser.add_argument('--workers', type=int, default=6)
    parser.add_argument('--organs', default=str(ORGANS), help='folder of .organ.json files')
    args = parser.parse_args()
    fit(args.workers, args.organs)


if __name__ == '__main__':
    main()
