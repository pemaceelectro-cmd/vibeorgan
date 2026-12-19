"""Verify that changing the preview key does not truncate a held waveform."""
from copy import deepcopy
from queue import Queue
import numpy as np
from bank_io import load_factory_catalog, MODELS
from voice_editor import OrganGUI, SR, BLOCK
from pitch import sounding_freq

class DryOutput:
    def process_into(self, signal, out, parameters):
        out[:, 0] = signal
        out[:, 1] = signal


def run():
    g = OrganGUI.__new__(OrganGUI)
    g.use_native = False
    g.native_command = None
    g.engines = {k: (m.OrganJetDrive if k == 'flue' else m.OrganReed)(seed=123) for k, m in MODELS.items()}
    for e in g.engines.values():
        e.warmup()
    g.audio_identity = None
    g.audio_status = ''
    g.audio_sequence = 0
    g.reverb = DryOutput()
    g.reverb_params = ()
    g.audio_queue = Queue()
    g.work = np.empty(BLOCK)
    banks, ratios, _ = load_factory_catalog()
    key = ('flue', 'Principal')
    g.command = (True, sounding_freq(69, ratios[key]), tuple(banks[key][69]), 1, key, {})
    out = np.empty((BLOCK, 2))
    for _ in range(120):
        g.callback(out, BLOCK, None, None)
    assert not getattr(g, 'audio_failed', False), g.audio_status
    old = deepcopy(g.engines['flue'])
    expected = old.process(round(.005*SR))
    g.command = (True, sounding_freq(70, ratios[key]), tuple(banks[key][70]), 2, key, {})
    g.callback(out, BLOCK, None, None)
    item = None
    while not g.audio_queue.empty():
        item = g.audio_queue.get_nowait()
    assert item is not None and item[0] == 2 and np.isfinite(out).all(), g.audio_status
    fresh = item[1]
    n = len(expected)
    weights = np.linspace(0, 1, n)
    assert np.allclose(out[:n, 0], expected*(1-weights)+fresh[:n]*weights)
    assert np.array_equal(out[n:, 0], fresh[n:])
    print('PASS: 5 ms preview crossfade, old continuation, independent new-pipe tuner signal')

if __name__ == '__main__':
    run()
