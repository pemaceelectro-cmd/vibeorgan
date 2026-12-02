from pitch import sounding_freq, note_name
from engine_utils import SAMPLE_RATE as SR, tuning_inputs, render_cancellable, apply_parameters
import numpy as np
from organ_reed_numba import OrganReed, PARAMS, DSP_API_VERSION, oversampling_factor, resonator_delay
if DSP_API_VERSION != 6:
    raise RuntimeError("Incompatible reed DSP version")
import math
from scipy.interpolate import PchipInterpolator

from pitch_estimator import estimate_pitch

DEFAULTS = np.array([p[5] for p in PARAMS], dtype=float)

PARAM_INDEX = {p[0]: i for i, p in enumerate(PARAMS)}

TUNE_INDEX = PARAM_INDEX["reedOffset"]

def calibrate_pipe(bank, notes, progress=lambda *args: None, cancelled=lambda: False, full=False, single=False, subset=False, frequency_multiplier=1.):
    """Tune only reedOffset, with independent verification."""
    bank, notes, multiplier, allowed = tuning_inputs(PARAMS, bank, notes, frequency_multiplier,
                                           full, single, subset)
    engine = OrganReed(sr=SR, seed=42)
    engine.warmup()
    lo, hi = PARAMS[TUNE_INDEX][2:4]
    result = bank.copy()
    anchors = {}
    failed = set()
    checked = set(notes)
    def render(n):
        return render_cancellable(engine, n, cancelled)

    def measure(m, offset, seed=42, robust=False):
        f = sounding_freq(m, multiplier)
        engine.reset(seed=seed)
        apply_parameters(engine, PARAMS, bank[m])
        engine.freq = f
        engine.gate = True
        engine.reedOffset = float(offset)
        engine.outputLevel = .5
        render(int(SR*max(.65, 5*engine.windAttack, (64 if robust else 36)/f)))
        n = int(SR*max(.22 if not robust else .35, (18 if robust else 10)/f))
        pitches = [estimate_pitch(render(n), SR, f > 2000) for _ in range(3 if robust else 2)]
        if any(v is None or v <= 0 for v in pitches):
            return None
        errors = np.array([1200*math.log2(v/f) for v in pitches])
        if np.ptp(errors) > (3 if robust else 8):
            return None
        return errors
    def verify(m, offset):
        vals = []
        for seed in (42, 1729):
            e = measure(m, offset, seed, True)
            if e is None:
                return None, False
            vals.extend(e)
        worst = float(max(vals, key=abs))
        return worst, abs(worst) <= 2
    def tune(m, start):
        best = (float('inf'), float(start))
        seen = set()
        for initial in (start, 0., start-100, start+100, start-300, start+300):
            x = float(np.clip(initial, lo, hi))
            prev = None
            for _ in range(14):
                key = round(x, 5)
                if key in seen:
                    break
                seen.add(key)
                errors = measure(m, x)
                if errors is None:
                    break
                e = float(np.mean(errors))
                if abs(e) < best[0]:
                    best = (abs(e), x)
                if abs(e) < .25:
                    break
                step = -.8*e
                if prev is not None and abs(x-prev[0]) > 1e-8:
                    slope = (e-prev[1])/(x-prev[0])
                    if .2 < slope < 3:
                        step = -e/slope
                prev = (x, e)
                new = float(np.clip(x+np.clip(step, -400, 400), lo, hi))
                if abs(new-x) < .00001:
                    break
                x = new
            if best[0] < .25:
                break
        x = best[1]
        if best[0] < 8:
            for _ in range(4):
                e, ok = verify(m, x)
                if ok:
                    return x, e, True
                if e is None:
                    break
                new = float(np.clip(x-e, lo, hi))
                if abs(new-x) < .00001:
                    break
                x = new
        e, ok = verify(m, best[1])
        return best[1], e, ok
    def add(m, start):
        x, e, ok = tune(m, start)
        if ok:
            anchors[m] = x-bank[m, TUNE_INDEX]
            failed.discard(m)
            result[m, TUNE_INDEX] = x
        else:
            failed.add(m)
            result[m, TUNE_INDEX] = bank[m, TUNE_INDEX]
            e, ok = verify(m, result[m, TUNE_INDEX])
            if ok:
                anchors[m] = 0.
                failed.discard(m)
        return e, ok
    def interpolate():
        out = bank.copy()
        keys = sorted(anchors)
        if len(keys) < 2:
            return result.copy()
        curve = PchipInterpolator(keys, [anchors[k] for k in keys], extrapolate=False)
        for m in range(keys[0], keys[-1]+1):
            if m not in failed:
                out[m, TUNE_INDEX] = np.clip(bank[m, TUNE_INDEX]+float(curve(m)), lo, hi)
        return out
    reports = {}
    for i, m in enumerate(notes):
        progress(i, len(notes), f'Tuning {note_name(m)}')
        reports[m] = add(m, bank[m, TUNE_INDEX])
    if full or single or subset:
        if cancelled():
            raise InterruptedError('Tuning cancelled')
        return result, [(m, *reports[m]) for m in notes]
    if len(anchors) < 2:
        raise ValueError('Fewer than two stable references; no changes applied.')
    for i in range(8):
        remaining = allowed-checked
        if not remaining:
            break
        m = max(sorted(remaining), key=lambda k:min(abs(k-j) for j in checked))
        checked.add(m)
        progress(i, 8, f'Adaptive check {note_name(m)}')
        start = interpolate()[m, TUNE_INDEX]
        e, ok = verify(m, start)
        if ok:
            anchors[m] = start-bank[m, TUNE_INDEX]
            result[m, TUNE_INDEX] = start
        else:
            add(m, start)
    final = interpolate()
    reports = {}
    for i, m in enumerate(sorted(checked)):
        progress(i, len(checked), f'Verifying {note_name(m)}')
        e, ok = verify(m, final[m, TUNE_INDEX])
        if not ok:
            x, e, ok = tune(m, final[m, TUNE_INDEX])
            final[m, TUNE_INDEX] = x if ok else bank[m, TUNE_INDEX]
            if not ok:
                e, ok = verify(m, final[m, TUNE_INDEX])
        reports[m] = (e, ok)
    if cancelled():
        raise InterruptedError('Tuning cancelled')
    return final, [(m, *reports[m]) for m in sorted(checked)]

