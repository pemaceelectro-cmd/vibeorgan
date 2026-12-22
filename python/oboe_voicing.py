"""Spectrum of the Hautbois source voice: a conical resonator with every partial.

The first profile of the Hautbois had weak even partials (H2 16 dB and H4 9 dB below H1), the
tone of a stopped cylinder (Cromorne, Clarinette). An oboe has a conical resonator, which
supports the whole harmonic series, and recorded oboe pipes have an H2 between 4 dB below and
8 dB above H1 (docs/OBOE_VOICING.md).

This tool gives every note of the source (``factory_presets.json``) the H2-H8 levels of
``character_profiles.PROFILES['Hautbois']``, which hold at sounding C4, then the change along
the compass of ``compass_spectrum.py``. It writes the H2-H8 trims and ``outputLevel`` only
(same perceived level): pitch, speech and bore are untouched. The store of
``compass_spectrum.py`` is updated too, so its ``apply`` and ``revert`` stay valid.

    python oboe_voicing.py [--workers 4]

The targets are absolute: running it again gives the same voice within the measuring noise.
Regenerate the examples afterwards (docs/OBOE_VOICING.md).
"""
import argparse
from concurrent.futures import ProcessPoolExecutor

import numpy as np

import compass_spectrum as compass
from bank_io import MODELS
from character_profiles import PROFILES
from harmonic_voicing import HARMONICS, VOICING_NAMES, band_weight
from json_io import read_json, write_json_atomic
from pipe_character import offset_trims
from pitch import frequency_status, sounding_freq

REGISTER = 'Hautbois'
MODEL = MODELS['reed']
TRIMS = [MODEL.PARAM_INDEX[name] for name in VOICING_NAMES]
LEVEL = MODEL.PARAM_INDEX['outputLevel']


def active(frequency):
    """Partials whose trim still acts: above, the engine fades it out before Nyquist."""
    return [band_weight(k * frequency, compass.SR) >= .5 for k in HARMONICS]


def source_powers(job):
    """(power of H1-H16 without the equalizer, response in dB of the present trims)."""
    frequency, row, character = job
    response = compass.response_db([row[c] for c in TRIMS], character, 'reed', frequency)
    powers = compass.partial_powers('reed', row, frequency, character)
    return powers * 10 ** (-response / 10), response


def solve(raw, start, character, frequency):
    """Trims that give H2-H8 the C4 profile; the partials that are not active keep start."""
    present = compass.response_db(start, character, 'reed', frequency)
    level = 10 * np.log10(np.maximum(raw, 1e-30)) + present
    offsets = [target - (level[k - 1] - level[0]) if acts else 0.
               for k, target, acts in zip(HARMONICS, PROFILES[REGISTER], active(frequency))]
    return [round(t, 4) for t in offset_trims(start, character, frequency, offsets)]


def perceived_power(raw, response, frequency):
    """Loudness-weighted power of H1-H16 after the equalizer."""
    from revoice_flues import loudness_weight
    weight = np.array([10 ** (loudness_weight(k * frequency) / 10)
                       for k in range(1, compass.PARTIALS + 1)])
    return float(np.sum(raw * weight * 10 ** (response / 10)))


def apply(workers):
    factory = read_json(compass.FACTORY)
    record = next(p for p in factory['presets'] if p['register'] == REGISTER)
    character, rows = record.get('character', {}), record['values']
    notes = {}
    for note, row in enumerate(rows):
        frequency = sounding_freq(note, record['frequency_multiplier'])
        if not frequency_status(frequency) and row[LEVEL] > 0:
            notes[note] = frequency
    with ProcessPoolExecutor(max_workers=workers) as pool:
        sources = dict(zip(notes, pool.map(
            source_powers, [(f, rows[note], character) for note, f in notes.items()],
            chunksize=4)))
        # Going up, a partial that reaches the end of the band holds its last solved trim.
        trims, based = [0.] * len(TRIMS), {}
        for note, frequency in notes.items():
            raw, response = sources[note]
            trims = solve(raw, trims, character, frequency)
            gain = (perceived_power(raw, response, frequency) / perceived_power(
                raw, compass.response_db(trims, character, 'reed', frequency), frequency)) ** .5
            level = round(min(MODEL.PARAMS[LEVEL][3], rows[note][LEVEL] * gain), 6)
            for column, value in zip((*TRIMS, LEVEL), (*trims, level)):
                rows[note][column] = value
            based[note] = [*trims, level]
        law = dict(zip(notes, pool.map(
            compass.voice_row,
            [('reed', compass.FAMILY[REGISTER], f, rows[note], character)
             for note, f in notes.items()], chunksize=4)))
    changes = {}
    for note, result in law.items():
        if result:
            final = [*result[0], result[1]]
            for column, value in zip((*TRIMS, LEVEL), final):
                rows[note][column] = value
            changes[str(note)] = [based[note], final]
    store = read_json(compass.STORE)
    store['voices'][REGISTER] = changes
    for path, data in ((compass.FACTORY, factory), (compass.STORE, store)):
        write_json_atomic(path, data,
                          final_newline=path.read_text(encoding='utf-8').endswith('\n'))
    print(f'{REGISTER}: {len(notes)} notes')


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--workers', type=int, default=4)
    apply(parser.parse_args().workers)


if __name__ == '__main__':
    main()
