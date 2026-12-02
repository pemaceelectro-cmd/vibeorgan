"""Test portable nested documents and the complete in-window editing workflow."""
from pathlib import Path
from tempfile import TemporaryDirectory
from unittest.mock import patch
import shutil
import json
import tkinter as tk
import numpy as np
from organ_model import Organ
from vibeorgan_studio import StudioApp
from bank_io import decode_bank, VOICE_EXTENSION
from section_stop import Stop
from stop_io import Voice
from json_io import read_json
from gain_ui import db_to_gain
from stop_audio import StopAudio

ROOT = Path(__file__).resolve().parent


def reject(fn):
    try:
        fn()
    except (ValueError, KeyError, TypeError):
        return
    raise AssertionError('Previous schema accepted')


def test_portability():
    for path in sorted((ROOT.parent / 'examples'/'organs').glob('*.organ.json')):
        with TemporaryDirectory() as tmp:
            # Copy the organ alone. No voices, stops or presets in its directory.
            copy = Path(tmp)/path.name
            shutil.copyfile(path, copy)
            with patch('bank_io.load_factory_catalog', side_effect=AssertionError('External factory access')), \
                 patch('organ_layout.load_preset_layout', side_effect=AssertionError('External room access')):
                organ = Organ.load(copy)
                assert json.loads(json.dumps(organ.encode())) == read_json(copy)
                audio = StopAudio(48000, organ.layout)
                assert audio.publish_registration(organ, 69, seed=51) > 0
                output = np.empty((256, 2))
                for _ in range(24):
                    audio.callback(output, 256)
                assert np.isfinite(output).all()
            stop = organ.registration[0].stop
            voice = next(iter(stop.library.values())).encode()
            reject(lambda: decode_bank(dict(voice, version=6)))
            reject(lambda: Stop.decode(dict(stop.encode(), version=10)))
            reject(lambda: Organ.decode(dict(organ.encode(), version=3)))
    print('PASS: ten isolated, self-contained organs; nested strict schemas; real audio without external voice/stop/factory/room reads')


def visible_inside(widget, root):
    return (widget.winfo_ismapped() and widget.winfo_width() > 10 and widget.winfo_height() > 10
            and widget.winfo_rootx() >= root.winfo_rootx()
            and widget.winfo_rooty() >= root.winfo_rooty()
            and widget.winfo_rootx()+widget.winfo_width() <= root.winfo_rootx()+root.winfo_width()
            and widget.winfo_rooty()+widget.winfo_height() <= root.winfo_rooty()+root.winfo_height())


def test_gui():
    root = tk.Tk()
    app = StudioApp(root)
    root.update()
    try:
        with patch('tkinter.messagebox.askyesno', return_value=True), patch('tkinter.messagebox.showerror', side_effect=AssertionError('Unexpected GUI error')):
            path = ROOT.parent / 'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json'
            with patch('tkinter.filedialog.askopenfilename', return_value=str(path)):
                app.organ.open()
            app.organ.tree.selection_set('0')
            root.update()
            initial = app.organ.organ.encode()
            app.edit_stop()
            root.update()
            assert app.active == 1 and app.stop.model.encode() == initial['stops'][0]['stop']
            library_id = next(iter(app.stop.model.library))
            app.stop.library_tree.selection_set(library_id)
            app.edit_voice()
            root.update()
            assert app.active == 0
            row = app.voice.model.PARAM_INDEX['outputLevel']
            m = app.voice.current_midi
            old_value = app.voice.bank[m, row]
            app.voice.bank[m, row] *= .8
            app.voice.load_row()
            app.update_voice()
            root.update()
            assert app.active == 1
            assert np.isclose(app.stop.model.library[library_id].bank[m, row], old_value*.8)
            assert app.stop.model.sections[0].pipes[0].definition is app.stop.model.library[library_id]
            assert app.organ.organ.encode() == initial  # explicit commit, not live mutation
            app.stop.master_db.set('-8')
            app.update_stop()
            root.update()
            assert app.active == 2
            edited = app.organ.organ.registration[0].stop
            assert np.isclose(edited.master, db_to_gain(-8))
            assert np.isclose(edited.library[library_id].bank[m, row], old_value*.8)
            assert app.organ.organ.registration[0].enabled == initial['stops'][0]['enabled']
            with TemporaryDirectory() as tmp:
                dest = Path(tmp)/'Edited.organ.json'
                with patch('tkinter.filedialog.asksaveasfilename', return_value=str(dest)):
                    app.organ.save()
                assert Organ.load(dest).encode() == app.organ.organ.encode()
            app.show(0)
            app.send_voice()
            root.update()
            assert app.active == 1 and len(app.stop.model.library) >= 1
            count = len(app.organ.organ.registration)
            app.send_stop()
            root.update()
            assert len(app.organ.organ.registration) == count+1
            # A different document cannot be overwritten by a stale checkout.
            app.organ.adopt(Organ())
            app.show(1)
            root.update()
            with patch.object(app, 'error') as error:
                app.update_stop()
                error.assert_called_once()
            # Pinned keyboard and workspace scrolling at laptop and compact sizes.
            for size in ('1160x800', '800x600', '640x480'):
                root.geometry(size)
                root.update()
                for i, editor in enumerate((app.voice, app.stop, app.organ)):
                    app.show(i)
                    root.update()
                    assert visible_inside(editor.keyboard.canvas, root), (size, i, 'keyboard')
                    page = app.pages[i]
                    assert page.canvas.winfo_height() > 25
                    if size == '640x480':
                        assert page.canvas.xview()[1]-page.canvas.xview()[0] < 1
                        assert page.canvas.yview()[1]-page.canvas.yview()[0] < 1
                    page.canvas.xview_moveto(1)
                    page.canvas.yview_moveto(1)
                    root.update()
                    assert visible_inside(editor.keyboard.canvas, root)
                    page.canvas.xview_moveto(0)
                    page.canvas.yview_moveto(0)
            print('PASS: unified three-tab edit/transfer/replace/save; isolated drafts, preserved gain and activation, stale checkout rejection; pinned keyboards at 1160x800, 800x600, 640x480')
    finally:
        for editor in (app.voice, app.stop, app.organ):
            editor.shutdown()
        root.destroy()


if __name__ == '__main__':
    test_portability()
    import sys
    if '--gui' in sys.argv:
        test_gui()
