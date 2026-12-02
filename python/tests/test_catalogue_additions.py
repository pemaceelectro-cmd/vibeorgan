"""Check source-reconstructed compasses, divided stops and mixture breaks."""
from pathlib import Path
from catalogue_additions import ABSENT_KEYS, ADDITIONS
from organ_model import Organ

EXAMPLES = Path(__file__).resolve().parents[2] / 'examples' / 'organs'


def test_additions_are_playable():
    assert len(ADDITIONS) == 10
    for recipe in ADDITIONS:
        organ = Organ.load(EXAMPLES / (recipe.name + '.organ.json'))
        assert organ.layout.stereo_width > 0
        if ' Chamber - ' in recipe.name:
            left, right = (organ.layout.get(f'great_{side}') for side in ('c', 'cs'))
            assert 0 < right.x-left.x <= 1.37
        assert organ.registration
        for division in recipe.divisions:
            low, high = organ.compass(division.id)
            assert (low, high) == (division.low, division.low + division.keys - 1)
            stops = [item.stop for item in organ.registration if item.stop.division_id == division.id]
            assert [stop.name for stop in stops] == [name for name, _ in division.stops]
            for stop in stops:
                notes = {note for note in range(low, high+1) if any(r.audible for r in stop.resolve(note))}
                assert notes, (recipe.name, stop.name)
                assert notes.isdisjoint(ABSENT_KEYS.get(recipe.name[:2], ()))
        assert any(organ.stops_for_key(69, 'great')), recipe.name


def test_documented_breaks():
    def get_stop(number, name):
        organ = Organ.load(next(EXAMPLES.glob(f'{number} *.organ.json')))
        return next(e.stop for e in organ.registration if e.stop.name == name)

    holpijp = get_stop(31, 'Holpijp 8 bas')
    assert all(r.audible for r in holpijp.resolve(59))
    assert not holpijp.resolve(60)
    sesquialtra = get_stop(34, 'Sesquialtra/Cornett')
    for note, ranks in ((56, (3, 5)), (57, (5, 6)), (61, (6, 8))):
        assert tuple(r.pipe.ratio for r in sesquialtra.resolve(note)) == ranks
    mixture = get_stop(40, 'Plein-Jeu II-V')
    for note, ranks in ((36, (4, 6)), (48, (3, 4, 6)), (60, (2, 3, 4, 6)),
                        (72, (1.5, 2, 3, 4, 6)), (91, (1.5, 2, 3, 4, 6))):
        assert tuple(r.pipe.ratio for r in mixture.resolve(note)) == ranks

