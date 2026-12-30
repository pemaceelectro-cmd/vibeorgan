"""The Python DSP against the native engine: every per-pipe synthesis feature, same seeds.

Needs the native library (build/core). The Python pipe draws its noise from pipe_runtime.XorShift,
the generator of the C++ engine, so that both render the same samples up to rounding.
"""
from copy import deepcopy
import math
from pathlib import Path

import numpy as np

from bank_io import MODELS, factory_characters, load_factory_catalog
from division_wind import DivisionWind
from engine_utils import apply_parameters
from midi_render import OfflineEngine
from native_organ import NativeEngine
from native_pipe import NativePipe
from organ_model import Organ
from pipe_runtime import XorShift
from pitch import playable_notes, sounding_freq
from stop_audio import StopAudio
from voice_pool import compact_delay
from wind_supply import default_wind

ROOT = Path(__file__).resolve().parent
SR, BLOCK = 48000, 480
HELD, RELEASED = 28800, 38400
LIMIT_DB = -100.       # error relative to the held note

# One feature at a time on the original flue loop, then everything together.
LOOP = {
    'plain': {},
    'wander': dict(wander_depth=.03, wander_rate_hz=6.),
    'wind sensitivity': dict(wind_sensitivity=.4),
    'wind pitch': dict(wind_pitch_cents=2.),
    'chiff': dict(chiff_db=7., chiff_periods=20.),
    'fundamental lock': dict(fundamental_lock=.5),
    'formant': dict(formant_hz=1500., formant_gain_db=9., formant_slope=.3, formant_q=3.),
    'all': dict(wander_depth=.01, wander_rate_hz=3., wind_sensitivity=1.4, wind_pitch_cents=-1.,
                chiff_db=-4., chiff_periods=45., fundamental_lock=.8, formant_hz=900.,
                formant_gain_db=-6.),
}
REED = {
    'plain': {}, 'wander': LOOP['wander'], 'wind sensitivity': LOOP['wind sensitivity'],
    'formant': LOOP['formant'],
    'all': dict(LOOP['wander'], **LOOP['wind sensitivity'], **LOOP['formant']),
}


def swing(n, depth=.3, rate=5.):
    return 1 + depth*np.sin(2*np.pi*rate*np.arange(n)/SR)


def python_pipe(kind, row, frequency, seed, character, register=None, note=0):
    model = MODELS[kind]
    engine = (model.OrganJetDrive if kind == 'flue' else model.OrganReed)(
        sr=SR, seed=1, compact=True)
    apply_parameters(engine, model.PARAMS, row)
    engine.freq, engine.character, engine.rng = frequency, dict(character), XorShift(seed)
    if kind == 'flue':
        engine.register, engine.pipe_note = register, note
    compact_delay(engine, kind)
    engine.reset_state()
    return engine


def render(pipe, wind, gates=((True, HELD), (False, RELEASED))):
    parts, at = [], 0
    for gate, length in gates:
        pipe.gate = gate
        for start in range(at, at+length, BLOCK):
            n = min(BLOCK, at+length-start)
            parts.append(pipe.process_into(
                np.empty(n), None if wind is None else wind[start:start+n].copy()).copy())
        at += length
    return np.concatenate(parts)


def error_db(value, reference, held=HELD):
    level = np.sqrt(np.mean(reference[:held]**2))
    return 20*math.log10((np.sqrt(np.mean((value-reference)**2)) + 1e-30)/(level + 1e-30))


def compare(label, kind, row, frequency, character, wind, gates=((True, HELD), (False, RELEASED))):
    # An empty character selects the native record without character fields.
    with NativePipe(kind, row, frequency, 11, dict(character)) as native:
        expected = render(native, wind, gates)
        release = native.release_samples
    pipe = python_pipe(kind, row, frequency, 11, character)
    assert pipe.release_samples == release, (label, pipe.release_samples, release)
    actual = render(pipe, wind, gates)
    assert np.isfinite(actual).all(), label
    error = error_db(actual, expected, gates[0][1])
    assert error < LIMIT_DB, (label, round(error, 1))
    return error


def test_features():
    """Original flue loop and reeds, one character field at a time, under a moving wind."""
    banks, ratios, _ = load_factory_catalog()
    wind = swing(HELD+RELEASED)
    for kind, names, features in (('flue', ('Principal', 'Bourdon', 'Gambe'), LOOP),
                                  ('reed', ('Trompette', 'Vox humana', 'Clarinette'), REED)):
        keys = [(kind, name) for name in names]
        for feature, character in features.items():
            errors = [compare(f'{key[1]} {note} {feature}', kind, banks[key][note],
                              sounding_freq(note, ratios[key]), character, wind)
                      for key in keys for note in (36, 60, 96)
                      if note in playable_notes(ratios[key], SR)]
            print(f'PASS: {kind} {feature}: {len(errors)} pipes, worst error {max(errors):.0f} dB',
                  flush=True)


def test_mouth_tone():
    """Attack whistle of the jet drive (docs/ATTACK_TRANSIENTS.md), with a quick repetition."""
    banks, ratios, _ = load_factory_catalog()
    characters = factory_characters()
    wind = swing(HELD+RELEASED)
    gates = ((True, HELD-4000), (False, 1000), (True, 3000), (False, RELEASED))
    tone = dict(mouth_tone_periods=20., mouth_tone_db=-45., mouth_tone_slope=6.)
    errors = [compare(f'{name} {note} mouth tone', 'flue', banks['flue', name][note],
                      sounding_freq(note, ratios['flue', name]),
                      dict(characters['flue', name], **tone), wind, gates)
              for name in ('Principal', 'Bourdon', 'Open Flute') for note in (36, 60, 84)]
    print(f'PASS: {len(errors)} pipes with a mouth tone, worst error {max(errors):.0f} dB', flush=True)


def test_bass_chiff():
    """Stronger mouth tone and attack noise in the bass (docs/ATTACK_TRANSIENTS.md)."""
    banks, ratios, _ = load_factory_catalog()
    characters = factory_characters()
    wind = swing(HELD+RELEASED)
    gates = ((True, HELD), (False, RELEASED))
    tone = dict(mouth_tone_periods=20., mouth_tone_db=-50., mouth_tone_slope=6., mouth_tone_bass=20.,
                chiff_bass=3.)
    errors = [compare(f'{name} {note} bass chiff', 'flue', banks['flue', name][note],
                      sounding_freq(note, ratios['flue', name]),
                      dict(characters['flue', name], **tone, **model), wind, gates)
              for name in ('Principal', 'Bourdon', 'Gambe') for note in (36, 54, 66)
              for model in ({}, {'jet_drive': 0.})]
    print(f'PASS: {len(errors)} pipes with a bass chiff, worst error {max(errors):.0f} dB', flush=True)


def test_growth_slope():
    """Faster jet in the bass (docs/FLUE_ATTACK_SPEED.md): the cap of 1, and no change above C4."""
    banks, ratios, _ = load_factory_catalog()
    characters = factory_characters()
    wind = swing(HELD+RELEASED)
    gates = ((True, HELD), (False, RELEASED))
    errors = [compare(f'{name} {note} growth slope', 'flue', banks['flue', name][note],
                      sounding_freq(note, ratios['flue', name]),
                      dict(characters['flue', name], jet_growth=growth, jet_growth_slope=.5),
                      wind, gates)
              for name, growth in (('Principal', .3), ('Bourdon', .2), ('Gambe', .7))
              for note in (36, 48, 72)]
    print(f'PASS: {len(errors)} pipes with a growth slope, worst error {max(errors):.0f} dB', flush=True)


def test_factory_voices():
    """Every factory voice with its own character (jet drive included)."""
    banks, ratios, _ = load_factory_catalog()
    characters = factory_characters()
    wind = swing(HELD+RELEASED)
    errors = []
    for key, bank in banks.items():
        allowed = playable_notes(ratios[key], SR)
        for note in (48, 84):
            if note in allowed:
                errors.append(compare(f'{key} {note}', key[0], bank[note],
                                      sounding_freq(note, ratios[key]),
                                      characters.get(key, {}), wind))
    print(f'PASS: {len(errors)} factory pipes with their character, worst error '
          f'{max(errors):.0f} dB', flush=True)


def test_reopening():
    """A key pressed again during the ring-down, and after it."""
    banks, ratios, _ = load_factory_catalog()
    characters = factory_characters()
    for key in (('flue', 'Principal'), ('reed', 'Trompette')):
        gates = ((True, 14400), (False, 1920), (True, 14400), (False, RELEASED))
        for character in (characters.get(key, {}), {'wind_sensitivity': .9}):
            compare(f'{key} reopened', key[0], banks[key][60], sounding_freq(60, ratios[key]),
                    character, None, gates)
        pipe = python_pipe(key[0], banks[key][60], sounding_freq(60, ratios[key]), 5, {})
        render(pipe, None)
        assert pipe.runtime.finished
        assert np.max(np.abs(render(pipe, None, ((True, 9600),)))) > 0
    print('PASS: pipes reopened during and after their release', flush=True)


def small_organ(supply=None):
    """A two-manual example, with optional reservoirs."""
    organ = Organ.load(ROOT.parent / 'examples' / 'organs' /
                       '05 French Romantic - 1850 - Two manuals.organ.json')
    organ.wind_supply = supply
    return organ


def test_reservoirs():
    """The pressure of the reservoirs, against the native engine, at two tunings."""
    organ = small_organ()
    organ.wind_supply = default_wind(organ.layout.divisions, shared=False)
    organ.wind_supply['enabled'] = True
    for i, reservoir in enumerate(organ.wind_supply['reservoirs']):
        reservoir.update(droop=.12, capacity_cm2=4., recovery_seconds=.05 + .05*i, nominal_pa=900.)
    for entry in organ.registration:
        entry.enabled = True
    document = organ.encode()
    python, native = OfflineEngine(Organ.decode(document), -80), NativeEngine(organ)
    try:
        lowest = 1.
        events = [(1, 48), (1, 60), (1, 64), (0, 60), (1, 67), (0, 48), (0, 64), (0, 67)]
        for on, note in events:
            for division, index in native.divisions.items():
                native.call('note', index, note, on)
                (python.on if on else python.off)((division, note), *((division, note) if on else ()))
            native.render(4800)
            python.render(4800)
            supply = organ.wind_supply['division_reservoirs']
            for division, index in native.divisions.items():
                a = python.winds[0].pressure[supply[division]]
                b = native.call('pressure', index)
                assert abs(a-b) < 1e-9, (division, note, a, b)
                lowest = min(lowest, a)
        assert lowest < .98
    finally:
        python.close()
        native.close()
    print(f'PASS: reservoir pressure, down to {lowest:.3f} of nominal', flush=True)


def test_bellows(a4=440.):
    """The physical bellows, against the native engine: dip on chords, recovery. At another
    pitch the reservoirs run once on the output clock and the source clocks share them."""
    organ = small_organ()
    organ.wind_supply = default_wind(organ.layout.divisions, shared=False, bellows=True)
    organ.wind_supply['enabled'] = True
    for i, reservoir in enumerate(organ.wind_supply['reservoirs']):
        reservoir.update(capacity_cm2=4. + 2.*i, nominal_pa=800.)
        reservoir['bellows'].update(damping=.1 + .1*i, trunk_length_m=2. + i)
    for entry in organ.registration:
        entry.enabled = True
    document = organ.encode()
    python, native = OfflineEngine(Organ.decode(document), -80, a4=a4), NativeEngine(organ)
    supplied = python.supply_wind or python.winds[0]
    try:
        assert (python.supply_wind is not None) == (a4 != 440.)
        assert native.call('tuning', a4, 0)
        lowest, highest = 1., 1.
        events = [(1, 48), (1, 60), (1, 64), (0, 60), (1, 67), (0, 48), (0, 64), (0, 67)]
        for on, note in events:
            for division, index in native.divisions.items():
                native.call('note', index, note, on)
                (python.on if on else python.off)((division, note), *((division, note) if on else ()))
            for _ in range(4):
                native.render(1200)
                python.render(1200)
                supply = organ.wind_supply['division_reservoirs']
                for division, index in native.divisions.items():
                    a = supplied.pressure[supply[division]]
                    b = native.call('pressure', index)
                    assert abs(a-b) < 1e-9, (division, note, a, b)
                    assert all(w.pressure == supplied.pressure for w in python.winds)
                    lowest, highest = min(lowest, a), max(highest, a)
        assert lowest < .98 and highest > 1., (lowest, highest)
        native.render(96000)
        python.render(96000)
        for division, index in native.divisions.items():
            assert abs(native.call('pressure', index) - 1.) < .01
    finally:
        python.close()
        native.close()
    print(f'PASS: bellows pressure at A4 {a4:g}, from {lowest:.3f} to {highest:.3f} of nominal',
          flush=True)


def test_preview_reservoirs(a4=440.):
    """The registration preview of the editors follows the same reservoirs, also with
    source clocks (another pitch), where they run once on the output clock."""
    organ = small_organ(default_wind(Organ.load(next((ROOT.parent / 'examples' / 'organs').glob(
        '05 *.organ.json'))).layout.divisions))
    organ.wind_supply['enabled'] = True
    organ.wind_supply['reservoirs'][0].update(droop=.12, capacity_cm2=4.)
    for entry in organ.registration:
        entry.enabled = True
    audio = StopAudio(layout=organ.layout, native=False)
    native = NativeEngine(organ)
    out = np.empty((512, 2), np.float32)
    try:
        audio.set_tuning(a4, "Equal")
        assert native.call('tuning', a4, 0)
        for note in (60, 62, None):
            for division, index in native.divisions.items():
                native.call('all_off') if division == next(iter(native.divisions)) else None
                if note is not None:
                    native.call('note', index, note, 1)
            if note is None:
                audio.release()
            else:
                audio.publish_registration(organ, note, seed=4)
            for _ in range(20):
                audio.callback(out, 512)
                native.render(512)
            assert not audio.last_error, audio.last_error
            a, b = audio.winds[0].pressure[0], native.call('pressure', 0)
            assert abs(a-b) < 1e-9, (note, a, b)
            assert (audio.supply_wind is not None) == (a4 != 440.)
    finally:
        native.close()
    organ.wind_supply['enabled'] = False
    audio.publish_registration(organ, 60, seed=4)
    assert audio.winds == ()
    print(f'PASS: reservoirs of the registration preview at A4 {a4:g}', flush=True)


def organ_outputs():
    """(case, Python, native) organ output of one pipe with the same seed, wet off."""
    for tremulant, supplied, a4 in ((None, False, 440.), ((5.5, .3), False, 440.),
                                    ((4., .4), True, 440.), ((5.5, .3), True, 415.)):
        organ = small_organ()
        if supplied:
            organ.wind_supply = default_wind(organ.layout.divisions)
            organ.wind_supply['enabled'] = True
            organ.wind_supply['reservoirs'][0].update(droop=.1, capacity_cm2=2.)
        entry = next(e for e in organ.registration if e.stop.division_id != 'pedal'
                     and len(e.stop.section_at(60).resolve(60, SR)) == 1)
        organ.registration = [entry]
        entry.enabled = True
        division, note = entry.stop.division_id, 60
        low, high = organ.compass(division)
        index = sum(sum(r.audible for r in entry.stop.section_at(n).resolve(n, SR))
                    for n in range(low, note))
        python = OfflineEngine(Organ.decode(organ.encode()), -80, a4=a4)
        native = NativeEngine(organ)
        try:
            native.call('wet', -80.)
            assert native.call('tuning', a4, 0)
            if tremulant:
                python.change({'trem': {division: list(tremulant)}})
                native.call('trem', native.divisions[division], *tremulant)
            python.render(48000)       # the wet control fades out
            native.render(48000)
            python.on('key', division, note)
            pipe = next(iter(python.active.values()))[0][0]
            pipe.rng = XorShift(12345 + index*2654435761)
            native.call('note', native.divisions[division], note, 1)
            parts = [[], []]
            for block in range(150):
                if block == 110:
                    python.off('key')
                    native.call('note', native.divisions[division], note, 0)
                parts[0].append(python.render(512))
                parts[1].append(native.render(512))
            a, b = (np.concatenate(p)[:, 0] for p in parts)
            yield tremulant, supplied, a4, a, b
        finally:
            python.close()
            native.close()


def test_tremulant():
    """Organ output with an irregular tremulant, reservoirs and another pitch."""
    for tremulant, supplied, a4, a, b in organ_outputs():
        # The room gives the direct sound only; its gain is compared separately.
        gain = np.dot(a, b)/np.dot(a, a)
        error = error_db(a*gain, b, 110*512)
        print(f'tremulant {tremulant}, reservoirs {supplied}, A4 {a4}: gain {gain:.6f}, '
              f'error {error:.0f} dB', flush=True)
        assert abs(20*math.log10(abs(gain))) < .001 and error < LIMIT_DB, (gain, error)
    print('PASS: tremulant and reservoirs in the organ output', flush=True)


def test_block_sizes():
    """Pipes and division winds do not depend on the block size."""
    whole, parts = (DivisionWind(('great',)) for _ in range(2))
    settings = {'great': (5.5, .3)}
    a = whole.block(48000, settings)['great']
    b = np.concatenate([parts.block(n, settings)['great'] for n in (333, 691, 46976)])
    assert np.array_equal(a, b) and np.ptp(a) > .4
    peaks = [a[i:i+8727].max() for i in range(12000, 40000, 8727)]
    assert np.ptp(peaks) > .005        # no two beats alike
    assert DivisionWind(('great',)).block(512)['great'] is None
    banks, ratios, _ = load_factory_catalog()
    key = ('flue', 'Principal')
    pipe = python_pipe('flue', banks[key][60], sounding_freq(60, ratios[key]), 3, LOOP['all'])
    other = deepcopy(pipe)
    pipe.gate = other.gate = True
    wind = swing(9600)
    x = pipe.process_into(np.empty(9600), wind)
    y = np.concatenate([other.process_into(np.empty(n), wind[at:at+n].copy())
                        for at, n in ((0, 1000), (1000, 77), (1077, 8523))])
    assert np.allclose(x, y, rtol=0, atol=1e-12)
    print('PASS: independent of the block size', flush=True)


if __name__ == '__main__':
    test_block_sizes()
    test_features()
    test_mouth_tone()
    test_growth_slope()
    test_bass_chiff()
    test_factory_voices()
    test_reopening()
    test_reservoirs()
    test_bellows()
    test_bellows(415.)
    test_preview_reservoirs()
    test_preview_reservoirs(415.)
    test_tremulant()
