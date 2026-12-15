"""MIDI Offline GUI smoke test; on Linux run it with xvfb-run -a -s '-screen 0 800x600x24'.

ORGAN_TEST_FILE selects the organ; the default is the French Symphonic example.
"""
import os, sys, pathlib, tempfile
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import tkinter as tk
from tkinter import ttk, filedialog
import mido
import vibeorgan_midi_offline as m
ROOT = pathlib.Path(__file__).resolve().parents[2]
organ = os.environ.get('ORGAN_TEST_FILE') or str(
    ROOT / 'examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json')
with tempfile.TemporaryDirectory() as td:
    path = str(pathlib.Path(td)/'test.mid')
    mid = mido.MidiFile()
    track = mid.add_track()
    track.append(mido.Message('note_on', note=48, velocity=90))
    track.append(mido.Message('note_off', note=48, time=480))
    mid.save(path)
    def descendants(w):
        for c in w.winfo_children():
            yield c
            yield from descendants(c)
    def check(root, *args, **kwargs):
        root.update_idletasks()
        print('GUI geometry:', root.winfo_width(), root.winfo_height(), 'requested:', root.winfo_reqwidth(), root.winfo_reqheight())
        def fits_screen(w):
            return w.winfo_width() <= w.winfo_screenwidth() and w.winfo_height() <= w.winfo_screenheight()
        assert fits_screen(root)
        def click(label, p):
            filedialog.askopenfilename = lambda **kw:p
            next(w for w in descendants(root) if isinstance(w, ttk.Button) and w.cget('text') == label).invoke()
            root.update_idletasks()
        click('Open MIDI', path)
        click('Open organ', organ)
        tree = next(w for w in descendants(root) if isinstance(w, ttk.Treeview) and 'channel' in w['columns'])
        assert tree.set('0:0', 'division') != 'Muted', tree.item('0:0')
        click('Open MIDI', path)
        assert tree.set('0:0', 'division') != 'Muted'
        next(w for w in descendants(root) if isinstance(w, ttk.Button) and w.cget('text') == 'Piano roll…').invoke()
        root.update_idletasks()
        w = next(w for w in root.winfo_children() if isinstance(w, tk.Toplevel))
        assert fits_screen(w)
        print('Piano roll geometry:', w.winfo_width(), w.winfo_height())
        w.destroy()
        root.destroy()
    tk.Tk.mainloop = check
    m.gui()
    print('GUI smoke test: PASS')
