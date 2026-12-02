"""Recalibrate factory pipes without changing tonal controls."""
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import argparse, math
import numpy as np
from bank_io import MODELS, validate_bank
from continuity import measure, summary
from json_io import read_json, write_json_atomic
from pitch import playable_notes, sounding_freq
from engine_utils import SAMPLE_RATE as SR
ROOT = Path(__file__).resolve().parent


def tune_row(engine, model, original, frequency, seed):
    """Tune one oscillator, retaining the previous offset only if validated."""
    row = original.copy()
    flue = hasattr(model, 'OrganJetDrive')
    idx = model.PARAM_INDEX['lengthOffset' if flue else 'reedOffset']
    lower, upper = model.PARAMS[idx][2:4]
    if flue:
        period = model.pipe_period(frequency, row)
        mn, mx = model.nominal_bounds(frequency, row, engine.buffers.shape[1])
        lower = max(lower, (mn-period*row[0])*1000/SR)
        upper = min(upper, (mx-period*row[0])*1000/SR)
        slope = -1200/(math.log(2)*period*1000/SR)
    else:
        slope = 1.
    previous = None
    for _ in range(4):
        err, _, _ = measure(engine, model, row, frequency, seed, False)
        if err is None or abs(err) < .15 or lower > upper:
            break
        x = row[idx]
        local_slope = slope
        if previous and abs(x-previous[0]) > 1e-10:
            observed = (err-previous[1])/(x-previous[0])
            if .15 < observed/slope < 6:
                local_slope = observed
        previous = (x, err)
        row[idx] = np.clip(x-err/local_slope, lower, upper)
        if row[idx] == x:
            break
    err, level, harmonics = measure(engine, model, row, frequency, seed+1, True)
    retained = err is None or abs(err) > 2
    if retained:
        row = original.copy()
        err, level, harmonics = measure(engine, model, row, frequency, seed+1, True)
    result = dict(error_cents=err, rms_dbfs=level, harmonics=harmonics)
    return row, result, bool(row[idx] != original[idx]), retained


def recalibrate(job):
    record, seed = job
    kind = record['type']
    model = MODELS[kind]
    engine = (model.OrganJetDrive if kind == 'flue' else model.OrganReed)()
    engine.warmup()
    bank = np.asarray(record['values'], dtype=float)
    rows = []
    changed = 0
    retained = []
    for midi in playable_notes(record['frequency_multiplier']):
        f = sounding_freq(midi, record['frequency_multiplier'])
        bank[midi], result, modified, fallback = tune_row(engine, model, bank[midi], f, seed)
        changed += modified
        if fallback:
            retained.append(midi)
        rows.append(dict(midi=midi, **result))
    stats = summary(rows)
    stats.update(tested=len(rows), changed_offsets=changed, retained_offsets=retained,
                 max_pitch_error_cents=max((abs(r['error_cents']) for r in rows if r['error_cents'] is not None), default=0.),
                 min_level_dbfs=min(r['rms_dbfs'] for r in rows))
    record = dict(record, values=validate_bank(kind, bank).tolist())
    print(record['register'], stats, flush=True)
    return record, stats, rows


def main(workers=4, seed=20261129):
    path = ROOT/'factory_presets.json'
    data = read_json(path)
    for model in MODELS.values():
        (model.OrganJetDrive if hasattr(model, 'OrganJetDrive') else model.OrganReed)().warmup()
    with ProcessPoolExecutor(max_workers=workers) as pool:
        result = list(pool.map(recalibrate, [(r, seed) for r in data['presets']]))
    report = {r['register']: {**s, 'rows': rows} for r, s, rows in result}
    write_json_atomic(ROOT/'retuning_report.json', {'seed': seed, 'validation_seed': seed+1, 'presets': {r['register']: s for r, s, _ in result}})
    failures = [r['register'] for r, s, _ in result if s['pitch_failures'] or s['level_max_db'] > .5 or s['harmonic_max_db'] > 8 or s['min_level_dbfs'] < -90]
    if failures:
        raise RuntimeError(f'Factory not replaced: {failures}')
    data['presets'] = [r for r, _, _ in result]
    write_json_atomic(path, data)
    write_json_atomic(ROOT/'factory_independent_validation.json', {'seed': seed+1, 'presets': report})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--seed', type=int, default=20261129)
    args = parser.parse_args()
    main(args.workers, args.seed)
