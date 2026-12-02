"""Section editor regression tests: real Tk widgets, mocked file dialogs, no sound device."""
import math, tempfile, json
from pathlib import Path
from unittest.mock import patch
import tkinter as tk
import stop_editor as sb
from section_stop import Stop
from gain_ui import db_to_gain

EX = Path(__file__).resolve().parent.parent/'examples'/'voices'
def run():
    root = tk.Tk()
    g = sb.StopBuilder(root)
    root.update()
    try:
        with patch.object(sb.messagebox, 'showerror', side_effect=AssertionError), patch.object(sb.messagebox, 'askyesno', return_value=True) as confirm:
            a = g.model.import_voice(next(EX.glob('* Bourdon.voice.organ')))
            b = g.model.import_voice(next(EX.glob('* Bombard.voice.organ')))
            g.model.add_pipe(0, a)
            g.refresh_all()
            assert g.remove_break_button.instate(['disabled'])
            g.grid_var.set('Half octave (6)')
            g.update_break_choices()
            g.break_var.set('66 — F♯4')
            g.add_break()
            root.update()
            assert g.start == 66 and not g.section().pipes and g.remove_break_button.instate(['!disabled'])
            g.add_pipe(b)
            g.region_db.set('-6')
            g.apply_master()
            g.pipe_db.set('-3')
            g.apply_master()
            g.key_db.set('-12')
            g.apply_master()
            g.grid_var.set('Octave (12)')
            g.update_break_choices()
            g.break_var.set('84 — C6')
            g.add_break()
            root.update()
            g.add_pipe(a)
            assert g.start == 84 and g.section().pipes[0].voice_id == a
            g.prev_section_button.invoke()
            root.update()
            assert g.start == 66
            before = g.model.encode()
            confirm.return_value = False
            g.remove_break_button.invoke()
            assert g.model.encode() == before
            confirm.return_value = True
            g.remove_break_button.invoke()
            root.update()
            assert 66 not in g.model.sections and g.start == 0 and 84 in g.model.sections
            assert g.undo_break_button.instate(['!disabled'])
            assert g.model.section_at(66).pipes[0].voice_id == a
            g.undo_break_button.invoke()
            root.update()
            assert g.start == 66 and g.model.encode() == before and g.undo_break_button.instate(['disabled'])
            g.quick_pipe_gain(-3)
            assert math.isclose(g.selected_pipe().gain, db_to_gain(-6))
            g.quick_pipe_gain(None)
            assert g.selected_pipe().gain == 0
            g.quick_pipe_gain(0)
            assert g.selected_pipe().gain == 1
            g.reset_key_gain()
            assert g.selected_pipe().curve[g.midi] == 1
            g.region_db.set('-9')
            g.pipe_db.set('-4')
            g.key_db.set('-7')
            g.master_db.set('-2')
            assert g.pending_volumes()
            with tempfile.TemporaryDirectory() as tmp:
                path = Path(tmp)/'Test.stop.json'
                with patch.object(sb.filedialog, 'asksaveasfilename', return_value=str(path)):
                    g.save()
                t = Stop.decode(json.loads(path.read_text()))
                assert t.sections[66].gain == db_to_gain(-9) and t.sections[66].pipes[0].gain == db_to_gain(-4) and t.sections[66].pipes[0].curve[g.midi] == db_to_gain(-7) and t.master == db_to_gain(-2)
                assert not g.pending_volumes() and not g.dirty
            g.clear_section_button.invoke()
            root.update()
            assert not g.section().pipes and len(g.model.library) == 2 and len(g.model.sections) == 3
            g.next_section_button.invoke()
            root.update()
            assert g.start == 84 and len(g.section().pipes) == 1
            for size in ('1160x850', '800x760'):
                root.geometry(size)
                root.update()
                for w in (g.remove_break_button, g.undo_break_button, g.clear_section_button, g.add_break_button, g.keyboard.canvas, g.pipe_entry, g.key_entry):
                    assert w.winfo_ismapped() and w.winfo_width() > 10 and w.winfo_height() > 10, (size, w)
                    assert w.winfo_rootx()+w.winfo_width() <= root.winfo_rootx()+root.winfo_width(), (size, w, 'horizontal clipping')
                    assert w.winfo_rooty()+w.winfo_height() <= root.winfo_rooty()+root.winfo_height(), (size, w, 'vertical clipping')
                assert g.library_tree.winfo_height() > 30 and g.pipe_tree.winfo_height() > 30
            print('PASS: visible break controls, cancel/delete/undo exact round trip, section navigation, empty sections, gain shortcuts, save pending volumes, compact geometry')
    finally:
        g.dirty = False
        g.region_db.set(sb.format_db(g.section().gain))
        g.master_db.set(sb.format_db(g.model.master))
        g.close()
if __name__ == '__main__':
    run()
