"""Jet-drive voicing of the flue families: validation over every note the examples play.

docs/jet_drive/04_VOICING.md. Every flue voice embedded in the example organs is
rendered with its family's jet-drive character (pipe_character.JET_FAMILIES) on every
key its stop plays (division compass, mixture breaks, note gains > 0), and with the
original loop for the level reference. Per note:

- start: held level, fundamental (the speaking regime) present;
- pitch of the speaking regime (phase slope over 300 ms), cents, and an independent
  pitch estimate (no octave, twelfth or other regime);
- attack: time for the speaking partial to reach half its held amplitude (ms and periods);
- amplitude stability (H ripple over 300 ms, dB), re-attack after a 25 ms gap, release to
  -20 dB;
- perceived level (revoice_flues.analyse weighting) of the jet drive and of the original
  loop, for the level anchoring of the generators (flue_level_curve).

    python jet_drive_voicing.py [--family Principal ...] [--every 1] [--workers 8]
        [--out ../build/listening/jet-drive-step4/voicing.json]
"""
import argparse
import collections
import glob
import json
import math
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

import jet_drive_transients as jt
from flue_level_curve import voice_key
from native_pipe import NativePipe
from pipe_character import character_for, split_register
from pitch import sounding_freq
from pitch_estimator import estimate_pitch
from revoice_flues import loudness_weight

ROOT = Path(__file__).resolve().parent.parent
SR = jt.SR


def used_voices(pattern='examples/organs/*.organ.json'):
    """Unique flue voices of the example organs (by acoustic content) and their keys."""
    uses, voices = collections.defaultdict(set), {}
    for path in sorted(glob.glob(str(ROOT / pattern))):
        organ = json.loads(Path(path).read_text(encoding='utf-8-sig'))
        compass = organ['compasses']
        for entry in organ['stops']:
            stop = entry['stop']
            lo, hi = compass[stop['division_id']]
            library = {v['id']: v['voice'] for v in stop['voices']}
            starts = sorted(s['start_midi'] for s in stop['sections'])
            for section in stop['sections']:
                end = min([s for s in starts if s > section['start_midi']] + [128])
                for pipe in section['pipes']:
                    voice = library[pipe['voice_id']]
                    if voice['type'] != 'flue':
                        continue
                    key = voice_key(voice['frequency_multiplier'], voice['values'])
                    voices[key] = voice
                    for note in range(max(lo, section['start_midi']), min(hi + 1, end)):
                        if pipe['note_gains'][note] > 0:
                            uses[key].add(note)
    return voices, {k: sorted(v) for k, v in uses.items()}


def loudness(x, f):
    """Perceived level of a held segment (revoice_flues.analyse): rms and partial weights."""
    rms = float(np.sqrt(np.mean(x * x)))
    if rms <= 0:
        return None
    spectrum = np.abs(np.fft.rfft(x * np.hanning(len(x))))
    partials = []
    for k in range(1, 9):
        b = round(k * f * len(x) / SR)
        partials.append(float(spectrum[b - 1:b + 2].max()) ** 2 if b + 1 < len(spectrum) else 0.)
    total = sum(partials) or 1e-30
    weighted = sum(p * 10 ** (loudness_weight((k + 1) * f) / 10) for k, p in enumerate(partials))
    return 10 * math.log10(rms * rms * weighted / total)


def speaking_order(row, character):
    mode = int(character.get('speaking_mode', 1))
    return 2 * mode - 1 if row[jt.IX['closed']] > .5 else mode


def check(row, f, character, hold=None):
    """Measurements of one pipe (f: pipe frequency; the regime is f times the order)."""
    target = f * speaking_order(row, character)
    hold = hold or max(1.2, 90 / target)
    n = int(hold * SR)
    with NativePipe('flue', row, f, seed=3, character=character) as pipe:
        pipe.gate = True
        x = pipe.process(n)
        pipe.gate = False
        rel = pipe.process(int(max(.5, 30 / target) * SR))
    a, b = n - int(.35 * SR), n - int(.05 * SR)
    held = x[a:b]
    level = float(np.sqrt(np.mean(held ** 2)))
    finite = bool(np.isfinite(x).all() and np.isfinite(rel).all())
    out = dict(f=target, finite=finite, level_db=20 * math.log10(max(level, 1e-12)))
    if not finite or level < 1e-5:
        return dict(out, starts=False, ok=False)
    env = {k: np.abs(jt.demodulate(x, k * target, target)) for k in (1, 2, 3) if k * target < .45 * SR}
    e = {k: float(np.median(v[a:b])) for k, v in env.items()}
    # Partials of the pipe below the regime (an overblown pipe falling to its fundamental).
    under = float(np.median(np.abs(jt.demodulate(x, f, f))[a:b])) if target != f else 0.
    z = jt.demodulate(x, target, target)[a:b]
    slope = np.polyfit(np.arange(len(z)) / SR, np.unwrap(np.angle(z)), 1)[0]
    cents = 1200 * math.log2((target + slope / (2 * math.pi)) / target)
    p = estimate_pitch(held[:max(4800, int(8 * SR / target))], SR) if target < 5000 else None
    estimate = 1200 * math.log2(p / target) if p else None
    h1 = env[1]
    t50 = np.flatnonzero(h1[:n] >= .5 * e[1])
    attack_ms = 1000 * t50[0] / SR if len(t50) else None
    ripple = float(20 * np.log10(h1[a:b].max() / max(h1[a:b].min(), 1e-12)))
    tail = np.abs(jt.demodulate(np.concatenate([x[-int(.2 * SR):], rel]), target, target))[int(.2 * SR):]
    below = np.flatnonzero(tail < .1 * e[1])
    release_ms = 1000 * below[0] / SR if len(below) else None
    with NativePipe('flue', row, f, seed=3, character=character) as q:
        q.gate = True
        q.process(int(max(.6, 40 / target) * SR))
        q.gate = False
        q.process(int(.025 * SR))
        q.gate = True
        y = q.process(int(.4 * SR))
    back = np.flatnonzero(np.abs(jt.demodulate(y, target, target)) >= 10 ** (-3 / 20) * e[1])
    reattack_ms = 1000 * back[0] / SR if len(back) else None
    # A regime is lost when the independent pitch estimate finds another period, or when
    # a partial exceeds the speaking one by more than 6 dB (a Quintadena's twelfth or a
    # bright Principal's octave at the level of the fundamental is timbre, not a regime).
    octave = e.get(2, 0) > 2 * e[1] or (estimate is not None and abs(estimate - 1200) < 50)
    twelfth = e.get(3, 0) > 2 * e[1] or (estimate is not None and abs(estimate - 1902) < 50)
    lower = under > e[1] or (estimate is not None and estimate < -50)
    other = estimate is not None and abs(estimate) > 50
    starts = e[1] > .1 * max(e.values())
    ok = (starts and not (octave or twelfth or lower or other) and abs(cents) < 2 and ripple < 1
          and reattack_ms is not None and reattack_ms < max(80, 4000 / target)
          and release_ms is not None)
    return dict(out, starts=starts, cents=cents, estimate_cents=estimate, octave=octave,
                twelfth=twelfth, lower=lower, other_regime=other, ripple_db=ripple,
                attack_ms=attack_ms, attack_periods=None if attack_ms is None else attack_ms * target / 1000,
                release_ms=release_ms, reattack_ms=reattack_ms, ok=ok,
                h2_db=20 * math.log10(max(e.get(2, 0), 1e-12) / e[1]),
                h3_db=20 * math.log10(max(e.get(3, 0), 1e-12) / e[1]),
                loudness=loudness(held, target))


def reference_loudness(row, f, character):
    """Perceived level of the original loop (same character, jet drive off)."""
    target = f * speaking_order(row, character)
    hold = max(1.2, 90 / target)
    with NativePipe('flue', row, f, seed=3, character=dict(character, jet_drive=0.)) as pipe:
        pipe.gate = True
        x = pipe.process(int(hold * SR))
    held = x[-int(.35 * SR):-int(.05 * SR)]
    return loudness(held, target) if np.isfinite(held).all() else None


def job(args):
    key, register, multiplier, row, note, character = args
    f = sounding_freq(note, multiplier)
    if not 20 <= f < .45 * SR:
        return key, note, None
    r = check(np.array(row, dtype=float), f, character)
    r['reference_loudness'] = reference_loudness(np.array(row, dtype=float), f, character)
    r['register'] = register
    return key, note, r


def family_character(voice):
    character = character_for('flue', voice['register'])
    return character


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--family', nargs='*', help='base register names (default: all)')
    ap.add_argument('--every', type=int, default=1, help='test one key in N')
    ap.add_argument('--workers', type=int, default=8)
    ap.add_argument('--set', nargs='*', default=[], help='key=value applied to every voice')
    ap.add_argument('--out', type=Path, default=ROOT / 'build/listening/jet-drive-step4/voicing.json')
    args = ap.parse_args()
    sets = {k: float(v) for k, v in (s.split('=') for s in args.set)}
    voices, uses = used_voices()
    jobs = []
    for key, voice in voices.items():
        base, _ = split_register(voice['register'])
        if args.family and base not in args.family:
            continue
        character = dict(family_character(voice), **sets)
        for note in uses[key][::args.every]:
            jobs.append((key, voice['register'], voice['frequency_multiplier'],
                         voice['values'][note], note, character))
    results = collections.defaultdict(dict)
    with ProcessPoolExecutor(max_workers=args.workers) as pool:
        for key, note, r in pool.map(job, jobs, chunksize=4):
            if r is not None:
                results[key][note] = r
    report = {}
    for key, notes in results.items():
        register = next(iter(notes.values()))['register']
        bad = [n for n, r in notes.items() if not r['ok']]
        diff = [r['loudness'] - r['reference_loudness'] for r in notes.values()
                if r.get('loudness') is not None and r.get('reference_loudness') is not None]
        attack = [r['attack_ms'] for r in notes.values() if r.get('attack_ms') is not None]
        cents = [abs(r['cents']) for r in notes.values() if r.get('cents') is not None]
        report[key] = dict(register=register, notes=len(notes), failed=sorted(bad),
                           max_abs_cents=max(cents) if cents else None,
                           level_vs_original_db=(float(np.median(diff)) if diff else None,
                                                 float(np.min(diff)) if diff else None,
                                                 float(np.max(diff)) if diff else None),
                           attack_ms_median=float(np.median(attack)) if attack else None,
                           detail={str(n): r for n, r in sorted(notes.items())})
        print(f"{register:40} {len(notes):3} notes, {len(bad):3} failed "
              f"{sorted(bad)[:12]} cents<= {report[key]['max_abs_cents'] or float('nan'):.2f} "
              f"level {report[key]['level_vs_original_db'][0] or float('nan'):+.1f} dB "
              f"attack {report[key]['attack_ms_median'] or float('nan'):.0f} ms", flush=True)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, indent=1, default=float), encoding='utf-8')
    total = sum(r['notes'] for r in report.values())
    failed = sum(len(r['failed']) for r in report.values())
    print(json.dumps(dict(voices=len(report), notes=total, failed=failed)))


if __name__ == '__main__':
    main()
