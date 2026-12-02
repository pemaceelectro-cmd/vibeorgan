"""Regression tests for the refactored stop model and regenerated examples."""
import json
from pathlib import Path
import tempfile

import numpy as np
import bank_io as io
from engine_utils import tuning_inputs, render_cancellable
from export_presets import export, COMPOUND_STOPS
from json_io import read_json
from section_stop import Stop
from stop_audio import StopAudio
from stop_io import load_voice, stop_path

ROOT = Path(__file__).resolve().parent
EXAMPLES = ROOT.parent / 'examples'


def expect_error(fn, error=ValueError):
    try:
        fn()
    except error:
        return
    raise AssertionError('Expected validation failure')


def test_model():
    stop = Stop()
    voice = load_voice(EXAMPLES / 'voices' / '02 Bourdon.voice.organ')
    key = stop.add_voice(voice)
    assert key == stop.add_voice(load_voice(EXAMPLES / 'voices' / '02 Bourdon.voice.organ'))
    a = stop.add_pipe(0, key, gain=.5)
    b = stop.add_pipe(0, key, gain=.7, detune_cents=3.)
    stop.sections[0].gain = .4
    a.curve[69] = .8
    before = stop.encode()
    resolved = stop.resolve(69)
    assert a.definition is b.definition and a.bank is b.bank
    assert a.curve is not b.curve and not a.bank.flags.writeable
    assert resolved[0].gain == .5*.4*.8 and resolved[1].gain == .7*.4
    assert resolved[0].frequency == 440.
    assert resolved[0].slot != resolved[1].slot
    assert stop.encode() == before  # Resolution is read-only.
    a.gain = .25
    assert resolved[0].gain == .5*.4*.8 and stop.resolve(69)[0].gain == .25*.4*.8
    data = voice.encode()
    data['values'][69][0] = 1234
    assert voice.encode()['values'][69][0] != 1234  # No mutable JSON shadow.
    expect_error(lambda: stop.resolve(-1))
    stop.add_break(61)  # Internal sections accept any MIDI break; the editor offers grids.
    expect_error(lambda: stop.add_break(61))
    expect_error(lambda: stop.remove_voice(key))
    assert stop_path('Test.STOP.JSON').name == 'Test.stop.json'
    assert io.voice_save_path('Test.voice').name == 'Test.voice.organ'
    with tempfile.TemporaryDirectory() as directory:
        p = Path(directory) / 'invalid.json'
        for text in ('{"a": 1, "a": 2}', '{"a": NaN}', '{"a": Infinity}'):
            p.write_text(text)
            expect_error(lambda: read_json(p))
    model = io.MODELS['flue']
    expect_error(lambda: tuning_inputs(model.PARAMS, voice.bank, [0], 1., False, True, False, model.CLOSED_INDEX))
    expect_error(lambda: render_cancellable(None, 1, lambda: True), InterruptedError)
    print('PASS: shared immutable bank, pure mapping, independent gains, JSON validation, tuning cancellation')


def test_examples():
    with tempfile.TemporaryDirectory() as directory:
        path = Path(directory)
        assert export(path) == (31, 44)
        generated = sorted(p.relative_to(path) for p in (p for p in path.rglob('*') if p.is_file()))
        delivered = sorted(p.relative_to(EXAMPLES) for p in EXAMPLES.rglob('*') if p.is_file() and p.parent.name in ('voices', 'stops'))
        assert generated == delivered
        assert all((path/p).read_text(encoding='utf-8') == (EXAMPLES/p).read_text(encoding='utf-8')
                   for p in generated)
    audio = StopAudio()
    cases = 0
    highest_peak = 0.
    for path in sorted((EXAMPLES/'stops').glob('*.stop.json')):
        stop = Stop.decode(read_json(path))
        for start, section in sorted(stop.sections.items()):
            if not section.pipes:
                continue
            end = stop.end(start)
            keys = [m for m in range(start, end+1) if any(r.audible for r in stop.resolve(m))]
            assert keys, (path, start)
            if len(stop.sections) > 1:
                # Every intended rank of a nonempty compound section must play.
                for m in range(start, end+1):
                    if start == 0 and not all(r.audible for r in stop.resolve(m)):
                        continue  # Celestes retain the normal 8' lower limit.
                    assert all(r.audible for r in stop.resolve(m)), (path, m)
            m = 69 if 69 in keys else keys[len(keys)//2]
            prepared, _ = audio.prepare(section, m, seed=123)
            audio.publish(prepared, stop.master, stop.division_id, midi=m)
            out = np.empty((256, 2), np.float32)
            peak = 0.
            for _ in range(90):
                audio.callback(out, 256)
                assert np.isfinite(out).all()
                peak = max(peak, audio.peak)
                assert not audio.clipping, (path, start, m, audio.peak)
            assert peak > 1e-5, (path, start)
            highest_peak = max(highest_peak, peak)
            cases += 1
    print(f'PASS: reproducible 31 voice and 44 stop exports; {cases} section audio previews; maximum sampled peak {highest_peak:.6f}')


if __name__ == '__main__':
    test_model()
    test_examples()
