"""Note-by-note verification of a jet-drive voice (docs/jet_drive/03_TRANSIENTS.md, section 7).

The tuning of a jet-drive pipe is analytic (PipeCompiler.cpp, jetDrive: describing function
of the jet and of the mouth losses). This tool renders every note of a voice inside its
compass and checks:
- the oscillation starts (held level, fundamental present);
- the held frequency at nominal pressure (phase slope of the partial at f; cents, target
  |error| < 1, failure above 2);
- no unintended permanent octave (held H2 > H1, or a pitch near 2 f);
- no unintended lock on the twelfth (held H3 > H1, or a pitch near 3 f), nor on any other
  regime (independent pitch estimate more than 50 cents away, below 5 kHz);
- amplitude stability (peak-to-peak of the H1 envelope over 300 ms, dB);
- fast re-attack (25 ms gap: time for H1 to come back within 3 dB);
- natural release (time for H1 to fall by 20 dB).
Tuning, temperament and resampling stay outside the pipe (PitchResampler), as before.

    python jet_drive_calibrate.py --voice "01 Principal" [--low 36 --high 96] [--set key=value ...]
        [--out docs/jet_drive/calibration_principal.json]
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np

import jet_drive_transients as jt
from native_pipe import NativePipe
from pitch_estimator import estimate_pitch

ROOT = Path(__file__).resolve().parent.parent
SR = jt.SR


def h_envelope(x, f, k=1):
    return np.abs(jt.demodulate(x, k * f, f))


def check_note(voice, note, sets, hold=1.6):
    row, f, character = jt.pipe_setting(voice, note, sets)
    if f >= .45 * SR or f < 20:
        return None
    pipe = NativePipe('flue', row, f, seed=3, character=character)
    pipe.gate = True
    x = pipe.process(int(hold * SR))
    pipe.gate = False
    rel = pipe.process(int(.6 * SR))
    pipe.close()
    held = x[int((hold - .35) * SR):int((hold - .05) * SR)]
    level = float(np.sqrt(np.mean(held ** 2)))
    e = {k: float(np.median(h_envelope(x, f, k)[int((hold - .35) * SR):int((hold - .05) * SR)]))
         for k in (1, 2, 3) if k * f < .45 * SR}
    # Held frequency: phase slope of the partial demodulated at f over 300 ms (valid from
    # 16 Hz to Nyquist, unlike a short autocorrelation window); the regime check below uses
    # the partial levels and an independent pitch estimate.
    cents = None
    if level > 1e-5:
        z = jt.demodulate(x, f, f)[int((hold - .35) * SR):int((hold - .05) * SR)]
        slope = np.polyfit(np.arange(len(z)) / SR, np.unwrap(np.angle(z)), 1)[0]
        cents = 1200 * math.log2((f + slope / (2 * math.pi)) / f)
    p = estimate_pitch(held[:max(4800, int(8 * SR / f))], SR) if level > 1e-5 and f < 5000 else None
    estimate = 1200 * math.log2(p / f) if p else None
    env1 = h_envelope(x, f)[int((hold - .35) * SR):int((hold - .05) * SR)]
    ripple = float(20 * np.log10(env1.max() / max(env1.min(), 1e-12))) if level > 1e-5 else None
    # Release: H1 of the release relative to the held H1.
    r1 = h_envelope(np.concatenate([x[-int(.2 * SR):], rel]), f)[int(.2 * SR):]
    below = np.flatnonzero(r1 < .1 * e[1])
    release_ms = 1000 * below[0] / SR if len(below) else None
    # Fast re-attack: 25 ms gap after one second.
    q = NativePipe('flue', row, f, seed=3, character=character)
    q.gate = True
    q.process(SR)
    q.gate = False
    q.process(int(.025 * SR))
    q.gate = True
    y = q.process(int(.4 * SR))
    q.close()
    back = np.flatnonzero(h_envelope(y, f) >= 10 ** (-3 / 20) * e[1])
    reattack_ms = 1000 * back[0] / SR if len(back) else None
    starts = level > 1e-4 and e[1] > .1 * max(e.values())
    octave = e.get(2, 0) > e[1] or (estimate is not None and abs(estimate - 1200) < 50)
    twelfth = e.get(3, 0) > e[1] or (estimate is not None and abs(estimate - 1902) < 50)
    other = estimate is not None and abs(estimate) > 50
    finite = bool(np.isfinite(x).all() and np.isfinite(rel).all() and np.isfinite(y).all())
    ok = (finite and starts and not octave and not twelfth and not other and cents is not None
          and abs(cents) < 2
          and ripple is not None and ripple < 1 and reattack_ms is not None and reattack_ms < 60
          and release_ms is not None)
    return dict(note=note, freq=f, level_db=20 * math.log10(max(level, 1e-12)), starts=starts,
                cents=cents, estimate_cents=estimate, octave=octave, twelfth=twelfth,
                other_regime=other, ripple_db=ripple,
                reattack_ms=reattack_ms, release_ms=release_ms, finite=finite, ok=ok,
                h2_db=20 * math.log10(max(e.get(2, 0), 1e-12) / e[1]) if e[1] else None,
                h3_db=20 * math.log10(max(e.get(3, 0), 1e-12) / e[1]) if e[1] else None)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--voice', default='01 Principal')
    ap.add_argument('--low', type=int, default=36)
    ap.add_argument('--high', type=int, default=96)
    ap.add_argument('--set', nargs='*', default=[])
    ap.add_argument('--out', type=Path)
    args = ap.parse_args()
    sets = {k: float(v) for k, v in (s.split('=') for s in args.set)}
    rows = []
    for note in range(args.low, args.high + 1):
        r = check_note(args.voice, note, sets)
        if r is None:
            continue
        rows.append(r)
        print(f"{note:3} {r['freq']:8.1f} Hz {r['level_db']:6.1f} dB pitch "
              f"{r['cents'] if r['cents'] is not None else float('nan'):+6.2f} c H2 {r['h2_db']:+6.1f} "
              f"H3 {r['h3_db']:+6.1f} ripple {r['ripple_db'] or float('nan'):4.2f} dB re-attack "
              f"{r['reattack_ms'] or float('nan'):5.1f} ms release {r['release_ms'] or float('nan'):6.1f} ms "
              f"{'ok' if r['ok'] else 'FAIL'}", flush=True)
    cents = [abs(r['cents']) for r in rows if r['cents'] is not None]
    summary = dict(voice=args.voice, settings=sets, notes=len(rows), ok=sum(r['ok'] for r in rows),
                   below_1_cent=sum(c < 1 for c in cents), max_abs_cents=max(cents) if cents else None,
                   octave=sum(r['octave'] for r in rows), twelfth=sum(r['twelfth'] for r in rows),
                   other_regime=sum(r['other_regime'] for r in rows),
                   failed=[r['note'] for r in rows if not r['ok']])
    print(json.dumps(summary))
    if args.out:
        args.out.write_text(json.dumps(dict(summary=summary, notes=rows), indent=1), encoding='utf-8')


if __name__ == '__main__':
    main()
