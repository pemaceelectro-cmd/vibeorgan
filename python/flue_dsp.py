import math
from fast_tanh import fast_tanh
from functools import lru_cache
from dsp_workspace import DSPWorkspace
from pitch import validate_frequency, sounding_freq, check_voice_multiplier, validate_midi_note
import numpy as np
from scipy.signal import butter, sosfilt, iirpeak
from numba import njit

from fractional_delay import delay_coefficients, set_delay
from flue_kernels import filter_tick, adsr_tick

# Jet instability tilt per unit of jet length in periods (PipeModel.h JetTiltScale).
JET_TILT_SCALE = 10.
# Stopped pipes: band-pass at the twelfth (PipeModel.h JetStoppedScale, JetStoppedQ).
JET_STOPPED_SCALE, JET_STOPPED_Q = 15., 4.
# Cents per 1 % of pressure given by the full jet law, delay ~ 1/sqrt(p) (PipeModel.h read).
WIND_PITCH_CENTS = 2.1
CHIFF_FIELDS = ('chiff_db', 'chiff_periods', 'chiff_spread_db', 'chiff_bass')
from pipe_geometry import BoreRadiation, bore_effects
from harmonic_voicing import HarmonicVoicing, VOICING_PARAMS, formant_of
from jet_drive import JetPipe, uses_jet
from pipe_runtime import PipeRuntime, release_limits

# Five-point Lagrange interpolation; positions[index] is the next write location.
@njit(cache=True, inline='always')
def delay_tick_prepared(buffer, positions, index, x, k, c):
    mask = len(buffer)-1
    pos = positions[index]
    buffer[pos] = x
    y = 0.0
    for i in range(5):
        y += c[i]*buffer[(pos-k-i)&mask]
    positions[index] = (pos+1)&mask
    return y

def oversampling_factor(freq, sr=48000.):
    scaled = freq * 48000. / sr
    return 1 if scaled <= 2000. else 4 if scaled <= 7000. else 8 if scaled <= 12544. else 16


def delay_bounds(freq, size, sr=48000.):
    factor = oversampling_factor(freq, sr)
    return 2. / factor, (size-5.) / factor

@njit(cache=True, inline='always')
def pipe_period_samples(sr, freq, closed):
    return sr / (max(1.0, freq) * (2.0 if closed >= .5 else 1.0))

@njit(cache=True, inline='always')
def pipe_delays(sr, freq, closed, length_ratio, length_offset, jet_ratio, jet_offset, size):
    p = pipe_period_samples(sr, freq, closed)
    return (min(max(p * length_ratio + length_offset * sr / 1000., 2.), size-5.),
            min(max(p * jet_ratio + jet_offset * sr / 1000., 2.), size-5.))

# Numba Jet Drive kernel: out and noise run at internal sample rate sr.
# buffers/positions/env/z/feedback states survive calls.
# wind_factors runs at output rate (index n//factor).
@njit(cache=True, nogil=True)
def process_block(out, noise, sr, freq, gate, pressure, jet_ratio,
                  drive, boost, level, length_ratio, length_offset, noise_attack, noise_sustain, wind_attack, wind_release, jet_bias, jet_offset, wind_sustain, wind_decay, chiff_attack, chiff_decay, chiff_release, feedback_scale, excitation_scale, closed, buffers, positions, env, b, a, z, feedback, wind_factors=None, factor=1, wind_pitch=0.):
    f = max(1.0, freq)
    p = 1000.0/f
    wa = min(30.0, max(3.0, p*2))*0.001 * wind_attack
    wd = min(60.0, max(5.0, p*3))*0.001 * wind_decay
    wr = min(80.0, max(12.0, p*4))*0.001 * wind_release
    ea = min(20.0, max(2.0, p*1.5))*0.001 * chiff_attack
    er = min(50.0, max(10.0, p*2))*0.001 * chiff_release
    bore, jet = pipe_delays(sr, f, closed, length_ratio, length_offset, jet_ratio, jet_offset, buffers.shape[1])
    bk, bc = delay_coefficients(bore, buffers.shape[1])
    jk, jc = delay_coefficients(jet, buffers.shape[1])
    bias = fast_tanh(jet_bias)
    tilt_gain = (JET_STOPPED_SCALE if closed >= .5 else JET_TILT_SCALE)*jet*f/sr
    reflection = -1.0 if closed >= .5 else 1.0
    deviation = 0.
    for n in range(len(out)):
        if wind_pitch != 0. and wind_factors is not None and n % factor == 0:
            # A faster jet (higher pressure) shortens its delay and sharpens the pipe.
            change = wind_factors[n//factor] - 1.
            if change != deviation:
                deviation = change
                d = min(max(change, -.5), .5)
                jk = set_delay(jc, jet*(1. - wind_pitch*d + .5*wind_pitch*(wind_pitch+1.)*d*d),
                               buffers.shape[1])
        wind = adsr_tick(env, 0, gate, sr, wa, wd, wind_sustain, wr)
        exc = adsr_tick(env, 1, gate, sr, ea, chiff_decay, noise_sustain, er)
        breath = filter_tick(noise[n], b, a, z, 0)*noise_attack*exc*excitation_scale
        x = breath + feedback
        j = delay_tick_prepared(buffers[0], positions, 0, x, jk, jc)
        # Jet instability (sources/windows/VibeOrganPlugins/src/dsp/PipeModel.h): while the wind
        # is above its held level the faster jet favours the next mode.
        tilt = filter_tick(j, b, a, z, 6)
        if gate and env[0, 1] < 3 and wind > wind_sustain and wind_sustain > 0:
            j += tilt_gain*(math.sqrt(wind/wind_sustain) - 1.)*tilt
        j = filter_tick((fast_tanh(drive*j + jet_bias) - bias), b, a, z, 2)
        y = delay_tick_prepared(buffers[1], positions, 1, j, bk, bc)
        raw_feedback = reflection*filter_tick(y, b, a, z, 1)*boost*pressure*(1. if wind_factors is None else wind_factors[n//factor])*wind*feedback_scale
        # Open pipes: the fundamental pressure mode provides selective jet
        # feedback. Keep the unfiltered return as the radiation source so the
        # nonlinear excitation still contributes upper partials.
        if closed < .5:
            feedback = .10*raw_feedback + .90*filter_tick(raw_feedback, b, a, z, 5)
            radiation_source = breath + raw_feedback
        else:
            feedback = raw_feedback
            radiation_source = x
        out[n] = fast_tanh(filter_tick(filter_tick(radiation_source, b, a, z, 3), b, a, z, 4))*level
    return feedback

@lru_cache(maxsize=8192)
def filter_coefficients(order, cutoff, kind, sr):
    return butter(order, cutoff, btype=kind, fs=sr)


# Flue pipe preparation and rendering interface; the kernel above
# remains independent of the GUI.
class OrganJetDrive:
    def __init__(self, sr=48000, freq=440.0, seed=None, compact=False):
        validate_frequency(freq, sr)
        self.sr, self.freq = sr, freq
        self.gate = False
        self.closed = 0.0
        self.lengthRatio = 1.0
        self.lengthOffset = 0.0  # Additive offset in milliseconds
        self.pressure, self.jetRatio, self.lossRatio = 0.6, 0.42, 1.3
        self.excCutoff, self.driveAmt, self.loopBoost, self.outputLevel = 1000., 1.8, 6., 0.5
        self.noiseAttack, self.noiseSustain = .8, .15
        self.windAttack, self.windRelease = 1., 1.
        self.jetBias, self.jetOffset = 0., 0.
        self.feedbackHighpassRatio = .1
        self.windSustain, self.windDecay = .85, 1.
        self.chiffAttack, self.chiffDecay, self.chiffRelease = 1., .1, 1.
        self.feedbackScale, self.excitationScale = .33, .33
        self.outputHighpass = 20.
        self.lossMaxCutoff = 4000.
        self.radiationCutoff = 6000.
        self.boreDiameter, self.boreTaper = 25., 1.
        self.geometry = BoreRadiation()
        self.voicing = HarmonicVoicing()
        # Voice character, with the register and note of the fixed chiff spread. With
        # jet_drive = 1 the physical jet (jet_drive.py) replaces the loop above.
        self.character, self.register, self.pipe_note = {}, None, 0
        self.formant = ()
        self.runtime = PipeRuntime()
        self.jet = JetPipe(compact)
        for parameter, _, _, _, _, default in VOICING_PARAMS:
            setattr(self, parameter, default)
        self.rng = np.random.default_rng(seed)
        self.workspace = DSPWorkspace()
        size = 1 << max(14, (math.ceil(sr/2*10 + sr*.125)+8).bit_length())
        self.max_delay_capacity = size
        self.buffers = np.zeros((2, 16 if compact else size))
        self.positions = np.zeros(2, dtype=np.int64)
        self.env = np.zeros((2, 4))
        self.b = np.zeros((7, 3))
        self.a = np.zeros((7, 3))
        self.z = np.zeros((7, 2))
        self.feedback = 0.0
        self.last_cutoffs = None
        self._bore_key = None
        self._bore_effects = None
        self._chiff_key = self._chiff = None
        self.factor = 1
        self.dsp_sr = sr
        self.decimator = None
        self.decimator_state = None
        self._filter(2, 2, 20., 'highpass')
        self._filter(3, 2, 20., 'highpass')
        self._filter(4, 1, 6000., 'lowpass')
        self.set_register("Principal")
        self._update_filters()

    def _filter(self, i, order, cutoff, kind):
        b, a = filter_coefficients(order, min(max(cutoff, 1.), .499*self.dsp_sr), kind, self.dsp_sr)
        self.b[i, :] = 0.
        self.a[i, :] = 0.
        self.b[i, :len(b)] = b
        self.a[i, :len(a)] = a

    def _update_filters(self):
        factor = oversampling_factor(self.freq, self.sr)
        if factor != self.factor:
            self.factor = factor
            self.dsp_sr = self.sr * factor
            self.last_cutoffs = None
            self.reset_state()
            self.decimator = butter(8, .45*self.sr, fs=self.dsp_sr, output='sos') if factor > 1 else None
            self.decimator_state = np.zeros((len(self.decimator), 2)) if factor > 1 else None
        floor = min(20., max(1., .625*self.freq))
        cuts = (self.excCutoff, min(self.lossMaxCutoff, max(1., self.freq)*self.lossRatio),
                max(floor, self.freq * self.feedbackHighpassRatio), self.radiationCutoff, self.outputHighpass, self.freq, self.boreDiameter, self.boreTaper,
                self.closed >= .5, self.character.get('fundamental_lock', 1.))
        if self.last_cutoffs is None or cuts[0] != self.last_cutoffs[0]:
            self._filter(0, 1, cuts[0], 'lowpass')
        if self.last_cutoffs is None or cuts[1] != self.last_cutoffs[1]:
            self._filter(1, 2, cuts[1], 'lowpass')
        if self.last_cutoffs is None or cuts[2] != self.last_cutoffs[2]:
            self._filter(2, 2, cuts[2], 'highpass')
        if self.last_cutoffs is None or cuts[3] != self.last_cutoffs[3]:
            self._filter(4, 1, cuts[3], 'lowpass')
        if self.last_cutoffs is None or cuts[4] != self.last_cutoffs[4]:
            self._filter(3, 2, cuts[4], 'highpass')
        if self.last_cutoffs is None or cuts[5:] != self.last_cutoffs[5:]:
            # Geometric resonance selectivity. ka at the inlet and taper
            # moderate the Q; the peak filter is unity at nominal pitch.
            ka = 2*math.pi*self.freq*self.boreDiameter*.0005/343.
            q = max(1.8, min(4., 3.8/(1+2*ka+.4*abs(math.log(self.boreTaper)))))
            self.b[5], self.a[5] = iirpeak(self.freq, q, fs=self.dsp_sr)
            # Fundamental lock m: (1 - m) + m * peak. Below 1 the upper modes are freer.
            if cuts[-1] != 1.:
                self.b[5] = (1. - cuts[-1])*self.a[5] + cuts[-1]*self.b[5]
            # Jet instability tilt: RBJ high-pass, Q 1/sqrt(2), at 1.5 f.
            w0 = 2*math.pi*min(1.5*self.freq, .45*self.dsp_sr)/self.dsp_sr
            alpha, c = math.sin(w0)/math.sqrt(2.), math.cos(w0)
            a0 = 1 + alpha
            self.b[6] = ((1+c)/2/a0, -(1+c)/a0, (1+c)/2/a0)
            self.a[6] = (1., -2*c/a0, (1-alpha)/a0)
            if self.closed >= .5:
                # Stopped pipes: band-pass at the twelfth, zero phase at its centre.
                w3 = 2*math.pi*min(3*self.freq, .45*self.dsp_sr)/self.dsp_sr
                al, c3 = math.sin(w3)/(2*JET_STOPPED_Q), math.cos(w3)
                self.b[6] = (al/(1+al), 0., -al/(1+al))
                self.a[6] = (1., -2*c3/(1+al), (1-al)/(1+al))
        self.last_cutoffs = cuts

    def reset_state(self):
        self.buffers.fill(0.)
        self.positions.fill(0)
        self.env.fill(0.)
        self.z.fill(0.)
        self.feedback = 0.
        self.geometry.reset()
        self.voicing.reset()
        self.jet.reset()
        self.runtime.reset()
        if self.decimator_state is not None:
            self.decimator_state.fill(0.)

    def set_register(self, name):
        from preset_catalog import FLUE_REGISTERS
        for parameter, _, _, _, _, default in VOICING_PARAMS:
            setattr(self, parameter, default)
        for key, value in FLUE_REGISTERS[name].items():
            setattr(self, key, float(value))
        self.reset_state()

    def note_on(self, midi_note, velocity=1., frequency_multiplier=1.):
        midi_note = validate_midi_note(midi_note)
        target = validate_frequency(sounding_freq(midi_note, check_voice_multiplier(frequency_multiplier)), self.sr)
        if target != self.freq or not self.gate:
            self.reset_state()
        self.freq = target
        self.gate = True

    def note_off(self):
        self.gate = False

    def process(self, n):
        out = np.empty(n, dtype=np.float64)
        return self.process_into(out)

    def process_into(self, out, wind_factors=None):
        validate_frequency(self.freq, self.sr)
        self._update_filters()
        if self.runtime.restarts(self.gate):
            self.reset_state()
        if uses_jet(self):
            return self._process_jet(out, wind_factors)
        self.runtime.begin(self.gate, self._release_limits(), self.rng,
                           self.character.get('wander_depth', 0.) > 0)
        wind_factors = self.runtime.wind(self.character, self.sr, len(out), wind_factors)
        chiff_key = (self.noiseAttack, self.noiseSustain, self.chiffDecay, self.freq,
                     *(self.character.get(k, 0.) for k in CHIFF_FIELDS), self.register, self.pipe_note)
        if chiff_key != self._chiff_key:
            from bank_io import chiff_shape   # bank_io imports this model
            self._chiff = chiff_shape(*chiff_key[:4], self.character, self.register, self.pipe_note)
            self._chiff_key = chiff_key
        chiff_peak, chiff_sustain, chiff_decay = self._chiff
        self.formant = formant_of(self.character)
        work, noise = self.workspace.buffers(out, self.factor, self.rng)
        key = (self.freq, self.boreDiameter, self.boreTaper, bool(self.closed), self.lengthRatio)
        if key != self._bore_key:
            self._bore_effects = bore_effects(*key)
            self._bore_key = key
        correction, attenuation, _ = self._bore_effects
        self.feedback = process_block(work, noise, float(self.dsp_sr), float(self.freq), self.gate,
            self.pressure, self.jetRatio, self.driveAmt, self.loopBoost*attenuation, self.outputLevel,
            self.lengthRatio, self.lengthOffset+correction, chiff_peak, chiff_sustain, self.windAttack, self.windRelease, self.jetBias, self.jetOffset, self.windSustain, self.windDecay, self.chiffAttack, chiff_decay, self.chiffRelease, self.feedbackScale, self.excitationScale, float(self.closed), self.buffers, self.positions, self.env, self.b, self.a, self.z, self.feedback, wind_factors, self.factor,
            .5*self.character.get('wind_pitch_cents', 0.)/WIND_PITCH_CENTS)
        if self.factor > 1 and len(out):
            filtered, self.decimator_state = sosfilt(self.decimator, work, zi=self.decimator_state)
            out[:] = filtered[self.factor-1::self.factor]
        self.geometry.process(out, self.sr, self.freq, self.boreDiameter, self.boreTaper, bool(self.closed), self.lengthRatio)
        self.voicing.process(out, self)
        self.runtime.finish(out, self.sr)
        return out

    def _release_limits(self):
        period = 1000./self.freq
        return release_limits(max(
            min(80., max(12., period*4))*.001*self.windRelease,
            min(50., max(10., period*2))*.001*self.chiffRelease, 1./self.dsp_sr), self.sr)

    def _process_jet(self, out, wind_factors):
        work = out if self.factor == 1 else self.workspace.oversampled(len(out)*self.factor)
        level = self.jet.synthesize(self, work, len(out), wind_factors)
        if self.factor > 1 and len(out):
            filtered, self.decimator_state = sosfilt(self.decimator, work, zi=self.decimator_state)
            out[:] = filtered[self.factor-1::self.factor]
        out *= level
        self.formant = formant_of(self.character)
        self.geometry.process(out, self.sr, self.freq, self.boreDiameter, self.boreTaper, bool(self.closed), self.lengthRatio)
        self.voicing.process(out, self)
        self.runtime.finish(out, self.sr)
        return out

    @property
    def release_samples(self):
        """Longest release of the pipe; runtime.finished tells when it is silent earlier."""
        if uses_jet(self):
            self._update_filters()
            return self.jet.prepare(self).limits[1]
        return self._release_limits()[1]

    def process_sample(self):
        return float(self.process(1)[0])

    def warmup(self):
        self.process(0)

