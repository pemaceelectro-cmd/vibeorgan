"""Calibrate native physical pipes; Python owns only the search and interpolation."""
import math
import numpy as np
from scipy.interpolate import PchipInterpolator
from engine_utils import tuning_inputs
from pitch import sounding_freq, note_name
from pitch_estimator import estimate_pitch
from native_engine import NativePipe

SR = 48000
TOLERANCE = 1.


def measure(kind, row, frequency, seed, cancelled=lambda:False, robust=False):
    """Independent pitch estimator, no target-assisted mode selection."""
    with NativePipe(kind, row, frequency, seed) as pipe:
        pipe.gate = True
        def render(seconds):
            frames = round(SR*seconds); parts = []
            while frames:
                if cancelled(): raise InterruptedError('Tuning cancelled')
                n = min(frames, SR//4)
                parts.append(pipe.process(n)); frames -= n
            return np.concatenate(parts)
        render(max(1.0 if robust else .55, (64 if robust else 30)/frequency))
        samples = [render(max(.4 if robust else .25, (20 if robust else 12)/frequency))
                   for _ in range(3 if robust else 1)]
    pitches = [estimate_pitch(x, SR, frequency > 2000) for x in samples]
    if any(v is None or v <= 0 for v in pitches): return None
    errors = [1200*math.log2(v/frequency) for v in pitches]
    return max(errors, key=abs) if robust else float(np.mean(errors))


def tune_row(kind, model, original, f, cancelled=lambda:False):
    """Change only the relevant tuning offset. Retain the original on failure."""
    row = np.array(original, dtype=float, copy=True)
    j = model.PARAM_INDEX['lengthOffset' if kind == 'flue' else 'reedOffset']
    lo, hi = model.PARAMS[j][2:4]
    if kind == 'flue':
        p = model.pipe_period(f, row)
        slope = -1200/(math.log(2)*p*1000/SR)
        # Respect the exact delay bounds, including the bore end correction.
        cap = 1 << max(14, (math.ceil(SR/2*5.02 + SR*.0625)+8).bit_length())
        mn, mx = model.nominal_bounds(f, row, cap)
        lo, hi = max(lo,(mn-p*row[0])*1000/SR), min(hi,(mx-p*row[0])*1000/SR)
    else:
        slope = 1.
    if hi < lo: return row, None, False
    probe = row.copy()
    probe[model.PARAM_INDEX['outputLevel']] = .5
    def verify():
        es = [measure(kind, probe, f, seed, cancelled, True) for seed in (42,7391)]
        return None if any(e is None for e in es) else max(es,key=abs)
    first = verify()
    if first is not None and abs(first) <= TOLERANCE: return row, first, True
    best = (abs(first) if first is not None else math.inf, row[j])
    previous = None
    for _ in range(10):
        e = measure(kind, probe, f, 1729, cancelled)
        if e is None: break
        x = probe[j]
        if abs(e) < best[0]: best = (abs(e), x)
        if abs(e) <= .15: break
        local = slope
        if previous is not None and abs(x-previous[0]) > 1e-10:
            observed = (e-previous[1])/(x-previous[0])
            if .15 < observed/slope < 6: local = observed
        previous = x,e
        new = float(np.clip(x-e/local,lo,hi))
        if abs(new-x) < 1e-10: break
        probe[j] = new
    probe[j] = best[1]
    # The last measured point can be better than the tracked best.
    e = verify()
    if e is not None and abs(e) <= TOLERANCE:
        row[j] = probe[j]
        return row,e,True
    return row,first,False


def calibrate(model, bank, notes, progress, cancelled, *, full, single, subset, frequency_multiplier):
    kind = 'flue' if hasattr(model,'CLOSED_INDEX') else 'reed'
    bank, notes, multiplier, allowed = tuning_inputs(model.PARAMS,bank,notes,frequency_multiplier,
        full,single,subset,getattr(model,'CLOSED_INDEX',None))
    j = model.PARAM_INDEX['lengthOffset' if kind == 'flue' else 'reedOffset']
    result=bank.copy(); reports={}; anchors={}
    def run(m, guess=None):
        if cancelled(): raise InterruptedError('Tuning cancelled')
        original=bank[m].copy()
        if guess is not None: original[j]=guess
        row,e,ok=tune_row(kind,model,original,sounding_freq(m,multiplier),cancelled)
        if not ok and guess is not None:
            row,e,ok=tune_row(kind,model,bank[m],sounding_freq(m,multiplier),cancelled)
        result[m]=row if ok else bank[m]
        reports[m]=(e,ok)
        if ok: anchors[m]=row[j]-bank[m,j]
    for i,m in enumerate(notes):
        progress(i,len(notes),f'Tuning {note_name(m)}'); run(m)
    if not (full or single or subset):
        if len(anchors)<2: raise ValueError('Fewer than two stable tuning references; no changes applied')
        def interpolate():
            for group in ((0,1) if kind=='flue' else (None,)):
                eligible=[m for m in sorted(allowed) if group is None or bank[m,model.CLOSED_INDEX]==group]
                keys=[m for m in eligible if m in anchors]
                if len(keys)<2: continue
                curve=PchipInterpolator(keys,[anchors[m] for m in keys],extrapolate=False)
                for m in eligible:
                    if m in reports: continue
                    if keys[0]<=m<=keys[-1]: result[m,j]=np.clip(bank[m,j]+float(curve(m)),*model.PARAMS[j][2:4])
        for i in range(8):
            remaining=allowed-set(reports)
            if not remaining: break
            interpolate()
            m=max(sorted(remaining),key=lambda k:min(abs(k-v) for v in reports))
            progress(i,8,f'Adaptive check {note_name(m)}'); run(m,result[m,j])
        interpolate()
    return result,[(m,*reports[m]) for m in sorted(reports)]
