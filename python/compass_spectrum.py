"""Timbre of each pipe along the compass, from the scale of its family (flues and reeds).

One timbre per stop, transposed, is not what an organ builder gets. Pipe lengths halve at
the octave but diameters only every 16 semitones or so: relative to its length a treble pipe
is wider than a bass pipe, damps its upper modes more and radiates fewer partials. The
open flues already carried a common tilt of 1.5 dB per octave (jet_drive_trims.py), and the
reeds had almost the same spectrum on every key. This tool gives

* open flues the difference between the scale progression of their family and the common
  normal scale (``SCALES``);
* reeds a radiation that closes in absolute frequency (``REED_CUTOFF``).

Stopped flues are left alone: recorded Bourdon pipes keep about the same twelfth from F#2 to G7.

The change is zero at sounding C4, where each voice keeps its timbre, and follows the
sounding pitch, so ranks derived at another footage stay consistent. It is written in the
H2-H8 trims of the sources (``factory_presets.json``, ``mutation_extensions.json``), a linear
equalizer after the pipe: pitch, speech and bore are untouched, and the file format does not
change. ``outputLevel`` keeps the perceived level of every note. The Vox humana is left alone:
its formant already changes the spectrum from note to note.

The values follow published pipe scales and recorded pipes (docs/COMPASS_SPECTRUM.md).

    python compass_spectrum.py apply [--workers 8] [--report report.json]
    python compass_spectrum.py revert

``compass_spectrum.json`` keeps the trims and levels before and after, so ``apply`` starts
from the originals when run again. Rows changed since by another tool become new originals.
"""
import argparse
import json
import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

from bank_io import MODELS
from harmonic_voicing import HARMONICS, VOICING_NAMES, formant_of, sections
from json_io import write_json_atomic
from pipe_character import offset_trims
from pitch import frequency_status, sounding_freq
from preset_catalog import CATALOG

ROOT = Path(__file__).resolve().parent
FACTORY = ROOT / 'factory_presets.json'
EXTENSIONS = ROOT / 'mutation_extensions.json'
STORE = ROOT / 'compass_spectrum.json'
SR = 48000
C4_HZ = 440 * 2 ** (-9 / 12)
PARTIALS = 16
MAX_OFFSET_DB = 18.      # largest change of one partial

# Timbre per half tone of scale. With the normal scale (diameter halved in 16 semitones) a
# pipe gets 4 half tones wider relative to its length per octave; Pykett's Silbermann slopes
# steepen by about 1.5 dB per octave of partials over the same interval.
DB_PER_HALF_TONE = 1.5 / 4

# Scale of a family relative to the normal scale, in half tones (positive = wider = fewer
# partials), at the sounding keys C1 to C7 and relative to C4.
KEYS = (24, 36, 48, 60, 72, 84, 96)
SCALES = {
    # Silbermann: bottom octave 1.5 half tones wider. Treble: the scale tables disagree (+1 to
    # -2) and the recorded Montre does not get brighter, so it stays normal.
    'Principal': (1.5, 1.5, 0., 0., 0., 0., 0.),
    # Pasi and Janke, Rohrfloete 8' and 4': narrow bass, wide treble.
    'Open flute': (-4., -4., -2.5, 0., 2., 4.5, 6.),
    # Between the scale tables (Pasi Gamba 0.8 half tone per octave, Salicional 0) and the
    # recorded Gamba, whose partials fall as if it were 2.7.
    'String': (-3., -3., -1.5, 0., 1.5, 3., 3.5),
}
SCALES['Principal mutation'] = SCALES['Principal']
SCALES['Flute mutation'] = SCALES['Open flute']

# Reeds: second-order radiation limit at a fixed frequency (Hz). Fitted on the H2-H8 slopes
# along the compass of a recorded Trumpet and Oboe and of the Trumpet of Hergert and Hoeper:
# 1.56 and 1.50 kHz, with no extra rise in the bass.
REED_CUTOFF = 1550.
REED_FAMILIES = ('Chorus reed', 'Solo reed')
FAMILY = {p.name: p.family for p in CATALOG}
FAMILY['Quint 5 1/3'] = 'Principal mutation'    # extension rows (mutation_ranks.py)


def scale_half_tones(family, key):
    return float(np.interp(key, KEYS, SCALES[family]))


def radiation_db(frequency, cutoff):
    return -20 * math.log10(1 + (frequency / cutoff) ** 2)


def offsets_db(family, frequency, closed=False):
    """Wanted change of H2-H8 relative to H1 (dB) for one pipe, 0 at C4."""
    octaves = math.log2(frequency / C4_HZ)
    if family in REED_FAMILIES:
        def shape(f, k):
            return radiation_db(k * f, REED_CUTOFF) - radiation_db(f, REED_CUTOFF)
        out = [shape(frequency, k) - shape(C4_HZ, k) for k in HARMONICS]
    elif family in SCALES and not closed:
        width = scale_half_tones(family, 60 + 12 * octaves)
        out = [-DB_PER_HALF_TONE * width * math.log2(k) for k in HARMONICS]
    else:
        return [0.] * len(HARMONICS)
    return [min(max(x, -MAX_OFFSET_DB), MAX_OFFSET_DB) for x in out]


def response_db(trims, character, kind, frequency):
    """Compiled equalizer response at H1-H16, the reed tail included."""
    sos = sections(float(SR), float(frequency), tuple(map(float, trims)),
                   formant_of(character), tail=kind == 'reed')
    z = np.exp(-2j * np.pi * frequency * np.arange(1, PARTIALS + 1) / SR)
    h = np.ones(PARTIALS, dtype=complex)
    for b0, b1, b2, a0, a1, a2 in sos:
        h *= (b0 + b1 * z + b2 * z * z) / (a0 + a1 * z + a2 * z * z)
    return 20 * np.log10(np.maximum(np.abs(h), 1e-15))


def partial_powers(kind, row, frequency, character):
    """Steady power of H1-H16 of one pipe (partials above the audio band are 0)."""
    from native_pipe import NativePipe
    with NativePipe(kind, row, frequency, seed=3, character=character) as pipe:
        pipe.gate = True
        x = pipe.process(int(max(1.5, 120 / frequency) * SR))
    x = x[-int(max(.4, 40 / frequency) * SR):]
    spectrum = np.abs(np.fft.rfft(x * np.hanning(len(x)))) ** 2
    powers = np.zeros(PARTIALS)
    for k in range(1, PARTIALS + 1):
        b = round(k * frequency * len(x) / SR)
        if k * frequency < .45 * SR and b + 2 < len(spectrum):
            powers[k - 1] = spectrum[max(b - 2, 0):b + 3].max()
    return powers


def voice_row(job):
    """New (trims, level) of one row, or None when the row is left as it is."""
    kind, family, frequency, row, character = job
    model = MODELS[kind]
    index = model.PARAM_INDEX
    if frequency_status(frequency):
        return None
    offsets = offsets_db(family, frequency, kind == 'flue' and row[index['closed']] > .5)
    if not any(offsets):
        return None
    columns = [index[name] for name in VOICING_NAMES]
    old = [float(row[c]) for c in columns]
    new = [round(t, 4) for t in offset_trims(old, character, frequency, offsets)]
    level = float(row[index['outputLevel']])
    if level > 0:
        # The equalizer is linear and after the pipe: one render of the old row and the two
        # responses give the new perceived level.
        from revoice_flues import loudness_weight
        powers = partial_powers(kind, row, frequency, character)
        if powers.max() <= 0 or not np.isfinite(powers).all():
            return None
        change = (response_db(new, character, kind, frequency)
                  - response_db(old, character, kind, frequency))
        weight = np.array([10 ** (loudness_weight(k * frequency) / 10)
                           for k in range(1, PARTIALS + 1)])
        gain = np.sum(powers * weight) / np.sum(powers * weight * 10 ** (change / 10))
        level = round(float(min(model.PARAMS[index['outputLevel']][3], level * gain ** .5)), 6)
    return new, level


def load_sources():
    """Both source documents and their voices: (name, kind, family, multiplier, character,
    {note: row})."""
    from mutation_ranks import RANKS
    factory = json.loads(FACTORY.read_text(encoding='utf-8'))
    extensions = json.loads(EXTENSIONS.read_text(encoding='utf-8'))
    from pipe_character import character_for
    voices, ratios = [], {}
    for p in factory['presets']:
        ratios[p['register']] = p['frequency_multiplier']
        voices.append((p['register'], p['type'], FAMILY[p['register']], p['frequency_multiplier'],
                       p.get('character', {}), {str(m): r for m, r in enumerate(p['values'])}))
    for rank in RANKS:
        ratios[rank.name] = ratios[rank.parent] * 2. ** rank.octaves
        if extensions.get(rank.name):
            voices.append((rank.name, 'flue', FAMILY[rank.name], ratios[rank.name],
                           character_for('flue', rank.name), extensions[rank.name]))
    return factory, extensions, voices


def columns_of(kind):
    index = MODELS[kind].PARAM_INDEX
    return [index[name] for name in (*VOICING_NAMES, 'outputLevel')]


def restore(voices):
    """Put back the originals of the rows this tool wrote and nobody changed since."""
    if not STORE.exists():
        return
    stored = json.loads(STORE.read_text(encoding='utf-8'))['voices']
    for name, kind, _, _, _, rows in voices:
        columns = columns_of(kind)
        for note, (before, after) in stored.get(name, {}).items():
            if [rows[note][c] for c in columns] == after:
                for c, value in zip(columns, before):
                    rows[note][c] = value


def save_sources(factory, extensions):
    for path, data in ((FACTORY, factory), (EXTENSIONS, extensions)):
        write_json_atomic(path, data,
                          final_newline=path.read_text(encoding='utf-8').endswith('\n'))


def apply(workers, report_path=None):
    factory, extensions, voices = load_sources()
    restore(voices)
    jobs = [((name, note), (kind, family, sounding_freq(int(note), ratio), row, character))
            for name, kind, family, ratio, character, rows in voices
            for note, row in rows.items()]
    with ProcessPoolExecutor(max_workers=workers) as pool:
        results = dict(zip([key for key, _ in jobs],
                           pool.map(voice_row, [job for _, job in jobs], chunksize=8)))
    store, report = {}, {}
    for name, kind, family, ratio, _, rows in voices:
        columns = columns_of(kind)
        for note, row in rows.items():
            result = results[name, note]
            if result is None:
                continue
            before = [row[c] for c in columns]
            after = [*result[0], result[1]]
            for c, value in zip(columns, after):
                row[c] = value
            store.setdefault(name, {})[note] = [before, after]
            report.setdefault(name, {})[note] = [
                round(x, 2) for x in offsets_db(family, sounding_freq(int(note), ratio),
                                                kind == 'flue'
                                                and row[MODELS[kind].PARAM_INDEX['closed']] > .5)]
        print(f'{name}: {len(store.get(name, {}))} notes', flush=True)
    save_sources(factory, extensions)
    write_json_atomic(STORE, {'about': 'H2-H8 trims and outputLevel [before, after] '
                                       'compass_spectrum.py', 'voices': store},
                      final_newline=True)
    if report_path:
        Path(report_path).write_text(json.dumps(report, indent=1), encoding='utf-8')


def revert():
    factory, extensions, voices = load_sources()
    restore(voices)
    save_sources(factory, extensions)
    STORE.unlink(missing_ok=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('command', choices=('apply', 'revert'))
    parser.add_argument('--workers', type=int, default=8)
    parser.add_argument('--report', type=Path)
    args = parser.parse_args()
    if args.command == 'apply':
        apply(args.workers, args.report)
    else:
        revert()


if __name__ == '__main__':
    main()
