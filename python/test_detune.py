"""Detune regression: bank row, guards, JSON, unison spread, actual sound and Tk."""
import argparse, math, json
from pathlib import Path
import numpy as np
from section_stop import Stop
from stop_audio import StopAudio
from stop_io import check_detune
import bank_io as io
EX = Path(__file__).resolve().parent.parent/'examples'/'voices'

def check():
    s = Stop()
    a = s.import_voice(EX/'02 Bourdon.voice.organ')
    b = s.import_voice(EX/'11 Bombard.voice.organ')
    p = s.add_pipe(0, a)
    q = s.add_pipe(0, a)
    r = s.add_pipe(0, b)
    s.add_break(72)
    t = s.add_pipe(72, b)
    orig = p.bank.copy()
    old = p.resolve(69)
    assert old.frequency == 440
    p.detune_cents = 5
    new = p.resolve(69)
    assert new.midi == 69 and new.frequency == 440*2**(5/1200) and new.gain == old.gain
    assert np.array_equal(p.bank, orig) and p.ratio == 1 and q.detune_cents == t.detune_cents == 0
    assert s.spread_unisons(0, p, 4) == [-2., 2.] and t.detune_cents == 0
    assert r.detune_cents == 0
    before = s.encode()
    try:
        s.spread_unisons(0, p, 51)
    except ValueError:
        pass
    else:
        raise AssertionError('Invalid spread accepted')
    assert s.encode() == before
    p.detune_cents = -5
    q.detune_cents = 5
    r.detune_cents = 3
    assert s.encode() == Stop.decode(json.loads(json.dumps(s.encode()))).encode()
    for value in (float('nan'), float('inf'), 51, -51, True):
        try:
            check_detune(value)
        except ValueError:
            pass
        else:
            raise AssertionError(value)
    p.detune_cents = 50
    assert p.resolve(127, sr=28000).reason == 'Nyquist guard'
    p.detune_cents = -5
    audio = StopAudio()
    section = s.section_at(69)
    engines, _ = audio.prepare(section, 69, seed=10)
    ranks = section.pipes
    assert len(engines) == 3
    measured = []
    tracks = []
    for i, (engine, gain) in enumerate(engines):
        engine.process(96000)
        x = engine.process(96000)
        model = io.MODELS[ranks[i].kind]
        f = model.estimate_pitch(x, 48000)
        err = 1200*math.log2(f/engine.freq)
        measured.append(f)
        tracks.append(x*gain)
        print(f'{ranks[i].kind} target {engine.freq:.4f} actual {f:.4f} error {err:+.3f} cents', flush=True)
        assert abs(err) < 3
    assert measured[1] > measured[0] and 1 < measured[1]-measured[0] < 4
    # The mixed dry signal retains both distinct fundamentals.
    from scipy.signal import find_peaks
    mix = tracks[0]+tracks[1]
    spec = np.abs(np.fft.rfft(mix*np.hanning(len(mix)), n=8*len(mix)))
    freqs = np.fft.rfftfreq(8*len(mix), 1/48000)
    peaks, _ = find_peaks(spec)
    peaks = peaks[(freqs[peaks] > 435)&(freqs[peaks] < 445)]
    strongest = sorted(peaks, key=lambda k:spec[k], reverse=True)[:2]
    assert np.allclose(sorted(freqs[strongest]), sorted(measured[:2]), atol=.2), freqs[strongest]
    print('PASS two distinct fundamental peaks in the sum; separation:', abs(measured[1]-measured[0]), flush=True)
    audio.publish(engines, .25, s.division_id, midi=69)
    out = np.empty((256, 2))
    audio.callback(out, 256)
    assert np.isfinite(out).all()
    q.gain = .5
    assert audio.relevel(s.section_at(69), 69, .25, s.division_id)
    q.detune_cents = 6
    assert not audio.relevel(s.section_at(69), 69, .25, s.division_id)
    print('PASS detune validation, bank row, independent sections, current format, Nyquist guard, actual DSP and gain-only path', flush=True)

def gui():
    import tkinter as tk
    from unittest.mock import patch
    import stop_editor as sb
    root = tk.Tk()
    g = sb.StopBuilder(root)
    root.update()
    try:
        with patch.object(sb.messagebox, 'showerror', side_effect=AssertionError), patch.object(sb.messagebox, 'askyesno', return_value=True):
            assert g.detune_button.instate(['disabled'])
            a = g.model.import_voice(EX/'02 Bourdon.voice.organ')
            g.add_pipe(a)
            g.add_pipe(a)
            root.update()
            g.pipe_tree.selection_set('0')
            root.update()
            g.set_detune('-2,5')
            assert g.selected_pipe().detune_cents == -2.5
            g.pipe_tree.selection_set('1')
            root.update()
            assert g.selected_pipe().detune_cents == 0
            g.detune_button.invoke()
            root.update()
            dlg = next(w for w in root.winfo_children() if isinstance(w, tk.Toplevel))
            def walk(w):
                for c in w.winfo_children():
                    yield c
                    yield from walk(c)
            button = next(w for w in walk(dlg) if isinstance(w, sb.ttk.Button) and w.cget('text') == 'Spread unisons')
            button.invoke()
            root.update()
            assert [p.detune_cents for p in g.section().pipes] == [-2, 2]
            g.grid_var.set('Half octave (6)')
            g.update_break_choices()
            g.break_var.set('66 — F♯4')
            g.add_break()
            root.update()
            g.add_pipe(a)
            g.set_detune(3.25)
            before = g.model.encode()
            g.remove_break()
            g.undo_break()
            root.update()
            assert g.model.encode() == before and g.selected_pipe().detune_cents == 3.25
            for size in ('1160x850', '800x760'):
                root.geometry(size)
                root.update()
                w = g.detune_button
                assert w.winfo_ismapped() and w.winfo_rooty()+w.winfo_height() <= root.winfo_rooty()+root.winfo_height()
                assert g.pipe_tree.winfo_height() > 30
            print('PASS Tk detune dialog, selected pipe, automatic spread and geometry', flush=True)
    finally:
        g.dirty = False
        g.close()
if __name__ == '__main__':
    p = argparse.ArgumentParser()
    p.add_argument('--gui', action='store_true')
    a = p.parse_args()
    check()
    if a.gui:
        gui()
