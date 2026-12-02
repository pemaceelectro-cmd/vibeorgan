from pitch import sounding_freq, note_name
from engine_utils import SAMPLE_RATE as SR, tuning_inputs, render_cancellable, apply_parameters
import numpy as np
from flue_dsp import OrganJetDrive, pipe_period_samples, pipe_delays, oversampling_factor, delay_bounds
import math
from scipy.interpolate import PchipInterpolator

PARAMS = [
    ('lengthRatio', 'Pipe length ratio', .01, 5.02, .001, 1.0),
    ('lengthOffset', 'Pipe length offset (ms)', -62.5, 62.5, .0020833333333333333, 0.0),
    ('pressure', 'Wind pressure', 0, 2, .01, .6),
    ('jetRatio', 'Jet delay ratio', .05, 1.15, .001, .42),
    ('lossRatio', 'Loss filter ratio', .65, 6., .01, 1.3),
    ('excCutoff', 'Noise cutoff (Hz)', 20, 9620, 10, 1000),
    ('driveAmt', 'Jet drive', .01, 7.01, .01, 1.8),
    ('loopBoost', 'Feedback gain', 0, 22, .05, 6),
    ('outputLevel', 'Output level', 0, 2, .01, .5),
    ('jetOffset', 'Jet delay offset (ms)', -2.0833333333333335, 2.0833333333333335, .0020833333333333333, 0.),
    ('jetBias', 'Jet bias', -1.5, 1.5, .01, 0.),
    ('feedbackHighpassRatio', 'Feedback high-pass ratio (0 = adaptive floor)', 0, .8, .001, .1),
    ('lossMaxCutoff', 'Maximum loss cutoff (Hz)', 500, 16000, 10, 4000.),
    ('noiseAttack', 'Breath noise amplitude', 0, 2, .01, .8),
    ('noiseSustain', 'Steady-state noise', 0, 1, .01, .15),
    ('windAttack', 'Wind attack time multiplier', .1, 10, .01, 1.),
    ('windRelease', 'Wind release time multiplier', .1, 10, .01, 1.),
    ('radiationCutoff', 'Radiation cutoff (Hz)', 200, 18000, 10, 6000.),
    ('windSustain', 'Wind sustain', 0, 1, .01, .85),
    ('windDecay', 'Wind decay multiplier', .1, 10, .01, 1.),
    ('chiffAttack', 'Chiff attack multiplier', .1, 10, .01, 1.),
    ('chiffDecay', 'Chiff decay (seconds)', .005, .5, .001, .1),
    ('chiffRelease', 'Chiff release multiplier', .1, 10, .01, 1.),
    ('feedbackScale', 'Feedback scale', 0, 1, .01, .33),
    ('excitationScale', 'Excitation scale', 0, 1, .01, .33),
    ('closed', 'Closed pipe (0=open, 1=stopped)', 0, 1, 1, 0),
    ('outputHighpass', 'Output high-pass (Hz)', 5, 200, 1, 20.),
]

from pipe_geometry import GEOMETRY_PARAMS, bore_effects
from harmonic_voicing import VOICING_PARAMS
PARAMS += GEOMETRY_PARAMS + list(VOICING_PARAMS)

from pitch_estimator import estimate_pitch

DEFAULTS = np.array([p[5] for p in PARAMS], dtype=float)

PARAM_INDEX = {p[0]: i for i, p in enumerate(PARAMS)}
CLOSED_INDEX = PARAM_INDEX["closed"]

def pipe_period(f, row):
    return pipe_period_samples(SR, float(f), float(row[CLOSED_INDEX]))

def geometry_delay(f, row):
    return SR/1000 * bore_effects(f, row[PARAM_INDEX['boreDiameter']], row[PARAM_INDEX['boreTaper']], bool(row[CLOSED_INDEX]), row[0])[0]


def nominal_bounds(f, row, size):
    lo, hi = delay_bounds(f, size)
    correction = geometry_delay(f, row)
    return lo-correction, hi-correction



def calibrate_pipe(bank, notes, progress=lambda *args: None, cancelled=lambda: False, full=False, single=False, subset=False, frequency_multiplier=1.):
    """Tune reference notes, all notes, or only one selected note."""
    bank, notes, multiplier, allowed = tuning_inputs(PARAMS, bank, notes, frequency_multiplier,
                                           full, single, subset, CLOSED_INDEX)
    tolerance = 2.0
    max_extra = 0 if full or single or subset else 8
    engine = OrganJetDrive(sr=SR, seed=42)
    engine.warmup()
    def render(n):
        return render_cancellable(engine, n, cancelled)

    def measure(m, d, seed=42, robust=False, accept_off_pitch=False):
        if cancelled():
            raise InterruptedError('Tuning cancelled')
        f = sounding_freq(m, multiplier)
        engine.reset_state()
        engine.rng = np.random.default_rng(seed)
        apply_parameters(engine, PARAMS, bank[m])
        engine.freq = float(f)
        engine.gate = True
        engine.lengthOffset = float((d-pipe_period(f, bank[m])*engine.lengthRatio)*1000/SR)
        # Measure actual amplitude-independent pitch unless the output is muted.
        engine.outputLevel = .5
        period_ms = 1000.0 / f
        wind_attack = min(30., max(3., 2*period_ms)) * .001 * engine.windAttack
        wind_decay = min(60., max(5., 3*period_ms)) * .001 * engine.windDecay
        chiff_attack = min(20., max(2., 1.5*period_ms)) * .001 * engine.chiffAttack
        settle = max(.45, wind_attack + wind_decay + .2, chiff_attack + engine.chiffDecay + .2)
        # Infrabass builds up much more slowly: wait for actual loop cycles.
        if f < 32.7:
            settle = max(settle, (64 if robust else 36)/f)
        render(int(max(settle, 1.0 if robust else .45)*SR))
        duration = max(.35, 18/f) if robust else max(.22, 10/f)
        n = int(duration*SR)
        count = 3 if robust else 2
        pitches = [estimate_pitch(render(n), SR, f > 2000.) for _ in range(count)]
        if any(v is None for v in pitches):
            return None
        if 1200*math.log2(max(pitches)/min(pitches)) > (3.0 if robust else 8.0):
            return None
        if robust and not accept_off_pitch and any(abs(1200*math.log2(v/f)) > tolerance for v in pitches):
            return None
        return float(max(pitches, key=lambda v: abs(math.log2(v/f)))) if robust and not accept_off_pitch else float(np.mean(pitches))
    def tune(m, initial=None, sustained=False):
        f = sounding_freq(m, multiplier)
        T = SR/f
        ratio, offset = bank[m, :2]
        P = pipe_period(f, bank[m])
        original = P*ratio+offset*SR/1000
        apply_parameters(engine, PARAMS, bank[m])
        engine.freq = f
        engine._update_filters()
        factor = oversampling_factor(f)
        z = np.exp(-2j*np.pi*f/(SR*factor))**np.arange(3)
        phase = sum(np.angle(np.dot(engine.b[i], z)/np.dot(engine.a[i], z)) for i in (1, 2))
        _, jet = pipe_delays(SR*factor, f, float(engine.closed), ratio, offset, engine.jetRatio, engine.jetOffset, engine.buffers.shape[1])
        jet /= factor
        # P = T for open pipes, T/2 for stopped pipes; filter phase at audible f.
        correction = geometry_delay(f, bank[m])
        guess = P+T*phase/(2*np.pi)-1/factor-jet-correction
        minimum, maximum = nominal_bounds(f, bank[m], engine.buffers.shape[1])
        low = max(minimum, P*ratio+PARAMS[1][2]*SR/1000)
        high = min(maximum, P*ratio+PARAMS[1][3]*SR/1000)
        best = (float('inf'), None, None)
        if low > high:
            return best
        # Try the phase-based estimate first, then explore nearby lengths.
        # A non-periodic trial does not imply that the pipe cannot be tuned.
        starts = (original, guess, guess*.85, guess*1.15,
                  guess-.10*P, guess+.10*P, guess-.20*P, guess+.20*P, guess-.35*P, guess+.35*P)
        tested = set()
        if initial is not None:
            starts = (initial,) + starts
        if sustained:
            starts = starts[:3]
        for start in starts:
            d = float(np.clip(start, low, high))
            previous = None
            for _ in range(15):
                key = round(d, 6)
                if key in tested:
                    break
                tested.add(key)
                measured = measure(m, d, robust=sustained, accept_off_pitch=sustained)
                if measured is None:
                    break
                e = 1200*math.log2(measured/f)
                if abs(e) < best[0]:
                    best = (abs(e), d, e)
                if abs(e) < .5:
                    break
                # Limit the step to avoid jumping across oscillation modes.
                step = np.clip(.8*(P/T)*(T-SR/measured), -.25*P, .25*P)
                # Use measured local sensitivity if consistent with the
                # expected negative frequency/delay slope.
                if previous is not None:
                    old_d, old_e = previous
                    if abs(d-old_d) > 1e-8:
                        slope = (e-old_e)/(d-old_d)
                        nominal = -1200/(math.log(2)*P)
                        if 0.15 < slope/nominal < 6.:
                            step = np.clip(-e/slope, -.25*P, .25*P)
                previous = (d, e)
                new = float(np.clip(d+step, low, high))
                if abs(new-d) < max(1e-7, 1e-5*P):
                    break
                d = new
            if best[0] < .5:
                break
        return best

    anchors = {}
    failed = set()
    def add_reference(m, initial=None):
        best = tune(m, initial)
        f = sounding_freq(m, multiplier)
        original = pipe_period(f, bank[m])*bank[m, 0]+bank[m, 1]*SR/1000
        ok = best[0] <= tolerance
        if ok:
            anchors[m] = best[1]-original
            failed.discard(m)
        else:
            failed.add(m)
        return ok

    for i, m in enumerate(notes):
        progress(i, len(notes), f'Measuring {note_name(m)}')
        add_reference(m)
    if not anchors and not (single or subset or full):
        raise ValueError('No reference notes could be tuned; no changes applied.')

    def interpolate():
        result = bank.copy()
        for closed in (0, 1):
            keys = sorted((m for m in anchors if bank[m, CLOSED_INDEX] == closed), reverse=True)
            if not keys:
                continue
            periods = np.array([pipe_period(sounding_freq(m, multiplier), bank[m]) for m in keys])
            values = np.array([anchors[m] for m in keys])
            curve = PchipInterpolator(periods, values, extrapolate=False) if len(keys) >= 2 else None
            for m in sorted(allowed):
                if m in failed or bank[m, CLOSED_INDEX] != closed:
                    continue
                if m not in anchors and (curve is None or single or subset or full):
                    continue
                T = pipe_period(sounding_freq(m, multiplier), bank[m])
                correction = anchors[m] if m in anchors else float(curve(np.clip(T, periods[0], periods[-1])))
                minimum, maximum = nominal_bounds(sounding_freq(m, multiplier), bank[m], engine.buffers.shape[1])
                lo = max(PARAMS[1][2], (minimum-T*bank[m, 0])*1000/SR)
                hi = min(PARAMS[1][3], (maximum-T*bank[m, 0])*1000/SR)
                if lo <= hi:
                    result[m, 1] = np.clip(bank[m, 1]+correction*1000/SR, lo, hi)
        return result

    # In fast mode, check A4 and spread the remaining tests over the keyboard.
    checked = set(notes)
    for i in range(max_extra):
        if cancelled():
            raise InterruptedError('Tuning cancelled')
        result = interpolate()
        if 69 in allowed and 69 not in checked:
            m = 69
        else:
            remaining = allowed-checked
            if not remaining:
                break
            m = max(sorted(remaining), key=lambda k:min(abs(k-j) for j in checked))
        checked.add(m)
        progress(i, max_extra, f'Adaptive check {note_name(m)}')
        f = sounding_freq(m, multiplier)
        T = SR/f
        d = pipe_period(f, result[m])*result[m, 0]+result[m, 1]*SR/1000
        measured = measure(m, d)
        if measured is None or abs(1200*math.log2(measured/f)) > tolerance:
            add_reference(m, d)

    result = interpolate()
    # Verify all checked notes after the final
    # interpolation: a new anchor can change other corrections.
    results = []
    for i, m in enumerate(sorted(checked)):
        progress(i, len(checked), f'Final verification {note_name(m)}')
        f = sounding_freq(m, multiplier)
        d = pipe_period(f, result[m])*result[m, 0]+result[m, 1]*SR/1000
        measured = measure(m, d)
        e = None if measured is None else 1200*math.log2(measured/f)
        ok = e is not None and abs(e) <= tolerance
        if not ok:
            # Later anchors can move a previously valid interpolation out of
            # tolerance. Retune this exact note, without changing other rows.
            best = tune(m, d)
            if best[1] is not None and best[0] <= tolerance:
                P = pipe_period(f, bank[m])
                candidate = (best[1] - P*bank[m, 0])*1000/SR
                measured = measure(m, P*bank[m, 0]+candidate*SR/1000)
                e = None if measured is None else 1200*math.log2(measured/f)
                ok = e is not None and abs(e) <= tolerance
                if ok:
                    result[m, 1] = candidate
            if not ok:
                # Preserve the old offset and report the pitch of the row
                # that will actually be returned, not the rejected candidate.
                result[m, 1] = bank[m, 1]
                P = pipe_period(f, bank[m])
                measured = measure(m, P*bank[m, 0]+bank[m, 1]*SR/1000)
                e = None if measured is None else 1200*math.log2(measured/f)
                ok = e is not None and abs(e) <= tolerance
        results.append((m, e, ok))
    # A single deterministic noise seed can hide an unstable oscillation.
    # Verify candidates using independent starts and sustained windows.
    verified = []
    for i, (m, e, ok) in enumerate(results):
        if not ok:
            verified.append((m, e, False))
            continue
        progress(i, len(results), f'Stability check {note_name(m)}')
        f = sounding_freq(m, multiplier)
        P = pipe_period(f, result[m])
        d = P*result[m, 0]+result[m, 1]*SR/1000
        pitches = [measure(m, d, seed=seed, robust=True) for seed in (42, 137)]
        if any(v is None for v in pitches) and (f < 32.7 or f >= 2093.):
            # A short-window optimum can differ from the sustained pitch.
            # Retry at full settling length before reverting the correction.
            best = tune(m, d, sustained=True)
            if best[1] is not None and best[0] <= tolerance:
                candidate = best[1]
                retry = [measure(m, candidate, seed=seed, robust=True) for seed in (42, 137)]
                if all(v is not None for v in retry):
                    result[m, 1] = (candidate-P*bank[m, 0])*1000/SR
                    pitches = retry
        if any(v is None for v in pitches):
            result[m, 1] = bank[m, 1]
            original = P*bank[m, 0]+bank[m, 1]*SR/1000
            old = measure(m, original)
            verified.append((m, None if old is None else 1200*math.log2(old/f), False))
        else:
            errors = [1200*math.log2(v/f) for v in pitches]
            verified.append((m, max(errors, key=abs), True))
    if cancelled():
        raise InterruptedError('Tuning cancelled')
    return result, verified

