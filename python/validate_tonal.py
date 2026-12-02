"""Independent numerical validation of both complete tonal libraries."""
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path
import argparse
from bank_io import MODELS
from continuity import validate_audio_bank
from stop_io import load_voice
from json_io import write_json_atomic

ROOT = Path(__file__).resolve().parent


def main(workers=4, seed=20261201):
    paths = sorted((ROOT.parent / 'examples'/'tonal').glob('*/voice_banks/*.voice.organ'))
    assert len(paths) == 62
    voices = list(map(load_voice, paths))
    for model in MODELS.values():
        (model.OrganJetDrive if hasattr(model, 'OrganJetDrive') else model.OrganReed)().warmup()
    jobs = [((v.kind, v.name), v.bank, v.voice_ratio, seed) for v in voices]
    with ProcessPoolExecutor(max_workers=workers) as pool:
        result = list(pool.map(validate_audio_bank, jobs))
    report = {name: {**stats, 'rows': rows} for name, stats, rows in result}
    write_json_atomic(ROOT/'tonal_validation.json', {'seed': seed, 'presets': report})
    failures = [name for name, stats, _ in result if stats['pitch_failures'] or stats['min_level_dbfs'] < -90
                or stats['level_max_db'] > .5 or stats['harmonic_max_db'] > 8]
    if failures:
        raise RuntimeError(f'Tonal bank pitch/level/continuity failures: {failures}')
    print('PASS: all', sum(s['tested'] for _, s, _ in result), 'tonal bank rows')

if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--workers', type=int, default=4)
    parser.add_argument('--seed', type=int, default=20261201)
    args = parser.parse_args()
    main(args.workers, args.seed)
