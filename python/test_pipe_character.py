"""Voice character: validation, round trip and factory application."""
import copy
import json
import math
from pathlib import Path

import bank_io as io
import pipe_character as pc
from stop_io import Voice

ROOT = Path(__file__).resolve().parent
EXAMPLES = ROOT.parent / 'examples'


def rejected(function):
    try:
        function()
    except ValueError:
        return
    raise AssertionError('invalid character accepted')


def test_validation():
    assert io.validate_character(None) == {}
    assert io.validate_character({'wander_depth': .004}) == {'wander_depth': .004}
    for bad in ({'unknown': 1}, {'formant_hz': 150}, {'wander_depth': .2},
                {'wind_pitch_cents': 9}, {'formant_q': 0}, [], {'wander_rate_hz': 'fast'},
                {'chiff_db': 13}):
        rejected(lambda bad=bad: io.validate_character(bad))


def test_round_trip():
    path = next((EXAMPLES / 'voices').glob('*Vox humana.voice.organ'))
    data = json.loads(path.read_text(encoding='utf-8'))
    assert data['character']['formant_hz'] > 0
    voice = Voice.from_data(data, path.name)
    assert voice.encode() == data
    plain = dict(data)
    del plain['character']
    assert 'character' not in Voice.from_data(plain).encode()
    assert not Voice.from_data(plain).same_as(voice)


def test_compensation_and_idempotence():
    path = next((EXAMPLES / 'voices').glob('*Vox humana.voice.organ'))
    applied = json.loads(path.read_text(encoding='utf-8'))
    assert not pc.apply_to_voice(copy.deepcopy(applied)), 'examples are up to date'
    # Removing the formant and re-applying it restores the same compiled H2-H8.
    stripped = copy.deepcopy(applied)
    stripped['register'] = 'Unlisted voice'
    assert pc.apply_to_voice(stripped) and 'character' not in stripped
    columns = [applied['parameters'].index(f'harmonic{h}Gain') for h in pc.HARMONICS]
    for midi in (36, 48, 60, 72, 84):
        f = 440 * 2 ** ((midi - 69) / 12)
        before = [applied['values'][midi][c] for c in columns]
        after = [stripped['values'][midi][c] for c in columns]
        for h in pc.HARMONICS:
            if h * f < .4 * pc.SR:
                a = pc.voicing_db(before, applied['character'], f, h)
                b = pc.voicing_db(after, {}, f, h)
                assert abs(a - b) < .1, (midi, h, a, b)


def test_factory_table():
    assert pc.character_for('flue', 'Principal [Romantic]')['wind_pitch_cents'] > 0
    assert 'wind_pitch_cents' not in pc.character_for('reed', 'Trompette')
    assert pc.character_for('flue', 'Principal')['chiff_db'] == 1
    # Every flue family has a positive chiff: +0.5 dB for strings, at least +1 dB
    # otherwise, more on stopped flutes.
    assert pc.character_for('flue', 'Gambe')['chiff_db'] == .5
    chiffs = [f['chiff_db'] for f in pc.FAMILIES.values() if 'chiff_db' in f]
    assert min(chiffs) == .5 and sorted(set(chiffs))[1] >= 1
    assert pc.character_for('flue', 'Bourdon')['chiff_db'] > pc.character_for('flue', 'Principal')['chiff_db']
    assert 'chiff_db' not in pc.character_for('reed', 'Trompette')
    assert 'chiff_periods' not in pc.character_for('reed', 'Trompette')
    # Classical (little nicked) voices have a franker chiff than Romantic ones.
    assert pc.character_for('flue', 'Principal [Classical]')['chiff_db'] == 2
    assert pc.character_for('flue', 'Principal [Romantic]')['chiff_db'] == 1
    assert pc.character_for('flue', 'Principal')['chiff_periods'] == 20
    assert pc.character_for('flue', 'Bourdon')['chiff_periods'] == 45
    assert pc.character_for('flue', 'Principal')['chiff_spread_db'] == 2
    # Chiff length: 20 periods at 523 Hz, the peak raised by 15 log10 of the shortening.
    attack, sustain, decay = io.chiff_shape(.449, .062, .1, 523.25, {'chiff_periods': 20.})
    assert abs(decay - 20 / 523.25) < 1e-15
    assert abs(attack / .449 - 10 ** (.75 * math.log10(.1 / decay))) < 1e-12
    assert abs(attack * sustain - .449 * .062) < 1e-15
    assert io.chiff_shape(.449, .062, .1, 60., {'chiff_periods': 20.})[2] == .1  # never longer
    assert io.chiff_shape(.449, .062, .1, 4000., {'chiff_periods': 20.})[2] == .03  # 30 ms floor
    # Per-pipe spread: fixed, in [0, spread), absent from a preview pipe.
    spread = {'chiff_spread_db': 2.}
    assert io.chiff_shape(.449, .062, .1, 440., spread) == (.449, .062, .1)
    peaks = [io.chiff_shape(.449, .062, .1, 440., spread, 'Principal', n)[0] for n in range(128)]
    assert peaks == [io.chiff_shape(.449, .062, .1, 440., spread, 'Principal', n)[0]
                     for n in range(128)]
    assert all(.449 <= a < .449 * 10 ** .1 for a in peaks) and len(set(peaks)) > 100
    # Chiff scales the attack noise peak and keeps the steady breath noise.
    attack, sustain = io.chiff_noise(.449, .062, 6.)
    assert abs(attack / .449 - 10 ** .3) < 1e-12 and abs(attack * sustain - .449 * .062) < 1e-15
    attack, sustain = io.chiff_noise(1.5, .1, 12.)  # the peak is bounded at 2
    assert attack == 2. and abs(sustain - .075) < 1e-15
    classical = pc.character_for('reed', 'Vox humana [Classical]')
    romantic = pc.character_for('reed', 'Vox humana [Romantic]')
    assert classical['formant_gain_db'] > romantic['formant_gain_db']
    assert classical['wind_sensitivity'] < 1
    assert pc.character_for('flue', 'Unlisted voice') == {}
    # Every factory and example voice uses the table (the script was run).
    factory = json.loads((ROOT / 'factory_presets.json').read_text(encoding='utf-8'))
    for record in factory['presets']:
        assert record.get('character', {}) == pc.character_for(record['type'], record['register'])
    assert io.factory_characters()[('reed', 'Vox humana')]['formant_hz'] > 0


if __name__ == '__main__':
    test_validation()
    test_round_trip()
    test_compensation_and_idempotence()
    test_factory_table()
    print('PASS: voice character validation, round trip, formant compensation and factory table')
