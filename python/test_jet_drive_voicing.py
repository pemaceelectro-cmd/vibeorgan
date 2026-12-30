"""Jet-drive voicing (docs/jet_drive/04_VOICING.md).

- Serialization: the air jet fields survive voice, stop and organ save and reload; older
  documents without them load unchanged, and explicit defaults compile like absent fields;
  invalid values are refused.
- Examples: every flue voice carries its family's jet-drive character (pipe_character).
- Families: low, middle and high notes of every flue family start, hold the speaking regime
  within one cent and stay finite (the harmonic flute treble on its octave).
- Coherence: a higher cut-up slows the speech; a slower foot slows it too; a narrower mouth
  couples more strongly (faster speech); speaking_mode 2 sounds the octave of the pipe.
- Mouth tone (docs/ATTACK_TRANSIENTS.md): its length follows the pitch, it stays light, weaker
  in the Romantic voices, and leaves the speech and the held note alone.
"""
import copy
import json
import math
import tempfile
from pathlib import Path

import numpy as np

from bank_io import MODELS, decode_bank, encode_bank, validate_character
from jet_drive_voicing import check, used_voices
from native_pipe import NativePipe
from pipe_character import JET_ENABLED, JET_FAMILIES, character_for, split_register
from pitch import sounding_freq
from stop_io import load_voice

ROOT = Path(__file__).resolve().parent.parent
SR = 48000
JET_FIELDS = dict(jet_drive=1., mouth_width=.22, cut_up=.85, cut_up_slope=.1, jet_height=.3,
                  speaking_mode=2., labium_offset=.05, jet_convection=.45, jet_growth=.35,
                  foot_pressure_rise=6., mouth_loss=2., turbulence=.2)


def render(row, f, character, seconds=.6):
    with NativePipe('flue', row, f, seed=3, character=character) as pipe:
        pipe.gate = True
        return pipe.process(int(seconds * SR))


def test_serialization():
    voice = load_voice(ROOT / 'examples/voices/01 Principal.voice.organ')
    refs = [int(m) for m in voice.references]
    data = encode_bank(('flue', 'Test'), voice.bank, refs, 1., JET_FIELDS)
    text = json.dumps(data)
    key, bank, refs = decode_bank(json.loads(text))
    assert validate_character(json.loads(text)['character']) == dict(sorted(JET_FIELDS.items()))
    # Older documents: no character, or a character without the air jet fields.
    old = encode_bank(('flue', 'Old'), voice.bank, refs, 1., {'chiff_db': 1.})
    assert 'jet_drive' not in old['character']
    decode_bank(old)
    for bad in (dict(speaking_mode=1.5), dict(mouth_width=.5), dict(cut_up_slope=.6),
                dict(jet_drive=.5), dict(speaking_mode=4.), dict(jet_growth_slope=1.1),
                dict(mouth_tone_bass=61.), dict(chiff_bass=-1.)):
        try:
            validate_character(bad)
        except ValueError:
            continue
        raise AssertionError(f'accepted {bad}')
    # Explicit defaults compile exactly like absent fields, for both models.
    row, f = voice.bank[60], sounding_freq(60, voice.voice_ratio)
    for base in ({}, {'jet_drive': 1.}):
        absent = render(row, f, dict(base, chiff_db=1.))
        explicit = render(row, f, dict(base, chiff_db=1., mouth_width=.25, speaking_mode=1.,
                                       cut_up_slope=0., cut_up=.7, jet_height=.35,
                                       jet_growth_slope=0., mouth_tone_bass=0., chiff_bass=0.))
        assert np.array_equal(absent, explicit), base
    print('PASS: air jet fields round trip, older voices, validation, explicit defaults')


def test_documents():
    """Voice, stop and organ files with air jet fields save and reload identically."""
    from organ_model import Organ
    from section_stop import Stop
    organ_path = next(iter(sorted((ROOT / 'examples/organs').glob('02 *.organ.json'))))
    organ = Organ.load(organ_path)
    stop_path = ROOT / 'examples/stops/02 Bourdon.stop.json'
    stop = Stop.decode(json.loads(stop_path.read_text(encoding='utf-8')))
    with tempfile.TemporaryDirectory() as tmp:
        organ.save(Path(tmp) / 'organ.organ.json')
        again = Organ.load(Path(tmp) / 'organ.organ.json')
        assert again.encode() == organ.encode()
        stop.save(Path(tmp) / 'stop.stop.json')
        reloaded = Stop.decode(json.loads((Path(tmp) / 'stop.stop.json').read_text(encoding='utf-8')))
        assert reloaded.encode() == stop.encode()
    flues = [v for s in organ.encode()['stops'] for v in s['stop']['voices'] if v['voice']['type'] == 'flue']
    if JET_ENABLED:
        assert flues and all(v['voice']['character'].get('jet_drive') == 1. for v in flues)
    print(f'PASS: organ and stop save and reload ({len(flues)} flue voices)')


def test_example_characters():
    """Every example flue voice carries its family's character (pipe_character is idempotent)."""
    count = 0
    for path in sorted((ROOT / 'examples').rglob('*.voice.organ')):
        data = json.loads(path.read_text(encoding='utf-8'))
        if data['type'] != 'flue':
            continue
        base, _ = split_register(data['register'])
        assert data.get('character', {}) == character_for('flue', data['register']), path.name
        assert (data.get('character', {}).get('jet_drive') == 1.) == (JET_ENABLED and base in JET_FAMILIES)
        count += 1
    print(f'PASS: {count} example flue voices carry their family character')


def _families():
    """One voice per base register of the example organs, with its used keys."""
    voices, uses = used_voices()
    chosen = {}
    for key, voice in voices.items():
        base, style = split_register(voice['register'])
        if base in JET_FAMILIES and (base not in chosen or style is None):
            chosen[base] = (voice, uses[key])
    return chosen


def test_families():
    if not JET_ENABLED:
        print('SKIP: jet drive disabled in pipe_character')
        return
    failed, count = [], 0
    for base, (voice, keys) in sorted(_families().items()):
        character = voice.get('character', {})
        assert character.get('jet_drive') == 1., base
        for note in sorted({keys[0], keys[len(keys) // 2], keys[-1]}):
            f = sounding_freq(note, voice['frequency_multiplier'])
            r = check(np.array(voice['values'][note], dtype=float), f, character)
            count += 1
            if not (r['finite'] and r['starts'] and r.get('cents') is not None and abs(r['cents']) < 1
                    and not (r['octave'] or r['twelfth'] or r['lower'] or r['other_regime'])):
                failed.append((voice['register'], note, r.get('cents'), r.get('estimate_cents')))
    # Known limit (04_VOICING.md, section 6): the highest Tierce pipes (above 9 kHz).
    assert not failed, failed
    print(f'PASS: {count} low, middle and high notes of {len(_families())} flue families')


def _attack_ms(row, f, character, target=None):
    target = target or f
    x = render(row, f, character, 1.5)
    from jet_drive_transients import demodulate
    h1 = np.abs(demodulate(x, target, target))
    held = np.median(h1[-int(.3 * SR):])
    return 1000 * np.flatnonzero(h1 >= .5 * held)[0] / SR, x


def test_coherence():
    voice = load_voice(ROOT / 'examples/voices/01 Principal.voice.organ')
    row, f = voice.bank[60], sounding_freq(60, voice.voice_ratio)
    base = dict(voice.character, jet_drive=1.)
    low, _ = _attack_ms(row, f, dict(base, cut_up=.6))
    high, _ = _attack_ms(row, f, dict(base, cut_up=.8))
    assert high > low, (low, high)
    fast, _ = _attack_ms(row, f, dict(base, foot_pressure_rise=2.))
    slow, _ = _attack_ms(row, f, dict(base, foot_pressure_rise=40.))
    assert slow > fast, (fast, slow)
    narrow, _ = _attack_ms(row, f, dict(base, mouth_width=.2))
    wide, _ = _attack_ms(row, f, dict(base, mouth_width=.3))
    assert wide > narrow, (narrow, wide)
    # speaking_mode 2: the pipe at f sounds 2 f (a harmonic flute's treble).
    flute = load_voice(ROOT / 'examples/voices/04 Open Flute.voice.organ')
    row = np.array(flute.bank[60], dtype=float)
    row[MODELS['flue'].PARAM_INDEX['jetRatio']] /= 2  # as harmonic_flute.overblown_voice
    f = sounding_freq(60, flute.voice_ratio) / 2
    r = check(row, f, dict(character_for('flue', 'HarmonicFlute Overblown')))
    assert r['starts'] and abs(r['cents']) < 1 and not r['lower'], r
    print(f'PASS: cut-up {low:.0f} -> {high:.0f} ms, foot {fast:.0f} -> {slow:.0f} ms, '
          f'mouth {narrow:.0f} -> {wide:.0f} ms, harmonic flute on its octave')


def test_mouth_tone():
    import mouth_tone
    voices = mouth_tone.example_voices(ROOT / 'examples')
    medians = {}
    for style in ('Classical', 'Romantic'):
        for base in ('Principal', 'Bourdon', 'Open Flute'):
            voice = voices[f'{base} [{style}]']
            tone = tuple(voice['character'][k] for k in mouth_tone.FIELDS)
            found = [mouth_tone.check((voice, note, tone)) for note in (36, 48, 60, 72, 84)]
            unsafe = [note for note, _, runs in found if not mouth_tone.safe(runs)]
            assert not unsafe, (base, style, unsafe)
            medians[base, style] = np.median([m[0] for _, _, runs in found for m in runs])
    assert -30 < medians['Principal', 'Classical'] < -12, medians
    for base in ('Principal', 'Bourdon', 'Open Flute'):
        assert medians[base, 'Romantic'] < medians[base, 'Classical'] - 6, medians
    # The length is a number of periods: two octaves lower, the tone lasts about four times longer.
    voice = voices['Principal [Classical]']
    tone = tuple(voice['character'][k] for k in mouth_tone.FIELDS)
    low, high = (np.median([m[2] for m in mouth_tone.check((voice, note, tone))[2]]) for note in (48, 72))
    assert 2.5 < low / high < 7, (low, high)
    print(f'PASS: mouth tone {low:.0f} ms at C3, {high:.0f} ms at C5; levels',
          ', '.join(f'{" ".join(k)} {v:.0f} dB' for k, v in medians.items()))


if __name__ == '__main__':
    test_serialization()
    test_documents()
    test_example_characters()
    test_families()
    test_coherence()
    test_mouth_tone()
