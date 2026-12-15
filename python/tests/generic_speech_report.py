"""Speech of every stop of the example organs (docs/GENERIC_ORGANS.md, Attack and release;
docs/jet_drive/07_GEOMETRY.md).

Each stop alone, dry, at C3, C4 and C5 within its compass: attack (onset to -1 dB of the held
level, ms and periods of the key's 8-foot pitch), overshoot (largest 5 ms level in the first
0.5 s over the held level) and release (note-off to 40 dB below the held level). Run once per
mouth coupling (VIBEORGAN_JET_COUPLING, legacy or impedance) in a worker process.

    python tests/generic_speech_report.py [out.json]
"""
import json
import sys
from pathlib import Path

import numpy as np

from jet_analysis import ROOT, run_worker

SR = 48000
ORGANS = sorted((ROOT / 'examples' / 'organs').glob('*.organ.json'))
NOTES = (48, 60, 72)


def envelope(x, frame=SR // 200):
    hop = frame // 2
    n = max(len(x) // hop - 1, 0)
    return np.array([np.sqrt(np.mean(np.square(x[i * hop:i * hop + frame]))) for i in range(n)])


def measure_organ(path):
    from native_engine import NativeEngine
    from organ_model import Organ
    organ = Organ.load(Path(path))
    engine = NativeEngine(organ, workers=1)
    engine.set_balance(0., -80., -80.)
    rows = []
    try:
        for i in range(len(organ.registration)):
            engine.call('stop', i, 0)
        for i, entry in enumerate(organ.registration):
            stop = entry.stop
            kinds = {v.kind for v in stop.library.values()}
            low, high = organ.compass(stop.division_id)
            division = engine.divisions[stop.division_id]
            engine.call('stop', i, 1)
            for note in NOTES:
                if not low <= note <= high:
                    continue
                engine.call('all_off')
                engine.render(int(SR * 1.5))
                engine.call('note', division, note, 1)
                held = engine.render(int(SR * 2.0))
                engine.call('note', division, note, 0)
                tail = engine.render(int(SR * 1.5))
                x, y = held[:, 0] + held[:, 1], tail[:, 0] + tail[:, 1]
                level = float(np.sqrt(np.mean(np.square(x[-int(.3 * SR):]))))
                if not level > 1e-7:
                    continue
                env, hop = envelope(x), SR // 400
                start = next((k for k, e in enumerate(env) if e > level * 1e-3), 0)
                reach = next((k for k, e in enumerate(env) if e >= level * 10 ** (-1 / 20)), None)
                attack = None if reach is None else (reach - start) * hop / SR
                first = env[start:start + int(.5 * SR / hop)]
                over = float(20 * np.log10(max(first.max(), 1e-12) / level))
                rel_env = envelope(y)
                rel = next((k for k, e in enumerate(rel_env) if e < level * .01), None)
                f = 440 * 2 ** ((note - 69) / 12)
                rows.append({'stop': f'{stop.division_id}: {stop.name}', 'note': note,
                             'kind': 'reed' if 'reed' in kinds else 'flue',
                             'attack_ms': None if attack is None else 1000 * attack,
                             'attack_periods': None if attack is None else attack * f,
                             'overshoot_db': over,
                             'release_ms': None if rel is None else 1000 * rel * hop / SR,
                             'level_db': float(20 * np.log10(level))})
            engine.call('stop', i, 0)
    finally:
        engine.close()
    return rows


def worker(coupling):
    json.dump({p.stem: measure_organ(p) for p in ORGANS}, sys.stdout)


def summary(rows, kind):
    sel = [r for r in rows if r['kind'] == kind]

    def stats(key):
        v = np.array([r[key] for r in sel if r[key] is not None])
        return [round(float(np.median(v)), 1), round(float(v.min()), 1),
                round(float(v.max()), 1)] if len(v) else None
    return {'cases': len(sel), 'attack_periods': stats('attack_periods'),
            'attack_ms': stats('attack_ms'), 'overshoot_db': stats('overshoot_db'),
            'release_ms': stats('release_ms')}


def main(out):
    from concurrent.futures import ThreadPoolExecutor
    couplings = ('legacy', 'impedance')
    with ThreadPoolExecutor(2) as pool:
        parts = dict(zip(couplings, pool.map(lambda c: run_worker(Path(__file__), c), couplings)))
    report = {c: {organ: {k: summary(rows, k) for k in ('flue', 'reed')}
                  for organ, rows in organs.items()} for c, organs in parts.items()}
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_text(json.dumps({'summary': report, 'cases': parts}, indent=1), encoding='utf-8')
    for c, organs in report.items():
        for organ, kinds in organs.items():
            for k, s in kinds.items():
                print(c, organ[:28], k, s)


if __name__ == '__main__':
    if sys.argv[1:2] == ['worker']:
        worker(sys.argv[2])
    else:
        main(Path(sys.argv[1]) if len(sys.argv) > 1 else
             ROOT / 'build' / 'listening' / 'jet_speech' / 'speech.json')
