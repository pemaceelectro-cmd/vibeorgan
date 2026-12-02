"""Spatial gain, room propagation, compatibility and width transitions."""
from dataclasses import replace
from pathlib import Path
import math
import numpy as np
from organ_layout import default_layout
from organ_model import Organ
from pipe_stereo import LAYOUTS, gains, position_angle, realtime_gains
from stop_audio import StopAudio
from zone_audio import ZoneBus

SR = 48000
EXAMPLE = next((Path(__file__).resolve().parents[2]/'examples/organs').glob('02 *.organ.json'))


def test_pan_geometry():
    zone = default_layout().zones[0]
    for mode in LAYOUTS:
        z = replace(zone, pipe_layout=mode, pipe_positions=(.25,)*128,
                    rank_offsets=(0., .1, -.1))
        pan = [position_angle(z, n, (36, 96), 0) for n in range(36, 97)]
        assert (len(set(pan)) > 1) == (mode not in ('Centered', 'Custom'))
        for angle in pan:
            mid, side = gains(angle)
            assert math.isclose((mid+side)**2+(mid-side)**2, 2.)
            np.testing.assert_allclose((mid, side), realtime_gains(angle), atol=2e-8, rtol=0.)
        if mode != 'Centered':
            assert position_angle(z, 64, (36, 96), 0) != position_angle(z, 64, (36, 96), 1)


def test_zone_paths_and_width_zero():
    old = default_layout()
    zone = old.zones[0].id
    config = replace(old, zones=tuple(replace(z, pipe_layout='Chromatic') for z in old.zones))
    wide = replace(config, stereo_width=100.)
    keys = tuple(z.id for z in old.zones)
    signal = np.random.default_rng(42).normal(0, .01, 8192)

    def room(layout, mid, side=None):
        bus = ZoneBus(SR, layout, keys)
        bus.set_preview_wet(0.)
        for _, (engine, _, _) in bus.engines.items():
            engine.knobs[9] = 0.
        bus.late.knobs[9] = 0.
        samples = {zone: mid*signal}
        if side is not None:
            samples[zone, 'side'] = side*signal
        out = np.empty((len(signal), 2))
        bus.render(samples, out)
        return out

    reference = room(old, 1.)
    np.testing.assert_array_equal(reference, room(config, 1.))
    mid, side = gains(.35)
    np.testing.assert_allclose(room(wide, mid, side), reference*[mid+side, mid-side],
                               rtol=1e-12, atol=1e-14)


def test_preview_width_transition_is_partition_invariant():
    def run(partition):
        organ = Organ.load(EXAMPLE)
        engine = StopAudio(SR, organ.layout)
        engine.set_preview_wet(0.)
        engine.publish_registration(organ, 60, seed=13, division='great')

        def render(frames):
            output = np.empty((frames, 2))
            for start in range(0, frames, partition):
                block = output[start:start+partition]
                engine.callback(block, len(block))
                assert not engine.last_error, engine.last_error
            return output

        held = render(4096)
        original_bus = engine.bus
        engine.set_layout(replace(organ.layout, stereo_width=0.))
        assert engine.bus is original_bus
        closing = render(4096)
        engine.set_layout(organ.layout)
        reopening = render(4096)
        assert np.isfinite(closing).all() and np.isfinite(reopening).all()
        return np.concatenate((held, closing, reopening))

    np.testing.assert_allclose(run(128), run(269), rtol=1e-10, atol=1e-13)

