"""Focused tests for the factored library, analysis and native resource owner."""
import pathlib
import sys
import unittest
from unittest.mock import Mock

import numpy as np

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parents[1]))
from native_abi import NativeHandle
from voice_library import VoiceLibrary
from voice_scope import stable_pitch, waveform_window


class TestMaintenanceRefactor(unittest.TestCase):
    def test_library_tracks_independent_snapshots(self):
        library = VoiceLibrary()
        key = ('flue', 'Principal')
        baseline = library.factory[key].copy()
        self.assertFalse(library.has_unsaved())
        library.banks[key][69, 0] += .1
        self.assertTrue(library.has_unsaved(key))
        np.testing.assert_array_equal(library.factory[key], baseline)
        library.mark_saved(key)
        self.assertFalse(library.has_unsaved(key))
        library.references[key].add(68)
        self.assertTrue(library.has_unsaved(key))
        library.mark_saved(key)
        library.multipliers[key] *= 2
        self.assertTrue(library.has_unsaved(key))
        imported = ('flue', 'New voice')
        library.prepare_import(imported, baseline, {60, 72}, 2.)
        self.assertTrue(library.has_unsaved(imported))
        library.replace(imported, baseline.copy(), {60, 72}, 2.)
        library.mark_saved(imported)
        self.assertFalse(library.has_unsaved(imported))

    def test_analysis_rejects_unstable_pitch(self):
        signal = np.sin(2 * np.pi * 440 * np.arange(16384) / 48000)
        estimate = Mock(side_effect=[440., 450.])
        self.assertIsNone(stable_pitch(signal, .5, 440., estimate))
        estimate = Mock(side_effect=[440., 440.1, 440.05])
        self.assertEqual(stable_pitch(signal, .5, 440., estimate), 440.05)
        f, locked, start, span = waveform_window(signal, 440., 440.)
        self.assertTrue(locked)
        self.assertEqual(f, 440.)
        self.assertAlmostEqual(span, 3 * 48000 / 440)
        self.assertGreaterEqual(start, 0)
        self.assertLess(start + span, len(signal))
        self.assertFalse(waveform_window(signal, None, 440.)[1])

    def test_native_handle_is_released_once(self):
        class Resource(NativeHandle):
            close_function = 'release'

        resource = Resource()
        resource.handle = 123
        resource.lib = Mock()
        with resource:
            self.assertEqual(resource.handle, 123)
        resource.close()
        resource.lib.release.assert_called_once_with(123)
        self.assertIsNone(resource.handle)


if __name__ == '__main__':
    unittest.main()
