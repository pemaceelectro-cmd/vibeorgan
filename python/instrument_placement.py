"""Research-guided acoustic layouts for the documented examples.

Coordinates are estimated source centroids in metres, not surveyed positions.
The local y axis runs from behind the main case toward its audience; the
rectangular simulation is not an architectural floor plan. See LAYOUT_RESEARCH.md.
"""
from dataclasses import dataclass, replace
from organ_layout import case_pair, division_pair, standard_zones
from division_routing import split_zone


@dataclass(frozen=True)
class Placement:
    # (division, half-width, depth, height); overrides the standard case.
    overrides: tuple[tuple[str, float, float, float], ...] = ()
    # Borrowed pedal controls use the same source centroid(s) as the manuals.
    pedal_from: tuple[str, ...] = ()
    remote_choir: bool = False


FLOOR_CASE = (
    ('great', 1.0, 2.2, 2.5),
    ('swell', .9, 1.2, 2.5),
    ('pedal', 1.3, 1.1, 1.8),
)
PLACEMENTS = {
    '01 Harlton - Bishop and Starr 1869': Placement(),
    '02 Le Havre - Sacre Coeur': Placement(pedal_from=('great',)),
    '03 Moulins - Notre Dame choir': Placement(FLOOR_CASE),
    '04 Porto Vecchio - Saint Jean Baptiste': Placement(),
    '05 Lyon - Sacre Coeur': Placement(FLOOR_CASE, ('great',)),
    '06 Paris - Notre Dame choir': Placement((
        ('great', 1.5, 2.8, 4.), ('swell', 1.2, 1.3, 4.5),
        ('pedal', 2., 1.9, 3.))),
    '07 Sezanne - Saint Denis': Placement(),
    '08 Chester - St Werburgh': Placement(remote_choir=True),
    '09 Lyon - Ahrend classical choir': Placement((
        ('great', 1., 2.5, 3.5), ('swell', .75, 1.3, 4.5),
        ('pedal', 1.8, 1.9, 2.5), ('positive', .65, 4., 2.))),
    '10 Caen - Abbaye aux Dames romantic': Placement(FLOOR_CASE, ('great', 'swell')),
    '37 Massloh': Placement((('great', .45, 1.8, 2.), ('swell', .45, 1.8, 2.))),
    '38 Caen - Saint Michel': Placement(FLOOR_CASE),
    '39 Rouen - Sainte Madeleine choir': Placement(FLOOR_CASE, ('great', 'swell')),
    '40 Trouville': Placement(pedal_from=('great', 'swell')),
}


def instrument_zones(recipe, room, placement=None):
    # Catalogue names now contain a style prefix.
    if placement is None:
        placement = next((v for name, v in PLACEMENTS.items()
                          if recipe.name[:2] == name[:2]), None)
    if placement is None:
        tradition = recipe.name.split(' - ', 1)[0]
        # Compact chamber cases, including Hogwood's documented 1.37 m case.
        placement = (Placement((('great', .45, 1.8, 1.8),))
                     if tradition.endswith('Chamber') else Placement())
    desired = {d.id for d in recipe.divisions}
    kind = 'single' if desired == {'great'} else 'classical' if 'positive' in desired else 'gallery'
    pairs = {}
    for z in standard_zones(room, kind):
        key, _ = split_zone(z.id)
        if key in desired:
            pairs.setdefault(key, []).append(z)
    for key, width, depth, height in placement.overrides:
        if key in desired:
            pairs[key] = case_pair(room, key, key.title(), width, depth, height)
    if placement.remote_choir:
        # Documented separate chamber near the altar; lateral position unknown.
        pairs['choir'] = division_pair(room, 'choir', 'Choir', min(.9/room.width, .4), .88, 2.5)
    if placement.pedal_from:
        sources = [pairs[k] for k in placement.pedal_from]
        # Preserve the pedal's independently selectable keyboard and zone IDs.
        # A mixed-manual borrowing uses a centroid, not a fictional pedal tower.
        pairs['pedal'] = tuple(replace(pedal, **{
            axis: sum(getattr(pair[i], axis) for pair in sources)/len(sources)
            for axis in ('x', 'y', 'z')})
            for i, pedal in enumerate(pairs['pedal']))
    # Compositions with Positive but no Swell are also supported.
    if set(pairs) != desired:
        raise ValueError(f'Incomplete source layout for {recipe.name}')
    return tuple(z for division in recipe.divisions for z in pairs[division.id])
