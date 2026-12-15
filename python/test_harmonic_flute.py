"""Overblown harmonic flutes of the examples: table, voice transform and stop break."""
import json
from pathlib import Path

import numpy as np

import harmonic_flute as hf
from bank_io import MODELS
from pipe_character import character_for

ROOT = Path(__file__).resolve().parent
EXAMPLE = ROOT.parent / 'examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json'


def test_table():
    t = hf.table()
    notes = t['notes']
    assert min(notes) == t['break'] and max(notes) == 108
    assert list(notes) == list(range(t['break'], 109))
    for note in notes.values():
        assert abs(note['cents']) <= 1 and note['settle'] <= hf.MAX_SETTLE
        assert note['jet'] in hf.JETS and .5 < note['level'] < 3


def test_trim_remap():
    ix = MODELS['flue'].PARAM_INDEX
    row = np.zeros(len(MODELS['flue'].PARAMS))
    for h in range(2, 9):
        row[ix[f'harmonic{h}Gain']] = h
    out = hf.remapped_trims(row.copy(), ix)
    assert [out[ix[f'harmonic{h}Gain']] for h in range(2, 9)] == [0, 0, 2, 0, 3, 0, 4]


def test_examples():
    doc = json.loads(EXAMPLE.read_text(encoding='utf-8'))
    found = 0
    for entry in doc['stops']:
        stop = entry['stop']
        voices = {v['id']: v['voice'] for v in stop['voices']}
        registers = {v['register'] for v in voices.values()}
        if not any(r.startswith('HarmonicFlute') for r in registers):
            continue
        found += 1
        bass, treble = stop['sections'][0], stop['sections'][1]
        low = voices[bass['pipes'][0]['voice_id']]
        high = voices[treble['pipes'][0]['voice_id']]
        shift = round(12 * np.log2(low['frequency_multiplier']))
        assert treble['start_midi'] == hf.table()['break'] - shift
        # Jet drive: the smallest pipes return to the ordinary voice (JET_TOP_SOUNDING).
        for top in stop['sections'][2:]:
            assert top['start_midi'] == hf.JET_TOP_SOUNDING - shift
            assert voices[top['pipes'][0]['voice_id']] == low
            assert top['pipes'][0]['note_gains'] == bass['pipes'][0]['note_gains']
        assert len(stop['sections']) <= 3
        assert 'Overblown' not in low['register'] and 'Overblown' in high['register']
        assert high['frequency_multiplier'] == low['frequency_multiplier'] / 2
        assert high['character'] == character_for('flue', high['register'])
        assert high['character']['fundamental_lock'] == hf.LOCK
        assert 'fundamental_lock' not in low.get('character', {})
        # Pipe controls are copied across the break.
        assert bass['pipes'][0]['note_gains'] == treble['pipes'][0]['note_gains']
    assert found == 4  # Flûte harmonique 8 and Flûte octaviante 4 on the Great, Flûte traversière 8 and octaviante 4 on the Swell


if __name__ == '__main__':
    test_table()
    test_trim_remap()
    test_examples()
    print('PASS: harmonic flute table, trim remap and overblown treble of the examples')
