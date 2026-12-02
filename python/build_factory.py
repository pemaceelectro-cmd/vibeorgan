"""Build the factory with continuity-aware voicing.
Use --fresh to start from nominal catalog controls before revoicing.
A fresh seed search is experimental and may need manual voicing.
"""
from engine_utils import SAMPLE_RATE as SR, apply_parameters
import argparse
from concurrent.futures import ProcessPoolExecutor
import math
from fast_tanh import fast_tanh
from pathlib import Path
import numpy as np
from scipy.fft import rfft, next_fast_len
from bank_io import MODELS, validate_bank
from pitch import sounding_freq, playable_notes
from pitch_estimator import estimate_pitch
from pipe_geometry import bore_effects
from preset_catalog import CATALOG, scaled_diameter
from preset_catalog import FLUE_REGISTERS

ROOT = Path(__file__).resolve().parent


def controls(preset, midi):
    model = MODELS[preset.kind]
    f = sounding_freq(midi, preset.multiplier)
    values = dict(zip(model.PARAM_INDEX, model.DEFAULTS))
    values.update(FLUE_REGISTERS[preset.name] if preset.kind == 'flue' else preset.controls)
    values['boreDiameter'] = scaled_diameter(preset, f)
    if preset.kind == 'flue':
        values.update(lossMaxCutoff=min(16000., max(5000., f*values['lossRatio'])),
                      excCutoff=min(9620., max(120., 2.5*f)), noiseSustain=.07,
                      outputHighpass=min(20., max(5., .3*f)))
    else:
        values['noiseLevel'] = min(.012, values['noiseLevel'])
    values['radiationCutoff'] = min(18000., max(values['radiationCutoff'], 1.15*f))
    values['outputLevel'] = min(1.6, values['outputLevel']*10**(-preset.decay_db*(midi-60)/240))
    return np.array([values[s[0]] for s in model.PARAMS])


def local_pitch(x, f):
    """Target-local FFT used only during search, never for final validation."""
    x = x - np.mean(x)
    if not np.isfinite(x).all() or np.std(x) < 1e-8:
        return None
    n = len(x)
    nfft = next_fast_len(2*n)
    df = SR/nfft
    a = abs(rfft(x*np.hanning(n), nfft))
    lo = max(1, int(.75*f/df))
    hi = min(len(a)-2, int(1.25*f/df))
    if hi <= lo:
        return None
    k = lo+int(np.argmax(a[lo:hi+1]))
    if a[k] < .05*np.max(a) or a[k] < max(a[k-1], a[k+1]):
        return None
    l, c, r = np.log(np.maximum(a[k-1:k+2], 1e-30))
    den = l-2*c+r
    return (k+float(np.clip(.5*(l-r)/den, -.5, .5)) if den < 0 else k)*df


def build_one(job):
    preset, initial, seed = job
    model = MODELS[preset.kind]
    ix = model.PARAM_INDEX
    flue = preset.kind == 'flue'
    cls = model.OrganJetDrive if flue else model.OrganReed
    e = cls(seed=42)
    e.warmup()
    bank = np.stack([controls(preset, m) for m in range(128)]) if initial is None else initial.copy()
    j = ix['lengthOffset' if flue else 'reedOffset']
    lo, hi = model.PARAMS[j][2:4]

    def apply(row, f, noise_seed):
        e.reset_state()
        e.rng = np.random.default_rng(noise_seed)
        apply_parameters(e, model.PARAMS, row)
        e.freq = f
        e.gate = True
        e.outputLevel = .5

    def measure(row, f, noise_seed=42, verify=False):
        apply(row, f, noise_seed)
        e.process(int(SR*max(.85 if verify else .45, (48 if verify else 24)/f)))
        n = int(SR*max(.35 if verify else .2, (18 if verify else 10)/f))
        x = e.process(n*(2 if verify else 1))
        if verify:
            vals = [estimate_pitch(y, SR, f > 2000) for y in np.array_split(x, 2)]
            if any(y is None for y in vals):
                return None
            return max((1200*math.log2(y/f) for y in vals), key=abs)
        y = local_pitch(x, f)
        return None if y is None else 1200*math.log2(y/f)

    def valid(row, f, seeds, tolerance=2.):
        errors = []
        for noise_seed in seeds:
            error = measure(row, f, noise_seed, True)
            if error is None or abs(error) > tolerance:
                return False, error
            errors.append(error)
        return True, max(errors, key=abs)

    def fine(row, f):
        row = row.copy()
        lower = lo
        upper = hi
        if flue:
            P = model.pipe_period(f, row)
            minimum, maximum = model.nominal_bounds(f, row, e.buffers.shape[1])
            lower = max(lower, (minimum-P*row[0])*1000/SR)
            upper = min(upper, (maximum-P*row[0])*1000/SR)
            slope = -1200/(math.log(2)*P*1000/SR)
        else:
            slope = 1.
        if lower > upper:
            return None
        row[j] = np.clip(row[j], lower, upper)
        prev = None
        for _ in range(7):
            error = measure(row, f)
            if error is None:
                return None
            if abs(error) < .35:
                break
            x = row[j]
            s = slope
            if prev is not None and abs(x-prev[0]) > 1e-9:
                observed = (error-prev[1])/(x-prev[0])
                if .2 < observed/slope < 5.:
                    s = observed
            prev = (x, error)
            row[j] = np.clip(x-error/s, lower, upper)
            if abs(row[j]-x) < 1e-9:
                break
        ok, error = valid(row, f, (seed, 137, 271828), 1.5)
        return (row, error) if ok else None

    def phase_row(row, f, loss, hp, jet, margin):
        row = row.copy()
        row[ix['lossRatio']] = loss
        row[ix['feedbackHighpassRatio']] = hp
        row[ix['jetRatio']] = jet
        row[ix['jetOffset']] = 0.
        row[ix['noiseSustain']] = .008
        row[ix['lossMaxCutoff']] = min(16000., max(5000., f*loss))
        apply(row, f, 42)
        e._update_filters()
        z = np.exp(-2j*np.pi*f/e.dsp_sr)**np.arange(3)
        h = [np.dot(e.b[i], z)/np.dot(e.a[i], z) for i in (1, 2)]
        correction, attenuation, _ = bore_effects(f, e.boreDiameter, e.boreTaper, bool(e.closed), e.lengthRatio)
        small = e.driveAmt*(1-fast_tanh(e.jetBias)**2)*e.pressure*e.windSustain*e.feedbackScale*abs(h[0]*h[1])*attenuation
        row[ix['loopBoost']] = np.clip(margin/max(small, 1e-10), 0, 22.)
        P = model.pipe_period(f, row)
        d = P+SR/f*sum(np.angle(v) for v in h)/(2*np.pi)-1/e.factor-P*jet-correction*SR/1000
        row[j] = (d-P*row[0])*1000/SR
        minimum, maximum = model.nominal_bounds(f, row, e.buffers.shape[1])
        if not minimum <= d <= maximum or not lo <= row[j] <= hi:
            return None
        return row

    results = []
    repaired = 0
    for m in playable_notes(preset.multiplier):
        f = sounding_freq(m, preset.multiplier)
        row = bank[m]
        ok, error = valid(row, f, (seed, 137), 1.5)
        if not ok:
            candidate = fine(row, f)
            if candidate is None and flue:
                nominal = controls(preset, m)
                loss = nominal[ix['lossRatio']]
                configs = [(min(1.7, loss), .1, .42, 1.35), (min(1.7, loss), .25, .32, 1.45),
                         (2., .35, .25, 1.4), (loss, .1, .42, 1.30), (loss, .25, .32, 1.42),
                         (2.4, .4, .25, 1.55), (3.5, .5, .18, 1.5), (4., .6, .18, 1.7),
                         (1.45, .1, .32, 1.8), (2., .4, .25, 1.9), (4., .65, .12, 2.),
                         (1.2, .1, .32, 1.5), (1.3, .25, .26, 1.5), (1.5, .4, .18, 1.6),
                         (2., .6, .15, 1.5), (3., .5, .12, 1.25), (4., .6, .1, 1.25)]
                if f > 10000:
                    configs = configs[6:]+configs[:6]
                # Preserve the scaled geometry and original output gain.
                nominal[ix['outputLevel']] = row[ix['outputLevel']]
                for cfg in configs:
                    trial = phase_row(nominal, f, *cfg)
                    if trial is not None:
                        candidate = fine(trial, f)
                    if candidate is not None:
                        break
            if candidate is None and not flue:
                for offset in (0., row[j]-50, row[j]+50, row[j]-150, row[j]+150):
                    trial = row.copy()
                    trial[j] = np.clip(offset, lo, hi)
                    candidate = fine(trial, f)
                    if candidate is not None:
                        break
            if candidate is not None:
                bank[m], error = candidate
                ok = True
                repaired += 1
        results.append({'midi': m, 'error_cents': error, 'ok': bool(ok)})
    record = {'type': preset.kind, 'register': preset.name, 'family': preset.family, 'description': preset.description,
            'frequency_multiplier': preset.multiplier, 'parameters': [p[0] for p in model.PARAMS],
            'offset_unit': 'ms', 'values': validate_bank(preset.kind, bank).tolist()}
    print(f'{preset.name}: {sum(r["ok"] for r in results)}/{len(results)} ({repaired} repaired)', flush=True)
    return record, results


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--fresh', action='store_true')
    parser.add_argument('--seed', type=int, default=271828)
    args = parser.parse_args()
    if not args.fresh:
        from continuity import main as revoice
        revoice(args.workers, args.seed)
        return
    for key in MODELS:
        model = MODELS[key]
        (model.OrganJetDrive if key == 'flue' else model.OrganReed)().warmup()
    with ProcessPoolExecutor(max_workers=args.workers) as pool:
        pairs = list(pool.map(build_one, [(p, None, args.seed) for p in CATALOG]))
    records, _ = zip(*pairs)
    # Keep the existing factory intact unless the final revoicing passes.
    seeds = {(r['type'], r['register']): np.asarray(r['values'], dtype=float) for r in records}
    from continuity import main as revoice
    revoice(args.workers, args.seed, banks=seeds)

if __name__ == '__main__':
    main()
