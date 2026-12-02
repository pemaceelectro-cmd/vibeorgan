"""Interactive regression cases found during the v22 audit (no sound device)."""
from pathlib import Path
from unittest.mock import patch
import math
import tkinter as tk
from tkinter import ttk

from vibeorgan_studio import StudioApp
from organ_model import Organ
from gain_ui import db_to_gain, format_db

ROOT = Path(__file__).resolve().parent


def assert_close(a, b):
    assert math.isclose(a, b, rel_tol=1e-12), (a, b)


def test_gui():
    root = tk.Tk()
    app = StudioApp(root)
    root.update()
    try:
        with patch('tkinter.messagebox.askyesno', return_value=True), patch('tkinter.messagebox.showerror', side_effect=AssertionError('Unexpected GUI error')):
            app.organ.adopt(Organ.load(ROOT.parent / 'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json'))
            app.organ.tree.selection_set('0')
            app.edit_stop()
            root.update()
            g = app.stop
            g.audition.set(False)
            key = next(iter(g.model.library))
            g.add_pipe(key)
            root.update()
            g.pipe_tree.selection_set('0')
            root.update()
            first, second = g.section().pipes
            midi = g.midi
            g.region_db.set('-3')
            g.pipe_db.set('-6')
            g.key_db.set('-9')
            g.master_db.set('-12')
            g.pipe_tree.selection_set('1')
            root.update()
            assert_close(first.gain, db_to_gain(-6))
            assert_close(first.curve[midi], db_to_gain(-9))
            assert_close(g.section().gain, db_to_gain(-3))
            assert_close(g.model.master, db_to_gain(-12))
            assert second.gain == 1 and second.curve[midi] == 1
            g.key_db.set('-10')
            g.key(midi+1)
            root.update()
            assert_close(second.curve[midi], db_to_gain(-10))
            assert second.curve[midi+1] == 1
            g.region_db.set('-4')
            g.pipe_db.set('-7')
            g.break_var.set('72 — C5')
            g.add_break()
            root.update()
            assert g.start == 72 and not g.section().pipes
            assert_close(g.model.sections[0].gain, db_to_gain(-4))
            assert_close(second.gain, db_to_gain(-7))
            g.switch_section(0)
            root.update()
            g.pipe_tree.selection_set('0')
            root.update()
            g.pipe_db.set('not a number')
            g.region_db.set('-20')
            with patch.object(g, 'error') as error:
                g.pipe_tree.selection_set('1')
                root.update()
                error.assert_called_once()
            assert g.pipe_tree.selection() == ('0',)
            assert_close(g.model.sections[0].gain, db_to_gain(-4))  # transactional
            g.pipe_db.set(format_db(first.gain))
            g.region_db.set(format_db(g.section().gain))
            # Same register name does not authorize an unrelated loaded bank.
            g.library_tree.selection_set(key)
            app.edit_voice()
            root.update()
            same_name = g.model.library[key].encode()
            assert app.voice.adopt_voice_data(same_name)
            with patch.object(app, 'error') as error:
                app.update_voice()
                error.assert_called_once()
            assert g.model.library[key].encode() == same_name
            # An organ-level division change must not be overwritten by a stale stop draft.
            app.organ.organ.assign_division(0, 'swell')
            with patch.object(app, 'error') as error:
                app.update_stop()
                error.assert_called_once()
            assert app.organ.organ.registration[0].stop.division_id == 'swell'
            # Changing rooms must never rewrite the stop's stored division.
            from organ_layout import Layout, standard_zones
            g.model.division_id = 'swell'
            g.dirty = False
            room = app.organ.organ.layout.room
            single = Organ(layout=Layout(room, tuple(standard_zones(room, 'single')), 'Custom'))
            g.set_context(single)
            assert g.model.division_id == 'swell' and not g.dirty
            assert 'Division unavailable' in g.pitch.get()
            g.playing = True
            g.preview()
            assert not g.playing
            g.set_context(app.organ.organ)
            assert g.model.division_id == 'swell' and not g.dirty
            # Display-only dB formatting must not perturb the underlying master.
            app.organ.organ.master = .12345678901234567
            app.organ.master.set(format_db(app.organ.organ.master))
            app.organ.dirty = False
            assert app.organ.set_master()
            assert app.organ.organ.master == .12345678901234567 and not app.organ.dirty
            # Real wheel event over a descendant and pinned controls at compact sizes.
            for size in ('800x600', '640x480'):
                root.geometry(size)
                app.show(1)
                root.update()
                page = app.pages[1]
                page.canvas.yview_moveto(0)
                root.update()
                initial = page.canvas.yview()[0]
                g.region_entry.event_generate('<Button-5>')
                root.update()
                assert page.canvas.yview()[0] > initial, (size, page.canvas.yview())
                for widget in (g.release_button, g.audition_button, g.keyboard.canvas):
                    assert widget.winfo_ismapped() and widget.winfo_width() > 10 and widget.winfo_height() > 10
                    assert widget.winfo_rootx()+widget.winfo_width() <= root.winfo_rootx()+root.winfo_width()
                for index, editor in enumerate((app.voice, app.stop, app.organ)):
                    app.show(index)
                    root.update()
                    panel = app.pages[index].panel
                    assert panel._extent[0] >= panel.content.winfo_reqwidth()
                    assert panel._extent[1] >= panel.content.winfo_reqheight()
                    assert editor.release_button.winfo_ismapped()
                    assert editor.release_button.winfo_rootx()+editor.release_button.winfo_width() <= root.winfo_rootx()+root.winfo_width()
            print('PASS: pending section/pipe/key/master gains; invalid input rollback; stale same-name voice and division checkouts; exact master; unavailable divisions; descendant wheel; pinned audio controls')
    finally:
        for editor in (app.voice, app.stop, app.organ):
            editor.shutdown()
        root.destroy()

if __name__ == '__main__':
    test_gui()
