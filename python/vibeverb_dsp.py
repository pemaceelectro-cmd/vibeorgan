"""Spatial reverb with octave-band feedback delay networks. All lengths in metres, angles in degrees."""
from dataclasses import dataclass
from itertools import product
import math
import numpy as np
from numba import njit
from scipy import signal

C = 343.0
MIC_SPACING_LIMITS = (-5., 5.)  # signed stereo baseline, metres
PATTERNS = {'Omni': (1., 0.), 'Cardioid': (.5, .5), 'Wide cardioid': (.75, .25),
            'Supercardioid': (.37, .63), 'Hypercardioid': (.25, .75), 'Figure 8': (0., 1.)}
# Distinct, approximately coprime reference delays at 44.1 kHz.
DELAYS = np.array([701, 907, 1103, 1291, 1429, 1601, 1789, 1999], dtype=np.float64)
N_LINES = 8
# Four series Schroeder all-pass diffusers on the shared late excitation,
# before the band split, about 12 ms in total. Reference delays at 44.1 kHz,
# independent of room size so that the onset of the late field moves little;
# gains are the base gains scaled by diffusion / 0.85. Same as the C++ engine.
ALLPASS_DELAYS = np.array([113., 79., 197., 149.])
ALLPASS_GAINS = np.array([.75, .75, .625, .625])
FILTER_ORDER = 8
CONTROL_STEP = 32
INV_SQRT8 = 1. / math.sqrt(8.)
INPUT_SIGNS = np.array([1., 1., -1., 1., -1., -1., 1., -1.]) * INV_SQRT8
OUTPUT_SIGNS = np.array([[1., -1., 1., 1., -1., 1., -1., -1.], [1., 1., 1., -1., 1., -1., -1., -1.]]) * INV_SQRT8
BANDS = (63, 125, 250, 500, 1000, 2000, 4000, 8000)
CENTERS = np.array([62.5, 125, 250, 500, 1000, 2000, 4000, 8000])
N_BANDS = len(BANDS)

# Shared UI / JSON parameter bounds. The low-level geometry API also accepts
# heights at the floor and ceiling and clips them to the interior.
PARAM_LIMITS = dict(width=(2, 80), depth=(2, 80), height=(2, 35), sx=(0, 1), sy=(0, 1),
              sz=(.1, 34), mx=(0, 1), my=(0, 1), mz=(.1, 34), spacing=MIC_SPACING_LIMITS,
              pair_angle=(-180, 180), angle_l=(-180, 180), angle_r=(-180, 180),
              size=(.3, 2.5), diffusion=(0, .85), wall_absorption=(0, 1),
              floor_absorption=(0, 1), ceiling_absorption=(0, 1),
              predelay=(0, 150), early_gain=(0, 4), late_gain=(0, 4),
              stereo=(0, 1), wet=(0, 1), output_db=(-24, 12),
              dry_delay_scale=(1, 3), dry_delay_ms=(0, 150),
              modulation=(0, 1), spin=(.05, 3), wander=(0, 2))
DSP_LIMITS = {**PARAM_LIMITS, "sz": (0, 35), "mz": (0, 35)}
# Optional late-engine fields of acoustics.room (mirror of schema::roomOptional
# in sources/windows/VibeOrganPlugins/src/OrganSchema.h): (low, high, default, integer). For the
# four SDN diffusion fields, -1 means "default of the selected space". The
# Python reference DSP ignores them; the native engine renders them.
ROOM_OPTIONAL = dict(direct_gain=(0, 4, 1., False),
                     sdn_line_allpass=(-1, .9, -1., False),
                     sdn_output_allpass_stages=(-1, 6, -1, True),
                     sdn_output_allpass_gain=(-1, .9, -1., False),
                     sdn_output_allpass_scale=(-1, 3, -1., False),
                     air_temperature=(-10, 40, 20., False),
                     air_humidity=(10, 100, 50., False))
# The 24 SDN spaces: eight families in three characters, in the order of
# organ::sdn::SdnPreset (sources/windows/VibeOrganPlugins/src/sdn/SdnPresetId.h).
SDN_FAMILIES = (('studio', 'Studio'), ('small_room', 'Small Room'), ('chamber', 'Chamber'),
                ('concert_hall', 'Concert Hall'), ('large_hall', 'Large Hall'),
                ('chapel', 'Chapel'), ('church', 'Church'), ('cathedral', 'Cathedral'))
SDN_CHARACTERS = (('clear', 'Clear'), ('neutral', 'Neutral'), ('warm', 'Warm'))
SDN_SPACES = {f'{family}_{character}': f'{family_name} {character_name}'
              for family, family_name in SDN_FAMILIES for character, character_name in SDN_CHARACTERS}
# Keys of the first five spaces, still accepted when a document is read.
SDN_LEGACY_SPACES = {'chamber': 'chamber_neutral', 'chapel': 'chapel_neutral',
                     'small_church': 'church_clear', 'large_church': 'church_neutral',
                     'cathedral': 'cathedral_neutral'}
SDN_DECAY = {'space': 'Space (calibrated decay and size)', 'room': 'Room (RT60 bands, scaled space)'}
# Output diffusers of each family in SdnPresets.cpp: (stages, gain, delay scale).
_SDN_FAMILY_DIFFUSERS = {'studio': (1, .5, .4), 'small_room': (2, .5, .5), 'chamber': (2, .55, .6),
                         'concert_hall': (3, .55, .9), 'large_hall': (3, .6, 1.), 'chapel': (3, .55, .8),
                         'church': (4, .6, 1.), 'cathedral': (4, .6, 1.3)}


def sdn_space_diffusion(key):
    """Defaults of a space: (line all-pass gain, output stages, output gain, delay scale)."""
    key = SDN_LEGACY_SPACES.get(key, key)
    family, character = key.rsplit('_', 1)
    step = ('clear', 'neutral', 'warm').index(character) - 1
    stages, gain, scale = _SDN_FAMILY_DIFFUSERS[family]
    return round(.5 + .05 * step, 2), stages, round(gain + .05 * step, 2), scale


def default_sdn_space(width, depth, height):
    """Space used when a document names none: by room volume (same rule as C++)."""
    volume = width * depth * height
    family = 'small_room' if volume < 400 else 'chapel' if volume < 2500 else         'church' if volume < 25000 else 'cathedral'
    return family + '_neutral'

def rt_curve(base, hf):
    # Broad default trend; each band can subsequently be edited independently.
    return tuple(float(base * hf**max(0., (i-1)/6)) for i in range(N_BANDS))

def filterbank(fs):
    if not np.isfinite(fs) or fs <= 2*CENTERS[-1]*np.sqrt(2):
        raise ValueError('Eight-band engine requires a sample rate above 22.63 kHz')
    edges = np.sqrt(CENTERS[:-1]*CENTERS[1:])
    sos = np.zeros((N_BANDS, FILTER_ORDER, 6), dtype=np.float64)
    sos[:, :, 0] = sos[:, :, 3] = 1.  # pad to fixed shape with identity sections
    for b in range(N_BANDS):
        if b == 0:
            f = signal.butter(FILTER_ORDER, edges[0], fs=fs, btype='lowpass', output='sos')
        elif b == N_BANDS-1:
            f = signal.butter(FILTER_ORDER, edges[-1], fs=fs, btype='highpass', output='sos')
        else:
            f = signal.butter(FILTER_ORDER, [edges[b-1], edges[b]], fs=fs, btype='bandpass', output='sos')
        sos[b, :len(f)] = f
    return sos

# 0 = direct; remaining image sources have one or two wall bounces.
IMAGES = sorted([(sum(abs(2*n-(s < 0)) for n, s in p), p)
                 for p in product([(n, s) for n in (-1, 0, 1) for s in (-1, 1)], repeat=3)
                 if sum(abs(2*n-(s < 0)) for n, s in p) <= 2], key=lambda x:x[0])
N_PATHS = len(IMAGES)


def bounce_counts(comb):
    """Return wall, floor and ceiling bounce counts for an image index.

    z = 2*n*height + sign*source_z; negative first image is floor,
    positive mirrored image is ceiling. A second-order vertical image
    hits each horizontal surface once.
    """
    walls = sum(abs(2*n-(s < 0)) for n, s in comb[:2])
    n, s = comb[2]
    order = abs(2*n-(s < 0))
    floor = order//2 + int(order%2 and n <= 0)
    return walls, floor, order-floor


PATH_BOUNCES = tuple(bounce_counts(comb) for _, comb in IMAGES)
ABSORPTION_FIELDS = ('wall_absorption', 'floor_absorption', 'ceiling_absorption')


def surface_areas(p):
    return np.array([2*p.height*(p.width+p.depth), p.width*p.depth, p.width*p.depth])


def eyring_rt(p):
    """Diffuse-field broadband estimate (no air absorption); not a measured RT."""
    areas = surface_areas(p)
    alpha = np.dot(areas, [getattr(p, k) for k in ABSORPTION_FIELDS])/areas.sum()
    if alpha <= 0.:
        return math.inf
    if alpha >= 1.:
        return 0.
    return .161*p.width*p.depth*p.height/(-areas.sum()*math.log1p(-alpha))


@dataclass(frozen=True)
class Params:
    width: float = 12.
    depth: float = 16.
    height: float = 5.
    sx: float = .65
    sy: float = .72
    sz: float = 1.5
    mx: float = .5
    my: float = .25
    mz: float = 1.5
    spacing: float = .35
    pair_angle: float = 0.
    angle_l: float = 110.
    angle_r: float = 70.
    mic_l: str = 'Cardioid'
    mic_r: str = 'Cardioid'
    rt60_bands: tuple = rt_curve(1.7, .6)
    band_gain_db: tuple = (0.,)*N_BANDS
    size: float = 1.
    diffusion: float = .6
    wall_absorption: float = .35
    floor_absorption: float = .12
    ceiling_absorption: float = .48
    predelay: float = 8.
    early_gain: float = .7
    late_gain: float = .75
    stereo: float = 1.
    wet: float = .4
    output_db: float = 0.
    dry_delay_scale: float = 1.
    dry_delay_ms: float = 0.
    modulation: float = 0.
    spin: float = .65
    wander: float = .6
    # The late reverberation is always the Architectural SDN (the C++ engine);
    # the FDN of this module is the Python reference path only.
    sdn_space: str = 'church_neutral'
    sdn_decay: str = 'space'
    direct_gain: float = 1.
    sdn_line_allpass: float = -1.
    sdn_output_allpass_stages: int = -1
    sdn_output_allpass_gain: float = -1.
    sdn_output_allpass_scale: float = -1.
    air_temperature: float = 20.
    air_humidity: float = 50.



def mic_positions(p):
    """Signed spacing exchanges L/R locations, not their assigned polar patterns or angles."""
    dims = np.array([p.width, p.depth, p.height])
    center = np.array([p.mx*p.width, p.my*p.depth, p.mz])
    a = math.radians(p.pair_angle)
    off = .5*p.spacing*np.array([math.cos(a), math.sin(a), 0.])
    return np.clip(np.array([center-off, center+off]), .05, dims-.05)


def band_values(values, lo, hi, name):
    """Validate eight real finite controls without silent type coercion."""
    if not isinstance(values, (tuple, list, np.ndarray)) or np.ndim(values) != 1 or len(values) != N_BANDS:
        raise ValueError(f'{name}: expected eight real values')
    if any(isinstance(v, (bool, np.bool_)) or not isinstance(v, (int, float, np.integer, np.floating)) for v in values):
        raise ValueError(f'{name}: expected eight real values')
    try:
        arr = np.asarray(values, dtype=np.float64)
    except (OverflowError, TypeError, ValueError) as exc:
        raise ValueError(f'{name}: expected eight finite real values') from exc
    if not np.isfinite(arr).all() or np.any(arr < lo-1e-10) or np.any(arr > hi+1e-10):
        raise ValueError(f'{name}: outside supported range [{lo}, {hi}]')
    return np.clip(arr, lo, hi)


# Array contract: paths[channel, path, 0=delay / 1=gain].
# knobs[0:3] reserved, 3 size, 4 diffusion, 5 predelay (samples),
# 6 early gain, 7 late gain, 8 stereo width, 9 wet, 10 output gain,
# 11:13 diffuse microphone gains, 13:21 RT60 (seconds), 21:29 band gains,
# 29 modulation, 30 spin, 31 wander. Same order as the C++ engine.
def make_targets(p, fs):
    """Geometry outside the audio callback; fixed shape arrays for Numba."""
    if not np.isfinite(fs) or fs <= 0:
        raise ValueError('Sample rate must be positive and finite')
    # Match the supported GUI ranges; never silently truncate a room path.
    for key, (lo, hi) in DSP_LIMITS.items():
        value = getattr(p, key)
        if isinstance(value, (bool, np.bool_)) or not isinstance(value, (int, float, np.integer, np.floating)):
            raise ValueError(f'{key}: expected a real number')
        try:
            value = float(value)
        except (OverflowError, ValueError) as exc:
            raise ValueError(f'{key}: expected a finite number') from exc
        if not math.isfinite(value) or not lo-1e-10 <= value <= hi+1e-10:
            raise ValueError(f'{key} outside supported range [{lo}, {hi}]')
    if any(not isinstance(m, str) or m not in PATTERNS for m in (p.mic_l, p.mic_r)):
        raise ValueError('Unknown microphone pattern')
    dims = np.array([p.width, p.depth, p.height])
    src = np.clip([p.sx*p.width, p.sy*p.depth, p.sz], .05, dims-.05)
    mics = mic_positions(p)
    paths = np.zeros((2, N_PATHS, 2), np.float64)
    diffuse = np.empty(2)
    reflection = np.sqrt(1.-np.clip([getattr(p, k) for k in ABSORPTION_FIELDS], 0., 1.))
    path_reflection = np.prod(reflection[None, :]**np.array(PATH_BOUNCES), axis=1)
    for ch, (pattern, angle) in enumerate(((p.mic_l, p.angle_l), (p.mic_r, p.angle_r))):
        a, b = PATTERNS[pattern]
        v = np.array([math.cos(math.radians(angle)), math.sin(math.radians(angle)), 0.])
        diffuse[ch] = math.sqrt(a*a+b*b/3.)
        for j, (order, comb) in enumerate(IMAGES):
            img = np.array([2*n*dims[k]+s*src[k] for k, (n, s) in enumerate(comb)])
            delta = img-mics[ch]
            dist = float(np.linalg.norm(delta))
            cosang = float(np.dot(delta, v))/max(dist, 1e-8)
            if dist < 1e-8:
                cosang = 1.
            paths[ch, j, 0] = max(1., dist*fs/C)
            paths[ch, j, 1] = (a+b*cosang)*path_reflection[j]/max(.5, dist)
    # The late tail is driven after the mean physical source-to-mic flight time.
    flight = paths[:, 0, 0].mean()
    predelay = flight+fs*p.predelay*.001
    # Optional artistic alignment: delay both direct channels by the same
    # amount to preserve inter-microphone timing and stereo localization.
    # Never feed this compensation into the early or late network.
    paths[:, 0, 0] += (p.dry_delay_scale-1.)*flight+fs*p.dry_delay_ms*.001
    rt = band_values(p.rt60_bands, .15, 12., 'rt60_bands')
    db = band_values(p.band_gain_db, -24., 12., 'band_gain_db')
    knobs = np.array([0., 0., 0., p.size, p.diffusion, predelay,
                    p.early_gain, p.late_gain, p.stereo, p.wet, 10**(p.output_db/20),
                    diffuse[0], diffuse[1]], np.float64)
    knobs = np.concatenate((knobs, rt, 10**(db/20.)))
    knobs = np.concatenate((knobs, np.array([p.modulation, p.spin, p.wander])))
    return paths, knobs

@njit(cache=True, inline='always')
def tap(buf, pos, delay):
    # Causal linear fractional delay, with pos pointing to current write cell.
    d = max(1., min(delay, len(buf)-2.))
    i = int(d)
    f = d-i
    at = pos-i
    if at < 0:
        at += len(buf)
    prev = at-1 if at > 0 else len(buf)-1
    return (1-f)*buf[at]+f*buf[prev]

@njit(cache=True, inline='always')
def split_band(x, sos, states, b):
    # Transposed direct form II, double precision.
    for k in range(sos.shape[1]):
        c = sos[b, k]
        st = states[b, k]
        y = c[0]*x+st[0]
        st[0] = c[1]*x-c[4]*y+st[1]
        st[1] = c[2]*x-c[5]*y
        x = y
    return x

@njit(cache=True, inline='always')
def rotate(v, i, j, c, s):
    a, b = v[i], v[j]
    v[i] = c*a - s*b
    v[j] = s*a + c*b


# Update FDN coefficients at the control interval, not every sample.
# Feedback gains follow RT60; rotations provide diffusion.
@njit(cache=True, inline='always')
def update_network(fs, knobs, target_knobs, delay, gain, rotations, phase, random_values, rng, network_cache):
    # Smoothly interpolated, independently drawn random targets. A private,
    # deterministic PRNG makes offline and blockwise playback reproducible.
    if phase[1] >= 1.:
        phase[1] -= 1.
        for b in range(N_BANDS):
            for j in range(4):
                random_values[b, j, 0] = random_values[b, j, 1]
                rng[0] = (48271*rng[0]) % 2147483647
                random_values[b, j, 1] = 2.*rng[0]/2147483647.-1.
    u = phase[1]*phase[1]*(3.-2.*phase[1])
    size = knobs[3]
    settled = abs(size-target_knobs[3]) < 1e-5
    base = .24 + .63*knobs[4]/.85
    for b in range(N_BANDS):
        rt = knobs[13+b]
        if size != network_cache[0] or (1. if settled else 0.) != network_cache[1] or rt != network_cache[b+2]:
            for j in range(N_LINES):
                d = (DELAYS[j]+11*b+3*((b*j)%7))*fs/44100.*size
                if settled:
                    d = round(d)
                delay[b, j] = d
                gain[b, j] = math.exp(-6.907755278982137*d/(fs*rt))
            network_cache[b+2] = rt
        for j in range(4):
            random_angle = (1.-u)*random_values[b, j, 0]+u*random_values[b, j, 1]
            # Wander is a rotation excursion in radians, not delay in ms.
            angle = base + knobs[29]*knobs[31]*(.35*math.sin(phase[0]+2.39996323*(4*b+j))+.65*random_angle)
            rotations[b, j, 0] = math.cos(angle)
            rotations[b, j, 1] = math.sin(angle)
    network_cache[0] = size
    network_cache[1] = (1. if settled else 0.)
    phase[0] = (phase[0]+2.*math.pi*knobs[30]*CONTROL_STEP/fs)%(2.*math.pi)
    phase[1] += .5*knobs[30]*CONTROL_STEP/fs
    return math.cos(base), math.sin(base)


# Mode 4 receives the weighted and pre-delayed late excitation directly.
# Modes 0 to 3 use their own propagation history.
# Cursors are local to each delay; IIR states persist between blocks.
@njit(cache=True, nogil=True)
def run(x, out, fs, pos, hist, memory, offsets, caps, sos, states, output_states,
        paths, knobs, target_paths, target_knobs, mode, delay, gain, phase,
        rotations, random_values, rng, vector, controls, cursors, network_cache,
        allpass_memory, allpass_offsets, allpass_caps, allpass_cursors):
    """Stereo FDN, with fixed-size state and no per-block work arrays."""
    smooth = 1.-math.exp(-1./(.035*fs))
    for i in range(len(x)):
        for k in range(len(knobs)):
            knobs[k] += smooth*(target_knobs[k]-knobs[k])
        if pos % CONTROL_STEP == 0:
            controls[0], controls[1] = update_network(fs, knobs, target_knobs, delay, gain, rotations, phase, random_values, rng, network_cache)
        hp = pos % len(hist)
        if mode == 4:  # pre-delayed, gain-weighted sum of all zones
            excite = x[i]
        else:
            hist[hp] = x[i]
            excite = tap(hist, hp, knobs[5])
        # w[n] = x[n] + g w[n - D], y[n] = w[n - D] - g w[n].
        for k in range(4):
            cap = allpass_caps[k]
            d = cap-1
            at = allpass_cursors[k]
            read = at-d
            if read < 0:
                read += cap
            g = ALLPASS_GAINS[k]*knobs[4]/.85
            delayed = allpass_memory[allpass_offsets[k]+read]
            w = excite+g*delayed
            excite = delayed-g*w
            allpass_memory[allpass_offsets[k]+at] = w
            at += 1
            allpass_cursors[k] = 0 if at == cap else at
        late0, late1 = 0., 0.
        for b in range(N_BANDS):
            ex = split_band(excite, sos, states, b)
            left, right = 0., 0.
            for j in range(N_LINES):
                cap = caps[b, j]
                start = offsets[b, j]
                d = delay[b, j]
                k = int(d)
                frac = d-k
                read = cursors[b, j]-k
                if read < 0:
                    read += cap
                prev = read-1 if read > 0 else cap-1
                v = (1.-frac)*memory[start+read]+frac*memory[start+prev]
                left += OUTPUT_SIGNS[0, j]*v
                right += OUTPUT_SIGNS[1, j]*v
                vector[j] = gain[b, j]*v
            # Three butterfly stages, each composed of orthogonal Givens
            # rotations. Changing angles changes the feedback modes themselves.
            for j in range(4):
                rotate(vector, 2*j, 2*j+1, rotations[b, j, 0], rotations[b, j, 1])
            c, sn = controls[0], controls[1]
            for j in range(0, 8, 4):
                rotate(vector, j, j+2, c, sn)
                rotate(vector, j+1, j+3, c, sn)
            for j in range(4):
                rotate(vector, j, j+4, c, sn)
            for j in range(N_LINES):
                at = cursors[b, j]
                memory[offsets[b, j]+at] = INPUT_SIGNS[j]*ex + vector[j]
                at += 1
                cursors[b, j] = 0 if at == caps[b, j] else at
            # Output filtering suppresses leakage and modulation sidebands in
            # adjacent bands. Filters are not in the feedback loop.
            late0 += split_band(left, sos, output_states[0], b)*knobs[21+b]
            late1 += split_band(right, sos, output_states[1], b)*knobs[21+b]
        mid = .5*(late0+late1)
        late0 = (mid+knobs[8]*(late0-mid))*knobs[11]
        late1 = (mid+knobs[8]*(late1-mid))*knobs[12]
        dg, wg = math.cos(knobs[9]*math.pi/2.), math.sin(knobs[9]*math.pi/2.)
        if mode == 4:
            out[i, 0] = wg*late0
            out[i, 1] = wg*late1
            pos += 1
            continue
        for ch in range(2):
            dry, early = 0., 0.
            for j in range(paths.shape[1]):
                for k in range(2):
                    paths[ch, j, k] += smooth*(target_paths[ch, j, k]-paths[ch, j, k])
                val = tap(hist, hp, paths[ch, j, 0])*paths[ch, j, 1]
                if j == 0:
                    dry = val
                else:
                    early += val
            late = late0 if ch == 0 else late1
            if mode == 1:
                y = dry
            elif mode == 2:
                y = early
            elif mode == 3:
                y = late
            else:
                y = knobs[10]*(dg*dry+wg*(knobs[6]*early+knobs[7]*late))
            out[i, ch] = y
        pos += 1
    return pos

class Engine:
    def __init__(self, fs=48000, params=Params()):
        if not np.isfinite(fs) or fs <= 0 or int(fs) != fs:
            raise ValueError('Sample rate must be a positive integer')
        self.fs = int(fs)
        self.pos = 0
        self.sos = filterbank(self.fs)
        self.hist = np.zeros(int(fs*1.6)+8)
        # One shared stereo FDN per band, packed per-line ring capacities.
        self.caps = np.empty((N_BANDS, N_LINES), dtype=np.int64)
        for b in range(N_BANDS):
            for j in range(N_LINES):
                self.caps[b, j] = math.ceil((DELAYS[j]+11*b+3*((b*j)%7))*fs/44100.*2.5)+3
        self.cursors = np.zeros_like(self.caps)
        self.network_cache = np.full(N_BANDS+2, np.nan)
        self.offsets = (np.cumsum(self.caps.ravel())-self.caps.ravel()).reshape(self.caps.shape)
        self.delay_memory = np.zeros(int(self.caps.sum()))
        self.allpass_caps = np.array([max(1, round(d*fs/44100.))+1 for d in ALLPASS_DELAYS], dtype=np.int64)
        self.allpass_offsets = np.cumsum(self.allpass_caps)-self.allpass_caps
        self.allpass_cursors = np.zeros_like(self.allpass_caps)
        self.allpass_memory = np.zeros(int(self.allpass_caps.sum()))
        self.states = np.zeros((N_BANDS, FILTER_ORDER, 2))
        self.output_states = np.zeros((2, N_BANDS, FILTER_ORDER, 2))
        self.delay_samples = np.zeros((N_BANDS, N_LINES))
        self.feedback_gains = np.zeros_like(self.delay_samples)
        self.rotations = np.zeros((N_BANDS, 4, 2))
        self.random_values = np.random.default_rng(431).uniform(-1., 1., (N_BANDS, 4, 2))
        self.rng = np.array([1376312589], dtype=np.int64)
        self.vector = np.zeros(N_LINES)
        self.controls = np.zeros(2)
        self.paths, self.knobs = make_targets(params, fs)
        self.target_min = np.array([.3, 0., 1., 0., 0., 0., 0., 10**(-24/20), 0., 0.]+[.15]*8+[10**(-24/20)]*8+[0., .05, 0.])
        self.target_max = np.array([2.5, .85, len(self.hist)-2, 4., 4., 1., 1., 10**(12/20), 1., 1.]+[12.]*8+[10**(12/20)]*8+[1., 3., 2.])
        self.phase = np.zeros(2, dtype=np.float64)
    def validate_targets(self, targets):
        if (not isinstance(targets, (tuple, list)) or len(targets) != 2 or
            any(not isinstance(t, np.ndarray) or t.dtype != np.float64 or not t.flags.c_contiguous for t in targets) or
            targets[0].shape != (2, N_PATHS, 2) or targets[1].shape != (16+2*N_BANDS,) or
            not np.isfinite(targets[0]).all() or not np.isfinite(targets[1]).all()):
            raise ValueError('Invalid DSP targets; use make_targets()')
        paths, knobs = targets
        # Bounds for all values used by the compiled kernel, not just modulation.
        if (np.any(paths[:, :, 0] < 1.) or np.any(paths[:, :, 0] > len(self.hist)-2) or
            np.any(np.abs(paths[:, :, 1]) > 2.000000001) or
            np.any(knobs[3:] < self.target_min-1e-9) or np.any(knobs[3:] > self.target_max+1e-9)):
            raise ValueError('DSP targets outside supported ranges')

    def process(self, x, targets, mode=0, out=None):
        x = np.asarray(x, dtype=np.float64)
        if x.ndim != 1 or not np.isfinite(x).all():
            raise ValueError('Expected finite mono samples (1-D array)')
        x = np.ascontiguousarray(x)
        if mode not in (0, 1, 2, 3):
            raise ValueError('Unknown render mode')
        self.validate_targets(targets)
        paths, knobs = targets
        supplied_output = out is not None
        if out is None:
            out = np.empty((len(x), 2), np.float64)
        elif (not isinstance(out, np.ndarray) or out.shape != (len(x), 2) or out.dtype != np.float64 or
              not out.flags.c_contiguous or not out.flags.writeable or np.shares_memory(x, out)):
            raise ValueError('Output must be a separate writable contiguous float64 (N,2) buffer')
        # Caller-supplied output must not overwrite live coefficients or state.
        if supplied_output and any(np.shares_memory(out, a) for a in (paths, knobs, self.hist,
                self.delay_memory, self.states, self.output_states, self.paths, self.knobs,
                self.delay_samples, self.feedback_gains, self.phase, self.sos, self.caps, self.offsets,
                self.rotations, self.random_values, self.rng, self.vector, self.controls, self.cursors, self.network_cache,
                self.allpass_memory, self.allpass_offsets, self.allpass_caps, self.allpass_cursors)):
            raise ValueError('Output must not alias DSP targets or state')
        return self._process_prevalidated(x, targets, mode, out)

    def _process_prevalidated(self, x, targets, mode, out):
        """Internal realtime path: caller owns finite contiguous buffers and validated targets."""
        self.pos = run(x, out, self.fs, self.pos, self.hist, self.delay_memory, self.offsets, self.caps,
                       self.sos, self.states, self.output_states, self.paths, self.knobs,
                       targets[0], targets[1], mode, self.delay_samples, self.feedback_gains, self.phase,
                       self.rotations, self.random_values, self.rng, self.vector, self.controls, self.cursors, self.network_cache,
                       self.allpass_memory, self.allpass_offsets, self.allpass_caps, self.allpass_cursors)
        return out
    def warmup(self):
        # Compile without consuming samples or modifying the running state.
        self.process(np.zeros(0), (self.paths.copy(), self.knobs.copy()))

def impulse(p, fs=48000, seconds=None, mode=0):
    duration = seconds if seconds is not None else max(2., max(p.rt60_bands)*1.4+1.)
    if not np.isfinite(duration) or duration <= 0 or duration*fs < 1:
        raise ValueError('Impulse duration must contain at least one sample')
    n = int(fs*duration)
    x = np.zeros(n)
    x[0] = 1.
    return Engine(fs, p).process(x, make_targets(p, fs), mode)
