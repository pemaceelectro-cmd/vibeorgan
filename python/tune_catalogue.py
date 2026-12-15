"""Measure the tuning of playable pipes at 48 kHz.

Identical parameter sets are deduplicated. Mutations and celestes keep
their own target pitch, and only validated offset corrections are applied.
"""
from concurrent.futures import ProcessPoolExecutor
import hashlib
import math
import json
from pathlib import Path

import numpy as np

from bank_io import MODELS
from continuity import measure
from json_io import write_json_atomic
from pitch import frequency_status, midi_freq
from retune_factory import tune_row

ROOT = Path(__file__).resolve().parent.parent / 'bonus' / 'organs'
REPORT = ROOT.parent.parent / 'docs' / 'CATALOGUE_TUNING.json'
MEASUREMENT_SEED = 20261130
TOLERANCE_CENTS = 2
SR_MEASURE = 48000 // 4
ENGINES = {}


def assignments(doc):
    for entry in doc['stops']:
        stop = entry['stop']
        low, high = doc['compasses'][stop['division_id']]
        voices = {entry['id']: entry['voice'] for entry in stop['voices']}
        sections = stop['sections']
        for index, section in enumerate(sections):
            start = section['start_midi']
            end = sections[index + 1]['start_midi'] - 1 if index + 1 < len(sections) else 127
            for pipe in section['pipes']:
                voice = voices[pipe['voice_id']]
                for midi in range(max(low, start), min(high, end) + 1):
                    frequency = (
                        midi_freq(midi)
                        * voice['frequency_multiplier']
                        * 2 ** (pipe['detune_cents'] / 1200)
                    )
                    yield stop['name'], voice, midi, frequency


def key_for(voice, midi, frequency):
    parameters = np.asarray(voice['values'][midi], dtype=np.float64)
    signature = voice['type'].encode() + parameters.tobytes() + np.float64(frequency).tobytes()
    return hashlib.sha256(signature).hexdigest()


def warm_engine(kind, model):
    engine_type = model.OrganJetDrive if kind == 'flue' else model.OrganReed
    engine = engine_type()
    engine.warmup()
    return engine


def offset_parameter(kind):
    return 'lengthOffset' if kind == 'flue' else 'reedOffset'


def needs_correction(error_cents):
    return error_cents is None or abs(error_cents) > TOLERANCE_CENTS


def native_job(job):
    """Overblowing flues (fundamental_lock < 1, harmonic_flute.py) sound the octave of
    their pipe, which the Python reference does not model: measure the native pipe
    against twice the pipe frequency. Their offsets come from harmonic_flute's table."""
    from harmonic_flute import _pitch, _render
    import math
    key, kind, row, frequency, label, midi, character = job
    pitch = _pitch(_render(np.asarray(row, float), frequency, character))
    cents = None if pitch is None else 1200 * math.log2(pitch / (2 * frequency))
    x = _render(np.asarray(row, float), frequency, character, 1.)
    level = float(20 * np.log10(max(np.sqrt(np.mean(x[-SR_MEASURE:] ** 2)), 1e-15)))
    offset_index = MODELS[kind].PARAM_INDEX[offset_parameter(kind)]
    return key, dict(voice=label, midi=midi, frequency=2 * frequency, before=cents, after=cents,
                     level_db=level, changed=False, offset=float(row[offset_index]),
                     measured='native, octave of the pipe')


def overblowing(character):
    return character.get('fundamental_lock', 1.) < 1


def jet_job(job):
    """Jet-drive flues (docs/jet_drive/04_VOICING.md): the Python reference does not model
    them, and their compiler tunes each pipe on its speaking regime (harmonic balance), so
    the native pipe is measured on that regime and never corrected here."""
    from harmonic_flute import _pitch, _render
    import math
    key, kind, row, frequency, label, midi, character = job
    mode = int(character.get('speaking_mode', 1))
    closed = row[MODELS[kind].PARAM_INDEX['closed']] > .5
    target = frequency * (2 * mode - 1 if closed else mode)
    x = _render(np.asarray(row, float), frequency, character)
    # Phase slope of the speaking partial over the last 300 ms (jet_drive_voicing.check);
    # above 5 kHz the period estimator makes octave errors, so it only checks the regime
    # below that.
    import jet_drive_transients as jt
    z = jt.demodulate(x, target, target)[-int(.3 * jt.SR):]
    slope = np.polyfit(np.arange(len(z)) / jt.SR, np.unwrap(np.angle(z)), 1)[0]
    cents = 1200 * math.log2((target + slope / (2 * math.pi)) / target)
    pitch = _pitch(x) if target < 5000 else None
    if pitch is not None and abs(1200 * math.log2(pitch / target)) > 50:
        cents = 1200 * math.log2(pitch / target)  # another regime
    level = float(20 * np.log10(max(np.sqrt(np.mean(x[-SR_MEASURE:] ** 2)), 1e-15)))
    offset_index = MODELS[kind].PARAM_INDEX[offset_parameter(kind)]
    return key, dict(voice=label, midi=midi, frequency=target, before=cents, after=cents,
                     level_db=level, changed=False, offset=float(row[offset_index]),
                     measured='native jet drive, speaking regime')


def run_job(job):
    if job[1] == 'flue' and job[6].get('jet_drive'):
        return jet_job(job)
    return native_job(job) if overblowing(job[6]) else test_job(job[:6])


def harmonic_lock(cents):
    """True when an estimate is a ratio p/q of the target (p, q <= 8, not 1) within 10 cents:
    the period estimator locked on a partial, or on the spacing of two, rather than the
    fundamental."""
    if cents is None or abs(cents) < 50:
        return False
    from fractions import Fraction
    ratio = Fraction(2 ** (cents / 1200)).limit_denominator(8)
    return (ratio != 1 and ratio.numerator <= 8
            and abs(cents - 1200 * math.log2(ratio)) < 10)


def spectral_cents(engine, model, row, frequency):
    """Pitch error (cents) of the fundamental partial, from the interpolated spectral peak."""
    from continuity import apply_parameters
    sr = 48000
    engine.reset_state()
    engine.formant = ()
    engine.rng = np.random.default_rng(MEASUREMENT_SEED)
    apply_parameters(engine, model.PARAMS, row)
    engine.freq = frequency
    engine.gate = True
    engine.process(sr)
    x = engine.process(sr)
    n = 8 * len(x)
    spectrum = np.abs(np.fft.rfft((x - x.mean()) * np.hanning(len(x)), n))
    bins = np.fft.rfftfreq(n, 1 / sr)
    window = (bins > frequency * .98) & (bins < frequency * 1.02)
    i = int(np.argmax(np.where(window, spectrum, 0)))
    a, b, c = np.log(spectrum[i - 1:i + 2] + 1e-20)
    peak = bins[i] + .5 * (a - c) / (a - 2 * b + c) * sr / n
    return 1200 * math.log2(peak / frequency)


def test_job(job):
    key, kind, row, frequency, label, midi = job
    model = MODELS[kind]
    if kind not in ENGINES:
        ENGINES[kind] = warm_engine(kind, model)
    engine = ENGINES[kind]
    row = np.asarray(row)
    before, level, _ = measure(engine, model, row, frequency, MEASUREMENT_SEED, True)
    if harmonic_lock(before):
        # Vox humana and regals: the formant partial can be 13-18 dB above a weak
        # fundamental and the period estimator then locks on it (docs/REED_LEVELS.md).
        before = spectral_cents(engine, model, row, frequency)
    after = before
    changed = False
    if needs_correction(before):
        candidate, stats, modified, _ = tune_row(engine, model, row, frequency, MEASUREMENT_SEED)
        candidate_error = stats['error_cents']
        if candidate_error is not None and abs(candidate_error) <= TOLERANCE_CENTS and modified:
            row = candidate
            after = candidate_error
            changed = True

    offset_index = model.PARAM_INDEX[offset_parameter(kind)]
    return key, dict(
        voice=label,
        midi=midi,
        frequency=frequency,
        before=before,
        after=after,
        level_db=level,
        changed=changed,
        offset=float(row[offset_index]),
    )


def collect_jobs(paths):
    jobs = {}
    assignment_count = 0
    out_of_range = []
    for path in paths:
        document = json.loads(path.read_text(encoding='utf-8'))
        for stop, voice, midi, frequency in assignments(document):
            assignment_count += 1
            if frequency_status(frequency):
                out_of_range.append([path.name, stop, midi, frequency])
                continue
            key = key_for(voice, midi, frequency)
            if key not in jobs:
                jobs[key] = (
                    key, voice['type'], voice['values'][midi], frequency, voice['register'], midi,
                    dict(voice.get('character', {})),
                )
    return jobs, assignment_count, out_of_range


def apply_fixes(path, fixes):
    document = json.loads(path.read_text(encoding='utf-8'))
    updates = {}
    # Defer writes until every lookup has used the original tuning parameters.
    for _, voice, midi, frequency in assignments(document):
        if frequency_status(frequency):
            continue
        correction = fixes.get(key_for(voice, midi, frequency))
        if correction:
            index = voice['parameters'].index(offset_parameter(voice['type']))
            updates[id(voice), midi] = (voice, midi, index, correction['offset'])

    for voice, midi, index, offset in updates.values():
        voice['values'][midi][index] = offset
    if updates:
        write_json_atomic(path, document)


def main(update=False):
    """Measure every configuration, or with update=True only those missing
    from the current report (stale entries are dropped)."""
    from export_organs import RECIPES

    tune([ROOT / (recipe.name + '.organ.json') for recipe in RECIPES], REPORT, update)


def tune(paths, report, update=False):
    """Measure the organs at paths, apply the validated corrections and write the report."""
    jobs, assignment_count, out_of_range = collect_jobs(paths)
    print(len(paths), assignment_count, len(jobs), len(out_of_range), flush=True)
    results = {}
    if update:
        previous = json.loads(Path(report).read_text(encoding='utf-8'))['results']
        # Failed entries are measured again.
        results = {key: previous[key] for key in jobs
                   if key in previous and not needs_correction(previous[key]['after'])}
    pending = [job for key, job in jobs.items() if key not in results]
    print('measuring', len(pending), flush=True)
    for kind, model in MODELS.items():
        warm_engine(kind, model)

    with ProcessPoolExecutor(max_workers=4) as pool:
        measurements = pool.map(run_job, pending, chunksize=12)
        for count, (key, result) in enumerate(measurements, 1):
            results[key] = result
            if count % 250 == 0:
                print(f'{count}/{len(pending)}', flush=True)
    results = {key: results[key] for key in jobs}

    failures = [result for result in results.values() if needs_correction(result['after'])]
    fixes = {key: result for key, result in results.items() if result['changed']}
    for path in paths:
        apply_fixes(path, fixes)

    write_json_atomic(report, dict(
        sample_rate=48000,
        reference='A440 equal temperament; harmonic ratios and intentional detuning preserved',
        organs=len(paths),
        assignments=assignment_count,
        unique_cases=len(jobs),
        corrected=sum(result['changed'] for result in results.values()),
        failures=failures,
        out_of_range=out_of_range,
        results=results,
    ))
    print(
        'Corrections', len(fixes), 'failed', len(failures), 'out of range', len(out_of_range),
        flush=True,
    )


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--update', action='store_true',
                        help='measure only configurations missing from the report')
    main(parser.parse_args().update)
