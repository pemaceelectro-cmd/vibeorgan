"""Check depth convention, layouts, and DSP arrival times independently."""
from dataclasses import replace
from pathlib import Path
import math
import numpy as np
from organ_layout import Layout, load_preset, preset_names, standard_zones
from organ_model import Organ
from vibeverb_dsp import make_targets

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
    room = load_preset(preset_names()[2])
    z = standard_zones(room)[0]
    near = replace(z, y=z.y+1.)
    assert np.all(make_targets(near.params(room), 48000)[0][:, 0, 0] < make_targets(z.params(room), 48000)[0][:, 0, 0])
    print('PASS: 8 room templates, standard zone placement, nearer source arrives earlier')

def gui():
    import tkinter as tk
    from unittest.mock import patch
    from organ_editor import LayoutEditor
    root = tk.Tk()
    root.geometry('850x700')
    editor = None
    try:
        organ = Organ.load(ROOT.parent / 'examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json')
        # Pedal zones at the Great's positions share one label (pedal borrowing Great ranks).
        layout = organ.layout
        great = {z.id[len('great'):]: z for z in layout.zones if z.id.startswith('great_')}
        layout = replace(layout, zones=tuple(
            replace(z, x=great[z.id[len('pedal'):]].x, y=great[z.id[len('pedal'):]].y,
                    z=great[z.id[len('pedal'):]].z) if z.id.startswith('pedal_') else z
            for z in layout.zones))
        editor = LayoutEditor(root, layout, lambda layout: None)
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
