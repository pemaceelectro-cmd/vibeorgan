"""Generic example organs: complete instruments typical of a style, not copies of one organ.

The examples in examples/organs are these generic organs. The 50 documented catalogue organs
(export_organs.RECIPES) are exported to bonus/organs, which the repository ignores.

Stop lists, compasses, rooms and voicing choices are editorial syntheses of the style; the
research and the measurements are in docs/GENERIC_ORGANS.md. Rank models are the factory
voices and stops of examples/voices and examples/stops, voiced by tonal_styles (spectrum,
foot-pressure speech, chiff) and leveled by flue_level_curve and reed_levels.

Pipeline (from python/), after a change of the factory voices, stops or of this file:
    python generic_organs.py                # writes examples/organs/<name>.organ.json
    python reed_levels.py fit               # reed levels -> reed_levels.json
    python generic_organs.py
    python generic_organs.py fit-levels     # flue levels -> generic_levels.json
    python generic_organs.py
    python generic_organs.py tune           # pitch check and corrections, docs/GENERIC_TUNING.json
Without such a change, ``python generic_organs.py`` then ``tune`` reproduce the examples.
"""
from dataclasses import dataclass, replace
from pathlib import Path

from documented_organs import DivisionSpec, InstrumentSpec
from instrument_placement import Placement

ROOT = Path(__file__).resolve().parent.parent / 'examples'


def division(key, rows, keys, low=36):
    """rows: 'Label|model' separated by ';'."""
    return DivisionSpec(key, keys, tuple(tuple(r.split('|')) for r in rows.split(';')), low)


@dataclass(frozen=True)
class GenericOrgan:
    spec: InstrumentSpec
    placement: Placement
    pipe_layout: str            # stereo order of the pipes on each windchest
    sdn_space: str              # SDN graph of the room (family_character)
    # Lowers every flue stop when a reed could not reach its level target at the +12 dB cap
    # of reed_levels ("SHORT" in its fit); spec.master_db is raised by the same amount.
    flue_trim_db: float = 0.
    # (division, dB) applied to every stop of a division before the reed fit.
    division_trim_db: tuple[tuple[str, float], ...] = ()


GERMAN = GenericOrgan(
    InstrumentSpec(
        '01 Central German Baroque - 1740 - Three manuals', '', '09 Lutheran Gallery Church', (
            division('great',
                     'Bordun 16|Subbass;Principal 8|Principal;Viola di Gamba 8|Gambe;'
                     'Rohrflöte 8|Rohrflute;Octava 4|Octave;Spitzflöte 4|Spitzflute4;'
                     'Quinta 2 2/3|Twelfth;Octava 2|Super Octave;Cornett III|German Cornett III;'
                     'Mixtur IV|German Mixtur IV;Zimbel II|German Zimbel II;'
                     'Trompete 8|German Trumpet', 49),
            division('positive',
                     'Gedackt 8|Gedackt;Quintadena 8|Quintadena;Principal 4|Octave;'
                     'Rohrflöte 4|Rohrflute4;Nasat 2 2/3|Nazard;Octava 2|Super Octave;'
                     'Tertia 1 3/5|Tierce;Mixtur III|German Mixtur III;Krummhorn 8|Cromorne', 49),
            division('swell',
                     'Spillpfeife 8|Rohrflute;Salicional 8|Salicional;'
                     'Unda maris 8|Celeste:Salicional;Principal 4|Octave;Waldflöte 2|Piccolo;'
                     'Sesquialtera II|German Sesquialtera;Scharf IV|Scharf IV;'
                     'Vox humana 8|Vox humana', 49),
            division('pedal',
                     'Principalbass 16|Principal Bass;Subbass 16|Subbass;Violon 16|Gambe16;'
                     'Octavbass 8|Principal;Octavbass 4|Octave;'
                     'Mixtur VI|Freiberg Pedalmixtur VI;Posaune 16|German Trombone;'
                     'Trompete 8|German Trumpet;Clarin 4|Clairon', 25)),
        'Generic Central German organ of about 1740 (Silbermann, Hildebrandt, Trost): '
        'Hauptwerk, Rückpositiv, Oberwerk and Pedal, manuals C-c3, pedal C-c1. A440, equal '
        'temperament (choose a well temperament in the settings).', -1, 'classical'),
    Placement((('great', 1.5, 2.8, 5.5), ('swell', 1.2, 1.6, 8.), ('pedal', 2.8, 1.9, 3.5),
               ('positive', .8, 4.5, 4.))),
    'C / C-sharp sides', 'church_clear', -2.)

SYMPHONIC = GenericOrgan(
    InstrumentSpec(
        '02 French Symphonic - 1880 - Three manuals', '', '05 Gothic Cathedral Occupied', (
            division('great',
                     'Montre 16|Principal Bass;Bourdon 16|Subbass;Montre 8|Principal;'
                     'Bourdon 8|Bourdon;Flûte harmonique 8|HarmonicFlute;'
                     'Viole de gambe 8|Gambe;Prestant 4|Octave;'
                     'Flûte octaviante 4|HarmonicFlute4;Doublette 2|Super Octave;'
                     'Fourniture IV|Fourniture IV;Cymbale III|Cymbale III;'
                     'Cornet V|Cornet V (treble);Bombarde 16|Bombarde;Trompette 8|Trompette;'
                     'Clairon 4|Clairon', 56),
            division('positive',
                     'Quintaton 16|Quintadena16;Principal 8|Principal;Flûte 8|Open Flute;'
                     'Bourdon 8|Bourdon;Salicional 8|Salicional;'
                     'Unda maris 8|Celeste:Salicional;Prestant 4|Octave;Flûte douce 4|Flute 4;'
                     'Octavin 2|Piccolo;Plein-Jeu III|Fourniture III;Trompette 8|Trompette;'
                     'Clarinette 8|Clarinette', 56),
            division('swell',
                     'Bourdon 16|Subbass;Diapason 8|Principal;Cor de nuit 8|Gedackt;'
                     'Flûte traversière 8|HarmonicFlute;Viole de gambe 8|Gambe;'
                     'Voix céleste 8|Celeste:Gambe;Flûte octaviante 4|HarmonicFlute4;'
                     'Octavin 2|Piccolo;Basson 16|Basson;'
                     'Trompette harmonique 8|Harmonic Trumpet;Basson-Hautbois 8|Hautbois;'
                     'Voix humaine 8|Vox humana;Clairon 4|Clairon', 56),
            division('pedal',
                     'Soubasse 32|Resultant 32;Contrebasse 16|Principal Bass;'
                     'Soubasse 16|Subbass;Flûte 8|Principal;Violoncelle 8|Gambe;'
                     'Flûte 4|Octave;Bombarde 16|Bombarde;Basson 16|Basson;'
                     'Trompette 8|Trompette;Clairon 4|Clairon', 30)),
        'Generic French symphonic organ of about 1880 (Cavaillé-Coll): Grand-Orgue, Positif, '
        'Récit expressif and Pédale, manuals C-g3, pedal C-f1. A440, equal temperament.',
        -1.5, 'romantic'),
    # Positif inside the main case, below the Grand-Orgue; Récit box behind and above.
    Placement((('great', 1.6, 2.6, 6.), ('swell', 1.3, 1.2, 8.5), ('pedal', 3., 1.6, 4.),
               ('positive', 1.1, 3.4, 3.6))),
    'Chromatic', 'cathedral_warm', -1.5)

CLASSICAL = GenericOrgan(
    InstrumentSpec(
        '03 French Classical - 1750 - Four manuals', '', '12 Baroque Abbey Church', (
            division('positive',
                     'Montre 8|Principal;Bourdon 8|Bourdon;Prestant 4|Octave;Flûte 4|Flute 4;'
                     'Nazard 2 2/3|Nazard;Doublette 2|Super Octave;Quarte de nazard 2|Piccolo;'
                     'Tierce 1 3/5|Tierce;Larigot 1 1/3|Larigot;Fourniture III|Fourniture III;'
                     'Cymbale II|Cymbale II;Cromorne 8|Cromorne', 51),
            division('great',
                     'Montre 16|Principal Bass;Bourdon 16|Subbass;Montre 8|Principal;'
                     'Bourdon 8|Bourdon;Prestant 4|Octave;Nazard 2 2/3|Nazard;'
                     'Doublette 2|Super Octave;Quarte de nazard 2|Piccolo;Tierce 1 3/5|Tierce;'
                     'Fourniture IV|Fourniture IV;Cymbale III|Cymbale III;'
                     'Grand Cornet V|Cornet V (treble);Trompette 8|Trompette;Clairon 4|Clairon;'
                     'Voix humaine 8|Vox humana', 51),
            division('swell', 'Cornet V|Cornet V (treble);Trompette 8|Trompette;'
                              'Hautbois 8|Hautbois', 27, 60),
            division('echo', 'Bourdon 8|Bourdon;Flûte 4|Flute 4;Cornet III|Cornet III;'
                             'Trompette 8|Trompette', 39, 48),
            division('pedal',
                     'Flûte 16|Principal Bass;Flûte 8|Principal;Flûte 4|Octave;'
                     'Bombarde 16|Bombarde;Trompette 8|Trompette;Clairon 4|Clairon', 30)),
        'Generic Parisian classical organ of about 1750 (Clicquot, Dom Bedos): Positif de dos, '
        'Grand-Orgue, Récit (c1-d3), Écho (c-d3) and Pédale, manuals C-d3, pedal C-f1. A440, '
        'equal temperament (choose a meantone or Rameau-type temperament in the settings).',
        -1, 'classical'),
    # Positif de dos at the gallery rail; Récit high in the main case; Écho box low inside it.
    Placement((('great', 1.5, 2.8, 5.5), ('swell', .9, 2.2, 8.), ('pedal', 2.6, 1.8, 3.5),
               ('positive', .8, 4.6, 4.), ('echo', .9, 1.6, 3.))),
    'C / C-sharp sides', 'church_clear', -2., (('echo', -4.),))

GENERIC = (GERMAN, SYMPHONIC, CLASSICAL)

# Reed speech of the generic organs (docs/GENERIC_ORGANS.md, "Attack and release"), set on the
# embedded voices only: the factory voices and the catalogue organs are unchanged. Values are
# absolute; ('x', k) scales the factory value. Measured at C3-C5 (dry): Hautbois, Basson and
# Vox humana needed 110-200 ms to reach 90 % of their tone, far slower than the chorus reeds
# (40-80 ms); the 16' Bombarde and Posaune rose 6 to 9 dB above their held level; the Clarinette
# started with a 2-6 ms click 11-14 dB above it (its direct reed radiation, before the bore).
SPEECH_FIXES = {
    'Hautbois': {'windAttack': .012},
    'Basson': {'windAttack': .012},
    'Vox humana': {'windAttack': .012},
    'Bombarde': {'windAttack': .12, 'aeroGain': ('x', .85)},
    'German Trombone': {'windAttack': .12, 'aeroGain': ('x', .85)},
    # A slower wind rise alone leaves the reed flat for a second; less direct reed radiation
    # removes most of the click while the pitch settles within 0.85 s.
    'Clarinette': {'windAttack': .15, 'directMix': .25},
}

# Flue levels: target perceived level (dB, dry, C3-C5, ISO 226 weighting as reed_levels) of a
# stop relative to the principal 8 of its division (of the Great when it has none). Sources:
# per-stop volumes of the BYU Organ Stop Library (docs/GENERIC_ORGANS.md, "Relative levels"):
# Schnitger, St. Jacobi Hamburg for the German organ, Cavaille-Coll, Santa Maria del Coro for
# the symphonic organ, Clicquot, Poitiers for the classical organ. Mixtures and cornets are set
# about 2-3 dB below the measured values, which include the room's response to their treble.
# Stops not listed keep their factory level. ``python generic_organs.py fit-levels`` measures
# the exported organs and stores the gains in generic_levels.json.
LEVEL_TARGETS = {
    GERMAN.spec.name: {
        'great: Rohrflöte 8': -3.5, 'great: Octava 2': -3., 'great: Cornett III': -2.,
        'great: Mixtur IV': 1., 'great: Zimbel II': -2.,
        'positive: Gedackt 8': -4.5, 'positive: Quintadena 8': -5.5,
        'positive: Mixtur III': 0.,
        'swell: Spillpfeife 8': -3.5, 'swell: Salicional 8': -6.5, 'swell: Unda maris 8': -7.,
        'swell: Waldflöte 2': -3., 'swell: Sesquialtera II': -2.5, 'swell: Scharf IV': 1.,
        'pedal: Principalbass 16': 3., 'pedal: Subbass 16': -3., 'pedal: Violon 16': -4.,
        'pedal: Octavbass 8': 1., 'pedal: Mixtur VI': 3.,
    },
    SYMPHONIC.spec.name: {
        'great: Montre 16': -3., 'great: Bourdon 16': -5., 'great: Bourdon 8': -3.,
        'great: Flûte harmonique 8': 0., 'great: Viole de gambe 8': -2.5,
        'great: Prestant 4': -1., 'great: Flûte octaviante 4': -1.5, 'great: Doublette 2': -2.,
        'great: Fourniture IV': -1., 'great: Cymbale III': -3., 'great: Cornet V': 3.,
        'positive: Quintaton 16': -6., 'positive: Bourdon 8': -4., 'positive: Salicional 8': -2.5,
        'positive: Unda maris 8': -4., 'positive: Prestant 4': -1., 'positive: Flûte douce 4': -4.,
        'positive: Octavin 2': -4., 'positive: Plein-Jeu III': -2.,
        'swell: Bourdon 16': -5., 'swell: Flûte traversière 8': -1., 'swell: Cor de nuit 8': -4.,
        'swell: Viole de gambe 8': -4., 'swell: Voix céleste 8': -5.,
        'swell: Flûte octaviante 4': -3., 'swell: Octavin 2': -3.5,
        'pedal: Soubasse 32': -4., 'pedal: Contrebasse 16': 1., 'pedal: Soubasse 16': -2.,
        'pedal: Violoncelle 8': -2.,
    },
    CLASSICAL.spec.name: {
        'great: Montre 16': -2.5, 'great: Bourdon 16': -3.5, 'great: Bourdon 8': -4.5,
        'great: Prestant 4': -2., 'great: Nazard 2 2/3': -2.5, 'great: Doublette 2': -4.5,
        'great: Quarte de nazard 2': -4., 'great: Tierce 1 3/5': -3.5,
        'great: Fourniture IV': 1., 'great: Cymbale III': -1., 'great: Grand Cornet V': 4.5,
        'positive: Bourdon 8': -2., 'positive: Prestant 4': -1.5, 'positive: Nazard 2 2/3': -3.,
        'positive: Doublette 2': -3.5, 'positive: Tierce 1 3/5': -2.,
        'positive: Fourniture III': 2., 'positive: Cymbale II': 0.,
        'swell: Cornet V': 2.,
        'echo: Bourdon 8': -8.5, 'echo: Flûte 4': -10., 'echo: Cornet III': -6.,
        'pedal: Flûte 16': -1., 'pedal: Flûte 8': 2., 'pedal: Flûte 4': 2.,
    },
}
LEVELS = Path(__file__).resolve().parent / 'generic_levels.json'
TUNING = Path(__file__).resolve().parent.parent / 'docs' / 'GENERIC_TUNING.json'
# The weighting discounts the very high ranks of the small mixtures (Zimbel, Cymbale, Scharf)
# that the audience measurements include; a larger gain would make their treble harsh.
MAX_LEVEL_GAIN_DB = 9.


def level_gain_db(organ_name, key):
    from json_io import read_json
    if not hasattr(level_gain_db, 'table'):
        level_gain_db.table = read_json(LEVELS) if LEVELS.exists() else {}
    return float(level_gain_db.table.get(organ_name, {}).get(key, 0.))


def measure_levels(path):
    """Perceived level (dB) of every stop and of its reference principal, dry, C3-C5."""
    import numpy as np
    from native_engine import NativeEngine
    from organ_model import Organ
    from reed_levels import REFERENCE, perceived_db
    sr = 48000
    organ = Organ.load(Path(path))
    engine = NativeEngine(organ, workers=1)
    engine.set_balance(0., -80., -80.)
    levels = {}
    try:
        for i in range(len(organ.registration)):
            engine.call('stop', i, 0)
        for i, entry in enumerate(organ.registration):
            stop = entry.stop
            low, high = organ.compass(stop.division_id)
            division = engine.divisions[stop.division_id]
            engine.call('stop', i, 1)
            values = []
            for note in (48, 55, 60, 67, 72):
                if low <= note <= high:
                    engine.call('all_off')
                    engine.render(sr // 2)
                    engine.call('note', division, note, 1)
                    engine.render(int(sr * .8))
                    y = engine.render(sr // 2)
                    if np.max(np.abs(y)) > 1e-7:
                        values.append(perceived_db(y[:, 0] + y[:, 1]))
            engine.call('stop', i, 0)
            levels[i] = float(np.mean(values))
    finally:
        engine.close()
    refs = {}
    for i, entry in enumerate(organ.registration):
        stop = entry.stop
        if (stop.division_id not in refs and REFERENCE.search(stop.name)
                and all(v.kind != 'reed' for v in stop.library.values())):
            refs[stop.division_id] = i
    result = {}
    for i, entry in enumerate(organ.registration):
        stop = entry.stop
        ref = refs.get(stop.division_id, refs.get('great'))
        result[f'{stop.division_id}: {stop.name}'] = levels[i] - levels[ref]
    return organ.name, result


def fit_levels(folder=ROOT / 'organs', workers=3):
    from concurrent.futures import ProcessPoolExecutor
    from json_io import read_json, write_json_atomic
    table = read_json(LEVELS) if LEVELS.exists() else {}
    paths = [Path(folder) / (g.spec.name + '.organ.json') for g in GENERIC]
    with ProcessPoolExecutor(workers) as pool:
        for organ_name, measured in pool.map(measure_levels, paths):
            gains = table.setdefault(organ_name, {})
            for key, target in LEVEL_TARGETS.get(organ_name, {}).items():
                base = measured[key] - gains.get(key, 0.)
                gains[key] = round(min(MAX_LEVEL_GAIN_DB, target - base), 2)
                print(f'{organ_name[:30]:30} {key:32} {base:+6.1f} -> {target:+5.1f}'
                      f'  gain {gains[key]:+5.1f} dB', flush=True)
    write_json_atomic(LEVELS, table)


def finish_layout(generic):
    def finish(layout):
        room = replace(layout.room, sdn_space=generic.sdn_space, sdn_decay='room')
        zones = []
        for zone in layout.zones:
            mode, width = generic.pipe_layout, 50. if generic.pipe_layout != 'Chromatic' else 32.
            if zone.id.startswith('pedal_'):
                mode, width = 'C / C-sharp sides', 50.
            elif mode == 'Chromatic' and zone.id.endswith('_cs'):
                mode = 'Reverse chromatic'
            zones.append(replace(zone, pipe_layout=mode, stereo_width=width,
                                 rank_offsets=(0., -.08, .08, -.16, .16)))
        return replace(layout, room=room, zones=tuple(zones), stereo_width=75.)
    return finish


def fix_speech(stop, voices):
    """Replace the embedded voices listed in SPEECH_FIXES (in place)."""
    import re
    from bank_io import MODELS
    for key, voice in tuple(stop.library.items()):
        base = re.sub(r'\s*\[.*\]$', '', voice.name)
        if base not in SPEECH_FIXES:
            continue
        index = MODELS[voice.kind].PARAM_INDEX
        bank = voice.bank.copy()
        for name, value in SPEECH_FIXES[base].items():
            column = index[name]
            if isinstance(value, tuple):
                bank[:, column] = voices[base].bank[:, column] * value[1]
            else:
                bank[:, column] = value
        bank.flags.writeable = False
        stop.replace_voice(key, replace(voice, bank=bank))


def build(generic, files, voices):
    from export_organs import build_organ
    from gain_ui import db_to_gain
    organ = build_organ(generic.spec, files, voices, generic.placement, finish_layout(generic),
                        (), generic.flue_trim_db)
    trims = dict(generic.division_trim_db)
    for entry in organ.registration:
        stop = entry.stop
        fix_speech(stop, voices)
        gain = trims.get(stop.division_id, 0.)
        gain += level_gain_db(generic.spec.name, f'{stop.division_id}: {stop.name}')
        stop.master *= db_to_gain(gain)
    return organ


def export(root=ROOT, organs=GENERIC, output=None):
    """Stops and voices are read from root; the organs are written to output (root/organs)."""
    from catalogue_additions import DERIVED
    from catalogue_voicing import extend_voices
    from json_io import read_json
    from stop_io import load_voice
    output = Path(output) if output else root / 'organs'
    output.mkdir(parents=True, exist_ok=True)
    files = {read_json(p)['name'].replace('/', '-'): p for p in (root / 'stops').glob('*.stop.json')}
    voices = {v.name: v for v in map(load_voice, (root / 'voices').glob('*.voice.organ'))}
    extend_voices(voices)
    extend_voices(voices, DERIVED)
    for generic in organs:
        build(generic, files, voices).save(output / generic.spec.name)
    return len(organs)


if __name__ == '__main__':
    import sys
    if sys.argv[1:2] == ['fit-levels']:
        fit_levels(*sys.argv[2:3])
    elif sys.argv[1:2] == ['tune']:
        from tune_catalogue import tune
        folder = Path(sys.argv[2]) if len(sys.argv) > 2 else ROOT / 'organs'
        tune([folder / (g.spec.name + '.organ.json') for g in GENERIC], TUNING)
    else:
        print(f'Exported {export()} generic organs.')
