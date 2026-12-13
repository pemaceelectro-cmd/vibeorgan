"""Jet instability (PipeModel.h, flue_dsp.py): the foot pressure overshoot favours the next
mode at the attack and leaves the steady tone of the pipe unchanged.

This is the original flue loop's mechanism: the example voices now use the jet drive
(docs/jet_drive/04_VOICING.md), so the renders here select the original loop."""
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
    pipe = NativePipe('flue', row, f, seed=3, character=dict(character, jet_drive=0.))
    pipe.gate = True
    x = pipe.process(SR)
    pipe.close()
    return x


def burst_db(e, steady_from=.6):
    steady = np.median(e[int(steady_from * SR):int(.8 * SR)])
    return 20 * np.log10(e[:int(.15 * SR)].max() / steady)


def test_classical_speech():
    # Castellengo (ISMA 2004): with a normal pallet the octave leads by a few periods and
    # stays weak; the fundamental follows almost at once.
    voice = load_voice(ROOT / 'examples/voices/01 Principal.voice.organ')
    leads = []
    for note in (48, 60, 72):
        f = sounding_freq(note, voice.voice_ratio)
        plain = render(voice.bank[note], f, voice.character)
        speech = render(voiced_speech(voice.bank, 'classical')[note], f, voice.character)
        e1, e2 = envelope(speech, f), envelope(speech, 2 * f)
        lead = (onset_ms(e1) - onset_ms(e2)) * f / 1000
        before = (onset_ms(envelope(plain, f)) - onset_ms(envelope(plain, 2 * f))) * f / 1000
        leads.append((before, lead))
        assert lead < 6, (note, lead)
        assert burst_db(e2) < 4, (note, burst_db(e2))
        if note == 60:
            assert lead > before + .5, (before, lead)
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


def test_stopped_twelfth():
    # Stopped pipes: band-pass at the twelfth; it leads in the bass, the held tone is kept.
    voice = load_voice(ROOT / 'examples/voices/09 Stopped Flute.voice.organ')
    note = 36
    f = sounding_freq(note, voice.voice_ratio)
    plain = render(voice.bank[note], f, voice.character)
    speech = render(voiced_speech(voice.bank, 'classical')[note], f, voice.character)
    lead = onset_ms(envelope(speech, f)) - onset_ms(envelope(speech, 3 * f))
    before = onset_ms(envelope(plain, f)) - onset_ms(envelope(plain, 3 * f))
    assert 0 < lead and lead > before + 5, (before, lead)
    tail = slice(-SR // 4, None)
    a, b = plain[tail], speech[tail]
    assert abs(20 * np.log10(np.sqrt(np.mean(b * b)) / np.sqrt(np.mean(a * a)))) < .2
    return before, lead


def test_held_pressure_kept():
    voice = load_voice(ROOT / 'examples/voices/02 Bourdon.voice.organ')
    for style in ('classical', 'romantic'):
        bank = voiced_speech(voice.bank, style)
        np.testing.assert_allclose(bank[:, IX['pressure']] * bank[:, IX['windSustain']],
                                   voice.bank[:, IX['pressure']] * voice.bank[:, IX['windSustain']],
                                   rtol=1e-12)
        # The jet drive takes its held pressure from pressure: it is kept as it is.
        jet = voiced_speech(voice.bank, style, jet=True)
        np.testing.assert_array_equal(jet[:, IX['pressure']], voice.bank[:, IX['pressure']])


if __name__ == '__main__':
    leads = test_classical_speech()
    stopped = test_stopped_twelfth()
    test_held_pressure_kept()
    print('PASS: jet instability, H2 lead (periods) plain -> classical '
          + ', '.join(f'{a:+.1f} -> {b:+.1f}' for a, b in leads)
          + ', stopped H3 lead %+.0f -> %+.0f; steady tone kept' % stopped)
