"""Jet instability (PipeModel.h, flue_dsp.py): the foot pressure overshoot favours the next
mode at the attack and leaves the steady tone of the pipe unchanged."""
from pathlib import Path

import numpy as np

from bank_io import MODELS
from native_pipe import NativePipe
from pitch import sounding_freq
from stop_io import load_voice
from tonal_styles import voiced_speech

ROOT = Path(__file__).resolve().parent.parent
SR = 48000
IX = MODELS['flue'].PARAM_INDEX


def envelope(x, f):
    t = np.arange(len(x)) / SR
    n = max(8, int(SR / f))
    k = np.ones(n) / n
    z = np.convolve(np.convolve(x * np.exp(-2j * np.pi * f * t), k, 'same'), k, 'same')
    return np.abs(z)


def onset_ms(e):
    steady = np.median(e[int(.6 * SR):int(.8 * SR)])
    return 1000 * np.argmax(e >= .5 * steady) / SR


def render(row, f, character):
    pipe = NativePipe('flue', row, f, seed=3, character=dict(character))
    pipe.gate = True
    x = pipe.process(SR)
    pipe.close()
    return x


def test_classical_speech():
    voice = load_voice(ROOT / 'examples/voices/01 Principal.voice.organ')
    leads = []
    for note in (36, 48):
        f = sounding_freq(note, voice.voice_ratio)
        plain = render(voice.bank[note], f, voice.character)
        speech = render(voiced_speech(voice.bank, 'classical')[note], f, voice.character)
        lead = onset_ms(envelope(speech, f)) - onset_ms(envelope(speech, 2 * f))
        before = onset_ms(envelope(plain, f)) - onset_ms(envelope(plain, 2 * f))
        leads.append((before, lead))
        assert lead > 5 and lead > before + 5, (note, before, lead)
        # Same held pressure: the steady tone is the pipe's own.
        tail = slice(-SR // 4, None)
        a, b = plain[tail], speech[tail]
        assert abs(20 * np.log10(np.sqrt(np.mean(b * b)) / np.sqrt(np.mean(a * a)))) < .1
        sa = np.abs(np.fft.rfft(a * np.hanning(len(a))))
        sb = np.abs(np.fft.rfft(b * np.hanning(len(b))))
        fr = np.fft.rfftfreq(len(a), 1 / SR)
        for h in (1, 2, 3):
            band = np.abs(fr - h * f) < .1 * f
            assert abs(20 * np.log10(sb[band].max() / sa[band].max())) < .3
    return leads


def test_held_pressure_kept():
    voice = load_voice(ROOT / 'examples/voices/02 Bourdon.voice.organ')
    for style in ('classical', 'romantic'):
        bank = voiced_speech(voice.bank, style)
        np.testing.assert_allclose(bank[:, IX['pressure']] * bank[:, IX['windSustain']],
                                   voice.bank[:, IX['pressure']] * voice.bank[:, IX['windSustain']],
                                   rtol=1e-12)


if __name__ == '__main__':
    leads = test_classical_speech()
    test_held_pressure_kept()
    print('PASS: jet instability, H2 lead (ms) plain -> classical '
          + ', '.join(f'{a:+.0f} -> {b:+.0f}' for a, b in leads) + '; steady tone kept')
