"""Spatial integration, portable organ settings and measured preset checks."""
import argparse
from dataclasses import replace
from pathlib import Path
import tempfile
import time
import numpy as np
from scipy.signal import butter, sosfilt
from organ_model import Organ
from organ_layout import (Layout, Zone, default_layout, load_preset,
                          preset_names, standard_zones)
from section_stop import Stop
from stop_audio import StopAudio
from zone_audio import ZoneBus
from vibeverb_dsp import Engine, make_targets, BANDS
from json_io import read_json
from export_organs import export as export_organs, RECIPES
from export_presets import export as export_stops

ROOT = Path(__file__).resolve().parent
SR = 48000


def fail(fn):
    try:
        fn()
    except (ValueError, KeyError, TypeError):
        return
    raise AssertionError('Invalid data accepted')


def check_model():
    paths = sorted((ROOT.parent / 'examples'/'organs').glob('*.organ.json'))
    assert len(paths) == len(RECIPES)
    for p in paths:
        o = Organ.load(p)
        assert o.encode() == read_json(p) or __import__('json').loads(__import__('json').dumps(o.encode())) == read_json(p)
        for entry in o.registration:
            assert o.layout.require_division(entry.stop.division_id)
        with tempfile.TemporaryDirectory() as t:
            path = o.save(Path(t)/'check')
            assert Organ.load(path).encode() == o.encode()
    o = Organ.load(paths[1])
    d = o.encode()
    fail(lambda:Organ.decode(dict(d, version=0)))
    bad = dict(d, acoustics={**d['acoustics'], 'zones': []})
    fail(lambda:Organ.decode(bad))
    fail(lambda:Layout(o.layout.room, (o.layout.zones[0], o.layout.zones[0])).validate())
    fail(lambda:Layout(o.layout.room, (replace(o.layout.zones[0], x=-1),)).validate())
    bad_stop = Stop.decode(o.registration[0].stop.encode())
    bad_stop.division_id = 'not-defined'
    fail(lambda:o.add_stop(bad_stop))
    fail(lambda:Stop.decode(dict(o.registration[0].stop.encode(), version=9)))
    fail(lambda:Organ.decode(dict(d, version=1)))
    with tempfile.TemporaryDirectory() as d:
        p = Path(d)
        export_stops(p)
        assert export_organs(p) == len(RECIPES)
        for x in paths:
            generated = read_json(p/'organs'/x.name)
            delivered = read_json(x)
            # Platform math libraries may round a generated voicing coefficient
            # differently in its last few bits. All other fields compare exactly.
            for a, b in zip(generated['stops'], delivered['stops'], strict=True):
                for va, vb in zip(a['stop']['voices'], b['stop']['voices'], strict=True):
                    np.testing.assert_allclose(va['voice'].pop('values'), vb['voice'].pop('values'),
                                               rtol=0., atol=1e-14)
            assert generated == delivered
    print(f'PASS: {len(RECIPES)} portable organ examples, reproducible layout and voicing, strict schema checks', flush=True)


def check_routing():
    layout = default_layout()
    rng = np.random.default_rng(42)
    a = rng.normal(0, .01, 8192)
    b = rng.normal(0, .01, 8192)
    # Sum inputs before the single FDN; a linear reference uses two independent
    # identically initialized engines, only for this mathematical test.
    shared = ZoneBus(SR, layout, ['great_c', 'great_c'])
    assert len(shared.engines) == 1
    p = layout.get('great_c').params(layout.room)
    t = make_targets(p, SR)
    out = np.empty((len(a), 2))
    shared.render({'great_c': a+b}, out)
    ref = Engine(SR, p).process(a, t)+Engine(SR, p).process(b, t)
    np.testing.assert_allclose(out, ref, rtol=1e-10, atol=1e-12)
    zones = ZoneBus(SR, layout, ['great_c', 'great_cs'])
    zones.render({'great_c': a, 'great_cs': b}, out)
    q = layout.get('great_cs').params(layout.room)
    tq = make_targets(q, SR)
    np.testing.assert_allclose(out, Engine(SR, p).process(a, t)+Engine(SR, q).process(b, tq), rtol=1e-10, atol=1e-12)
    assert not np.array_equal(t[0], tq[0])
    z = ZoneBus(SR, layout, ['great_c'])
    chunks = []
    for i in range(0, len(a), 517):
        x = a[i:i+517]
        y = np.empty((len(x), 2))
        z.render({'great_c': x}, y)
        chunks.append(y)
    np.testing.assert_array_equal(np.concatenate(chunks), Engine(SR, p).process(a, t))
    # Source moves change direct arrival times according to the actual geometry.
    close = replace(layout.zones[0], y=layout.room.depth*.43)
    near = make_targets(close.params(layout.room), SR)[0]
    assert np.mean(near[:, 0, 0]) < np.mean(t[0][:, 0, 0])
    tail = np.empty((SR, 2))
    shared.render({}, tail)
    assert np.max(np.abs(tail)) > 1e-7
    assert shared.remaining['great_c'] > 0
    print('PASS: shared-zone superposition, two-zone routing, spatial delay, exact block invariance and release tail', flush=True)


def check_diatonic_sides():
    layout = default_layout()
    assert layout.divisions == ('great', 'swell', 'pedal')
    assert len(layout.zones) == 6
    for division in layout.divisions:
        left = layout.get(division+'_c')
        right = layout.get(division+'_cs')
        assert left.x < right.x and left.y == right.y and left.z == right.z
        for midi in range(128):
            assert layout.zone_for(division, midi) == (right if midi%2 else left)
    fail(lambda:Layout(layout.room, layout.zones[:-1]).validate())
    fail(lambda:layout.zone_for('great', 128))
    # Footage, mutations, section changes and fine tuning do not move a pipe
    # to the other side: the bank is planted according to its keyboard note.
    organ = Organ.load(ROOT.parent / 'examples'/'organs'/'02 French Romantic - Le Havre - Sacre Coeur.organ.json')
    for entry in organ.registration:
        entry.enabled = True
    audio = StopAudio(SR, organ.layout)
    out = np.empty((256, 2))
    bus = audio.bus
    for midi, suffix in ((60, '_c'), (61, '_cs'), (72, '_c'), (73, '_cs')):
        expected = {s.division_id+suffix for s in organ.stops_for_key(midi) if any(r.audible for r in s.resolve(midi))}
        count = audio.publish_registration(organ, midi, seed=100)
        assert count > 0 and {z for _, _, z in audio.command[1]} == expected
        assert audio.bus is bus
        for _ in range(50):
            audio.callback(out, 256)
            assert np.isfinite(out).all()
    assert bus.late_remaining > 0
    # Preview a mixture explicitly; every rank follows the same key side.
    mixture = next(s for s in organ.enabled_stops() if 'Fourniture' in s.name)
    for midi in (60, 61, 83, 84):
        voices, _ = audio.prepare(mixture.section_at(midi), midi, seed=9)
        assert len(voices) > 1
        audio.publish(voices, mixture.master, mixture.division_id, midi=midi)
        assert {z for _, _, z in audio.command[1]} == {organ.layout.zone_for(mixture.division_id, midi).id}
    print('PASS: all 384 division/key mappings, mixtures across breaks, both sides and retained tails', flush=True)


def measure_presets():
    # Measure late component, not direct/early mix. T20 estimate from -5 to -25 dB
    # of octave-band Schroeder integrated energy; nominal FDN RT targets are not
    # asserted to equal architectural RT measurements.
    for name in preset_names():
        room = load_preset(name)
        p = standard_zones(room)[0].params(room)
        n = int(SR*(max(room.rt60_bands)*1.5+2))
        x = np.zeros(n)
        x[0] = 1.
        t = make_targets(p, SR)
        e = Engine(SR, p)
        y = e.process(x, t, mode=3)
        assert np.isfinite(y).all() and np.max(np.abs(y)) > 0
        measured = []
        for f in BANDS:
            sos = butter(3, [f/2**.5, f*2**.5], btype='bandpass', fs=SR, output='sos')
            sig = sosfilt(sos, y, axis=0)
            power = np.sum(sig*sig, axis=1)
            energy = np.cumsum(power[::-1])[::-1]
            db = 10*np.log10(np.maximum(energy/energy[0], 1e-30))
            idx = np.flatnonzero((db <= -5)&(db >= -25))
            assert len(idx) > 100
            slope = np.polyfit(idx/SR, db[idx], 1)[0]
            measured.append(-60/slope)
        assert all(np.isfinite(measured)) and min(measured) > 0
        assert measured[3] > measured[7], (name, measured)
        print(f'{name}: target mid {(room.rt60_bands[3]+room.rt60_bands[4])/2:.2f} s, rendered T20x3 mid {(measured[3]+measured[4])/2:.2f} s; octave estimates '+', '.join(f'{v:.2f}' for v in measured), flush=True)
    print(f'PASS: {len(preset_names())} finite church late impulse responses, positive band decays and HF damping', flush=True)


def check_registration():
    organ = Organ.load(ROOT.parent / 'examples'/'organs'/'02 French Romantic - Le Havre - Sacre Coeur.organ.json')
    for entry in organ.registration:
        entry.enabled = True
    audio = StopAudio(SR, organ.layout)
    count = audio.publish_registration(organ, 60, seed=12)
    assert count > len(organ.registration)
    assert len(audio.bus.engines) == 6 and len(audio.bus.engines) < len(organ.registration)
    out = np.empty((256, 2), np.float32)
    peak = 0.
    times = []
    for i in range(160):
        t = time.perf_counter()
        audio.callback(out, 256)
        times.append((time.perf_counter()-t)*1000)
        assert np.isfinite(out).all()
        peak = max(peak, audio.peak)
    assert peak > 1e-6 and peak < 1.
    old_bus = audio.bus
    audio.release()
    for i in range(160):
        audio.callback(out, 256)
    assert audio.bus is old_bus and np.max(np.abs(out)) > 1e-8
    for entry in organ.registration:
        entry.enabled = False
    organ.registration[3].enabled = True
    audio.publish_registration(organ, 60, seed=12)
    assert audio.bus is old_bus
    print(f'PASS: {len(organ.registration)} enabled stops, {count} pipes, {len(audio.bus.engines)} shared engines; peak {peak:.6f}; callback median {np.median(times[10:]):.2f} ms, p95 {np.percentile(times[10:],95):.2f} ms (5.33 ms block budget)', flush=True)


def gui():
    import tkinter as tk
    from unittest.mock import patch
    from stop_editor import StopBuilder
    from registration_editor import OrganBuilder
    from organ_editor import LayoutEditor
    root = tk.Tk()
    g = StopBuilder(root)
    root.update()
    try:
        g.zone_var.set('swell')
        g.change_zone()
        assert g.model.division_id == 'swell'
        assert g.model.encode()['division_id'] == 'swell'
        def apply_layout(layout):
            g.organ.layout = layout
            g.set_context(g.organ)
        e = LayoutEditor(root, g.organ.layout, apply_layout)
        root.update()
        from tkinter import ttk
        def widgets(w):
            for c in w.winfo_children():
                yield c
                yield from widgets(c)
        for size in ('950x730', '850x700'):
            e.w.geometry(size)
            root.update()
            for w in widgets(e.w):
                if isinstance(w, ttk.Button) and w.cget('text') in ('Apply layout', 'Cancel', 'Apply source', 'Refresh plan', 'Use template…'):
                    assert w.winfo_ismapped() and w.winfo_rooty()+w.winfo_height() <= e.w.winfo_rooty()+e.w.winfo_height(), (size, w)
        e.zvars['x'].set('4.0')
        e.apply()
        root.update()
        assert g.organ.layout.zones[0].x == 4.0
        for size in ('1160x850', '800x760'):
            root.geometry(size)
            root.update()
            for w in (g.zone_combo, g.keyboard.canvas, g.pipe_tree):
                assert w.winfo_ismapped() and w.winfo_width() > 20 and w.winfo_rootx()+w.winfo_width() <= root.winfo_rootx()+root.winfo_width(), (size, w)
    finally:
        g.dirty = False
        g.close()
    root = tk.Tk()
    g = OrganBuilder(root)
    root.update()
    try:
        g.adopt(Organ.load(ROOT.parent / 'examples'/'organs'/'02 French Romantic - Le Havre - Sacre Coeur.organ.json'))
        root.update()
        g.tree.selection_set('0')
        root.update()
        g.zone.set('swell')
        g.assign()
        assert g.organ.registration[0].stop.division_id == 'swell'
        g.toggle()
        assert not g.organ.registration[0].enabled
        e = LayoutEditor(root, g.organ.layout, g.set_layout)
        root.update()
        e.preset.set('01 Intimate Chapel')
        e.preset_changed()
        e.apply()
        root.update()
        assert g.organ.layout.room.width == 8
    finally:
        g.dirty = False
        g.close()
    print('PASS: zone selection in both editors, layout edit, preset selection and compact stop geometry', flush=True)

if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--gui', action='store_true')
    parser.add_argument('--measure', action='store_true')
    args = parser.parse_args()
    check_model()
    check_routing()
    check_registration()
    check_diatonic_sides()
    if args.measure:
        measure_presets()
    if args.gui:
        gui()
