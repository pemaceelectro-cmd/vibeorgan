"""Regression tests for the shared piano and the reorganized voice editor."""
import tkinter as tk
from unittest.mock import patch
import numpy as np
import voice_editor as studio
import stop_editor as stops
from pitch import sounding_freq
from parameter_layout import display_rows
from ui_common import PianoKeyboard


class FakeStream:
    def __init__(self, **kwargs):
        self.callback = kwargs['callback']
        self.running = False

    def start(self):
        self.running = True

    def stop(self):
        self.running = False

    def close(self):
        self.running = False


def run():
    root = tk.Tk()
    gui = studio.OrganGUI(root)
    root.update()
    try:
        assert isinstance(gui.keyboard, PianoKeyboard)
        assert len(gui.keyboard.keys) == 128
        assert gui.keyboard.keys[69].cget('relief') == 'sunken'
        assert gui.keyboard.keys[15].cget('state') == 'disabled'
        assert gui.keyboard.keys[16].cget('state') == 'normal'
        left, right = gui.keyboard.canvas.xview()
        assert left < gui.keyboard.centers[69]/gui.keyboard.total_width < right
        assert gui.scope.winfo_height() > 50
        gui.audition.set(False)
        bank = gui.bank.copy()
        gui.keyboard.keys[60].invoke()
        assert gui.current_midi == 60 and not gui.playing
        gui.keyboard.keys[15].invoke()
        assert gui.current_midi == 60 and np.array_equal(gui.bank, bank)
        # A pending text edit belongs to the old MIDI row, not the next key.
        j = gui.model.PARAM_INDEX['pressure']
        gui.entries[j].set('0.71')
        gui.keyboard.keys[61].invoke()
        assert gui.bank[60, j] == .71 and gui.bank[61, j] == bank[61, j]
        gui.activate(('flue', 'Octave'))
        assert gui.keyboard.keys[3].cget('state') == 'disabled'
        assert gui.keyboard.keys[4].cget('state') == 'normal'
        assert gui.keyboard.keys[124].cget('state') == 'normal'
        assert gui.keyboard.keys[125].cget('state') == 'disabled'
        gui.keyboard.keys[124].invoke()
        gui.activate(('reed', 'Clairon'))
        assert gui.current_midi == 124
        gui.activate(('reed', 'Bombarde'))
        gui.keyboard.keys[28].invoke()
        gui.activate(('flue', 'Octave'))
        assert gui.current_midi == 28
        gui.keyboard.keys[4].invoke()
        gui.activate(('reed', 'Bombarde'))
        assert gui.current_midi == 28 and gui.keyboard.keys[4].cget('state') == 'disabled'
        for kind, name in [('flue', 'Principal'), ('reed', 'Bombarde')]:
            gui.activate((kind, name))
            names = [p[0] for p in gui.model.PARAMS]
            headings, rows = display_rows(kind, names)
            assert len(headings) == 5
            assert all(int(gui.scales[gui.model.PARAM_INDEX[n]].grid_info()['row']) == r for n, r in rows.items())
        with patch.object(studio, 'sd', type('Audio', (), {'OutputStream': FakeStream})):
            gui.audition.set(True)
            gui.keyboard.keys[69].invoke()
            assert gui.playing and gui.command[1] == sounding_freq(69, .5)
            out = np.empty((256, 2), np.float32)
            gui.callback(out, 256, None, None)
            assert np.isfinite(out).all()
            gui.keyboard.keys[69].invoke()
            assert not gui.playing and not gui.command[0]
            gui.keyboard.keys[72].invoke()
            assert gui.playing and gui.current_midi == 72
            gui.audition.set(False)
            gui.audition_changed()
            assert not gui.playing
            gui.toggle()
            assert gui.playing
            gui.keyboard.keys[74].invoke()
            assert not gui.playing and gui.current_midi == 74
        # All 128 keys are locked throughout tuning, not just the current key.
        gui.calibrating = True
        gui.load_row()
        assert all(k.cget('state') == 'disabled' for k in gui.keyboard.keys.values())
        gui.keyboard.keys[69].invoke()
        assert gui.current_midi == 74
        gui.calibrating = False
        gui.load_row()
        assert gui.keyboard.keys[69].cget('state') == 'normal'
        for size in ('1200x850', '1000x760'):
            root.geometry(size)
            root.update()
            assert gui.scope.winfo_height() >= 50 and gui.param_canvas.winfo_height() >= 100
            for widget in (gui.keyboard.canvas, gui.button, gui.target_label, gui.register_combo):
                assert widget.winfo_ismapped()
                assert widget.winfo_rootx()+widget.winfo_width() <= root.winfo_rootx()+root.winfo_width()
                assert widget.winfo_rooty()+widget.winfo_height() <= root.winfo_rooty()+root.winfo_height()
            gui.monitor_tabs.select(1)
            root.update()
            pane = gui.monitor_tabs.nametowidget(gui.monitor_tabs.tabs()[1])
            assert all(w.winfo_ismapped() and w.winfo_y()+w.winfo_height() <= pane.winfo_height() for w in pane.winfo_children())
            gui.monitor_tabs.select(0)
            root.update()
        print('PASS: shared 128 keys, native pitch range, selected-row editing, audition/release, tuning lock, layout and monitor tabs')
    finally:
        gui.close()
    root = tk.Tk()
    builder = stops.StopBuilder(root)
    root.update()
    try:
        assert isinstance(builder.keyboard, PianoKeyboard)
        builder.audition.set(False)
        builder.keyboard.keys[12].invoke()
        assert builder.midi == 12 and not builder.playing
        assert len(builder.keyboard.keys) == 128
        assert builder.keyboard.keys[12].cget('relief') == 'sunken'
        print('PASS: shared keyboard in Stop Builder; all MIDI keys available for independent sections')
    finally:
        builder.dirty = False
        builder.close()


if __name__ == '__main__':
    run()
