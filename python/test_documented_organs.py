"""Check published disposition counts, named ranks, compasses and sounding footage."""
from fractions import Fraction
from pathlib import Path
import math
import re
from catalogue_30 import RECIPES
from organ_model import Organ

EXPECTED = (
    ((1, 54, 4),),
    ((1, 56, 6), (2, 56, 10), (3, 30, 2)),
    ((1, 56, 4), (2, 56, 5), (3, 30, 1)),
    ((1, 56, 8), (2, 56, 7), (3, 30, 4)),
    ((1, 56, 6), (2, 56, 7), (3, 30, 2)),
    ((1, 56, 12), (2, 56, 10), (3, 30, 8)),
    ((1, 56, 13), (2, 56, 6), (3, 56, 11), (4, 30, 6)),
    ((1, 61, 9), (2, 61, 10), (3, 61, 6), (4, 30, 10)),
    ((1, 51, 13), (2, 51, 7), (3, 27, 4), (4, 27, 4)),
    ((1, 56, 8), (2, 56, 8), (3, 30, 4)),
)
ROMAN = {'II': 2, 'III': 3, 'IV': 4, 'V': 5}
ROOT = Path(__file__).resolve().parent.parent/'examples'/'organs'

def test():
    assert all((ROOT / (recipe.name + '.organ.json')).is_file() for recipe in RECIPES)
    stops = assignments = 0
    for recipe, expected in zip(RECIPES, EXPECTED):
        organ = Organ.load(ROOT/(recipe.name+'.organ.json'))
        assert set(organ.layout.divisions) == {d.id for d in recipe.divisions}
        assert len(organ.layout.zones) == 2*len(expected)
        assert len(organ.registration) == sum(t[2] for t in expected)
        for division, (_, keys, count) in zip(recipe.divisions, expected):
            assert organ.compass(division.id) == (division.low, division.low+keys-1)
            actual = [e.stop for e in organ.registration if e.stop.division_id == division.id]
            assert len(actual) == count
            assert [s.name for s in actual] == [label for label, _ in division.stops]
            for stop, (label, model) in zip(actual, division.stops):
                stops += 1
                roman = re.sub(r"\s+\([^)]*\)$", "", label).split()[-1]
                for midi in range(division.low, division.low+keys):
                    resolved = stop.resolve(midi)
                    # Overblown harmonic flute pipes (harmonic_flute.py) are an octave
                    # long and sound their octave: count them at their sounding ratio.
                    ratios = [p.pipe.ratio * (2 if p.pipe.name.split(' [')[0].endswith(' Overblown') else 1)
                              for p in resolved]
                    assert all(p.audible for p in resolved), (recipe.name, label, midi)
                    if (model.startswith('Celeste:') and midi < 48) or ((model.startswith('Treble:') or model == 'Cornet V (treble)') and midi < 60):
                        assert not resolved, (recipe.name, label, midi)
                        continue
                    if roman in ROMAN:
                        assert len(resolved) == ROMAN[roman], (recipe.name, label, midi, ratios)
                    elif model == 'Resultant 32':
                        assert ratios == [.5, .75]
                    else:
                        match = re.search(r'(\d+(?: \d+/\d+)?)\s*(?:\([^)]*\))?$', label)
                        assert match, label
                        feet = sum(Fraction(p) for p in match.group(1).split())
                        if model == 'Gross Quint 10 2/3':
                            feet = Fraction(32, 3)
                        assert len(ratios) == 1 and math.isclose(ratios[0], 8/float(feet), rel_tol=1e-12), (recipe.name, label, midi, ratios)
                    if model.startswith('Celeste:'):
                        assert resolved[0].pipe.detune_cents == 5.
                    if midi == 36 and model == 'English 19-22-26':
                        assert ratios == [6, 8, 12]
                    if midi == 36 and model == 'English 15-19-22':
                        assert ratios == [4, 6, 8]
                    assignments += len(resolved)
    assert stops == 215
    print(f'PASS: 10 published dispositions, 31 divisions, {stops} stop controls, {assignments} playable rank/key assignments')

if __name__ == '__main__':
    test()
