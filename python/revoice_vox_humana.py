"""Calibrate the short-resonator Vox humana rank and fit its radiation."""
from pathlib import Path
import numpy as np
from continuity import validate_audio_bank
from bank_io import MODELS
model = MODELS["reed"]
from harmonic_voicing import VOICING_NAMES, band_weight
from pitch import playable_notes, sounding_freq
from retune_factory import tune_row
from revoice_characters import fit
from vox_humana_profile import resonator_controls, spectral_targets
from json_io import read_json, write_json_atomic
from bank_io import validate_bank
from concurrent.futures import ProcessPoolExecutor
ROOT = Path(__file__).resolve().parent
IX = model.PARAM_INDEX
TRIMS = [IX[k] for k in VOICING_NAMES]
GAIN = IX['outputLevel']
SEED = 20261209

def prepare(job):
    midi, original = job
    f = sounding_freq(midi, 1.)
    engine = model.OrganReed(seed=SEED)
    engine.warmup()
    row = original.copy()
    blend = float(np.clip((110-midi)/22, 0, 1))
    blend = blend*blend*(3-2*blend)
    for key, value in resonator_controls(f).items():
        row[IX[key]] = np.clip(original[IX[key]]+blend*(value-original[IX[key]]), *model.PARAMS[IX[key]][2:4])
    row[TRIMS] = 0.
    if midi >= 110:
        from continuity import measure
        err, db, h = measure(engine, model, row, f, SEED+1, True)
        return midi, row, dict(error_cents=err, rms_dbfs=db, harmonics=h)
    row, result, _, _ = tune_row(engine, model, row, f, SEED)
    err = result['error_cents']
    if err is None or abs(err) > 2:
        raise RuntimeError((midi, err))
    return midi, row, result

def main():
    path = ROOT/'factory_presets.json'
    data = read_json(path)
    rec = next(r for r in data['presets'] if r['register'] == 'Vox humana')
    reference = read_json(ROOT.parent / 'examples/calibration'/'vox_humana_reference.json')
    bank = np.array(reference['record']['values'])
    notes = list(playable_notes(1.))
    model.OrganReed().warmup()
    with ProcessPoolExecutor(max_workers=4) as pool:
        raw = list(pool.map(prepare, [(m, bank[m]) for m in notes]))
    targets = np.full((len(raw), 7), np.nan)
    for i, (m, row, r) in enumerate(raw):
        f = sounding_freq(m, 1.)
        h = np.asarray(r['harmonics'])
        n = len(h)-1
        if n < 1:
            continue
        wanted = spectral_targets(f, np.arange(2, n+2))
        weights = np.array([band_weight(k*f, 48000) for k in range(2, n+2)])
        cap = np.minimum(28., np.maximum(0., (h[1:]+83)*1.35))
        targets[i, :n] = h[1:]+weights*np.minimum(wanted-h[1:], cap)
    for j in range(7):
        valid = np.flatnonzero(np.isfinite(targets[:, j]))
        y = targets[valid, j]
        if len(y):
            targets[valid, j] = np.minimum.reduce(y[None, :]+2.5*np.abs(valid[:, None]-valid[None, :]), axis=1)
    for i, (m, row, r) in enumerate(raw):
        f = sounding_freq(m, 1.)
        h = np.asarray(r['harmonics'])
        row[TRIMS] = fit(f, h, targets[i]) if len(h) > 1 else 0.
        bank[m] = row
    _, _, measured = validate_audio_bank((('reed', 'Vox raw fit'), bank, 1., SEED+2))
    baseline = reference['validation']['rows']
    desired = np.median([r['rms_dbfs']+.6*(r['midi']-69)/12 for r in baseline if 48 <= r['midi'] <= 84])-2.
    desired = np.array([desired-.6*(m-69)/12 for m in notes])
    actual = np.array([r['rms_dbfs'] for r in measured])
    ceiling = actual+20*np.log10(2/np.maximum(bank[notes, GAIN], 1e-12))
    desired -= max(0., float(np.max(desired-ceiling)))
    bank[notes, GAIN] *= 10**((desired-actual)/20)
    bank[:, GAIN] = np.clip(bank[:, GAIN], 0, 2)
    bank[:notes[0]] = bank[notes[0]]
    bank = validate_bank('reed', bank)
    name, stats, rows = validate_audio_bank((('reed', 'Vox humana'), bank, 1., SEED+3))
    if stats['pitch_failures'] or stats['level_max_db'] > .5 or stats['harmonic_max_db'] > 8 or stats['min_level_dbfs'] < -90:
        raise RuntimeError(stats)
    rec['values'] = bank.tolist()
    # The trims were fitted without the formant: pipe_character.py (run next) adds it back
    # and re-solves them so that the compiled H2-H8 response stays the fitted one.
    rec.pop('character', None)
    rec['description'] = 'Short cylindrical-equivalent resonator with travelling vocal formant; independently tuned. No automatic tremulant.'
    write_json_atomic(path, data)
    write_json_atomic(ROOT/'vox_humana_validation.json', {'seed': SEED+3, 'presets': {name: {**stats, 'rows': rows}}})
    report = read_json(ROOT/'factory_independent_validation.json')
    report['presets'][name] = {**stats, 'rows': rows, 'seed': SEED+3}
    write_json_atomic(ROOT/'factory_independent_validation.json', report)
if __name__ == '__main__':
    main()
