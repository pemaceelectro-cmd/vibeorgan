"""Verify the dispositions and tuning report coverage of the 50 catalogue organs."""
import json
from pathlib import Path
from export_organs import RECIPES
from organ_model import Organ
from tune_catalogue import assignments, key_for

ROOT = Path(__file__).resolve().parent.parent


def test_catalogue():
    report = json.loads((ROOT / 'docs/CATALOGUE_30_TUNING.json').read_text())
    files = [ROOT / 'examples/organs' / (r.name + '.organ.json') for r in RECIPES]
    assert len(files) == len(RECIPES) == report['organs'] == 50
    seen = set()
    count = 0
    for path, recipe in zip(files, RECIPES):
        assert path.name == recipe.name + '.organ.json'
        organ = Organ.load(path)
        doc = organ.encode()
        for division in recipe.divisions:
            actual = [e.stop.name for e in organ.registration if e.stop.division_id == division.id]
            assert actual == [name for name, _ in division.stops], (path, division.id)
            assert organ.compass(division.id) == (division.low, division.low + division.keys - 1)
        playable = set()
        for name, voice, midi, frequency in assignments(doc):
            key = key_for(voice, midi, frequency)
            result = report['results'][key]
            assert result['after'] is not None and abs(result['after']) <= 2
            seen.add(key)
            playable.add(name)
            count += 1
        assert all(e.stop.name in playable for e in organ.registration)
    assert count == report['assignments']
    assert seen == set(report['results'])
    print(f'PASS: {len(files)} organs, {count} assignments, {len(seen)} configurations verified')


if __name__ == '__main__':
    test_catalogue()
