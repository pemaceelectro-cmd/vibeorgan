"""Educational examples, not historical replicas, using previously voiced stops."""
from dataclasses import replace
from pathlib import Path
from organ_layout import STANDARD_COMPOSITIONS, composition_zones
from organ_model import Organ

ROOT = Path(__file__).resolve().parent.parent


def export():
    # The compositions reuse stops of a catalogue organ (bonus/, export_organs.py).
    source = Organ.load(ROOT / 'bonus' / 'organs' / '07 French Eclectic - Sezanne - Saint Denis.organ.json')
    output = ROOT / 'examples' / 'organs' / 'compositions'
    output.mkdir(exist_ok=True)
    selected = {'great': ('Montre 8', 'Prestant 4'),
                'swell': ('Flûte harmonique 8', 'Viole de gambe 8'),
                'positive': ('Bourdon 8', 'Prestant 4'),
                'pedal': ('Soubasse 16', 'Flûte 8')}
    for number, (name, divisions) in enumerate(STANDARD_COMPOSITIONS.items(), 1):
        layout = replace(source.layout, zones=composition_zones(
            source.layout.room, divisions, source.layout.zones))
        organ = Organ('Demo - ' + name, layout)
        organ.master = source.master
        organ.compasses = {d: source.compass(d) for d in divisions}
        for d in divisions:
            for index, stop_name in enumerate(selected[d]):
                stop = next(e.stop for e in source.registration
                            if e.stop.division_id == d and e.stop.name == stop_name)
                organ.add_stop(stop, enabled=index == 0)
        # No default couplers: each manual can be tested independently.
        organ.save(output / f'{number:02d} {"-".join(divisions)}.organ.json')


if __name__ == '__main__':
    export()
