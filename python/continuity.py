"""Rebuild factory voicing curves and measure adjacent-note continuity."""
from engine_utils import SAMPLE_RATE as SR, apply_parameters
import argparse
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import math
import numpy as np
from scipy.ndimage import gaussian_filter1d, median_filter
from scipy.fft import rfft, next_fast_len
from bank_io import MODELS, load_factory_catalog, validate_bank
from pitch import playable_notes, sounding_freq
from pitch_estimator import estimate_pitch
from preset_catalog import CATALOG
from json_io import write_json_atomic
from build_factory import controls, local_pitch
from harmonic_voicing import VOICING_NAMES
ROOT = Path(__file__).resolve().parent

def measure(e, model, row, f, seed, verify=False, character=None):
    e.reset_state()
    e.character = character or {}
    e.rng = np.random.default_rng(seed)
    apply_parameters(e, model.PARAMS, row)
    e.freq = f
    e.gate = True
    e.process(int(SR*max(.85 if verify else .4, (48 if verify else 20)/f)))
    x = e.process(int(SR*max(.35 if verify else .18, (18 if verify else 9)/f))*(2 if verify else 1))
    if not np.isfinite(x).all():
        return None, -300., []
    db = float(20*np.log10(max(np.sqrt(np.mean(x*x)), 1e-15)))
    if not verify:
        y = local_pitch(x, f)
        return (None if y is None else 1200*math.log2(y/f)), db, []
    ys = [estimate_pitch(v, SR, f > 2000) for v in np.array_split(x, 2)]
    err = None if any(v is None for v in ys) else max((1200*math.log2(v/f) for v in ys), key=abs)
    n = len(x)
    nfft = next_fast_len(2*n)
    sp = abs(rfft((x-x.mean())*np.hanning(n), nfft))
    df = SR/nfft
    amps = []
    for h in range(1, 9):
        if h*f >= .43*SR:
            break
        mid = h*f/df
        w = max(2., mid*.0025)
        amps.append(np.max(sp[max(1, int(mid-w)):min(len(sp), int(mid+w)+2)]))
    hs = [float(20*np.log10(max(v/max(amps[0], 1e-20), 1e-5))) for v in amps] if amps else []
    return err, db, hs

def summary(rows):
    levels = np.abs(np.diff([r['rms_dbfs'] for r in rows]))
    h = []
    for a, b in zip(rows, rows[1:]):
        common = list(zip(a['harmonics'][1:], b['harmonics'][1:]))
        if common:
            h.append(max(abs(max(-45, x)-max(-45, y)) for x, y in common))
    return {'level_max_db': float(max(levels, default=0)), 'level_p95_db': float(np.percentile(levels, 95)), 'level_over_3db': int(np.sum(levels > 3)), 'harmonic_max_db': float(max(h, default=0)), 'harmonic_p95_db': float(np.percentile(h, 95)) if h else 0., 'pitch_failures': [r['midi'] for r in rows if r['error_cents'] is None or abs(r['error_cents']) > 2]}

def job(args):
    p, old, seed = args
    model = MODELS[p.kind]
    flue = p.kind == 'flue'
    ix = model.PARAM_INDEX
    old = old.copy()
    old[:, [ix[name] for name in VOICING_NAMES]] = 0.  # Calibrate the oscillator before radiation voicing.
    e = (model.OrganJetDrive if flue else model.OrganReed)(seed=seed)
    e.warmup()
    notes = playable_notes(p.multiplier)
    j = ix['lengthOffset' if flue else 'reedOffset']
    g = ix['outputLevel']
    lo, hi = model.PARAMS[j][2:4]
    def test(row, f, s=seed):
        return measure(e, model, row, f, s, True)
    def tune(row, f):
        row = row.copy()
        lower, upper = lo, hi
        if flue:
            P = model.pipe_period(f, row)
            mn, mx = model.nominal_bounds(f, row, e.buffers.shape[1])
            lower = max(lo, (mn-P*row[0])*1000/SR)
            upper = min(hi, (mx-P*row[0])*1000/SR)
            if lower > upper:
                return None
            slope = -1200/(math.log(2)*P*1000/SR)
        else:
            slope = 1.
        row[j] = np.clip(row[j], lower, upper)
        prev = None
        for _ in range(5):
            x = row[j]
            err, _, _ = measure(e, model, row, f, 42)
            if err is None:
                return None
            if abs(err) < .30:
                break
            s = slope
            if prev is not None and abs(x-prev[0]) > 1e-9:
                observed = (err-prev[1])/(x-prev[0])
                s = observed if .15 < observed/slope < 6 else s
            prev = (x, err)
            row[j] = np.clip(x-err/s, lower, upper)
            if abs(row[j]-x) < 1e-9:
                break
        err, db, h = test(row, f)
        if err is None or abs(err) > 2:
            return None
        return row, err, db, h
    baseline = []
    bank = old.copy()
    rows = []
    fallback = []
    base = np.stack([controls(p, m) for m in range(128)])
    if flue:
        for k in ('lossRatio', 'jetRatio', 'feedbackHighpassRatio', 'noiseSustain', 'loopBoost'):
            v = old[notes, ix[k]]
            base[notes, ix[k]] = gaussian_filter1d(median_filter(v, size=5, mode='nearest'), 2., mode='nearest')
        base[notes, ix['lossMaxCutoff']] = [min(16000., max(5000., sounding_freq(m, p.multiplier)*base[m, ix['lossRatio']])) for m in notes]
    base[:, j] = old[:, j]
    def record(m, err, db, h):
        return {'midi': m, 'error_cents': err, 'rms_dbfs': db, 'harmonics': h}
    for m in notes:
        f = sounding_freq(m, p.multiplier)
        err, db, h = test(old[m], f)
        baseline.append(record(m, err, db, h))
        candidate = tune(base[m], f)
        if candidate is None:
            for w in (.5, .85, 1.):
                candidate = tune(base[m]*(1-w)+old[m]*w, f)
                if candidate is not None:
                    break
        if candidate is None:
            fallback.append(m)
            candidate = (old[m].copy(), err, db, h)
        bank[m], err, db, h = candidate
        rows.append(record(m, err, db, h))
    levels = np.array([r['rms_dbfs'] for r in rows])
    midi = np.array(notes)
    good = levels > -100
    mid = good&(midi >= 48)&(midi <= 84)
    if not mid.any():
        mid = good
    old_levels = np.array([r["rms_dbfs"] for r in baseline])
    target = float(np.median(old_levels[mid]+p.decay_db*(midi[mid]-69)/12)) if mid.any() else -35.
    curve = target-p.decay_db*(midi-69)/12
    ceiling = levels+20*np.log10(2/np.maximum(bank[notes, g], 1e-12))
    if good.any():
        curve -= max(0., float(np.max((curve-ceiling)[good])))
    bank[notes, g] = np.clip(bank[notes, g]*10**((curve-levels)/20), 0, 2)
    # Non-playable rows are nominal rather than falsely labelled calibrated.
    for m in set(range(128))-set(notes):
        bank[m] = controls(p, m)
    final = []
    for m in notes:
        f = sounding_freq(m, p.multiplier)
        err, db, h = test(bank[m], f, seed+1)
        final.append(record(m, err, db, h))
    report = {'before': summary(baseline), 'after': summary(final), 'before_rows': baseline, 'after_rows': final, 'fallback': fallback}
    print(p.name, report['before'], report['after'], 'fallback', fallback, flush=True)
    rec = {'type': p.kind, 'register': p.name, 'family': p.family, 'description': p.description, 'frequency_multiplier': p.multiplier, 'parameters': [s[0] for s in model.PARAMS], 'offset_unit': 'ms', 'values': validate_bank(p.kind, bank).tolist()}
    return p.name, rec, report

def validate_audio_bank(job):
    """job: (key, bank, ratio, seed[, character]); only the formant of the character is
    measured, not its wind wander or chiff."""
    key, bank, ratio, seed = job[:4]
    character = {k: v for k, v in (job[4] if len(job) > 4 else {}).items()
                 if k.startswith('formant_')}
    model = MODELS[key[0]]
    engine = (model.OrganJetDrive if key[0] == 'flue' else model.OrganReed)(seed=seed)
    engine.warmup()
    rows = []
    for m in playable_notes(ratio):
        error, db, harmonics = measure(engine, model, bank[m], sounding_freq(m, ratio), seed, True,
                                       character)
        rows.append({'midi': m, 'error_cents': error, 'rms_dbfs': db, 'harmonics': harmonics})
    stats = summary(rows)
    stats['tested'] = len(rows)
    stats['max_pitch_error_cents'] = max((abs(r['error_cents']) for r in rows if r['error_cents'] is not None), default=0.)
    stats['min_level_dbfs'] = min(r['rms_dbfs'] for r in rows)
    print(key[1], stats, flush=True)
    return key[1], stats, rows


def main(workers=4, seed=8791, banks=None):
    if banks is None:
        banks, _, _ = load_factory_catalog()
    MODELS['flue'].OrganJetDrive().warmup()
    MODELS['reed'].OrganReed().warmup()
    with ProcessPoolExecutor(max_workers=workers) as pool:
        result = list(pool.map(job, [(p, banks[p.kind, p.name], seed) for p in CATALOG]))
    failures = [name for name, _, report in result if report['after']['pitch_failures'] or report['after']['level_max_db'] > .5 or report['after']['harmonic_max_db'] > 8]
    if failures:
        raise RuntimeError(f'Factory not replaced; pitch/continuity checks failed: {failures}')
    from revoice_characters import apply_profiles
    raw = {'format': 'organ-studio-factory', 'version': 5, 'presets': [r for _, r, _ in result]}
    report = {n: r for n, _, r in result}
    final = apply_profiles(raw, report)
    jobs = [((r['type'], r['register']), np.asarray(r['values']), r['frequency_multiplier'], seed+2) for r in final['presets']]
    with ProcessPoolExecutor(max_workers=workers) as pool:
        verified = list(pool.map(validate_audio_bank, jobs))
    failed = [name for name, stats, _ in verified if stats['pitch_failures'] or stats['level_max_db'] > .5 or stats['harmonic_max_db'] > 8 or stats['min_level_dbfs'] < -90]
    if failed:
        raise RuntimeError(f'Factory not replaced; character validation failed: {failed}')
    write_json_atomic(ROOT/'factory_presets.json', final)
    write_json_atomic(ROOT/'continuity_report.json', {'stage': 'uncoloured oscillators', 'before_seed': seed, 'after_seed': seed+1, 'presets': report})
    write_json_atomic(ROOT/'factory_independent_validation.json', {'seed': seed+2, 'presets': {name: {**stats, 'rows': rows} for name, stats, rows in verified}})
if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--seed', type=int, default=8791)
    args = parser.parse_args()
    main(args.workers, args.seed)
