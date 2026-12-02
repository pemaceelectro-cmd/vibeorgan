"""Le worker de calibration ne requiert aucun serveur graphique."""
import pathlib
import sys
import threading
import unittest
from queue import Queue

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from calibration_worker import run_calibration


class CalibrationWorkerTests(unittest.TestCase):
    def test_progress_and_result(self):
        class Model:
            @staticmethod
            def calibrate_pipe(bank, notes, progress, cancelled, **options):
                assert not cancelled()
                assert options['frequency_multiplier'] == 2
                progress(0, len(notes), 'note')
                return bank, notes

        messages, cancel = Queue(), threading.Event()
        worker = threading.Thread(target=run_calibration,
                                  args=(Model, [1], [60], messages, cancel),
                                  kwargs=dict(full=False, single=True, subset=False,
                                              frequency_multiplier=2))
        worker.start()
        worker.join(timeout=2)
        self.assertFalse(worker.is_alive())
        self.assertEqual(messages.get_nowait(), ('progress', 0, 1, 'note'))
        self.assertEqual(messages.get_nowait(), ('done', ([1], [60])))

    def test_cancellation_and_error(self):
        class Model:
            @staticmethod
            def calibrate_pipe(bank, notes, progress, cancelled, **options):
                assert cancelled()
                raise RuntimeError('cancelled')

        messages, cancel = Queue(), threading.Event()
        cancel.set()
        run_calibration(Model, [], [], messages, cancel, full=False, single=False,
                        subset=False, frequency_multiplier=1)
        self.assertEqual(messages.get_nowait(), ('error', 'cancelled'))
