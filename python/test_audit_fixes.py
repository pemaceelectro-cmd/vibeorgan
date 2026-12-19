"""Deterministic regressions for the independent v26 audit."""
from pathlib import Path
from queue import Queue
from types import SimpleNamespace
import copy
import numpy as np
from audio_controller import AudioController
from bank_io import MODELS, load_factory_catalog
from engine_utils import apply_parameters
from organ_layout import default_layout
from organ_model import Organ
from pitch import FOOTAGES, sounding_freq
from section_stop import Stop
from stop_audio import StopAudio, MAX_ACTIVE_VOICES, TRANSITION_SECONDS, engine_class
from stop_io import Voice, load_voice
from voice_editor import OrganGUI, SR, BLOCK
from zone_audio import VoicePreview

ROOT = Path(__file__).parent


def rejects(fn, value):
    try:
        fn(value)
    except ValueError:
        return
    raise AssertionError('Malformed document accepted')


def run():
    audio = StopAudio()
    base = load_voice(next((ROOT.parent / 'examples/voices').glob('*Principal.voice.organ')))
    stop = Stop()
    key = stop.add_voice(base)
    stop.add_pipe(0, key)
    out = np.empty((1024, 2), np.float32)
    def play(note):
        prepared, _ = audio.prepare(stop.section_at(note), note, seed=1)
        audio.publish(prepared, 1., midi=note)
        audio.callback(out, len(out))
        assert not audio.last_error
    play(69)
    old = audio.command.voices[0][0]
    assert audio.relevel(stop.section_at(69), 69, .8)
    assert audio.command.voices[0][0] is old
    data = base.encode()
    idx = MODELS[base.kind].PARAM_INDEX['outputLevel']
    data['values'][69][idx] *= .5
    stop.replace_voice(key, Voice.from_data(data, base.source))
    assert not audio.relevel(stop.section_at(69), 69, 1.)
    audio.release()
    audio.discard()
    play(70)
    assert not audio.tail and all(e is not old for e, _, _ in audio.active)
    bus = audio.bus
    (bus.late or bus.engines['great_c'][0]).delay_memory.fill(np.nan)
    audio.callback(out, len(out))
    assert audio.last_error and not out.any()
    play(72)
    assert audio.bus is not bus
    print('PASS: stale bank invalidation, gain-only phase, clean transport, poisoned bus recovery')
    p = VoicePreview(SR, default_layout())
    engine = p.bus.engines[p.key][0]
    x = np.zeros(BLOCK)
    x[0] = 1
    y = np.empty((BLOCK, 2))
    p.process_into(x, y, False)
    before = engine.pos
    for _ in range(100):
        p.process_into(np.zeros(BLOCK), y, True)
    assert engine.pos == before+100*BLOCK and not y.any()
    g = OrganGUI.__new__(OrganGUI)
    g.engines = {k: engine_class(k)(seed=123) for k in MODELS}
    g.audio_identity = None
    g.audio_status = ''
    g.audio_sequence = 0
    g.audio_queue = Queue()
    g.work = np.empty(BLOCK)
    g.reverb_params = False
    banks, ratios, _ = load_factory_catalog()
    k = ('flue', 'Principal')
    g.command = (True, sounding_freq(69, ratios[k]), tuple(banks[k][69]), 1, k, {})
    class Fault:
        def process_into(self, *a):
            raise RuntimeError('injected reverb failure')
    g.reverb = Fault()
    g.callback(y, BLOCK, None, None)
    assert g.audio_failed and not y.any()
    print('PASS: dry bypass clock, Voice callback fault boundary')
    for key in ('version', 'frequency_multiplier', 'values'):
        bad = base.encode()
        if key == 'values':
            bad[key][0][0] = str(bad[key][0][0])
        else:
            bad[key] = float(bad[key]) if key == 'version' else str(bad[key])
        rejects(Voice.from_data, bad)
    for key, value in [('version', 11.0), ('master_gain', '1'), ('voices', {}), ('sections', {})]:
        rejects(Stop.decode, dict(stop.encode(), **{key: value}))
    assert FOOTAGES["1/3'"] == 24
    print('PASS: strict nested numeric types and 1/3-foot selector')
    # Compare compact and full rings with identical seeds, all families at
    # three representative frequencies and a repeated pooled allocation.
    reduction = []
    checks = 0
    for key, bank in banks.items():
        for note in (36, 69, 96):
            target = sounding_freq(note, ratios[key])
            if not 20 <= target < .45*SR:
                continue
            voice = Voice(key[1], key[0], bank, ratios[key], frozenset({36, 69}))
            s = Stop()
            ident = s.add_voice(voice)
            s.add_pipe(0, ident)
            resolved = s.section_at(note).resolve(note)[0]
            e = audio._prepare_engine(resolved, 123)
            reference = engine_class(key[0])(sr=SR, seed=123)
            apply_parameters(reference, MODELS[key[0]].PARAMS, bank[note])
            reference.freq = target
            reference.gate = True
            reference.warmup()
            for _ in range(4):
                assert np.array_equal(e.process(1024), reference.process(1024)), (key, note)
            attr = 'buffers' if key[0] == 'flue' else 'buffer'
            reduction.append((getattr(e, attr).nbytes, getattr(reference, attr).nbytes))
            audio.pool.retire(e)
            checks += 1
    print(f'PASS: {checks} exact compact/full ring comparisons, including reused engines; compact bytes {sum(a for a,b in reduction)}, full bytes {sum(b for a,b in reduction)}')
    organ = Organ.load(ROOT.parent / 'examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json')
    for entry in organ.registration:
        entry.enabled = True
    audio = StopAudio(layout=organ.layout)
    for note in range(60, 72):
        n = audio.publish_registration(organ, note, seed=12, division='great')
        assert n <= MAX_ACTIVE_VOICES
        audio.callback(out, len(out))
        assert not audio.tail and not audio.last_error
    print('PASS: bounded rapid-change release workload at 1024 samples')
    # Explicit bound before allocating any oscillator.
    huge = SimpleNamespace(layout=organ.layout, master=1., wind_supply=None,
                           stops_for_key=lambda *a: [stop]*65)
    rejects(lambda value: audio.publish_registration(value, 60, division='great'), huge)
    class Stream:
        def __init__(self, **kw):
            self.kw = kw
            self.active = False
        def start(self):
            self.active = True
        def close(self):
            self.active = False
        def stop(self):
            self.active = False
    class Owner:
        def __init__(self):
            self.resets = 0
        def reset_transport(self):
            self.resets += 1
    controller = AudioController()
    a, b = Owner(), Owner()
    driver = SimpleNamespace(OutputStream=Stream)
    controller.start(a, driver, None)
    old = controller.stream
    controller.start(b, driver, None)
    assert not old.active and a.resets == 1 and controller.owner is b
    controller.stream.active = False
    controller.recover(b)
    assert controller.stream is None and b.resets == 1
    print('PASS: shared stream ownership, inactive device recovery, preallocation bound')

def gui():
    import tkinter as tk
    from unittest.mock import patch
    from vibeorgan_studio import StudioApp
    from gain_ui import format_db
    root = tk.Tk()
    app = StudioApp(root)
    root.update()
    class Stream:
        def __init__(self, **kw):
            self.kw = kw
            self.active = False
        def start(self):
            self.active = True
        def stop(self):
            self.active = False
        def close(self):
            self.active = False
    driver = SimpleNamespace(OutputStream=Stream)
    try:
        g = app.organ
        g.adopt(Organ.load(ROOT.parent / 'examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json'))
        g.device = 3
        g.blocksize = 2048
        assert app.stop.transport is app.voice.transport is g.transport
        with patch('registration_editor.sd', driver), patch('voice_editor.sd', driver), patch('stop_editor.sd', driver):
            g.key(60)
            assert g.playing
            old = g.audio.command
            g.master.set('invalid')
            with patch.object(g, 'error') as error:
                g.key(62)
                error.assert_called_once()
            assert g.midi == 60 and g.audio.command is old and g.playing
            g.master.set(format_db(g.organ.master))
            out = np.empty((2048, 2), np.float32)
            g.audio.callback(out, len(out))
            stream = g.stream
            app.show(0)
            assert not stream.active and not g.audio.active and not g.audio.tail
            assert not g.audio.command.voices
            app.voice.toggle()
            assert app.voice.playing
            assert app.voice.stream.kw['device'] == 3 and app.voice.stream.kw['blocksize'] == 2048
            class Fault:
                def process_into(self, *a):
                    raise RuntimeError('injected')
            app.voice.reverb = Fault()
            app.voice.callback(out, len(out), None, None)
            assert not out.any() and app.voice.audio_failed
            app.voice.refresh()
            assert not app.voice.playing
            app.voice.toggle()
            assert app.voice.playing and not app.voice.audio_failed
            app.voice.callback(out, len(out), None, None)
            assert np.isfinite(out).all()
            app.show(1)
            assert app.voice.stream is None and not app.voice.playing
            stop = app.stop
            base = load_voice(next((ROOT.parent / 'examples/voices').glob('*Principal.voice.organ')))
            model = Stop()
            ident = model.add_voice(base)
            model.add_pipe(0, ident)
            stop.adopt(model)
            stop.audition.set(True)
            stop.key(60)
            assert stop.playing and stop.stream.kw['device'] == 3 and stop.stream.kw['blocksize'] == 2048
            (stop.audio.bus.late or stop.audio.bus.engines['great_c'][0]).delay_memory.fill(np.nan)
            stop.audio.callback(out, len(out))
            assert stop.audio.last_error
            stop.key(62)
            stop.audio.callback(out, len(out))
            assert not stop.audio.last_error
            app.show(2)
            assert stop.stream is None and not stop.audio.active
        print('PASS: shared actual GUI transport, invalid master preserves note, tab stop, Voice and Stop recovery', flush=True)
    finally:
        for editor in (app.voice, app.stop, app.organ):
            editor.shutdown()
        root.destroy()


if __name__ == '__main__':
    import argparse
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--gui', action='store_true')
    parser.add_argument('--gui-only', action='store_true')
    args = parser.parse_args()
    if not args.gui_only:
        run()
    if args.gui or args.gui_only:
        gui()
