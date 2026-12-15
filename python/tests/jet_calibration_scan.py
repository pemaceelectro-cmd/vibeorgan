"""Calibration scan of the jet-drive flues over the MIDI range (docs/jet_drive/07_GEOMETRY.md).

Every MIDI note whose pitch the engine accepts (20 Hz to 0.45 x 48 kHz) of the factory voices
Gamba, Salicional, Principal, Octave, Open Flute, Flute 4, Bourdon and Stopped Flute, as
authored, with the legacy and the impedance mouth coupling. Per note: tuning error, mute,
unstable or octaviated notes (transient octaves that settle are reported apart), NaN and
excessive output, re-attack discontinuities; between neighbouring notes: timbre and level
breaks.

    python tests/jet_calibration_scan.py [out_dir]     (default build/listening/jet_calibration)
"""
import json
import sys
from pathlib import Path

import numpy as np

from jet_analysis import RATE, ROOT, frequency, load_voice, measure, render, rms, run_worker

VOICES = ('14 Gamba', '13 Salicional', '01 Principal', '03 Octave', '04 Open Flute',
          '10 Flute 4', '02 Bourdon', '09 Stopped Flute')
COUPLINGS = ('legacy', 'impedance')
# Limits of the checks.
TUNING_CENTS = 1.
MUTE_DB = -70.
PITCH_SPREAD_CENTS = 2.
LEVEL_SPREAD_DB = 1.5
PEAK = 1.
CENTROID_BREAK = .5      # harmonic numbers between neighbours
SLOPE_BREAK = 6.         # dB/octave between neighbours
LEVEL_BREAK = 3.         # dB between neighbours
REATTACK_JUMP = 4.       # largest sample step after a re-attack / largest held step


def note_case(voice, midi):
    f = frequency(voice, midi)
    # Long enough for the slow bass attacks: at least 1.5 s, and 60 periods before the last
    # second (the steadiness window).
    hold = round(max(1.5, 1. + 60 / f), 2)
    held, released, again = render(voice, midi, held=hold, release=1., reattack=True)
    m = measure(held, released, f, held=hold)
    m['midi'] = midi
    if again is not None and not m['mute']:
        steady_step = float(np.max(np.abs(np.diff(held[-RATE // 4:]))))
        m['reattack_jump'] = float(np.max(np.abs(np.diff(again[:RATE // 10])))) / max(steady_step, 1e-12)
        m['reattack_finite'] = bool(np.all(np.isfinite(again)))
        m['reattack_level_db'] = float(20 * np.log10(max(rms(again[-RATE // 4:]), 1e-12))) - m['rms_db']
    return m


def worker(coupling):
    out = {}
    for name in VOICES:
        voice = load_voice(name)
        notes = [n for n in range(128) if 20 <= frequency(voice, n) <= .45 * 48000]
        out[name] = [note_case(voice, n) for n in notes]
    json.dump(out, sys.stdout)


def problems(cases):
    """Problems per note and between neighbours."""
    found = []
    for c in cases:
        n = c['midi']
        if not c['finite']:
            found.append((n, 'nan'))
            continue
        if c['mute'] or c['rms_db'] < MUTE_DB:
            found.append((n, 'mute'))
            continue
        if c['peak'] > PEAK:
            found.append((n, f"peak {c['peak']:.2f}"))
        if c['regime'] != 1:
            found.append((n, f"regime {c['regime']}"))
        elif abs(c['cents']) > TUNING_CENTS:
            found.append((n, f"tuning {c['cents']:+.2f} c"))
        if c['regime'] == 0:
            continue
        if c['pitch_spread_cents'] > PITCH_SPREAD_CENTS or c['level_spread_db'] > LEVEL_SPREAD_DB:
            found.append((n, f"unstable {c['pitch_spread_cents']:.1f} c {c['level_spread_db']:.1f} dB"))
        if c.get('reattack_finite') is False:
            found.append((n, 'reattack nan'))
        elif c.get('reattack_jump', 0) > REATTACK_JUMP:
            found.append((n, f"reattack jump x{c['reattack_jump']:.1f}"))
    ok = [c for c in cases if c['finite'] and not c['mute'] and c['regime'] == 1]
    for a, b in zip(ok, ok[1:]):
        if b['midi'] != a['midi'] + 1:
            continue
        d = abs(b['centroid_harmonic'] - a['centroid_harmonic'])
        s = abs(b['slope_db_octave'] - a['slope_db_octave'])
        l = abs(b['rms_db'] - a['rms_db'])
        if d > CENTROID_BREAK or s > SLOPE_BREAK or l > LEVEL_BREAK:
            found.append((b['midi'], f'break {d:.2f} h {s:.1f} dB/oct {l:.1f} dB'))
    return found


def transient_octaves(cases):
    """Notes whose attack passes through another regime and then settles on the fundamental."""
    return [c['midi'] for c in cases if not c['mute'] and c.get('regime') == 1 and
            any(r > 1 for r in c.get('attack_regimes', []))]


def main(out_dir):
    out_dir.mkdir(parents=True, exist_ok=True)
    from concurrent.futures import ThreadPoolExecutor
    with ThreadPoolExecutor(len(COUPLINGS)) as pool:
        parts = dict(zip(COUPLINGS, pool.map(lambda c: run_worker(Path(__file__), c), COUPLINGS)))
    (out_dir / 'scan.json').write_text(json.dumps(parts, indent=1), encoding='utf-8')
    summary = {}
    for coupling, voices in parts.items():
        for name, cases in voices.items():
            p = problems(cases)
            good = [c for c in cases if c['finite'] and not c['mute'] and c['regime'] == 1]
            cents = np.array([abs(c['cents']) for c in good])
            summary.setdefault(coupling, {})[name] = {
                'notes': len(cases), 'speaking': len(good),
                'max_abs_cents': float(cents.max()) if len(cents) else None,
                'within_1_cent': int((cents <= TUNING_CENTS).sum()),
                'problems': p, 'transient_octaves': transient_octaves(cases)}
            print(f"{coupling:10s} {name:18s} notes {len(cases)} speaking {len(good)} "
                  f"max |cents| {summary[coupling][name]['max_abs_cents']:.2f} "
                  f"problems {len(p)} transient octaves {len(summary[coupling][name]['transient_octaves'])}")
            for n, what in p:
                print(f'    {n:3d} {what}')
    (out_dir / 'summary.json').write_text(json.dumps(summary, indent=1), encoding='utf-8')


if __name__ == '__main__':
    if sys.argv[1:2] == ['worker']:
        worker(sys.argv[2])
    else:
        main(Path(sys.argv[1]) if len(sys.argv) > 1 else ROOT / 'build' / 'listening' / 'jet_calibration')
