"""Dry, RMS-matched samples; compare the supplied baseline to the new bank."""
from pathlib import Path
import argparse
import numpy as np
from scipy.io.wavfile import write
from stop_io import load_voice
from bank_io import MODELS
from engine_utils import apply_parameters, SAMPLE_RATE as SR
from pitch import sounding_freq
ROOT = Path(__file__).resolve().parent

def render(voice, path):
    model = MODELS['reed']
    e = model.OrganReed(seed=91)
    e.warmup()
    chunks = []
    for m in (48, 57, 60, 65, 69, 72, 81, 84):
        e.reset(91)
        apply_parameters(e, model.PARAMS, voice.bank[m])
        e.freq = sounding_freq(m, 1.)
        e.gate = True
        hold = e.process(int(1.25*SR))
        e.note_off()
        tail = e.process(int(.25*SR))
        data = np.r_[hold, tail]
        rms = np.sqrt(np.mean(hold[-SR//2:]**2))
        data *= min(.1/max(rms, 1e-12), .9/max(np.max(np.abs(data)), 1e-12))
        data[-480:] *= np.linspace(1., 0., 480)
        chunks.extend((data, np.zeros(SR//5)))
    x = np.concatenate(chunks)
    assert np.isfinite(x).all() and np.max(np.abs(x)) <= .900001
    write(path, SR, np.round(x*32767).astype(np.int16))

if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--baseline', type=Path, required=True)
    p.add_argument('--output', type=Path, default=Path('.'))
    args = p.parse_args()
    args.output.mkdir(parents=True, exist_ok=True)
    render(load_voice(args.baseline), args.output/'vox_humana_before.wav')
    for style in ('classical', 'romantic'):
        render(load_voice(ROOT.parent / 'examples'/'tonal'/style/'voice_banks'/f'Vox humana [{style.title()}].voice.organ'), args.output/f'vox_humana_{style}.wav')
