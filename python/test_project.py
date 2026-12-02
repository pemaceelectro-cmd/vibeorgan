"""Current-format integration and regression tests (optional real Tk widgets)."""
import argparse
import json
import math
from pathlib import Path
import tempfile
from unittest.mock import patch
import numpy as np
import bank_io as io
from gain_ui import db_to_gain, gain_to_db
from pitch import playable_notes, sounding_freq, frequency_status
from pitch_estimator import estimate_pitch
from preset_catalog import PRIORITY
from export_presets import file_stem
from section_stop import Stop
from stop_audio import StopAudio
from stop_io import load_voice

ROOT = Path(__file__).resolve().parent


def voice(name):
    return load_voice(ROOT.parent / 'examples'/'voices'/(file_stem(PRIORITY.index(name)+1, name)+'.voice.organ'))


def must_fail(fn):
    try:
        fn()
    except (ValueError, KeyError):
        return
    raise AssertionError('Invalid data accepted')


def test_data():
    banks, ratios, _ = io.load_factory_catalog()
    assert tuple(k[1] for k in banks) == PRIORITY
    assert len(banks) == 26
    for k, b in banks.items():
        v = voice(k[1])
        assert v.kind == k[0] and v.voice_ratio == ratios[k] and np.array_equal(v.bank, b)
        assert not v.bank.flags.writeable
        must_fail(lambda: io.decode_bank(dict(v.encode(), version=4)))
        model = io.MODELS[k[0]]
        j = model.PARAM_INDEX['outputLevel']
        row = b[60].copy()
        row[j] = .5
        result = io.propagated_bank(k[0], row, 60, 6)
        assert np.isclose(result[72, j], .5*db_to_gain(-6))
    for p in (ROOT.parent / 'examples'/'stops').glob('*.stop.json'):
        d = json.loads(p.read_text())
        s = Stop.decode(d)
        assert s.encode() == d, p
        for m in range(128):
            for r in s.resolve(m):
                if r.frequency is not None:
                    assert not frequency_status(r.frequency) and r.midi == m
                    assert math.isclose(r.frequency, sounding_freq(m, r.pipe.ratio)*2**(r.pipe.detune_cents/1200))
                else:
                    assert r.reason
    assert len(list((ROOT.parent / 'examples'/'stops').glob('*.stop.json'))) == 44
    s = Stop()
    v = voice('Bourdon')
    a = s.add_voice(v)
    p = s.add_pipe(0, a)
    q = s.add_pipe(0, a)
    assert p.bank is q.bank and p.curve is not q.curve
    assert s.spread_unisons(0, p, 6) == [-3., 3.]
    s.add_break(66)
    assert not s.sections[66].pipes
    r = s.add_pipe(66, s.add_voice(voice('Clairon')))
    assert r.ratio == 2
    s.remove_break(66)
    assert s.section_at(66).pipes == [p, q]
    must_fail(lambda: Stop.decode(dict(s.encode(), version=7)))
    with tempfile.TemporaryDirectory() as tmp:
        path = s.save(Path(tmp)/'test')
        assert path.name == 'test.stop.json'
        assert Stop.decode(json.loads(path.read_text())).encode() == s.encode()
    assert db_to_gain('-inf') == 0 and math.isclose(gain_to_db(db_to_gain(-6)), -6)
    assert playable_notes(1)[0] == 16 and playable_notes(2)[-1] == 124
    x = 1e-8*np.sin(2*np.pi*440*np.arange(24000)/48000)
    assert abs(estimate_pitch(x, 48000)-440) < .1
    print('PASS: 26 factory voices, 44 stops, all MIDI mappings, native ratios, gain curves, detune, current schemas, pitch limits', flush=True)


def test_audio():
    banks, ratios, _ = io.load_factory_catalog()
    for key in [('flue', 'Bourdon'), ('reed', 'Bombarde'), ('flue', 'Principal'), ('reed', 'Clairon')]:
        model = io.MODELS[key[0]]
        bank = banks[key].copy()
        j = model.PARAM_INDEX['lengthOffset' if key[0] == 'flue' else 'reedOffset']
        bank[69, j] += .01 if key[0] == 'flue' else 5
        tuned, report = model.calibrate_pipe(bank, [69], single=True, frequency_multiplier=ratios[key])
        assert report[0][2], (key, report)
        assert np.array_equal(bank[:69], tuned[:69]) and np.array_equal(bank[70:], tuned[70:])
    s = Stop()
    a = s.add_voice(voice('Bourdon'))
    b = s.add_voice(voice('Trompette'))
    p = s.add_pipe(0, a)
    s.add_pipe(0, b)
    audio = StopAudio()
    prepared, info = audio.prepare(s.section_at(69), 69, seed=10)
    assert len(prepared) == 2
    audio.publish(prepared, .25, s.division_id, midi=69)
    out = np.empty((256, 2), np.float32)
    peak = 0
    for _ in range(200):
        audio.callback(out, 256)
        assert np.isfinite(out).all()
        peak = max(peak, np.max(np.abs(out)))
    assert peak > 1e-5
    p.gain = .5
    assert audio.relevel(s.section_at(69), 69, .25, s.division_id)
    audio.callback(out, 256)
    assert audio.active[0][0] is prepared[0][0]
    audio.publish((), .25, s.division_id, midi=69)
    audio.callback(out, 256)
    assert np.isfinite(out).all()
    print('PASS: native-footage individual tuning, mixed audio, live gain and reverb release', flush=True)


def test_gui():
    import tkinter as tk
    import voice_editor as studio
    from test_break_controls import run
    root = tk.Tk()
    g = studio.OrganGUI(root)
    root.update()
    try:
        assert len(g.vars) == 36
        diameter = g.model.PARAM_INDEX['boreDiameter']
        taper = g.model.PARAM_INDEX['boreTaper']
        assert int(g.scales[diameter].grid_info()['row']) == 3
        assert int(g.scales[taper].grid_info()['row']) == 4
        assert int(g.scales[g.model.PARAM_INDEX['outputLevel']].grid_info()['row']) == 1
        g.vars[taper].set(.7)
        root.update()
        assert 'Narrowing cone' in g.geometry_label.cget('text')
        g.reset()
        root.update()
        assert 'Cylindrical' in g.geometry_label.cget('text')
        g.activate(('flue', 'Bourdon'))
        root.update()
        assert g.pipe_type.get() == 'Stopped' and '880.00 Hz' in g.pipe_freq_label.cget('text')
        g.activate(('reed', 'Bombarde'))
        root.update()
        assert len(g.vars) == 31 and g.frequency_multiplier == .5 and g.command[1] == 220
        assert 'Expanding cone' in g.geometry_label.cget('text')
        assert int(g.scales[g.model.PARAM_INDEX['reedCurvature']].grid_info()['row']) == 6
        g.activate(('reed', 'Clairon'))
        root.update()
        assert g.command[1] == 880
        g.activate(('flue', 'Octave'))
        root.update()
        assert g.command[1] == 880
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'octave.voice.organ'
            with patch.object(studio.filedialog, 'asksaveasfilename', return_value=str(path)):
                g.save_bank()
            assert json.loads(path.read_text())['frequency_multiplier'] == 2
            g.activate(('reed', 'Trompette'))
            with patch.object(studio.filedialog, 'askopenfilename', return_value=str(path)), patch.object(studio.messagebox, 'showerror', side_effect=AssertionError):
                g.load_bank()
            assert g.current_key == ('flue', 'Octave') and g.frequency_multiplier == 2
        print('PASS: voice GUI model switching, native footage, stopped pipe, save/load', flush=True)
    finally:
        g.close()
    run()


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--gui', action='store_true')
    args = parser.parse_args()
    test_data()
    test_audio()
    if args.gui:
        test_gui()
