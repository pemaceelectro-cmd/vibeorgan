"""Compiled organ engine and external source monitor."""
import json
import os
from pathlib import Path
import tempfile

import numpy as np

from native_abi import DP, FP, NativeHandle, library, _error


class NativeEngine(NativeHandle):
    """Own a compiled organ engine and its block-render buffers."""

    close_function = 'vo_close'

    def __init__(self, organ, rate=48000, workers=None):
        self.handle = None
        self.lib = library()
        if workers is None:
            workers = max(1, min(8, int(os.environ.get('VIBEORGAN_RT_THREADS', '1'))))
        with tempfile.TemporaryDirectory(prefix='vibeorgan-') as tmp:
            path = Path(tmp) / 'instrument.organ.json'
            path.write_text(json.dumps(organ.encode(), ensure_ascii=False, allow_nan=False),
                            encoding='utf-8')
            self.handle = self.lib.vo_open(str(path).encode('utf-8'), rate, workers)
        if not self.handle:
            raise _error(self.lib)
        self.divisions = self._name_index('divisions', 'division_name')
        self.zones = self._name_index('zones', 'zone_name')

    def _name_index(self, count_function, name_function):
        return {self.call(name_function, i).decode(): i
                for i in range(self.call(count_function))}

    def monitor(self, sources, output):
        n = len(sources)
        if (sources.shape != (n, 2 * len(self.zones)) or sources.dtype != np.float64
                or not sources.flags.c_contiguous):
            raise ValueError('Invalid native acoustic source buffer')
        if (output.shape != (n, 2) or output.dtype != np.float64
                or not output.flags.c_contiguous):
            raise ValueError('Invalid native acoustic output buffer')
        if not self.call('monitor_render', sources.ctypes.data_as(DP),
                         output.ctypes.data_as(DP), n, sources.shape[1]):
            raise RuntimeError('Native acoustic render failed')
        return output

    def set_late_network(self, network):
        """0 = one feedback delay network, 1 = two coupled volumes. The previous network decays freely."""
        if not self.call('late_network', int(network)):
            raise ValueError('Late network must be 0 (single) or 1 (coupled)')

    def set_balance(self, direct_db=0., early_db=0., late_db=0.):
        """Live trims in dB on top of the document gains (-80 = off, at most +12)."""
        self.call('balance', float(direct_db), float(early_db), float(late_db))

    def call(self, name, *args):
        if not self.handle:
            raise RuntimeError('Native engine is closed')
        return getattr(self.lib, 'vo_' + name)(self.handle, *args)

    def render(self, n):
        if n < 0:
            raise ValueError('Negative render length')
        if getattr(self, '_frames', None) != n:
            self._frames = n
            self._left = np.empty(n, dtype=np.float32)
            self._right = np.empty(n, dtype=np.float32)
        l, r = self._left, self._right
        if not self.call('render', l.ctypes.data_as(FP), r.ctypes.data_as(FP), n):
            raise RuntimeError('Native render failed')
        return np.column_stack((l, r)).astype(np.float64)
