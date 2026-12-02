import sys, pathlib, unittest
sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from vibeorgan_midi_offline import MidiScore, next_preview_start

class PreviewStartTests(unittest.TestCase):
    def setUp(self):
        self.score = MidiScore.decode(dict(ppq=480, tracks=['Manual', 'Muted'], notes=[[0, 0, 60, 480, 1200, 90], [1, 1, 65, 1440, 1600, 90], [0, 0, 64, 1920, 2400, 90]], other=[], automation={}, tempo_map={0: 500000, 960: 1000000}, meter_map={0: '4/4'}, end_tick=2400))
        self.routes = {(0, 0): 'great', (1, 1): None}
    def test_initial_silence(self):
        self.assertEqual(next_preview_start(self.score, self.routes, 0), .5)
    def test_exact_attack(self):
        self.assertEqual(next_preview_start(self.score, self.routes, .5), .5)
    def test_held_note_and_muted_track(self):
        self.assertEqual(next_preview_start(self.score, self.routes, .6), 3.)
    def test_tempo_factor(self):
        self.assertEqual(next_preview_start(self.score, self.routes, .3, 2), 1.5)
    def test_no_next_note(self):
        with self.assertRaises(ValueError):
            next_preview_start(self.score, self.routes, 3.01)
    def test_transpose_out_of_range(self):
        self.score.notes[0][2] = 100
        self.score.rebuild()
        self.assertEqual(next_preview_start(self.score, self.routes, 0, transpose=40), 3.)

if __name__ == '__main__':
    unittest.main()
