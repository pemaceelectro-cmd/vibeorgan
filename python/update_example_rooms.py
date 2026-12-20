"""Give the example organs the current reverb presets (church_presets.py).

Only the acoustics section is rewritten: the room of the preset, the case
positions derived from it, the pipe stereo and the late gain. Stops, voices,
compasses, couplers and wind are left unchanged. The result is the same as
generic_organs.py would build. The composition demos keep their zone positions,
relative to the room.
"""
from concurrent.futures import ProcessPoolExecutor
from dataclasses import replace
import json
from pathlib import Path

from generic_organs import GENERIC, finish_layout
from instrument_placement import instrument_zones
from json_io import write_json_atomic
from late_calibration import calibrate
from organ_layout import ORGAN_EXTENSION, Layout, load_preset
from organ_model import Organ

ORGANS = Path(__file__).resolve().parent.parent / 'examples' / 'organs'
COMPOSITION_PRESET = '13 Gothic Collegiate Church'


def generic_layout(generic):
    recipe = generic.spec
    room = load_preset(recipe.church)
    layout, _ = calibrate(Layout(room, instrument_zones(recipe, room, generic.placement), recipe.church))
    return finish_layout(generic)(layout)


def composition_layout(path):
    """The complete composition sets the late gain of all of them, so that they compare."""
    old = Layout.decode(json.loads(path.read_text(encoding='utf-8'))['acoustics'])
    room = load_preset(COMPOSITION_PRESET)
    zones = tuple(replace(z, x=z.x/old.room.width*room.width, y=z.y/old.room.depth*room.depth,
                          z=z.z/old.room.height*room.height) for z in old.zones)
    return replace(old, room=room, zones=zones, preset=COMPOSITION_PRESET)


def write(path, layout):
    document = json.loads(path.read_text(encoding='utf-8'))
    document['acoustics'] = layout.encode()
    Organ.decode(document)
    write_json_atomic(path, document, final_newline=True)
    print(f'{path.name}: {layout.preset}, late gain {layout.room.late_gain}', flush=True)


def run():
    with ProcessPoolExecutor(4) as pool:
        for generic, layout in zip(GENERIC, pool.map(generic_layout, GENERIC)):
            write(ORGANS / (generic.spec.name + ORGAN_EXTENSION), layout)
    paths = sorted((ORGANS / 'compositions').glob('*' + ORGAN_EXTENSION))
    complete, _ = calibrate(composition_layout(paths[-1]))
    for path in paths:
        layout = composition_layout(path)
        write(path, replace(layout, room=replace(layout.room, late_gain=complete.room.late_gain)))


if __name__ == '__main__':
    run()
