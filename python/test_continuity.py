"""Independent full-range audio regression, including neighbouring pipe levels.

Each note is freshly excited with a new seed, then measured in two sustained
windows. Compare only harmonics common to both adjacent notes and above the
-45 dB measurement floor. No pitch target is fed to the final estimator.
"""
import argparse
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
from bank_io import MODELS, load_factory_catalog
from continuity import validate_audio_bank
from json_io import write_json_atomic

ROOT = Path(__file__).resolve().parent


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--seed', type=int, default=15485867)
    parser.add_argument('--workers', type=int, default=4)
    a = parser.parse_args()
    banks, ratios, _ = load_factory_catalog()
    MODELS['flue'].OrganJetDrive().warmup()
    MODELS['reed'].OrganReed().warmup()
    with ProcessPoolExecutor(max_workers=a.workers) as pool:
        result = list(pool.map(validate_audio_bank, [(k, b, ratios[k], a.seed) for k, b in banks.items()]))
    write_json_atomic(ROOT/'factory_independent_validation.json', {'seed': a.seed, 'presets': {k: {**stats, 'rows': rows} for k, stats, rows in result}})
    failures = [k for k, s, _ in result if s['pitch_failures'] or s['level_max_db'] > .5 or s['min_level_dbfs'] < -90 or s['harmonic_max_db'] > 8]
    if failures:
        raise AssertionError(f'Continuity or pitch check failed: {failures}')
    print(f'PASS: {sum(s["tested"] for _,s,_ in result)} independently rendered notes; no pitch failures, adjacent RMS jumps <= 0.5 dB, common-harmonic changes <= 8 dB', flush=True)
if __name__ == '__main__':
    main()
