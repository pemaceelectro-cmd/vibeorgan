"""Direct unison couplers: model, persistence, DSP and optional Tk UI."""
from pathlib import Path
import sys
import numpy as np
from organ_model import Organ
from stop_audio import StopAudio

ROOT = Path(__file__).resolve().parent


def load():
    return Organ.load(ROOT.parent / 'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json')


def test():
    organ = load()
    for entry in organ.registration:
        entry.enabled = entry.stop.division_id == 'great'
    assert not list(organ.stops_for_key(60, 'pedal'))
    organ.set_couplers([('pedal', 'great'), ('great', 'swell'), ('swell', 'pedal')])
    assert set(organ.sounding_divisions(60, 'pedal')) == {'pedal', 'great'}
    assert organ.sounding_divisions(68, 'pedal') == ()
    assert set(organ.sounding_divisions(60, 'great')) == {'great', 'swell'}
    assert Organ.decode(organ.encode()).couplers == organ.couplers
    old = organ.couplers.copy()
    for pairs in [[('great', 'great')], [('pedal', 'missing')], [('pedal', 'great')]*2]:
        try:
            organ.set_couplers(pairs)
        except ValueError:
            pass
        else:
            raise AssertionError('Invalid coupler accepted')
        assert organ.couplers == old
    organ.compasses['great'] = (48, 96)
    assert not list(organ.stops_for_key(36, 'pedal'))
    organ.compasses['great'] = (36, 96)
    audio = StopAudio(layout=organ.layout)
    for note in (36, 60, 61):
        count = audio.publish_registration(organ, note, seed=13, division='pedal')
        assert count > 0
        assert all(z == organ.layout.zone_for('great', note).id for _, _, z in audio.command.voices)
        out = np.empty((1024, 2), np.float32)
        peaks = []
        for _ in range(24):
            audio.callback(out, len(out))
            assert np.isfinite(out).all() and not audio.last_error
            peaks.append(audio.peak)
        assert max(peaks) > 1e-6
        print(f'Pedal → Great, MIDI {note}: {count} pipes, peak {max(peaks):.6f}')
    for entry in organ.registration:
        entry.enabled = True
    stops = list(organ.stops_for_key(60, 'pedal'))
    assert len({id(s) for s in stops}) == len(stops)
    assert {s.division_id for s in stops} == {'great', 'pedal'}
    count = audio.publish_registration(organ, 61, seed=13, division='pedal')
    assert count > 0 and {z for _, _, z in audio.command.voices} == {'great_cs', 'pedal_cs'}
    for _ in range(24):
        audio.callback(out, len(out))
        assert np.isfinite(out).all() and not audio.last_error
    organ.set_couplers([('great', 'pedal')])
    assert {s.division_id for s in organ.stops_for_key(60, 'great')} == {'great', 'pedal'}
    assert {s.division_id for s in organ.stops_for_key(68, 'great')} == {'great'}
    organ.set_couplers([])
    assert {s.division_id for s in organ.stops_for_key(60, 'pedal')} == {'pedal'}
    print('PASS: coupling direction, cycles, no cascade, no duplicates, compass, persistence, audio and uncoupling')


def gui():
    import tkinter as tk
    from tkinter import ttk
    from registration_editor import OrganBuilder
    root = tk.Tk()
    app = OrganBuilder(root)
    try:
        app.adopt(load())
        app.edit_couplers()
        root.update()
        def descendants(widget):
            for child in widget.winfo_children():
                yield child
                yield from descendants(child)
        popup = next(w for w in descendants(root) if isinstance(w, tk.Toplevel))
        next(w for w in descendants(popup) if isinstance(w, ttk.Checkbutton) and w.cget('text') == 'great → pedal').invoke()
        next(w for w in descendants(popup) if isinstance(w, ttk.Button) and w.cget('text') == 'Apply').invoke()
        assert app.organ.couplers == {('pedal', 'great')} and app.dirty
        app.edit_couplers()
        popup = next(w for w in descendants(root) if isinstance(w, tk.Toplevel))
        next(w for w in descendants(popup) if isinstance(w, ttk.Checkbutton) and w.cget('text') == 'great → pedal').invoke()
        next(w for w in descendants(popup) if isinstance(w, ttk.Button) and w.cget('text') == 'Cancel').invoke()
        assert app.organ.couplers == {('pedal', 'great')}
        print('PASS: Tk coupler dialog, Apply and Cancel')
    finally:
        app.shutdown()
        root.destroy()


if __name__ == '__main__':
    test()
    if '--gui' in sys.argv:
        gui()
