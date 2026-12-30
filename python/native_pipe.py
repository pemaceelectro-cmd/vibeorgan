"""Native single-pipe rendering used by editors and calibration."""
import numpy as np

from native_abi import DP, NativeHandle, library, _error

# Value order of vo_pipe_open_character (OrganDocument.h); defaults are a bypass.
CHARACTER_ORDER = (('formant_hz', 0.), ('formant_slope', 0.), ('formant_gain_db', 0.),
                   ('formant_q', 4.), ('wander_depth', 0.), ('wander_rate_hz', 1.5),
                   ('wind_sensitivity', 1.), ('wind_pitch_cents', 0.), ('chiff_db', 0.),
                   ('chiff_periods', 0.), ('chiff_spread_db', 0.),
                   ('fundamental_lock', 1.), ('jet_drive', 0.), ('jet_height', .35),
                   ('cut_up', .7), ('labium_offset', .1), ('jet_convection', .5),
                   ('jet_growth', .3), ('foot_pressure_rise', 4.), ('mouth_loss', 2.8),
                   ('turbulence', .1), ('mouth_width', .25), ('speaking_mode', 1.),
                   ('cut_up_slope', 0.), ('node_hole', 0.),
                   ('mouth_tone_periods', 0.), ('mouth_tone_db', -20.), ('mouth_tone_slope', 0.),
                   ('jet_growth_slope', 0.), ('mouth_tone_bass', 0.), ('chiff_bass', 0.))


class NativePipe(NativeHandle):
    """Fixed-parameter physical pipe. Prepare off the callback; render in blocks."""

    close_function = 'vo_pipe_close'

    def __init__(self, kind, params, frequency, seed=None, character=None):
        self.handle = None
        self.lib = library()
        if seed is None:
            seed = np.random.SeedSequence().generate_state(1)[0]
        self.seed = int(seed) & 0xffffffff
        row = np.ascontiguousarray(params, dtype=np.float64)
        if character:
            # The voice character (formant, wind wander and response) of bank_io.
            values = np.array([float(character.get(k, d)) for k, d in CHARACTER_ORDER])
            self.handle = self.lib.vo_pipe_open_character(
                kind.encode(), row.ctypes.data_as(DP), len(row), frequency, self.seed,
                values.ctypes.data_as(DP), len(values))
        else:
            self.handle = self.lib.vo_pipe_open(kind.encode(), row.ctypes.data_as(DP),
                                                len(row), frequency, self.seed)
        if not self.handle:
            raise _error(self.lib)
        self.freq = frequency
        self.gate = False
        self.sr = 48000
        self.release_samples = self.lib.vo_pipe_release_samples(self.handle)

    def reset_state(self):
        if not self.handle:
            raise RuntimeError('Native pipe is closed')
        self.lib.vo_pipe_reset(self.handle, self.seed)

    def process_into(self, out, wind_factors=None):
        if not self.handle:
            raise RuntimeError('Native pipe is closed')
        if out.dtype != np.float64 or not out.flags.c_contiguous or out.ndim != 1:
            raise ValueError('Native pipe requires contiguous float64 output')
        wind = None if wind_factors is None else np.ascontiguousarray(wind_factors, dtype=np.float64)
        if wind is not None and wind.shape != out.shape:
            raise ValueError('Invalid wind block')
        wind_ptr = None if wind is None else wind.ctypes.data_as(DP)
        if not self.lib.vo_pipe_render(self.handle, out.ctypes.data_as(DP),
                                       wind_ptr, len(out), int(self.gate)):
            raise RuntimeError('Native pipe render failed')
        return out

    def process(self, n):
        return self.process_into(np.empty(n, dtype=np.float64))

    def process_probe(self, n, wind_factors=None):
        """Render n frames and the jet-drive probe of each frame: foot pressure / P0, jet
        velocity / U0, convection delay (ms), labium deflection (eta - y0) / b, mouth
        velocity / U0 (zeros for the original loop)."""
        if not self.handle:
            raise RuntimeError('Native pipe is closed')
        out, probe = np.empty(n), np.empty((n, 5))
        wind = None if wind_factors is None else np.ascontiguousarray(wind_factors, dtype=np.float64)
        if wind is not None and wind.shape != out.shape:
            raise ValueError('Invalid wind block')
        if not self.lib.vo_pipe_render_probe(self.handle, out.ctypes.data_as(DP),
                                             probe.ctypes.data_as(DP),
                                             None if wind is None else wind.ctypes.data_as(DP),
                                             n, int(self.gate)):
            raise RuntimeError('Native pipe render failed')
        return out, probe

    def jet_coefficients(self):
        """The compiled jet-drive record (vo_pipe_jet_coefficients), or None."""
        values = np.empty(22)
        if not self.lib.vo_pipe_jet_coefficients(self.handle, values.ctypes.data_as(DP), 22):
            return None
        keys = ('fs', 'freq', 'closed', 'crossing', 'amp', 'offset', 'source', 'z', 'mass', 'loss',
                'band', 'foot', 'turbulence', 'output', 'attenuation', 'bore', 'b0', 'b1', 'b2',
                'a1', 'a2', 'chest')
        return dict(zip(keys, map(float, values)))
