"""Apply room_assignments.py to the catalogue organs without rebuilding stops.

Only the acoustics section is rewritten: the template room, the case positions
derived from it, the pipe stereo and the C80 late-gain calibration. Stops,
voices, compasses and couplers are left unchanged. The result is the same as
export_organs.py would build.
Run export_compositions.py afterwards: the composition demos copy organ 07.
"""
import json
from pathlib import Path
from catalogue_stereo import catalogue_stereo
from export_organs import RECIPES, example_sdn_layout
from instrument_placement import instrument_zones
from json_io import write_json_atomic
from organ_layout import Layout, load_preset
from organ_model import Organ
from shared_fdn_calibration import calibrate

ROOT = Path(__file__).resolve().parent.parent / 'examples' / 'organs'


def acoustics(recipe):
    room = load_preset(recipe.church)
    layout, result = calibrate(Layout(room, instrument_zones(recipe, room), recipe.church))
    layout = example_sdn_layout(recipe.name, layout)
    return catalogue_stereo(layout, recipe.name).encode(), result


def run(root=ROOT):
    changed = 0
    for recipe in RECIPES:
        path = root / (recipe.name + '.organ.json')
        doc = json.loads(path.read_text(encoding='utf-8'))
        encoded, _ = acoustics(recipe)
        if json.dumps(doc['acoustics'], sort_keys=True) == json.dumps(encoded, sort_keys=True):
            continue
        old = doc['acoustics']['preset']
        doc['acoustics'] = encoded
        Organ.decode(doc)
        write_json_atomic(path, doc, final_newline=True)
        changed += 1
        print(f'{recipe.name}: {old} -> {encoded["preset"]} '
              f'({encoded["room"]["sdn_space"]})', flush=True)
    return changed


if __name__ == '__main__':
    print(f'Updated {run()} organs.')
