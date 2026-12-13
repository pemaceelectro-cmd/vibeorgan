"""Jet drive (docs/jet_drive/02_JET_MODEL.md, 03_TRANSIENTS.md): Principal 8' and Bourdon 8'
start, hold within one cent, keep the fundamental, release to silence and stay finite;
they start without any attack noise; the analysis probe renders the same samples;
jet_drive = 0 keeps the original loop; the character validation accepts the jet fields
and refuses a non-binary flag."""
import math
from pathlib import Path

import numpy as np

from bank_io import validate_character
from native_pipe import NativePipe
from pitch import sounding_freq
from pitch_estimator import estimate_pitch
from stop_io import load_voice

ROOT = Path(__file__).resolve().parent.parent
SR = 48000


def render(row, f, character, hold=1.5, release=1.):
    pipe = NativePipe('flue', row, f, seed=3, character=dict(character))
    pipe.gate = True
    on = pipe.process(int(hold * SR))
    pipe.gate = False
    off = pipe.process(int(release * SR))
    pipe.close()
    return on, off


def test_voices():
    for file in ('01 Principal', '02 Bourdon'):
        voice = load_voice(ROOT / f'examples/voices/{file}.voice.organ')
        jet = dict(voice.character, jet_drive=1)
        for note in (48, 60, 72, 84, 96):
            f = sounding_freq(note, voice.voice_ratio)
            on, off = render(voice.bank[note], f, jet)
            assert np.isfinite(on).all() and np.isfinite(off).all(), (file, note)
            held = on[int(1.1 * SR):]
            level = np.sqrt(np.mean(held ** 2))
            assert level > 1e-3, (file, note, 'no oscillation')
            cents = 1200 * math.log2(estimate_pitch(held[:4800], SR) / f)
            assert abs(cents) < 1, (file, note, cents)
            assert np.sqrt(np.mean(off[int(.1 * SR):int(.2 * SR)] ** 2)) < .7 * level, (file, note)
            assert not off[-int(.1 * SR):].any(), (file, note, 'tail not silent')
            print(f'{file} {note}: {20 * math.log10(level):.1f} dB, {cents:+.2f} cents')


def test_starts_without_noise():
    """The arriving jet (d(u (1 + profile)) / dt) starts the oscillation by itself."""
    from bank_io import MODELS
    ix = MODELS['flue'].PARAM_INDEX
    for file in ('01 Principal', '02 Bourdon'):
        voice = load_voice(ROOT / f'examples/voices/{file}.voice.organ')
        row = np.array(voice.bank[60], dtype=float)
        row[ix['noiseAttack']] = row[ix['noiseSustain']] = 0
        f = sounding_freq(60, voice.voice_ratio)
        on, _ = render(row, f, dict(voice.character, jet_drive=1, turbulence=0), 1., .1)
        assert np.sqrt(np.mean(on[-SR // 4:] ** 2)) > 1e-3, (file, 'no start without noise')


def test_probe():
    voice = load_voice(ROOT / 'examples/voices/01 Principal.voice.organ')
    f = sounding_freq(60, voice.voice_ratio)
    character = dict(voice.character, jet_drive=1)
    a, _ = render(voice.bank[60], f, character, .3, .1)
    pipe = NativePipe('flue', voice.bank[60], f, seed=3, character=character)
    pipe.gate = True
    b, probe = pipe.process_probe(int(.3 * SR))
    coefficients = pipe.jet_coefficients()
    pipe.close()
    assert np.array_equal(a, b) and np.isfinite(probe).all()
    assert abs(probe[-1, 0] - 1) < .05 and abs(probe[-1, 1] - 1) < .03  # foot pressure, jet speed
    assert coefficients and coefficients['fs'] == SR and coefficients['closed'] == 0


def test_original_loop_kept():
    voice = load_voice(ROOT / 'examples/voices/01 Principal.voice.organ')
    f = sounding_freq(60, voice.voice_ratio)
    # The jet fields have no effect on the original loop (the example voice uses the jet).
    a, _ = render(voice.bank[60], f, dict(voice.character, jet_drive=0), .3, .1)
    b, _ = render(voice.bank[60], f, dict(voice.character, jet_drive=0, cut_up=1.5), .3, .1)
    assert np.array_equal(a, b)


def test_validation():
    assert validate_character({'jet_drive': 1, 'cut_up': .9})['cut_up'] == .9
    for bad in ({'jet_drive': .5}, {'cut_up': 5.}, {'jet_height': 0.}):
        try:
            validate_character(bad)
        except ValueError:
            continue
        raise AssertionError(bad)


if __name__ == '__main__':
    test_voices()
    test_starts_without_noise()
    test_probe()
    test_original_loop_kept()
    test_validation()
    print('jet drive tests passed')
