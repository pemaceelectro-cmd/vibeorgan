"""Shared late FDN, spatial gains, block invariance and finite output."""
import numpy as np
from organ_layout import default_layout
from zone_audio import ZoneBus
from vibeverb_dsp import Engine, make_targets

def run():
    sr = 48000
    layout = default_layout()
    keys = [z.id for z in layout.zones]
    rng = np.random.default_rng(42)
    n = 8192
    signals = {k: rng.normal(0, .001, n) for k in keys}
    bus = ZoneBus(sr, layout, keys)
    out = np.empty((n, 2))
    bus.render(signals, out)
    assert bus.late is not None and all(not hasattr(z[0], 'delay_memory') for z in bus.engines.values())
    ref = np.zeros_like(out)
    for key in keys:
        z = layout.get(key)
        p = z.params(layout.room)
        ref += 10**(z.gain_db/20)*Engine(sr, p).process(signals[key], make_targets(p, sr))
    np.testing.assert_allclose(out, ref, rtol=1e-10, atol=1e-12)
    other = ZoneBus(sr, layout, keys)
    chunks = []
    for i in range(0, n, 257):
        x = {k: v[i:i+257] for k, v in signals.items()}
        y = np.empty((len(next(iter(x.values()))), 2))
        other.render(x, y)
        chunks.append(y)
    np.testing.assert_allclose(np.concatenate(chunks), out, rtol=1e-10, atol=1e-12)
    tail = np.empty((sr, 2))
    bus.render({}, tail)
    assert np.isfinite(tail).all() and np.max(np.abs(tail)) > 1e-9
    print('PASS: six zones, one late network, reference superposition, block invariance, release')
if __name__ == '__main__':
    run()
