"""Full-division peak check for the example organs; no device required."""
from pathlib import Path
import numpy as np
from organ_model import Organ
from stop_audio import StopAudio


def test_full_registrations():
    root = Path(__file__).resolve().parent.parent
    paths = sorted((root / 'examples' / 'organs').glob('*.organ.json'))
    assert len(paths) == 10
    for path in paths:
        organ = Organ.load(path)
        for entry in organ.registration:
            entry.enabled = True
        peak = 0.
        for division in organ.layout.divisions:
            audio = StopAudio(layout=organ.layout)
            low, high = organ.compass(division)
            for note in (60, 61, 69):
                midi = max(low, min(high, note))
                audio.publish_registration(organ, midi, seed=12, division=division)
                out = np.empty((1024, 2), np.float32)
                for _ in range(24):
                    audio.callback(out, len(out))
                    assert not audio.last_error, audio.last_error
                    peak = max(peak, audio.peak)
        assert 0 < peak < 1., (path.name, peak)
        print(path.name, peak, flush=True)


if __name__ == '__main__':
    test_full_registrations()
