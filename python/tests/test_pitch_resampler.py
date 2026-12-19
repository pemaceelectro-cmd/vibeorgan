"""Tuning regression: source clocks, actual pipe previews and offline rendering."""
import math
from pathlib import Path
import unittest
import numpy as np
from organ_model import Organ
from midi_render import OfflineEngine
from stop_audio import StopAudio
from pitch_resampler import PitchBus, TEMPERAMENTS, ratios
from pitch_estimator import estimate_pitch

EXAMPLE = next((Path(__file__).resolve().parents[2]/'examples/organs').glob('02 *.organ.json'))

class TuningTests(unittest.TestCase):
    def test_partition_and_pitch(self):
        for a4 in (392., 415., 440., 465., 470.):
            for temperament in TEMPERAMENTS:
                for pc, ratio in enumerate(ratios(a4, temperament)):
                    def run(block):
                        bus = PitchBus(ratio, ('a', 'b'))
                        cursor = 0
                        output = []
                        for pos in range(0, 24000, block):
                            n = min(block, 24000-pos)
                            count = bus.source_count(n)
                            x = np.sin(2*np.pi*440*np.arange(cursor, cursor+count)/48000)
                            cursor += count
                            mix = bus.mix({'a': x}, n)
                            assert 'b' not in mix
                            output.append(mix.get('a', np.zeros(n)))
                        return np.concatenate(output)
                    x = run(1024)
                    # Crossings measure frequency independently of interpolation phase.
                    y = x[2000:]
                    i = np.flatnonzero((y[:-1] < 0)&(y[1:] >= 0))
                    crossings = i-y[i]/(y[i+1]-y[i])
                    f = (len(i)-1)*48000/(crossings[-1]-crossings[0])
                    self.assertLess(abs(1200*math.log2(f/(440*ratio))), .05)
                    if pc == 0:
                        np.testing.assert_array_equal(x, run(137))
    def test_preview_and_offline(self):
        organ = Organ.load(EXAMPLE)
        for entry in organ.registration:
            entry.enabled = entry.stop.name == 'Montre 8'
        self.assertEqual(sum(e.enabled for e in organ.registration), 1)
        for a4, temperament in ((440., 'Equal'), (415., 'Equal'), (465., 'Quarter-comma meantone')):
            note = 60
            expected = 440*2**((note-69)/12)*ratios(a4, temperament)[note%12]
            for preview in (True, False):
                if preview:
                    engine = StopAudio(layout=organ.layout)
                    engine.set_tuning(a4, temperament)
                    engine.set_preview_wet(0.)
                    engine.publish_registration(organ, note, seed=8, division='great')
                    def block(n):
                        out = np.empty((n, 2))
                        engine.callback(out, n)
                        self.assertFalse(engine.last_error, engine.last_error)
                        return out
                else:
                    engine = OfflineEngine(organ, -80, 1, a4, temperament)
                    engine.on((0, 0), 'great', note)
                    block = engine.render
                try:
                    output = np.concatenate([block(1024) for _ in range(90)])
                    self.assertTrue(np.isfinite(output).all())
                    f = estimate_pitch(output[-24000:, 0], 48000, True)
                    error = 1200*math.log2(f/expected)
                    print(f'{"preview" if preview else "offline"} {a4} {temperament}: {error:.5f} cents')
                    self.assertLess(abs(error), 1.)
                    if preview:
                        engine.release()
                    else:
                        engine.all_off()
                    for _ in range(48):     # a jet-drive pipe rings for up to 0.7 s
                        self.assertTrue(np.isfinite(block(1024)).all())
                    self.assertFalse(engine.tail if preview else engine.tails)
                finally:
                    if not preview:
                        engine.close()

if __name__ == '__main__':
    unittest.main()
