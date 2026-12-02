"""Local monitor mix: compare real DSP and check both compact workspaces."""
from dataclasses import replace
import sys
import numpy as np
from organ_layout import default_layout
from zone_audio import ZoneBus, VoicePreview
from stop_audio import StopAudio
from vibeverb_dsp import Engine, make_targets

SR = 48000

def run():
    layout = default_layout()
    original = layout.encode()
    key = 'great_c'
    p = layout.get(key).params(layout.room)
    x = np.random.default_rng(42).normal(0, .01, 8192)
    bus = ZoneBus(SR, layout, (key,))
    out = np.empty((len(x), 2))
    ref = Engine(SR, p)
    bus.render({key: x}, out)
    np.testing.assert_array_equal(out, ref.process(x, make_targets(p, SR)))
    engine = bus.engines[key][0]
    for wet in (0., 1., .23, None):
        pos = engine.pos
        bus.set_preview_wet(wet)
        assert bus.engines[key][0] is engine and engine.pos == pos
        assert bus.remaining[key] > 0
        target = make_targets(replace(p, wet=p.wet if wet is None else wet), SR)
        bus.render({}, out)
        np.testing.assert_array_equal(out, ref.process(np.zeros(len(x)), target))
        assert np.any(out) and np.isfinite(out).all()
    assert layout.encode() == original
    for invalid in (-.01, 1.01, float('nan'), True):
        try:
            bus.set_preview_wet(invalid)
        except ValueError:
            pass
        else:
            raise AssertionError('Invalid preview wet accepted')
    voice = VoicePreview(SR, layout, .75)
    voice.process_into(x, out)
    assert voice.bus._render_targets[voice.key][1][9] == .75
    voice.process_into(x, out, True)
    np.testing.assert_array_equal(out[:, 0], x)
    np.testing.assert_array_equal(out[:, 1], x)
    audio = StopAudio(SR, layout)
    command, bus = audio.command, audio.bus
    audio.set_preview_wet(.65)
    assert audio.command is command and audio.bus is bus
    assert all(t[1][9] == .65 for t in bus._render_targets.values())
    audio.set_layout(replace(layout, room=replace(layout.room, wet=.12)))
    audio.reset_output()
    assert all(t[1][9] == .65 for t in audio.bus._render_targets.values())
    audio.set_preview_wet(None)
    assert all(t[1][9] == .12 for t in audio.bus._render_targets.values())
    print('PASS: exact DSP reference at default, zero, full, intermediate and restored wet; retained tails and engines, diagnostic bypass, validated targets and reset persistence', flush=True)


def gui():
    import tkinter as tk
    from vibeorgan_studio import StudioApp
    from test_unified import visible_inside
    root = tk.Tk()
    app = StudioApp(root)
    try:
        initial = app.organ.organ.encode()
        stop_initial = app.stop.model.encode()
        voice_initial = app.voice.bank.copy()
        for size in ('800x600', '640x480'):
            root.geometry(size)
            for i, editor in enumerate((app.voice, app.stop)):
                app.show(i)
                root.update()
                for widget in (editor.wet_control, editor.wet_control.scale, editor.wet_control.room_button, editor.keyboard.canvas):
                    assert visible_inside(widget, root), (size, i, widget)
        app.show(0)
        root.update()
        app.voice.wet_control.scale.set(0)
        root.update()
        assert app.voice.preview_wet == .5 and app.stop.audio.preview_wet is None
        app.show(1)
        root.update()
        app.stop.wet_control.scale.set(-80)
        root.update()
        assert app.stop.audio.preview_wet == 0. and app.voice.preview_wet == .5
        assert app.organ.organ.encode() == initial and app.stop.model.encode() == stop_initial and not app.stop.dirty
        np.testing.assert_array_equal(app.voice.bank, voice_initial)
        layout = app.organ.organ.layout
        app.organ.organ.set_layout(replace(layout, room=replace(layout.room, wet=.35)))
        app.sync_context()
        assert app.voice.wet_control.override == .5 and app.stop.wet_control.override == 0.
        for i, editor in enumerate((app.voice, app.stop)):
            app.show(i)
            root.update()
            editor.wet_control.room_button.invoke()
            assert editor.wet_control.override is None and editor.wet_control.value.get() == editor.wet_control.mix_to_db(.35)
        assert app.voice.preview_wet is None and app.stop.audio.preview_wet is None
        print('PASS: both pinned controls at 800x600 and 640x480, independent settings, unchanged documents, room defaults and tab/room changes')
    finally:
        for editor in (app.voice, app.stop, app.organ):
            editor.shutdown()
        root.destroy()

if __name__ == '__main__':
    run()
    if '--gui' in sys.argv:
        gui()
