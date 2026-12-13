"""Check depth convention, layouts, and DSP arrival times independently."""
from dataclasses import replace
from pathlib import Path
import math
import numpy as np
from catalogue_30 import RECIPES
from organ_layout import Layout, load_preset, preset_names, standard_zones
from organ_model import Organ
from instrument_placement import instrument_zones
from export_organs import RECIPES as EXPORTED, example_sdn_layout
from vibeverb_dsp import make_targets, mic_positions, C

ROOT = Path(__file__).resolve().parent


def test():
    n = 0
    for name in preset_names():
        room = load_preset(name)
        gallery = Layout(room, standard_zones(room, 'gallery')).validate()
        classical = Layout(room, standard_zones(room, 'classical')).validate()
        assert gallery.get('pedal_c').y < gallery.get('great_c').y < room.my*room.depth
        assert classical.get('swell_c').y < classical.get('great_c').y < classical.get('positive_c').y < room.my*room.depth
        assert len(classical.zones) == 8
        assert math.isclose(classical.get('great_c').y, 2.8)
        assert math.isclose(classical.get('positive_c').y, 4.5)
        assert Layout(room, standard_zones(room, 'antiphonal')).validate().get('antiphonal_c').y > room.my*room.depth
    for recipe in RECIPES[:10]:
        organ = Organ.load(ROOT.parent / 'examples'/'organs'/(recipe.name+'.organ.json'))
        layout = organ.layout
        room = layout.room
        # Intra-zone stereo metadata is independent of the case geometry. The
        # zones are placed in the recipe's church, then follow the room the
        # example uses: the Paris choir organ moves into the measured 1987 room
        # with its case positions scaled to that box (example_sdn_layout).
        # The exported recipes carry the room assignments (room_assignments.py).
        exported = next(r for r in EXPORTED if r.name == recipe.name)
        church = load_preset(exported.church)
        placed = example_sdn_layout(exported.name,
                                    Layout(church, instrument_zones(exported, church), exported.church))
        assert placed.room.width == room.width and placed.room.depth == room.depth and placed.room.height == room.height
        delivered = [(z.id, z.name, z.x, z.y, z.z, z.gain_db) for z in layout.zones]
        expected = [(z.id, z.name, z.x, z.y, z.z, z.gain_db) for z in placed.zones]
        assert delivered == expected, recipe.name
        great = layout.get('great_c')
        if 'positive' in layout.divisions:
            assert great.y < layout.get('positive_c').y < room.my*room.depth
        if 'swell' in layout.divisions:
            assert layout.get('swell_c').y < great.y
        if 'pedal' in layout.divisions:
            assert layout.get('pedal_c').y <= great.y
        if recipe.name.startswith(('02 ', '05 ')):
            for side in ('c', 'cs'):
                g, p = (layout.get(key+'_'+side) for key in ('great', 'pedal'))
                assert (g.x, g.y, g.z) == (p.x, p.y, p.z)
        if recipe.name.startswith('10 '):
            for side in ('c', 'cs'):
                g, s, p = (layout.get(key+'_'+side) for key in ('great', 'swell', 'pedal'))
                assert all(math.isclose(getattr(p, k), (getattr(g, k)+getattr(s, k))/2) for k in ('x', 'y', 'z'))
        if recipe.name.startswith('08 '):
            assert layout.get('choir_c').y > room.my*room.depth > great.y
        for z in layout.zones:
            p = z.params(room)
            paths, _ = make_targets(p, 48000)
            expected = np.linalg.norm(np.array([z.x, z.y, z.z])-mic_positions(p), axis=1)*48000/C
            np.testing.assert_allclose(paths[:, 0, 0], expected, atol=1e-10)
            assert np.isfinite(paths).all()
            n += 1
    room = load_preset(preset_names()[2])
    z = standard_zones(room)[0]
    near = replace(z, y=z.y+1.)
    assert np.all(make_targets(near.params(room), 48000)[0][:, 0, 0] < make_targets(z.params(room), 48000)[0][:, 0, 0])
    print(f'PASS: 8 room templates, 10 documented layouts, {n} actual source-to-microphone flight-time checks')

def gui():
    import tkinter as tk
    from unittest.mock import patch
    from organ_editor import LayoutEditor
    root = tk.Tk()
    root.geometry('850x700')
    editor = None
    try:
        organ = Organ.load(ROOT.parent / 'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json')
        editor = LayoutEditor(root, organ.layout, lambda layout: None)
        root.update()
        editor.draw()
        labels = [editor.canvas.itemcget(i, 'text') for i in editor.canvas.find_all()
                  if editor.canvas.type(i) == 'text']
        assert 'Great C / Pedal C' in labels
        assert 'Great C# / Pedal C#' in labels
        assert 'Y = 0 / main-case wall' in labels
        editor.template.set('Classical (8 zones)')
        with patch('organ_editor.messagebox.askyesno', return_value=True):
            editor.use_template()
        root.update()
        editor.draw()
        assert len(editor.zones) == 8
        assert next(z for z in editor.zones if z.id == 'positive_c').y > next(z for z in editor.zones if z.id == 'great_c').y
        print('PASS: shared-marker labels, local depth convention and Classical template in Tkinter')
    finally:
        root.destroy()


if __name__ == '__main__':
    import sys
    test()
    if '--gui' in sys.argv:
        gui()
