import sys, tempfile, pathlib, wave, unittest, os
from unittest.mock import patch
from types import SimpleNamespace
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
import vibeorgan_midi_offline as m
from division_wind import DivisionWind
from offline_kernels import pcm24
import mido, numpy as np
class Tests(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.p = pathlib.Path(self.tmp.name)
        mid = mido.MidiFile()
        t = mid.add_track()
        t.append(mido.Message('note_on', note=48, velocity=90))
        t.append(mido.MetaMessage('set_tempo', tempo=600000, time=240))
        t.append(mido.Message('note_off', note=48, time=240))
        mid.save(self.p/'a.mid')
        self.s = m.MidiScore(self.p/'a.mid')
    def tearDown(self):
        self.tmp.cleanup()
    def test_tempo(self):
        self.assertAlmostEqual(self.s.duration, .55)
        self.assertAlmostEqual(self.s.seconds(360), .4)
        self.s.tempo_map[0] = 1000000
        self.s.rebuild()
        self.assertAlmostEqual(self.s.duration, .8)
    def test_wind_partition(self):
        for settings in ({'great': (5., .2)}, {'great': (5., 0.)}):
            whole, parts = DivisionWind(('great',)), DivisionWind(('great',))
            a = whole.block(1024, settings)['great']
            b = [parts.block(n, settings)['great'] for n in (333, 691)]
            if settings['great'][1]:
                np.testing.assert_array_equal(a, np.concatenate(b))
            else:
                self.assertEqual((a, b), (None, [None, None]))
            np.testing.assert_array_equal(whole.tremulants['great'], parts.tremulants['great'])
    def test_pcm(self):
        np.testing.assert_array_equal(pcm24(np.array([-1., 0., 1.]), 1., np.zeros(3)), [0, 0, 128, 0, 0, 0, 255, 255, 127])
    def test_channel_stop_preserves_new_attack(self):
        organ = SimpleNamespace(wind_supply=None, encode=lambda: {})
        for controller in (120, 123):
            for old_end in (300, 450):
                with self.subTest(controller=controller, old_end=old_end):
                    self.s.notes = [[0, 0, 48, 0, old_end, 90], [0, 0, 48, 200, 400, 90]]
                    self.s.other = [[0, 100, mido.Message(
                        'control_change', control=controller).dict()]]
                    self.s.tempo_map = {0: 500000}
                    self.s.rebuild()
                    engine = SimpleNamespace(keys={}, started=0, max_pipes=0, missing=0)
                    engine.on = lambda key, division, note: engine.keys.update({key: note})
                    engine.off = engine.keys.pop
                    engine.all_off = engine.keys.clear
                    engine.close = lambda: None
                    engine.render = lambda n: np.full((n, 2), len(engine.keys))
                    chunks = []
                    with patch('midi_render.validate_routing'), patch(
                        'midi_render.Organ.decode', return_value=organ
                    ), patch('native_engine.requested', return_value=False), patch(
                        'midi_render.OfflineEngine', return_value=engine
                    ):
                        m.render(self.s, organ, {(0, 0): 'pedal'}, tail=0, sink=chunks.append)
                    audio = np.concatenate(chunks)[:, 0]
                    expected = np.zeros_like(audio)
                    expected[:5000] = 1
                    expected[10000:20000] = 1
                    np.testing.assert_array_equal(audio, expected)
    def test_project_and_render(self):
        path = os.environ.get('ORGAN_TEST_FILE')
        if not path:
            self.skipTest('Set ORGAN_TEST_FILE to a V31 organ')
        org = m.Organ.load(path)
        idx = [i for i, e in enumerate(org.registration) if e.stop.division_id == 'pedal']
        self.assertTrue(idx)
        for i, e in enumerate(org.registration):
            e.enabled = i == idx[0]
        self.s.automation[120] = {'stops': idx, 'couplers': [], 'trem': {'pedal': [5, .2]}}
        self.s.rebuild()
        routes = {(0, 0): 'pedal'}
        m.save_project(self.p/'a.midi.json', self.s, org, routes, {})
        s, o, r, _ = m.load_project(self.p/'a.midi.json')
        self.assertEqual(s.encode(), self.s.encode())
        self.assertEqual(r, routes)
        before = o.encode()
        res = m.export_wav(self.p/'a.wav', s, o, r, tail=.1, wet_db=-6)
        self.assertGreater(res['peak'], 0)
        self.assertEqual(before, o.encode())
        self.assertEqual(res['frames'], 31200)
        with wave.open(str(self.p/'a.wav')) as w:
            self.assertEqual((w.getframerate(), w.getsampwidth(), w.getnchannels(), w.getnframes()), (48000, 3, 2, 31200))
        with self.assertRaises(InterruptedError):
            m.export_wav(self.p/'a.wav', s, o, r, cancel=lambda:True)
        with self.assertRaises(ValueError):
            m.render(s, o, r, start=100, length=10, tail=.1, sink=lambda _:None)
        s.automation[120]['stops'] = [999]
        s.rebuild()
        with self.assertRaises(ValueError):
            m.validate_routing(s, o, r)
    def test_coupled_reed(self):
        path = os.environ.get('ORGAN_TEST_FILE') or str(
            pathlib.Path(__file__).resolve().parents[2] / 'examples' / 'organs' /
            '02 French Symphonic - 1880 - Three manuals.organ.json')
        o = m.Organ.load(path)
        for e in o.registration:
            e.enabled = e.stop.name in ('Montre 8', 'Basson-Hautbois 8')
        o.set_couplers([('great', 'swell')])
        a = m.OfflineEngine(o, -6)
        a.on((0, 0, 60), 'great', 60)
        a.on((1, 0, 60), 'swell', 60)
        self.assertEqual(a.started, 2)
        self.assertEqual(len(a.refs), 2)
        a.change({'trem': {'swell': [5, .2]}})
        x = a.render(1024)
        self.assertTrue(np.isfinite(x).all())
        self.assertGreater(a.trem_state['swell'][2], 0)
        self.assertEqual(a.trem_state['great'][2], 0)
        a.off((0, 0, 60))
        self.assertEqual(len(a.active), 1)
        a.off((1, 0, 60))
        self.assertFalse(a.active)
        a.render(1024)
if __name__ == '__main__':
    unittest.main()
