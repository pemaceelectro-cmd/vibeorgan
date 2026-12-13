"""Reference measurements of the native flue kernel before the jet-drive work.

Measures, for Principal 8', Bourdon 8' and Gambe 8' (base voices, and their Classical
style) on MIDI 36, 48, 60, 72 and 84: harmonic levels, attack, pitch stability, CPU
time and delay memory. Writes docs/jet_drive/baseline.json and dry 48 kHz 24-bit
WAV files to build/listening/jet-drive-baseline/ (not versioned).

    python jet_drive_baseline.py            # measure, write JSON and WAV files
    python jet_drive_baseline.py --compare docs/jet_drive/baseline.json
                                            # measure again and print the differences

The DSP is not modified by this tool. It uses the native library (VIBEORGAN_NATIVE_LIBRARY).
"""
import argparse
import json
import math
import platform
import sys
import time
import wave
from pathlib import Path

import numpy as np

from bank_io import MODELS
from native_pipe import NativePipe
from pitch import sounding_freq
from pitch_estimator import estimate_pitch
from stop_io import load_voice
from tonal_styles import voiced_speech

ROOT = Path(__file__).resolve().parent.parent
SR = 48000
IX = MODELS['flue'].PARAM_INDEX
VOICES = (('Principal 8', '01 Principal'), ('Bourdon 8', '02 Bourdon'), ('Gambe 8', '14 Gamba'))
STYLES = ('base', 'classical')
NOTES = (36, 48, 60, 72, 84)
HOLD, RELEASE = 2.0, .5          # seconds of gate and of release in the renders
STEADY = (1.5, 1.9)              # steady window (s)
SEED = 3
WAV_DIR = ROOT / 'build/listening/jet-drive-baseline'
JSON_PATH = ROOT / 'docs/jet_drive/baseline.json'


def render(row, f, character, hold=HOLD, release=RELEASE):
    pipe = NativePipe('flue', row, f, seed=SEED, character=dict(character))
    pipe.gate = True
    on = pipe.process(int(hold * SR))
    pipe.gate = False
    off = pipe.process(int(release * SR))
    pipe.close()
    return np.concatenate([on, off])


def envelope(x, f):
    """Amplitude of the component at f: complex demodulation, two box filters of one
    period of f (−6 dB near f/2 away; neighbouring harmonics are rejected)."""
    t = np.arange(len(x)) / SR
    n = max(8, int(round(SR / f)))
    k = np.ones(n) / n
    z = np.convolve(np.convolve(x * np.exp(-2j * np.pi * f * t), k, 'same'), k, 'same')
    return 2 * np.abs(z)


def crossing_ms(e, level):
    i = int(np.argmax(e >= level))
    return 1000 * i / SR if e[i] >= level else None


def attack(x, f, k):
    """Onsets (10, 50, 90 % of the steady amplitude) and peak of harmonic k."""
    e = envelope(x[:int(HOLD * SR)], k * f)
    steady = float(np.median(e[int(STEADY[0] * SR):int(STEADY[1] * SR)]))
    if steady <= 0:
        return None
    t = {p: crossing_ms(e, p / 100 * steady) for p in (10, 50, 90)}
    head = e[:int(.3 * SR)]
    return dict(t10=t[10], t50=t[50], t90=t[90],
                peak_db=20 * math.log10(max(head.max(), 1e-30) / steady),
                peak_ms=1000 * int(np.argmax(head)) / SR)


def harmonics(x, f, count=8):
    seg = x[int(STEADY[0] * SR):int(STEADY[1] * SR)]
    w = np.hanning(len(seg))
    spec = np.abs(np.fft.rfft(seg * w)) * 2 / w.sum()
    fr = np.fft.rfftfreq(len(seg), 1 / SR)
    out = []
    for h in range(1, count + 1):
        if h * f >= .45 * SR:
            out.append(None)
            continue
        band = np.abs(fr - h * f) < .25 * f
        out.append(20 * math.log10(max(spec[band].max(), 1e-30)))
    return out


def pitch_track(x, f):
    """Cents against the nominal frequency, 100 ms frames, 50 ms hop."""
    frames, hop, size = [], int(.05 * SR), int(.1 * SR)
    for start in range(int(.05 * SR), int(HOLD * SR) - size, hop):
        p = estimate_pitch(x[start:start + size], SR)
        frames.append((start / SR, None if not p else 1200 * math.log2(p / f)))
    return frames


def pitch_summary(track):
    steady = [c for t, c in track if STEADY[0] - .5 <= t <= STEADY[1] and c is not None]
    early = [c for t, c in track if .05 <= t <= .2 and c is not None]
    return dict(steady_mean_cents=float(np.mean(steady)), steady_std_cents=float(np.std(steady)),
                steady_span_cents=float(np.ptp(steady)),
                early_mean_cents=float(np.mean(early)) if early else None)


def bit_capacity(x, minimum):
    s = minimum
    while s <= x and s < 1 << 22:
        s *= 2
    return s


def delay_memory(row, f, character):
    """Delay buffers of one pipe, mirroring PipeCompiler.cpp (calculated, not measured)."""
    closed = row[IX['closed']] != 0
    scaled = f * 48000 / SR
    factor = 1 if scaled <= 2000 else 4 if scaled <= 7000 else 8 if scaled <= 12544 else 16
    rate = SR * factor
    r = max(.00015, row[IX['boreDiameter']] * .0005)
    t = row[IX['boreTaper']]
    end = .6 * (r if closed else r + r * t)
    period = rate / (f * (2 if closed else 1))
    bore = period * row[IX['lengthRatio']] + (row[IX['lengthOffset']] + 2000 * end / 343) * rate / 1000
    jet = period * row[IX['jetRatio']] + row[IX['jetOffset']] * rate / 1000
    capacity = bit_capacity(math.ceil(SR / 2. * 10 + SR * .125) + 8, 1 << 14)
    headroom = 1.5 if dict(character).get('wind_pitch_cents', 0) else 1.
    size = min(capacity, bit_capacity(math.ceil(max(3., bore, jet * headroom)) + 5, 16))
    return dict(oversampling=factor, bore_samples=bore, jet_samples=jet, buffer_size=size,
                delay_bytes=2 * size * 8)


def cpu(row, f, character, seconds=5.):
    pipe = NativePipe('flue', row, f, seed=SEED, character=dict(character))
    pipe.gate = True
    pipe.process(SR // 10)
    out = np.empty(256)
    blocks = int(seconds * SR / 256)
    best = float('inf')
    for _ in range(3):
        t0 = time.perf_counter()
        for _ in range(blocks):
            pipe.process_into(out)
        best = min(best, time.perf_counter() - t0)
    pipe.close()
    ns = best / (blocks * 256) * 1e9
    return dict(ns_per_sample=ns, realtime_factor=seconds / best, blocks_of=256)


def write_wav(path, x):
    y = np.clip(x, -1, 1 - 2 ** -23)
    q = np.round(y * (1 << 23)).astype(np.int32)
    b = np.stack([q & 255, (q >> 8) & 255, (q >> 16) & 255], 1).astype(np.uint8)
    with wave.open(str(path), 'wb') as w:
        w.setnchannels(1)
        w.setsampwidth(3)
        w.setframerate(SR)
        w.writeframes(b.tobytes())


def measure(write=True):
    results = []
    if write:
        WAV_DIR.mkdir(parents=True, exist_ok=True)
    for label, file in VOICES:
        voice = load_voice(ROOT / f'examples/voices/{file}.voice.organ')
        for style in STYLES:
            bank = voice.bank if style == 'base' else voiced_speech(
                voice.bank, style, float(voice.character.get('jet_drive', 0)) == 1)
            for note in NOTES:
                f = sounding_freq(note, voice.voice_ratio)
                row = bank[note]
                closed = bool(row[IX['closed']] > .5)
                x = render(row, f, voice.character)
                levels = harmonics(x, f)
                k = 3 if closed else 2
                att = {f'H{h}': attack(x, f, h) for h in (1, 2, 3, 4) if h * f < .45 * SR}
                lead = None
                if att.get('H1') and att.get(f'H{k}') and att['H1']['t50'] is not None \
                        and att[f'H{k}']['t50'] is not None:
                    lead = att['H1']['t50'] - att[f'H{k}']['t50']
                track = pitch_track(x, f)
                item = dict(voice=label, style=style, note=note, freq=f, closed=closed,
                            level_dbfs=20 * math.log10(np.sqrt(np.mean(
                                x[int(STEADY[0] * SR):int(STEADY[1] * SR)] ** 2)) + 1e-30),
                            harmonics_dbfs=levels,
                            harmonics_rel_db=[None if v is None else v - levels[0] for v in levels],
                            attack=att, next_mode=k, next_mode_lead_ms=lead,
                            next_mode_lead_periods=None if lead is None else lead * f / 1000,
                            pitch=pitch_summary(track), cpu=cpu(row, f, voice.character),
                            memory=delay_memory(row, f, voice.character))
                if write:
                    name = f"{label.replace(' ', '')}_{style}_{note}.wav"
                    write_wav(WAV_DIR / name, x)
                    item['wav'] = f'build/listening/jet-drive-baseline/{name}'
                results.append(item)
                print(f"{label:12} {style:9} {note:3} lead {item['next_mode_lead_periods'] or 0:+5.1f} T "
                      f"pitch {item['pitch']['steady_mean_cents']:+6.2f}c "
                      f"cpu {item['cpu']['ns_per_sample']:6.0f} ns", flush=True)
    return results


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--compare', type=Path)
    args = ap.parse_args()
    results = measure(write=args.compare is None)
    meta = dict(sample_rate=SR, seed=SEED, hold_s=HOLD, release_s=RELEASE, steady_window_s=STEADY,
                python=sys.version.split()[0], machine=platform.processor() or platform.machine())
    if args.compare:
        ref = {(r['voice'], r['style'], r['note']): r for r in json.loads(args.compare.read_text())['results']}
        for r in results:
            b = ref.get((r['voice'], r['style'], r['note']))
            if not b:
                continue
            dh = max(abs(a - c) for a, c in zip(r['harmonics_rel_db'][:4], b['harmonics_rel_db'][:4])
                     if a is not None and c is not None)
            print(f"{r['voice']:12} {r['style']:9} {r['note']:3} "
                  f"pitch {r['pitch']['steady_mean_cents'] - b['pitch']['steady_mean_cents']:+.2f}c "
                  f"H1-H4 max {dh:.2f} dB lead {r['next_mode_lead_periods'] or 0:+.1f} "
                  f"(was {b['next_mode_lead_periods'] or 0:+.1f}) T "
                  f"cpu x{r['cpu']['ns_per_sample'] / b['cpu']['ns_per_sample']:.2f}")
        return
    JSON_PATH.parent.mkdir(parents=True, exist_ok=True)
    JSON_PATH.write_text(json.dumps(dict(meta=meta, results=results), indent=1), encoding='utf-8')
    print(f'Wrote {JSON_PATH.relative_to(ROOT)} and {len(results)} WAV files')


if __name__ == '__main__':
    main()
