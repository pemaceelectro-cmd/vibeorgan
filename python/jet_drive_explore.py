"""Automated parameter exploration of jet-drive attacks (docs/jet_drive/03_TRANSIENTS.md).

One parameter at a time around a base setting, in physically justified ranges, on
Principal 8' (open, next mode H2) and Bourdon 8' (stopped, next mode H3). For each case it
records the lead of the next mode (periods), the largest Hk/H1 during the attack and how
long Hk dominates, the settling time of the fundamental, the held Hk/H1 (no permanent
octave or twelfth) and the held pitch.

    python jet_drive_explore.py [--notes 48 60 72] [--out docs/jet_drive/exploration.json]
"""
import argparse
import json
import math
from pathlib import Path

import numpy as np

import jet_drive_transients as jt
from pitch_estimator import estimate_pitch

ROOT = Path(__file__).resolve().parent.parent

# (label, kind, key, values): kind 'set' = character field, 'row' = bank parameter
# (scaled for lossRatio), 'wind' = held wind factor, 'style' = speech style.
SWEEPS = (
    ('foot pressure rise (ms)', 'set', 'foot_pressure_rise', (1, 2, 4, 8, 16, 32)),
    ('wind overshoot (1 / windSustain)', 'row', 'windSustain', (1., .85, .7, .6, .5)),
    ('nominal wind (x)', 'wind', None, (.85, 1., 1.15)),
    ('cut-up (W, relative)', 'set', 'cut_up', (.5, .6, .7, .85, 1., 1.2)),
    ('jet thickness h / W', 'set', 'jet_height', (.15, .2, .25, .35, .5)),
    ('labium offset y0 / h', 'set', 'labium_offset', (-.5, -.25, 0., .1, .25, .5)),
    ('jet growth alpha h', 'set', 'jet_growth', (.15, .2, .3, .4, .5)),
    ('convection cp / Uj', 'set', 'jet_convection', (.3, .35, .4, .5, .6)),
    ('resonator losses (lossRatio x)', 'row', 'lossRatio', (.7, 1., 1.5, 2.5)),
    ('mouth loss 1 / alpha_vc^2', 'set', 'mouth_loss', (0., 1., 2.8, 5.)),
    ('turbulence', 'set', 'turbulence', (0., .1, .3, 1.)),
)
VOICES = (('Principal 8', '01 Principal'), ('Bourdon 8', '02 Bourdon'))


def case(voice_file, note, sets=None, rows=None, wind=1., base=None):
    sets = dict(base or {}, **(sets or {}))
    row, f, character = jt.pipe_setting(voice_file, note, sets, row_sets=rows)
    n = int(jt.HOLD * jt.SR)
    w = None if wind == 1 else np.full(n, float(wind))
    x, probe, c = jt.render(row, f, character, wind=w)
    a = jt.analyse(x, probe, f, row[jt.IX['closed']] > .5, c)
    held = x[int((jt.HOLD - .35) * jt.SR):int((jt.HOLD - .05) * jt.SR)]
    p = estimate_pitch(held[:4800], jt.SR)
    a['pitch_cents'] = 1200 * math.log2(p / f) if p else None
    return a


def row_values(voice_file, note, key, value):
    if key == 'lossRatio':
        row, _, _ = jt.pipe_setting(voice_file, note)
        return {key: float(np.clip(row[jt.IX[key]] * value, .3, 24))}
    return {key: value}


def record(a):
    k = a['next_mode']
    return dict(lead_periods=a['lead_periods'],
                next_over_h1_max_db=a.get(f'H{k}_over_H1_max_db'),
                next_dominates_ms=a.get(f'H{k}_dominates_ms'),
                next_over_h1_held_db=a.get(f'H{k}_over_H1_held_db'),
                h1_t50_periods=(a['partials']['H1']['t50'] or 0) / a['period_ms'],
                settle_ms=a['settle_ms'], pitch_cents=a['pitch_cents'],
                growth_h1=a['partials']['H1']['growth_db_per_period'],
                growth_next=a['partials'].get(f'H{k}', {}).get('growth_db_per_period'),
                linear_fastest=a.get('linear_fastest'), probe=a.get('probe'))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--notes', type=int, nargs='*', default=[48, 60, 72])
    ap.add_argument('--out', type=Path, default=ROOT / 'docs/jet_drive/exploration.json')
    args = ap.parse_args()
    results = []
    for label, file in VOICES:
        for name, kind, key, values in SWEEPS:
            for value in values:
                for note in args.notes:
                    sets = {key: value} if kind == 'set' else {}
                    rows = row_values(file, note, key, value) if kind == 'row' else {}
                    a = case(file, note, sets, rows, value if kind == 'wind' else 1.)
                    r = dict(voice=label, note=note, parameter=name, value=value, **record(a))
                    results.append(r)
                    print(f"{label:10} {note:3} {name:32} {value:6} lead {r['lead_periods'] if r['lead_periods'] is not None else float('nan'):+5.1f} T "
                          f"Hk/H1 max {r['next_over_h1_max_db'] if r['next_over_h1_max_db'] is not None else float('nan'):+5.1f} dB "
                          f"dom {r['next_dominates_ms']:4.0f} ms held {r['next_over_h1_held_db']:+5.1f} dB "
                          f"t50 {r['h1_t50_periods']:5.1f} T settle {r['settle_ms']:5.0f} ms "
                          f"pitch {r['pitch_cents'] if r['pitch_cents'] is not None else float('nan'):+6.1f} c", flush=True)
    args.out.write_text(json.dumps(results, indent=1, default=float), encoding='utf-8')


if __name__ == '__main__':
    main()
