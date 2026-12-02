"""Recalibrate the genuinely new low pipes of derived mutation ranks."""
from pathlib import Path
import numpy as np
from bank_io import MODELS, load_factory_catalog
from mutation_ranks import RANKS
from retune_factory import tune_row
from pitch import sounding_freq
from json_io import read_json, write_json_atomic

ROOT = Path(__file__).resolve().parent


def main(seed=20261201):
    _, factory_ratios, _ = load_factory_catalog()
    ratios = {name: ratio for (_, name), ratio in factory_ratios.items()}
    for recipe in RANKS:
        ratios[recipe.name] = ratios[recipe.parent] * 2.**recipe.octaves
    model = MODELS['flue']
    engine = model.OrganJetDrive()
    engine.warmup()
    path = ROOT/'mutation_extensions.json'
    data = read_json(path)
    reports = []
    for name, rows in data.items():
        for key, values in rows.items():
            midi = int(key)
            row, result, changed, retained = tune_row(engine, model, np.asarray(values), sounding_freq(midi, ratios[name]), seed)
            if result['error_cents'] is None or abs(result['error_cents']) > 2 or result['rms_dbfs'] < -90:
                raise RuntimeError(f'Uncalibrated extension: {name}, {midi}')
            rows[key] = row.tolist()
            reports.append(dict(rank=name, midi=midi, changed=changed, retained=retained, **result))
    write_json_atomic(path, data)
    write_json_atomic(ROOT/'extension_retuning_report.json', {'seed': seed, 'validation_seed': seed+1, 'rows': reports})
    print(f'PASS: {len(reports)} independently measured low extensions')


if __name__ == '__main__':
    main()
