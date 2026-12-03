"""Check the published dispositions, compasses and silent keys of organs 41–50."""
from pathlib import Path
from catalogue_extra import ABSENT_KEYS, EXTRA
from organ_model import Organ

EXAMPLES = Path(__file__).resolve().parents[2] / 'examples' / 'organs'
# Speaking stops per division, as counted in the cited sources.
PUBLISHED = {
    '41': (13, 13, 9, 9), '42': (11, 12, 4), '43': (9, 8, 3), '44': (10, 10, 3),
    '45': (13, 7, 3, 5), '46': (13, 7, 4, 5), '47': (12, 14, 11, 10),
    '48': (6, 6, 0), '49': (7, 5, 0), '50': (12, 8, 4),
}


def test_extra_organs_match_sources():
    assert len(EXTRA) == len(PUBLISHED) == 10
    for recipe in EXTRA:
        number = recipe.name[:2]
        assert tuple(len(d.stops) for d in recipe.divisions) == PUBLISHED[number], recipe.name
        organ = Organ.load(EXAMPLES / (recipe.name + '.organ.json'))
        absent = set(ABSENT_KEYS.get(number, ()))
        for division in recipe.divisions:
            low, high = organ.compass(division.id)
            assert (low, high) == (division.low, division.low + division.keys - 1)
            stops = [e.stop for e in organ.registration if e.stop.division_id == division.id]
            assert [stop.name for stop in stops] == [name for name, _ in division.stops]
            for stop in stops:
                notes = {n for n in range(low, high + 1) if any(r.audible for r in stop.resolve(n))}
                assert notes, (recipe.name, stop.name)
                assert notes.isdisjoint(absent), (recipe.name, stop.name)
        if not any(d.stops for d in recipe.divisions if d.id == 'pedal'):
            assert organ.couplers == {('pedal', 'great')}, recipe.name
        else:
            assert not organ.couplers, recipe.name
        assert any(organ.stops_for_key(69, 'great')), recipe.name
