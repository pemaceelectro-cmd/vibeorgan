"""Transfer and GUI integration tests (a desktop display, or Xvfb on Linux)."""
import io, json, pathlib, sys, tempfile
from unittest.mock import patch
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from organ_model import Organ
from offline_bridge import read_snapshot, launch_offline
from gain_ui import db_to_gain
from vibeorgan_studio import StudioApp
import vibeorgan_midi_offline as midi
import tkinter as tk
from tkinter import ttk, filedialog
import mido
ROOT = pathlib.Path(__file__).resolve().parents[1]

def descendants(w):
    for c in w.winfo_children():
        yield c
        yield from descendants(c)

def button(w, label):
    return next(c for c in descendants(w) if isinstance(c, ttk.Button) and c.cget('text') == label)

organ = Organ.load(ROOT.parent / 'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json')
root = tk.Tk()
app = StudioApp(root)
root.geometry('640x480')
app.organ.adopt(organ)
root.update()
app.organ.name.set('Unsaved — église')
app.organ.master.set('-12')
app.organ.organ.registration[0].enabled = False
original = organ.encode()
with patch('registration_editor.launch_offline') as launch, patch.object(app.organ, 'error', side_effect=AssertionError('unexpected error')):
    b = button(root, 'MIDI Offline…')
    assert b.winfo_ismapped()
    assert b.winfo_rootx()+b.winfo_width() <= root.winfo_rootx()+root.winfo_width()
    b.invoke()
    launch.assert_called_once()
    snapshot = launch.call_args.args[0]
assert snapshot.name == 'Unsaved — église' and snapshot.master == db_to_gain(-12)
assert snapshot.encode()['stops'] == original['stops'] and snapshot.encode()['acoustics'] == original['acoustics']
assert snapshot.couplers == organ.couplers and organ.encode() == original and app.organ.dirty
assert read_snapshot(io.BytesIO(json.dumps(snapshot.encode()).encode())).encode() == snapshot.encode()
with patch('registration_editor.launch_offline') as launch, patch.object(app.organ, 'error') as error:
    app.organ.master.set('invalid')
    b.invoke()
    launch.assert_not_called()
    error.assert_called_once()
for editor in (app.voice, app.stop, app.organ):
    editor.shutdown()
root.destroy()
# Actual process launch: inherited input is consumed by a child Python interpreter.
import subprocess
real = subprocess.Popen
with patch('offline_bridge.subprocess.Popen', side_effect=lambda args, **kw:real([sys.executable, '-c', 'from offline_bridge import read_snapshot; import sys; assert read_snapshot(sys.stdin.buffer).name == "Unsaved — église"'], **kw)):
    child = launch_offline(snapshot)
    assert child.wait(timeout=30) == 0
with tempfile.TemporaryDirectory() as td:
    path = pathlib.Path(td)/'test.mid'
    mid = mido.MidiFile()
    tr = mid.add_track()
    tr.append(mido.Message('note_on', note=48, velocity=90))
    tr.append(mido.Message('note_off', note=48, time=480))
    mid.save(path)
    def check(root):
        root.update_idletasks()
        assert any(isinstance(c, ttk.Label) and c.cget('text') == snapshot.name for c in descendants(root))
        rt = next(c for c in descendants(root) if isinstance(c, ttk.Treeview) and 'active' in c['columns'])
        assert len(rt.get_children()) == len(snapshot.registration)
        assert rt.set('0', 'active') == 'No'
        with patch.object(filedialog, 'askopenfilename', return_value=str(path)):
            button(root, 'Open MIDI').invoke()
        tree = next(c for c in descendants(root) if isinstance(c, ttk.Treeview) and 'channel' in c['columns'])
        assert tree.set('0:0', 'division') != 'Muted'
        assert root.winfo_width() <= root.winfo_screenwidth() and root.winfo_height() <= root.winfo_screenheight()
        root.destroy()
    with patch.object(tk.Tk, 'mainloop', check):
        midi.gui(snapshot)
print('PASS: compact Studio button, unsaved snapshot, registration, acoustics, master, invalid input, inherited stream, MIDI GUI and routing')
