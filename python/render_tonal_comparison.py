"""Dry, level-matched A4 samples of the two tonal libraries."""
from pathlib import Path
from example_names import english_file_label
import argparse
import numpy as np
from scipy.io.wavfile import write
from bank_io import MODELS
from engine_utils import SAMPLE_RATE as SR, apply_parameters
from stop_io import load_voice
from tonal_styles import PROFILES

ROOT = Path(__file__).resolve().parent
ORDER = ('Principal', 'Bourdon', 'Open Flute', 'Gambe', 'Trompette', 'Hautbois')


def render(output):
    output.mkdir(parents=True, exist_ok=True)
    for style in PROFILES:
        chunks = []
        for name in ORDER:
            voice = load_voice(ROOT.parent / 'examples'/'tonal'/style/'voice_banks'/(english_file_label(f'{name} [{style.title()}]')+'.voice.organ'))
            model = MODELS[voice.kind]
            engine = (model.OrganJetDrive if voice.kind == 'flue' else model.OrganReed)(seed=91)
            engine.warmup()
            apply_parameters(engine, model.PARAMS, voice.bank[69])
            engine.freq = 440.
            engine.gate = True
            hold = engine.process(int(1.3*SR))
            engine.note_off()
            tail = engine.process(int(.4*SR))
            data = np.concatenate((hold, tail))
            rms = np.sqrt(np.mean(hold[-SR//2:]**2))
            data *= min(10**(-20/20)/max(rms, 1e-12), .9/max(np.max(np.abs(data)), 1e-12))
            data[-480:] *= np.linspace(1., 0., 480)
            assert np.isfinite(data).all() and np.max(np.abs(data)) <= .900001
            chunks.extend((data, np.zeros(int(.3*SR))))
        data = np.concatenate(chunks)
        path = output/f'organ_v26_{style}.wav'
        write(path, SR, np.round(data*32767).astype(np.int16))
        print(path, len(data)/SR, 'seconds')


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--output', type=Path, default=Path('.'))
    args = p.parse_args()
    render(args.output)
