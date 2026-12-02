"""Regression tests for realistic manual selection and audio fault recovery."""
from pathlib import Path
from types import SimpleNamespace
import time
import numpy as np
from organ_model import Organ
from organ_layout import ORGAN_VERSION
from stop_audio import StopAudio
from registration_editor import ORGAN_BLOCK
from export_organs import RECIPES

ROOT = Path(__file__).resolve().parent


def test_manuals():
    ncases = 0
    for recipe in RECIPES:
        organ = Organ.load(ROOT.parent / 'examples'/'organs'/(recipe.name+'.organ.json'))
        audio = StopAudio(layout=organ.layout)
        peak = 0.
        for division in organ.layout.divisions:
            low, high = organ.compass(division)
            assert len(list(organ.stops_for_key(low-1, division))) == 0
            assert len(list(organ.stops_for_key(high+1, division))) == 0
            for note in (max(low, min(60, high)), max(low, min(61, high))):
                count = audio.publish_registration(organ, note, seed=13, division=division)
                assert count > 0, (recipe.name, division, note)
                allowed_zones = {organ.layout.zone_for(d, note).id
                                 for d in organ.sounding_divisions(note, division)}
                assert all(z in allowed_zones for _, _, z in audio.command.voices)
                out = np.empty((ORGAN_BLOCK, 2), np.float32)
                maximum = 0.
                for _ in range(24):
                    audio.callback(out, len(out))
                    assert not audio.last_error, audio.last_error
                    assert np.isfinite(out).all()
                    maximum = max(maximum, audio.peak)
                assert 1e-6 < maximum < 1., (recipe.name, division, note, maximum)
                peak = max(peak, maximum)
                ncases += 1
        data = organ.encode()
        assert data['version'] == ORGAN_VERSION == 6
        assert set(data['compasses']) == set(organ.layout.divisions)
        try:
            Organ.decode(dict(data, version=4))
        except ValueError:
            pass
        else:
            raise AssertionError('Previous schema accepted')
        print(f'{recipe.name}: {len(organ.registration)} stops / {len(organ.layout.zones)} zones, initial registration peak {peak:.5f}', flush=True)
    print(f'PASS: {ncases} manual/pedal and C/C-sharp audio previews', flush=True)


class BrokenReed:
    gate = True
    reset_called = False
    def process_into(self, out):
        out.fill(np.nan)
    def reset(self):
        self.reset_called = True


class FailingVoice:
    gate = True
    def process_into(self, out):
        raise RuntimeError('simulated DSP failure')


def test_faults():
    organ = Organ.load(ROOT.parent / 'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json')
    audio = StopAudio(layout=organ.layout)
    output = np.empty((256, 2), np.float32)
    reed = BrokenReed()
    audio._publish(((reed, 1., 'great_c'),), 1.)
    audio.callback(output, 256, status=SimpleNamespace(output_underflow=True))
    assert reed.reset_called and audio.underflows == 1 and not audio.last_error
    audio._publish(((FailingVoice(), 1., 'great_c'),), 1.)
    audio.callback(output, 256)
    assert audio.last_error and np.all(output == 0.)
    audio.callback(output, 256)
    assert np.all(output == 0.)
    audio.publish_registration(organ, 60, seed=8, division='great')
    for _ in range(40):
        audio.callback(output, 256)
    assert not audio.last_error and audio.peak > 0.
    old_bus = audio.bus
    audio.reset_output()
    assert audio.bus is not old_bus and audio.underflows == 0
    audio.publish_registration(organ, 60, seed=8, division='great')
    audio.callback(output, 256)
    # Transition tails are bounded to 8 ms; the room retains the older energy.
    audio.publish_registration(organ, 61, seed=8, division='great')
    audio.callback(output, 256)
    tail_count = len(audio.tail)
    audio.publish_registration(organ, 62, seed=8, division='great')
    audio.callback(output, 256)
    assert len(audio.tail) <= max(tail_count, len(audio.command.voices))
    print('PASS: reed recovery, callback failure containment, underrun reporting, rapid-note releases', flush=True)


def benchmark():
    organ = Organ.load(ROOT.parent / 'examples/organs/07 French Eclectic - Sezanne - Saint Denis.organ.json')
    for e in organ.registration:
        e.enabled = True
    audio = StopAudio(layout=organ.layout)
    count = audio.publish_registration(organ, 60, seed=12, division='great')
    out = np.empty((ORGAN_BLOCK, 2), np.float32)
    times = []
    peak = 0.
    for i in range(80):
        t = time.perf_counter()
        audio.callback(out, len(out))
        elapsed = time.perf_counter()-t
        assert not audio.last_error
        if i >= 8:
            times.append(elapsed*1000)
        peak = max(peak, audio.peak)
    print(f'Full Great: {count} pipes, median {np.median(times):.2f} ms, p95 {np.percentile(times,95):.2f} ms, budget {1000*ORGAN_BLOCK/48000:.2f} ms, peak {peak:.5f}', flush=True)
    assert peak > 0


def gui():
    import tkinter as tk
    from unittest.mock import patch
    from vibeorgan_studio import StudioApp
    root = tk.Tk()
    app = StudioApp(root)
    root.geometry('640x480')
    root.update()
    try:
        g = app.organ
        g.adopt(Organ.load(ROOT.parent / 'examples/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json'))
        g.manual.set('pedal')
        g.change_manual()
        root.update()
        assert str(g.keyboard.keys[69]['state']) == 'disabled'
        assert str(g.keyboard.keys[60]['state']) == 'normal'
        assert g.manual_combo.winfo_ismapped()
        class Stream:
            def __init__(self, **kw):
                self.kw = kw
            def start(self):
                pass
            def close(self):
                pass
        with patch('registration_editor.sd', SimpleNamespace(OutputStream=Stream, query_devices=lambda:[{'max_output_channels': 2, 'name': 'Mock stereo'}], check_output_settings=lambda **kwargs:None)):
            g.key(60)
            assert g.playing and g.stream.kw['blocksize'] == ORGAN_BLOCK
            assert all(z == 'pedal_c' for _, _, z in g.audio.command.voices)
            g.manual.set('swell')
            g.change_manual()
            g.key(61)
            assert all(z == 'swell_cs' for _, _, z in g.audio.command.voices)
            with patch('registration_editor.simpledialog.askinteger', side_effect=(48, 84)):
                g.edit_compass()
            assert g.organ.compass('swell') == (48, 84)
            assert str(g.keyboard.keys[36]['state']) == 'disabled'
            g.audio_settings()
            root.update()
            from tkinter import ttk
            def descendants(w):
                for child in w.winfo_children():
                    yield child
                    yield from descendants(child)
            popup = next(w for w in descendants(root) if isinstance(w, tk.Toplevel) and w.title() == 'Organ audio output')
            combos = [w for w in descendants(popup) if isinstance(w, ttk.Combobox)]
            combos[0].current(1)
            combos[1].set('2048')
            next(w for w in descendants(popup) if isinstance(w, ttk.Button) and w.cget('text') == 'Apply').invoke()
            assert g.blocksize == 2048 and g.device == 0 and g.stream is None
            g.key(60)
            assert g.stream.kw['blocksize'] == 2048 and g.stream.kw['device'] == 0
        print('PASS: compact unified GUI division selector, compass, stream and C/C-sharp routing')
    finally:
        for e in (app.voice, app.stop, app.organ):
            e.shutdown()
        root.destroy()


if __name__ == '__main__':
    import sys
    test_manuals()
    test_faults()
    benchmark()
    if '--gui' in sys.argv:
        gui()
