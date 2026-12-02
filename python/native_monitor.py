"""Native zone monitor and external voice mixing."""
import numpy as np

from native_abi import DP, MixVoice
from native_organ import NativeEngine


class NativeZoneBus:
    """External mono/Mid-Side monitoring through the same C++ FDN as the organ.

    Control thread publishes wet as an immutable scalar; audio thread owns DSP.
    No organ pipes are instantiated for this acoustic-only engine.
    """
    def __init__(self, sr, layout, keys, live_stereo=False):
        from organ_model import Organ
        if sr != 48000:
            raise ValueError('Native monitor requires the calibrated 48 kHz rate')
        self.layout = layout.validate()
        self.sr = sr
        self.engine = NativeEngine(Organ('Preview acoustics', layout), workers=1)
        self.engines = dict.fromkeys(keys)
        self.tail_samples = int(sr*(1.4*max(layout.room.rt60_bands)+2.))
        self._wet = layout.room.wet
        self._last_wet = None
        self._input = np.empty((0, 2*len(self.engine.zones)), dtype=np.float64)
        self._output = np.empty((0,2), dtype=np.float64)

    def set_preview_wet(self, wet):
        from organ_layout import number
        self._wet = self.layout.room.wet if wet is None else number(wet, 0., 1., 'Preview wet')

    def _prepare(self, n):
        if self._last_wet != self._wet:
            self.engine.call('monitor_wet', self._wet)
            self._last_wet = self._wet
        if len(self._input) != n:
            self._input = np.empty((n, 2*len(self.engine.zones)), dtype=np.float64)
            self._output = np.empty((n,2), dtype=np.float64)
    def render_voices(self, voices, out):
        n = len(out)
        if not n:
            return out
        self._prepare(n)
        commands = (MixVoice * len(voices))(*(MixVoice(p.handle, int(gate), self.engine.zones[z], count, left,
                    g0, g1, angle) for p, gate, z, count, left, g0, g1, angle in voices))
        if not self.engine.lib.vo_pipe_mix(commands, len(voices), self._input.ctypes.data_as(DP), n, len(self.engine.zones)):
            raise RuntimeError('Native preview mixer failed')
        return self._render_monitor(out)

    def render(self, signals, out):
        n = len(out)
        if not n:
            return out
        self._prepare(n)
        self._input.fill(0.)
        for key, samples in signals.items():
            side = isinstance(key, tuple)
            zone = key[0] if side else key
            if zone not in self.engines:
                raise ValueError('Unprepared acoustic zone')
            idx = self.engine.zones[zone] + (len(self.engine.zones) if side else 0)
            self._input[:, idx] = samples
        return self._render_monitor(out)

    def _render_monitor(self, out):
        self.engine.monitor(self._input, self._output)
        out[:] = self._output
        return out
