"""The ten generic example organs: dispositions, reproducible export and tuning report."""
import json
import tempfile
from pathlib import Path

import numpy as np

from generic_organs import GENERIC, TUNING, export
from organ_model import Organ
from tune_catalogue import offset_parameter

ROOT = Path(__file__).resolve().parent.parent
EXAMPLES = ROOT / 'examples' / 'organs'
# Speaking stops per division, as listed in docs/GENERIC_ORGANS.md.
STOPS = {
    '01': {'great': 12, 'positive': 9, 'swell': 8, 'pedal': 9},
    '02': {'great': 15, 'positive': 12, 'swell': 13, 'pedal': 10},
    '03': {'positive': 12, 'great': 15, 'swell': 3, 'echo': 4, 'pedal': 6},
    '04': {'great': 12, 'positive': 11, 'swell': 9, 'pedal': 10},
    '05': {'great': 12, 'swell': 9, 'pedal': 4},
    '06': {'great': 13, 'positive': 11, 'swell': 11, 'pedal': 10},
    '07': {'great': 11, 'pedal': 1},
    '08': {'great': 15, 'positive': 11, 'pedal': 2},
    '09': {'great': 12, 'swell': 13, 'positive': 10, 'pedal': 10},
    '10': {'great': 12, 'positive': 11, 'swell': 10, 'pedal': 7},
}
# Total speaking stops, as listed in orgues.txt and docs/GENERIC_ORGANS.md.
TOTALS = {'01': 38, '02': 50, '03': 40, '04': 42, '05': 25, '06': 45, '07': 12, '08': 28,
          '09': 45, '10': 40}


def same_except_tuning(generated, delivered):
    """Equal documents, except the tuning offsets that the pitch pass corrected."""
    for a, b in zip(generated['stops'], delivered['stops'], strict=True):
        for va, vb in zip(a['stop']['voices'], b['stop']['voices'], strict=True):
            x = np.array(va['voice'].pop('values'))
            y = np.array(vb['voice'].pop('values'))
            column = va['voice']['parameters'].index(offset_parameter(va['voice']['type']))
            x[:, column] = y[:, column]
            np.testing.assert_allclose(x, y, rtol=0., atol=1e-14)
    assert generated == delivered


def test():
    paths = sorted(EXAMPLES.glob('*.organ.json'))
    assert [p.name for p in paths] == [g.spec.name + '.organ.json' for g in GENERIC]
    for path in paths:
        organ = Organ.load(path)
        counts = {}
        for entry in organ.registration:
            counts[entry.stop.division_id] = counts.get(entry.stop.division_id, 0) + 1
        assert counts == STOPS[path.name[:2]], (path.name, counts)
        assert sum(counts.values()) == TOTALS[path.name[:2]], path.name
        assert set(organ.layout.divisions) == set(counts)
    report = json.loads(TUNING.read_text())
    assert report['organs'] == len(GENERIC)
    assert not report['failures'] and not report['out_of_range']
    with tempfile.TemporaryDirectory() as folder:
        assert export(output=folder) == len(GENERIC)
        for path in paths:
            generated = json.loads((Path(folder) / path.name).read_text(encoding='utf-8'))
            same_except_tuning(generated, json.loads(path.read_text(encoding='utf-8')))
    print(f'PASS: {len(paths)} generic organs, reproducible export, tuning report without failures',
          flush=True)


if __name__ == '__main__':
    test()
