"""Reduced-order beating-reed organ pipe, with a coupled acoustic resonator.
All quantities except time, frequency and delays are normalized. This is a
phenomenological aeroelastic model, not a calibrated fluid-structure solver.
"""
import math
from fast_tanh import fast_tanh
from dsp_workspace import DSPWorkspace
from pitch import validate_frequency, sounding_freq, check_voice_multiplier, validate_midi_note

DSP_API_VERSION = 6  # Resonator delay offset is in milliseconds.
import numpy as np
from numba import njit
from scipy.signal import butter, sosfilt

# Attribute, label, minimum, maximum, step, default
PARAMS = [
    ('reedRatio', 'Reed frequency ratio', 0.25, 3, .001, .81),
    ('reedOffset', 'Reed tuning offset (cents)', -2400, 2400, .1, 0.),
    ('pressure', 'Wind pressure', 0, 4, .01, .8),
    ('reedDamping', 'Mechanical damping', 0.002, 1, .001, .06),
    ('aeroGain', 'Aerodynamic excitation', 0, 4, .01, .45),
    ('reedGap', 'Rest opening', 0.01, 4, .01, .65),
    ('reedStiffness', 'Nonlinear stiffness', 0, 4, .01, .08),
    ('contactStiffness', 'Beating contact stiffness', 0, 20, .01, 2.),
    ('contactDamping', 'Contact damping', 0, 5, .01, .25),
    ('lengthRatio', 'Resonator length ratio', 0.01, 6, .001, 1.),
    ('lengthOffset', 'Resonator delay offset (ms)', -62.5, 62.5, .001, 0.),
    ('reflection', 'Resonator reflection', 0, 0.99, .001, .72),
    ('lossRatio', 'Resonator loss cutoff ratio', 0.1, 24, .01, 4.),
    ('coupling', 'Acoustic feedback to reed', 0, 1, .001, .06),
    ('flowGain', 'Airflow gain', 0, 4, .01, .7),
    ('noiseLevel', 'Turbulence level', 0, 0.6, .001, .015),
    ('windAttack', 'Wind attack (seconds)', 0.0005, 2, .001, .035),
    ('windRelease', 'Wind release (seconds)', 0.001, 1, .001, .025),
    ('radiationCutoff', 'Radiation low-pass (Hz)', 50, 24000, 10, 7000.),
    ('directMix', 'Direct reed / resonator mix', 0, 1, .01, .35),
    ('outputLevel', 'Output level', 0, 4, .01, .5),
]

from fractional_delay import delay_coefficients
from pipe_geometry import GEOMETRY_PARAMS, BoreRadiation, bore_effects
PARAMS += GEOMETRY_PARAMS + [('reedCurvature', 'Reed curvature (relative)', 0., 1., .01, .5)]
from harmonic_voicing import HarmonicVoicing, VOICING_PARAMS, formant_of
from pipe_runtime import PipeRuntime, release_limits
MECHANICAL_PARAMS = tuple(PARAMS)
PARAMS += list(VOICING_PARAMS)

def oversampling_factor(freq, sr=48000):
    # Constant acoustic sample rate across keys avoids discrete changes in
    # reed mechanics, resonator phase and radiation at oversampling thresholds.
    return 4


def resonator_delay(sr, freq, length, offset, size):
    raw = sr/freq*length + offset*sr/1000.
    return raw, min(size-5., max(3., raw))

# Normalised mechanical oscillator: state = x, v, wind, filtered feedback, DC,
# radiation, release gain. The 24 parameters p follow MECHANICAL_PARAMS.
# Substep h uses time normalised by reed angular frequency.
@njit(cache=True, nogil=True)
def process_block(out, noise, sr, freq, gate, p, buf, pos, state, wind_factors=None, factor=1):
    ratio, cents, pressure, damping, aero, gap, stiffness, contact, contact_damp, length, offset, reflection, loss, coupling, flow_gain, noise_level, attack, release, radiation, direct, level, diameter, taper, curvature = p
    reed_freq = freq*ratio*2.**(cents/1200.)
    # Adaptive mechanical substeps; normalized velocity dx/d(omega*t).
    substeps = max(4, int(math.ceil(2*math.pi*reed_freq/sr * math.sqrt(1+contact+12*stiffness)/.12)))
    h = 2*math.pi*reed_freq/(substeps*sr)
    delay = min(len(buf)-5., max(3., sr/freq*length+offset*sr/1000.))
    k, coeff = delay_coefficients(delay, len(buf))
    mask = len(buf)-1
    loss_a = 1-math.exp(-2*math.pi*min(.45*sr, freq*loss)/sr)
    rad_a = 1-math.exp(-2*math.pi*min(.45*sr, radiation)/sr)
    dc_a = 1-math.exp(-2*math.pi*min(12., .25*freq)/sr)
    wind_a = 1-math.exp(-1/(sr*(attack if gate else max(.001, release/5.))))
    release_step = 1. / max(1., sr * min(1., max(.001, release)))
    x, v, wind, lp, dc, rad, release_gain = state
    if not gate and release_gain <= 0.:
        out[:] = 0.
        return pos
    for n in range(len(out)):
        wind += wind_a*((pressure*(1. if wind_factors is None else wind_factors[n//factor]) if gate else 0.)-wind)
        back = 0.
        for i in range(5):
            back += coeff[i]*buf[(pos-k-i)&mask]
        lp += loss_a*(back-lp)
        acoustic = fast_tanh(lp)
        # Wind supplies negative damping; nonlinear damping limits amplitude.
        for j in range(substeps):
            penetration = max(0., x-gap)
            acc = -x-stiffness*x*x*x + (aero*wind*(1-x*x)-damping)*v
            acc += (.06+.04*curvature)*wind - coupling*acoustic - contact*penetration
            if penetration > 0.:
                acc -= contact_damp*v
            acc += noise[n]*noise_level*wind
            v += h*acc
            x += h*v
        if not math.isfinite(x) or not math.isfinite(v) or abs(x) > 20. or abs(v) > 100.:
            out[n:] = 0.
            buf[:] = 0.
            state[:] = 0.
            state[0] = .001
            return 0
        opening = max(0., gap-x)
        opening *= 1 + .12*(curvature-.5)*min(1., opening)
        delta_p = max(0., wind-coupling*acoustic)
        flow = flow_gain*opening*math.sqrt(delta_p)
        flow += noise_level*noise[n]*wind*min(1., opening)
        dc += dc_a*(flow-dc)
        source = flow-dc
        buf[pos] = source+reflection*lp
        pos = (pos+1)&mask
        rad += rad_a*(direct*source+(1-direct)*lp-rad)
        # A finite, smooth release silences the dry pipe, not the reverb.
        if gate:
            release_gain = min(1., release_gain + 1./max(1., .003*sr))
        else:
            release_gain = max(0., release_gain-release_step)
        fade = release_gain * release_gain * (3.-2.*release_gain)
        out[n] = level*fast_tanh(rad)*fade
        if not gate and release_gain <= 1e-12:
            out[n:] = 0.
            buf[:] = 0.
            state[:] = 0.
            state[0] = .001
            return 0
    state[:] = x, v, wind, lp, dc, rad, release_gain
    return pos

# Reed pipe preparation object. Do not reset its state between blocks.
class OrganReed:
    def __init__(self, sr=48000, freq=440., seed=None, compact=False):
        if not math.isfinite(sr) or sr < 8000:
            raise ValueError('Invalid sample rate')
        validate_frequency(freq, sr)
        self.sr = float(sr)
        self.freq = float(freq)
        self.gate = False
        for name, _, _, _, _, default in PARAMS:
            setattr(self, name, default)
        self.geometry = BoreRadiation()
        self.voicing = HarmonicVoicing(tail=True)
        # Voice character: its fixed formant follows the H2-H8 trims (HarmonicVoicing).
        self.character = {}
        self.formant = ()
        self.runtime = PipeRuntime()
        self.rng = np.random.default_rng(seed)
        self.workspace = DSPWorkspace()
        self._mechanical_key = None
        self._mechanical_vector = None
        self.max_delay_capacity = 1 << max(14, (math.ceil(self.sr*6/2 + self.sr*.0625*8)+8).bit_length())
        self.buffer = np.zeros(16 if compact else self.max_delay_capacity)
        self.pos = 0
        self.state = np.zeros(7)
        self.state[0] = .001
        self.factor = 1
        self.dsp_sr = self.sr
        self.decimator = None
        self.decimator_state = None
        self.last_freq = None

    def reset(self, seed=None):
        self.buffer.fill(0)
        self.pos = 0
        self.state.fill(0)
        self.state[0] = .001
        self.geometry.reset()
        self.voicing.reset()
        self.runtime.reset()
        if self.decimator_state is not None:
            self.decimator_state.fill(0.)
        if seed is not None:
            self.rng = np.random.default_rng(seed)

    reset_state = reset

    def note_on(self, midi_note, velocity=1., frequency_multiplier=1.):
        midi_note = validate_midi_note(midi_note)
        target = validate_frequency(sounding_freq(midi_note, check_voice_multiplier(frequency_multiplier)), self.sr)
        if target != self.freq or not self.gate:
            self.reset()
        self.freq = target
        self.gate = True

    def note_off(self):
        self.gate = False

    def process_into(self, out, wind_factors=None):
        f = float(self.freq)
        validate_frequency(f, self.sr)
        values = tuple(getattr(self, s[0]) for s in MECHANICAL_PARAMS)
        key = (f, self.boreDiameter, self.boreTaper, values)
        if key != self._mechanical_key:
            p = np.array(values, dtype=np.float64)
            correction, attenuation, _ = bore_effects(f, self.boreDiameter, self.boreTaper, False, self.lengthRatio, True)
            p[10] += correction
            p[11] *= attenuation
            self._mechanical_key, self._mechanical_vector = key, p
        p = self._mechanical_vector
        factor = oversampling_factor(f, self.sr)
        if factor != self.factor:
            self.factor = factor
            self.dsp_sr = self.sr*factor
            self.decimator = butter(8, .45*self.sr, fs=self.dsp_sr, output='sos') if factor > 1 else None
            self.decimator_state = np.zeros((len(self.decimator), 2)) if factor > 1 else None
            self.reset()
        if self.last_freq != f:
            self.reset()
            self.last_freq = f
        if self.runtime.restarts(self.gate):
            self.reset()
        self.runtime.begin(self.gate, self._release_limits(), self.rng,
                           self.character.get('wander_depth', 0.) > 0)
        wind_factors = self.runtime.wind(self.character, self.sr, len(out), wind_factors)
        work, noise = self.workspace.buffers(out, factor, self.rng)
        self.pos = process_block(work, noise, float(self.dsp_sr), f, bool(self.gate), p, self.buffer, self.pos, self.state, wind_factors, factor)
        if factor > 1 and len(out):
            filtered, self.decimator_state = sosfilt(self.decimator, work, zi=self.decimator_state)
            out[:] = filtered[factor-1::factor]
        self.geometry.process(out, self.sr, f, self.boreDiameter, self.boreTaper, False, self.lengthRatio, True)
        self.formant = formant_of(self.character)
        self.voicing.process(out, self)
        self.runtime.finish(out, self.sr)
        return out

    def _release_limits(self):
        return release_limits(max(min(1., max(.001, self.windRelease)),
                                  1./(self.sr*oversampling_factor(self.freq, self.sr))), self.sr)

    @property
    def release_samples(self):
        """Longest release of the pipe; runtime.finished tells when it is silent earlier."""
        return self._release_limits()[1]

    def process(self, n):
        return self.process_into(np.empty(n, dtype=np.float64))
    def process_sample(self):
        return float(self.process(1)[0])
    def warmup(self):
        self.process(0)
