"""Render a portable organ to stereo WAV without PortAudio or a sound device.
Use this diagnostic to distinguish synthesis/registration problems from output
hardware or real-time scheduling issues. The output is not normalized.
"""
import argparse
from pathlib import Path
import numpy as np
from scipy.io.wavfile import write
from engine_utils import SAMPLE_RATE
from organ_model import Organ
from stop_audio import StopAudio


def render(organ, division, notes, seconds=.65, tail=2., all_stops=False):
    if all_stops:
        for entry in organ.registration:
            if entry.stop.division_id == division:
                entry.enabled = True
    low, high = organ.compass(division)
    if not notes or any(not low <= note <= high for note in notes):
        raise ValueError(f'Choose notes within MIDI {low}–{high}')
    if seconds <= 0 or tail < 0 or seconds > 10 or tail > 30:
        raise ValueError('Note length must be 0–10 s, tail 0–30 s')
    audio = StopAudio(SAMPLE_RATE, organ.layout)
    parts = []
    peak = 0.

    def blocks(duration):
        nonlocal peak
        remaining = round(duration*SAMPLE_RATE)
        while remaining:
            n = min(1024, remaining)
            out = np.empty((n, 2), dtype=np.float32)
            audio.callback(out, n)
            if audio.last_error:
                raise RuntimeError(audio.last_error)
            peak = max(peak, audio.peak)
            parts.append(out)
            remaining -= n

    for note in notes:
        if not audio.publish_registration(organ, note, seed=42, division=division):
            raise ValueError(f'No audible stops on {division} at MIDI {note}')
        blocks(seconds)
    audio.release()
    blocks(tail)
    return np.concatenate(parts), peak


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('organ', type=Path)
    p.add_argument('output', type=Path)
    p.add_argument('--division')
    p.add_argument('--notes', nargs='+', type=int, default=[60, 64, 67, 72])
    p.add_argument('--all-stops', action='store_true')
    args = p.parse_args()
    organ = Organ.load(args.organ)
    audio, peak = render(organ, args.division or organ.layout.divisions[0], args.notes, all_stops=args.all_stops)
    write(args.output, SAMPLE_RATE, np.round(audio*32767).astype(np.int16))
    print(f'{args.output}: peak {peak:.6f} before clipping; {len(audio)/SAMPLE_RATE:.2f} s, stereo 48 kHz')


if __name__ == '__main__':
    main()
