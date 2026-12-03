"""Verify native harmonic ratios, break tables, and equal-frequency derivations."""
from pathlib import Path
import math
import numpy as np
from bank_io import MODELS
from catalogue_additions import ABSENT_KEYS as ADDITION_ABSENT_KEYS
from catalogue_extra import ABSENT_KEYS as EXTRA_ABSENT_KEYS
from export_presets import ADDITIONAL_STOPS, COMPOUND_STOPS, CATALOG, file_stem
from mutation_ranks import RANKS
from pitch import playable_notes, sounding_freq
from section_stop import Stop
from stop_io import load_voice
from json_io import read_json
from continuity import measure
from organ_model import Organ

ROOT = Path(__file__).resolve().parent
EXAMPLES = ROOT.parent / 'examples'
ABSENT_KEYS = {**ADDITION_ABSENT_KEYS, **EXTRA_ABSENT_KEYS}


def test_mutations():
    voices = {v.name: v for v in map(load_voice, (EXAMPLES/'voices').glob('*.voice.organ'))}
    low = read_json(ROOT/'mutation_extensions.json')
    engine = MODELS['flue'].OrganJetDrive()
    engine.warmup()
    count = 0
    measured = []
    extensions = 0
    for recipe in RANKS:
        voice, parent = voices[recipe.name], voices[recipe.parent]
        assert voice.voice_ratio == parent.voice_ratio * 2.**recipe.octaves
        notes = playable_notes(voice.voice_ratio)
        samples = set((notes[0], notes[len(notes)//2], notes[-1], 36, 60, 69, 84)) & set(notes)
        for midi in notes:
            index = midi+12*recipe.octaves
            if 0 <= index < 128:
                assert index in playable_notes(parent.voice_ratio)
                assert math.isclose(sounding_freq(midi, voice.voice_ratio), sounding_freq(index, parent.voice_ratio), rel_tol=1e-14)
                assert np.array_equal(voice.bank[midi], parent.bank[index])
                count += 1
            else:
                assert np.array_equal(voice.bank[midi], low[recipe.name][str(midi)])
                samples.add(midi)
                extensions += 1
        for midi in sorted(samples):
            target = sounding_freq(midi, voice.voice_ratio)
            error, level, _ = measure(engine, MODELS['flue'], voice.bank[midi], target, 20261130, True)
            assert error is not None and abs(error) <= 2 and level > -90, (voice.name, midi, error, level)
            measured.append(abs(error))
    n = len(CATALOG)+len(COMPOUND_STOPS)+len(RANKS)
    assignments = 0
    for index, recipe in enumerate(ADDITIONAL_STOPS, n+1):
        stop = Stop.decode(read_json(EXAMPLES/'stops'/(file_stem(index, recipe.name)+'.stop.json')))
        assert all(not stop.resolve(m) for m in list(range(36))+list(range(102, 128)))
        for m in range(36, 102):
            section = next(r for r in reversed(recipe.sections) if r.start <= m)
            expected = [voices[p.voice].voice_ratio for p in section.pipes]
            actual = stop.resolve(m)
            assert len(actual) == len(expected) and all(p.audible for p in actual)
            assert len(set(expected)) == len(expected)
            assert all(math.isclose(p.frequency, sounding_freq(m, r), rel_tol=1e-14) for p, r in zip(actual, expected))
            assignments += len(actual)
    # Check sounding keys and the intentionally absent keys (chamber organs, short octaves).
    for path in (EXAMPLES/'organs').glob('*.organ.json'):
        organ = Organ.load(path)
        absent = ABSENT_KEYS.get(path.name[:2], ())
        for entry in organ.registration:
            stop = entry.stop
            start, end = organ.compass(stop.division_id)
            for m in range(start, end+1):
                pipes = stop.resolve(m)
                if m in absent:
                    assert all(p.gain == 0. for p in pipes), (path, stop.name, m)
                else:
                    assert all(p.audible for p in pipes), (path, stop.name, m)
    print(f'PASS: {count} identical-frequency bank rows, {extensions} calibrated extension rows; '
          f'{len(measured)} measured pitches (max {max(measured):.3f} cents); {assignments} compound rank assignments; complete instrument compasses')

if __name__ == '__main__':
    test_mutations()
