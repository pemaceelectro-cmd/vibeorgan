"""Physical air-jet model of the flue pipes (voice character jet_drive = 1), in Numba.

Port of the native jet drive: preparation as in PipeCompiler.cpp (jetDrive, harmonicBalance,
physicalLoss), kernel as in PipeModel.h (jetFlue, tick), with the impedance coupling of the
mouth. Equations: docs/jet_drive/02_JET_MODEL.md and 06_IMPEDANCE_COUPLING.md of the full
repository. Same random generator and same order of operations as the C++ engine, so a pipe
with the same seed gives the same samples up to rounding.

Units of the kernel: pressure / nominal foot pressure, velocity / nominal jet velocity.
"""
from functools import lru_cache
import cmath
import math

import numpy as np
from numba import njit

from fast_tanh import fast_tanh
from flue_kernels import adsr_tick, filter_tick
from fractional_delay import delay_coefficients
from pipe_geometry import bore_effects
from pipe_runtime import release_limits, xorshift

# Character fields read here, with their defaults (OrganSchema.h).
CHARACTER_DEFAULTS = dict(
    jet_height=.35, cut_up=.7, labium_offset=.1, jet_convection=.5, jet_growth=.3, foot_pressure_rise=4., mouth_loss=2.8,
    turbulence=.1, mouth_width=.25, speaking_mode=1., cut_up_slope=0., node_hole=0.,
    mouth_tone_periods=0., mouth_tone_db=-20., mouth_tone_slope=0.,
    jet_growth_slope=0., mouth_tone_bass=0.)
# Engine parameters that the preparation depends on.
PARAMETERS = ('pressure', 'jetRatio', 'jetOffset', 'lengthRatio', 'closed', 'boreDiameter',
              'boreTaper', 'noiseAttack', 'noiseSustain', 'windAttack', 'windRelease',
              'windSustain', 'windDecay', 'chiffAttack', 'chiffDecay', 'chiffRelease',
              'excitationScale', 'outputLevel')

RHO, C0, CD = 1.2, 343., .9
C_REF, P_REF, TOE = .4, 750., .5           # reference convection ratio, wind (Pa), toe loss
TURBULENCE_SCALE, OUTPUT_PA = .05, 500.
MOUTH_INERTIA, MOUTH_END = 1., .6133
TONE_LOOP, TONE_DAMPING = 1.5, 1.41421356237309505   # mouth tone: loop gain, high-pass
# Irregular mouth tone, as in PipeCompiler.cpp and PipeModel.h: fixed spread of each mouth (loop
# phase in rad, dB, octaves of length), share of the turbulence (open, stopped), then its bandwidth
# and its action on phase, strength and noise, and the spread between attacks (dB, rad).
TONE_PHASE_SPREAD, TONE_DB_SPREAD, TONE_LENGTH_SPREAD = .9, 5., .42
TONE_FLUTTER_OPEN, TONE_FLUTTER_STOPPED = 1., .5
# The tone swells over this share of its length, then fades; its length is stretched.
TONE_SWELL, TONE_STRETCH = .5, 1.4
TONE_WIDTH, TONE_SWAY, TONE_PUSH, TONE_HISS, TONE_HIT_DB, TONE_HIT_PHASE = .2, 1.2, .8, .8, 2.25, .3
WALL_LOSS, RADIATION_LOSS, STOPPED_RADIATION_LOSS = 2., 3., 1.
TOE_ROOT, SMOOTH, JET_FLOOR, FOOT_QUIET = .70710678118654752, 1e-4, .05, 2e-4
RING, RING_FADE = .6, .15                  # longest ring-down and its fade (s)
WIND_LEVEL = .7                            # level ~ wind ** WIND_LEVEL
MAX_SLOTS = 1 << 18

# Indices of the float state, the integer state and the coefficients.
PRESSURE, CROSSED, LOWPASS, ENTERING, VELOCITY, RADIATED, SPEED, SPEED_STEP, SPEED_TARGET, TONE_LEFT, TONE_1, TONE_2, \
    TONE_COS, TONE_SIN, TONE_HIT, TONE_SWAYED, TONE_PUSHED = range(17)
COUNT, EMITTED, FOOT_LEFT, FOOT_NEXT, BORE_POS, HOLE_POS, RNG, TONE_GATE, TONE_RNG = range(9)
(K_CROSSING, K_AMP, K_OFFSET, K_SOURCE, K_Z, K_MASS, K_LOSS, K_BAND, K_FOOT, K_TURBULENCE,
 K_OUTPUT, K_ATTENUATION, K_HOLE, K_RADIATION, K_POLE, K_CHEST, K_FOOT_STEP, K_RELEASE_DAMP,
 K_HOLE_K, K_HOLE_FRAC, K_CLOSED, K_NOISE, K_LEVEL, K_WA, K_WD, K_WS, K_WR, K_CA, K_CD, K_CS,
 K_CR, K_TONE_GAIN, K_TONE_LIMIT, K_TONE_LENGTH, K_TONE_A1, K_TONE_A2, K_TONE_A3,
 K_TONE_PHASE, K_TONE_FLUTTER) = range(39)


def uses_jet(engine):
    """A jet-drive flue: character jet_drive = 1 and a positive pressure."""
    return engine.character.get('jet_drive', 0.) == 1 and engine.pressure > 0


def _clamp(x, lo, hi):
    return min(max(x, lo), hi)


def _bore_loss(f, rate, closed, radius, attenuation):
    """Wall and radiation losses per round trip, less the theoretical radiation of the mouth,
    which the mouth junction carries. Returns (b0, b1, b2), (1, a1, a2)."""
    wall = -math.log(attenuation)
    radiation = STOPPED_RADIATION_LOSS - 1 if closed else 2*RADIATION_LOSS - 1

    def target(n):
        kr = 2*math.pi*n*f/343*radius
        return math.exp(-wall*(WALL_LOSS*math.sqrt(n) - 1) - radiation*kr*kr/2)

    upper = 3.
    while upper > 2 and upper*f > .4*rate:
        upper -= 1
    h1, h2 = target(1), target(upper)
    t1, t2 = math.tan(math.pi*f/rate), math.tan(math.pi*upper*f/rate)
    ratio = h1*h1/(h2*h2)
    slope = ratio > 1 + 1e-9
    if slope and t2*t2 > ratio*t1*t1:
        k2 = (t2*t2 - ratio*t1*t1)/(ratio - 1)
    else:
        k2 = 0. if slope else 1e6
    k = min(math.sqrt(k2), math.tan(.45*math.pi))
    level = h1*math.sqrt(1 + t1*t1/(k*k)) if k > 0 else 2.
    if level <= 1:
        return (level*k/(1+k), level*k/(1+k), 0.), (1., (k-1)/(1+k), 0.)
    # Wide scales and high notes: second-order Butterworth.
    t14, t24 = t1**4, t2**4
    kb, lb = math.tan(.45*math.pi), min(1., h1)
    k_min = t1*(1/(h1*h1) - 1)**-.25 if h1 < 1 else 0.
    if t24 > ratio*t14:
        wanted = ((t24 - ratio*t14)/(ratio - 1))**.25 if ratio > 1 else math.inf
        kb = min(max(wanted, k_min), kb)
        lb = min(1., h1*math.sqrt(1 + t14/kb**4))
    elif h1 < 1:
        kb, lb = min(k_min, kb), 1.
    n = 1/(1 + math.sqrt(2.)*kb + kb*kb)
    b = lb*kb*kb*n
    return (b, 2*b, b), (1., 2*(kb*kb - 1)*n, (1 - math.sqrt(2.)*kb + kb*kb)*n)


BALANCE_K, BALANCE_N = 6, 64


@njit(cache=True)
def _residual(q, basis, loss, path, diff, masses, radiation, amp, offset, drag_loss, z, mass,
              scale, om):
    K, N = BALANCE_K, BALANCE_N
    x = np.zeros(K+1, dtype=np.complex128)
    x[0], x[1] = q[0], q[1]
    for k in range(2, K+1):
        x[k] = complex(q[2*k-2], q[2*k-1])
    profile = np.zeros(K+1, dtype=np.complex128)
    drag = np.zeros(K+1, dtype=np.complex128)
    for n in range(N):
        m, d = x[0].real, (path[0]*x[0]).real
        for k in range(1, K+1):
            m += 2*(x[k]*basis[n, k]).real
            d += 2*(path[k]*x[k]*basis[n, k]).real
        t = math.tanh(amp*d - offset)
        quadratic = drag_loss*abs(m)*m
        for k in range(K+1):
            c = basis[n, k].conjugate()/N
            profile[k] += t*c
            drag[k] += quadratic*c
    r = np.empty(2*K+1)
    for k in range(K+1):
        b = scale*loss[k]*cmath.exp(-1j*om*k*q[2*K])
        incoming = b*z*x[k]/(1. - b)
        e = ((z + mass + radiation[k])*x[k] + drag[k]
             - (diff[k]*profile[k] - 2.*incoming + masses[k]*x[k]))
        if k == 0:
            r[0] = e.real
        else:
            r[2*k-1] = e.real
            r[2*k] = e.imag
    return r


@njit(cache=True)
def _harmonic_balance(f, rate, closed, tau, lb, la, amplitude, bore, amp, offset, source, z,
                      mass, drag_loss, band, radiation_gain, pole, attenuation):
    """Round trip (samples) that makes the period of the held regime exactly 1 / f, with six
    harmonics of the mouth velocity; 0 when Newton's method does not converge."""
    K, N, M = BALANCE_K, BALANCE_N, 2*BALANCE_K+1
    om, lp = 2*math.pi*f/rate, band/(1+band)
    loss = np.empty(K+1, dtype=np.complex128)
    path, diff, masses, radiation = loss.copy(), loss.copy(), loss.copy(), loss.copy()
    for k in range(K+1):
        e = cmath.exp(-1j*om*k)
        loss[k] = (lb[0] + lb[1]*e + lb[2]*e*e)/(1. + la[1]*e + la[2]*e*e)
        path[k] = lp/(1. - (1-lp)*e)*cmath.exp(-1j*om*k*tau*rate)
        diff[k] = source*(1. - e)
        masses[k] = mass*e
        radiation[k] = radiation_gain*(1. - e)/(1. - pole*e)
    basis = np.empty((N, K+1), dtype=np.complex128)
    for n in range(N):
        for k in range(K+1):
            basis[n, k] = cmath.exp(2j*math.pi*k*n/N)
    scale = (1. if closed else -1.)*attenuation
    args = (basis, loss, path, diff, masses, radiation, amp, offset, drag_loss, z, mass, scale, om)
    q = np.zeros(M)
    q[1] = amplitude/2
    q[M-1] = bore
    floor = .1*amplitude
    for _ in range(40):
        r = _residual(q, *args)
        r0 = math.sqrt(np.sum(r*r))
        if not math.isfinite(r0):
            return 0.
        if r0 < 1e-12:
            return q[M-1]
        a = np.empty((M, M+1))
        for i in range(M):
            p = q.copy()
            h = 1e-7*max(1., abs(q[i]))
            p[i] += h
            a[:, i] = (_residual(p, *args) - r)/h
        a[:, M] = -r
        for col in range(M):
            pivot = col
            for row in range(col+1, M):
                if abs(a[row, col]) > abs(a[pivot, col]):
                    pivot = row
            if abs(a[pivot, col]) < 1e-300:
                return 0.
            if pivot != col:
                for c in range(M+1):
                    swap = a[col, c]
                    a[col, c] = a[pivot, c]
                    a[pivot, c] = swap
            for row in range(col+1, M):
                factor = a[row, col]/a[col, col]
                for c in range(col, M+1):
                    a[row, c] -= factor*a[col, c]
        step = np.zeros(M)
        for row in range(M-1, -1, -1):
            v = a[row, M]
            for c in range(row+1, M):
                v -= a[row, c]*step[c]
            step[row] = v/a[row, row]
        # Bounded step, then halved until the residual falls.
        size = 1/max(1., abs(step[M-1])/.25, np.max(np.abs(step[:M-1]))/(.1*amplitude))
        best = r0
        following = q.copy()
        for _try in range(12):
            trial = q + size*step
            trial[1] = max(trial[1], floor)
            rt = _residual(trial, *args)
            rn = math.sqrt(np.sum(rt*rt))
            if rn < best:
                best = rn
                following = trial
                break
            size /= 2
        if best >= r0:
            return 0.
        change = np.max(np.abs(following - q))
        q = following
        if change < 1e-11:
            return q[M-1]
    r = _residual(q, *args)
    return q[M-1] if math.sqrt(np.sum(r*r)) < 1e-9 else 0.


@njit(cache=True)
def _mouth(amplitude, amp, offset, drag_loss, z, y, g, low):
    """Reflection of the mouth for a velocity amplitude (describing function of the jet)."""
    a = amp*low*amplitude
    if a < 1e-9:
        n = 1 - math.tanh(offset)**2
    else:
        total = 0.
        for i in range(256):
            s = math.sin(2*math.pi*(i+.5)/256)
            total += math.tanh(a*s - offset)*s
        n = total*2/(256*a)
    resistance = 8*drag_loss*amplitude/(3*math.pi)
    return (z - y - resistance + n*g)/(z + y + resistance - n*g)


@njit(cache=True)
def _tune(f, fr, rate, closed, tau, lb, la, amp, offset, source, z, mass, drag_loss, band,
          radiation, pole, attenuation):
    """Bore round trip (samples) that puts the held regime at the pitch f, and the amplitude
    of the mouth velocity in that regime."""
    om = 2*math.pi*fr/rate
    e = cmath.exp(-1j*om)
    loss = (lb[0] + lb[1]*e + lb[2]*e*e)/(1. + la[1]*e + la[2]*e*e)
    y = mass*(1. - e) + radiation*(1. - e)/(1. - pole*e)
    lp = band/(1+band)
    low = lp/(1. - (1-lp)*e)
    g = source*amp*(1. - e)*low*cmath.exp(-1j*om*tau*rate)
    args = (amp, offset, drag_loss, z, y, g, abs(low))
    amplitude = 0.
    if attenuation*abs(loss*_mouth(0., *args)) > 1:
        lo, hi = 0., 1e-4
        while hi < 1e3 and attenuation*abs(loss*_mouth(hi, *args)) > 1:
            lo = hi
            hi *= 1.25
        for _ in range(60):
            mid = .5*(lo+hi)
            if attenuation*abs(loss*_mouth(mid, *args)) > 1:
                lo = mid
            else:
                hi = mid
        amplitude = .5*(lo+hi)
    nominal = rate/(f*(2 if closed else 1))
    bore = max(3., nominal + (cmath.phase(loss) + cmath.phase(_mouth(amplitude, *args)))/om)
    if amplitude > 0:
        balanced = _harmonic_balance(fr, rate, closed, tau, lb, la, amplitude, bore, amp, offset,
                                     source, z, mass, drag_loss, band, radiation, pole, attenuation)
        if balanced >= 3 and abs(balanced - bore) < .05*nominal:
            bore = balanced
    return bore, amplitude


def _mouth_spread(f, diameter, draw):
    """Fixed deviation (-1 to 1) of one mouth, as mouthSpread in PipeCompiler.cpp."""
    semitone = math.floor(12*math.log2(f/440) + 1000.5)
    bore = math.floor(diameter*100 + .5)
    h = ((semitone*16777619 & 0xffffffff ^ bore) + draw*0x9e3779b9) & 0xffffffff
    h ^= h >> 16
    h = h*0x85ebca6b & 0xffffffff
    h ^= h >> 13
    h = h*0xc2b2ae35 & 0xffffffff
    h ^= h >> 16
    return 2*(h/4294967296) - 1


def _mouth_tone(c, f, rate, held, crossing, amp, offset, source, z, mass, band, radiation, pole,
                diameter, closed):
    """Feedback of the lip on the jet during the attack, as mouthTone in PipeCompiler.cpp:
    gain, amplitude limit, length (internal samples), high-pass coefficients, loop phase and share
    of the turbulence."""
    off = (0., 1., 0., 0., 0., 0., 0., 0.)
    if c['mouth_tone_periods'] <= 0 or held <= 0 or 2*crossing > .45:
        return off
    lp, corner = band/(1+band), math.tan(math.pi*min(.45, crossing))

    def low(om):
        return lp/(1. - (1-lp)*cmath.exp(-1j*om))

    def highpass(om):
        s = 1j*math.tan(om/2)/corner
        return s*s/(s*s + math.sqrt(2.)*s + 1.)

    lo, hi = .5, 2.
    for _ in range(40):
        mid = .5*(lo+hi)
        om = 2*math.pi*mid*crossing
        if cmath.phase(highpass(om)) - 2*math.pi*(mid-1) + cmath.phase(low(om)) > 0:
            lo = mid
        else:
            hi = mid
    om = math.pi*(lo+hi)*crossing
    e = cmath.exp(-1j*om)
    jet = amp*(1 - math.tanh(offset)**2)*abs(low(om))
    y = mass*(1. - e) + radiation*(1. - e)/(1. - pole*e)
    mouth = jet*source*abs((1. - e)/(z + y))
    octaves = math.log2(f/261.6255653)
    bass = min(1., (1 - 2*octaves)/3) if octaves < 0 else max(0., (1 - octaves)/3)
    db = _clamp(c['mouth_tone_db'] + c['mouth_tone_slope']*octaves + c['mouth_tone_bass']*bass,
                -80., 20.)
    a1 = 1/(1 + corner*(corner + TONE_DAMPING))
    return (TONE_LOOP/(jet*abs(highpass(om))),
            10**((db + TONE_DB_SPREAD*_mouth_spread(f, diameter, 1))/20)*held/mouth,
            TONE_STRETCH*c['mouth_tone_periods']*rate/f*2**(TONE_LENGTH_SPREAD*_mouth_spread(f, diameter, 2)),
            a1, corner*a1, corner*corner*a1, TONE_PHASE_SPREAD*_mouth_spread(f, diameter, 3),
            TONE_FLUTTER_STOPPED if closed else TONE_FLUTTER_OPEN)


class JetCoefficients:
    """Prepared pipe, never modified; shared by every engine that plays it."""
    __slots__ = ('k', 'b', 'a', 'bore', 'bore_k', 'bore_c', 'bore_size', 'slots', 'hole_size',
                 'limits')


def _power_of_two(minimum, size):
    while size < minimum:
        size *= 2
    return size


@lru_cache(maxsize=8192)
def prepare(sr, factor, f, values, character, register, note):
    """Coefficients of one pipe. values follows PARAMETERS, character is a tuple of pairs;
    register and note seed the fixed chiff spread (register None: preview, no spread)."""
    from bank_io import chiff_shape   # bank_io imports the flue model
    p = dict(zip(PARAMETERS, values))
    given = dict(character)
    c = {key: given.get(key, default) for key, default in CHARACTER_DEFAULTS.items()}
    rate, closed = float(sr*factor), p['closed'] >= .5
    radius = max(.00015, p['boreDiameter']*.0005)
    _, attenuation, _ = bore_effects(f, p['boreDiameter'], p['boreTaper'], closed, p['lengthRatio'])
    lb, la = (np.array(v) for v in _bore_loss(f, rate, closed, radius, attenuation))

    # Mouth: nominal foot pressure (Pa), jet velocity (m/s), mouth height w (m), transit tau (s).
    p0 = P_REF*p['pressure']
    u0 = CD*math.sqrt(2*p0/RHO)
    mode = int(c['speaking_mode'])
    fr = f*(2*mode - 1 if closed else mode)
    cut_up = c['cut_up']*max(1., fr/261.6255653)**-c['cut_up_slope']
    transit = cut_up*max(p['jetRatio']/f + p['jetOffset']/1000, 2/rate)
    w = C_REF*u0*transit
    tau = max(w/(c['jet_convection']*u0), 3/rate)
    h = c['jet_height']*w
    half_width, width, d = .4*h, c['mouth_width'], 2*radius
    area = width*math.pi*d*w
    crossing = 1/(tau*rate)
    growth = min(1., c['jet_growth']*max(1., 261.6255653/fr)**c['jet_growth_slope'])
    amp = 2.5*math.exp(growth/c['jet_height'])
    offset = c['labium_offset']*h/half_width
    source = 2*CD*CD*(4/math.pi*math.sqrt(2*h*w))*half_width/(w*u0)*rate
    z = 2*CD*CD*C0*4*width*w/(u0*d)
    mass = 2*CD*CD*MOUTH_INERTIA*w/u0*rate
    # Radiation impedance of the mouth opening, bilinear transform.
    end, scale = MOUTH_END*math.sqrt(area/math.pi), 2*CD*CD/u0
    inertance, resistance = 2*scale*end*rate, scale*4*math.pi*C0*end*end/area
    radiation = resistance*inertance/(resistance + inertance)
    pole = _clamp((inertance - resistance)/(inertance + resistance), -.999, .999)
    drag = CD*CD*c['mouth_loss']
    band = u0/h/rate
    foot = 2*TOE/((1+TOE)*c['foot_pressure_rise']*.001*rate)
    bore, held = _tune(f, fr, rate, closed, tau, lb, la, amp, offset, source, z, mass, drag, band,
                       radiation, pole, attenuation)
    tone = _mouth_tone(c, fr, rate, held, crossing, amp, offset, source, z, mass, band, radiation, pole,
                       p['boreDiameter'], closed)

    period = 1000/f
    wind = (_clamp(period*2, 3, 30)*.001*p['windAttack'], _clamp(period*3, 5, 60)*.001*p['windDecay'],
            p['windSustain'], _clamp(period*4, 12, 80)*.001*p['windRelease'])
    attack, sustain, decay = chiff_shape(p['noiseAttack'], p['noiseSustain'], p['chiffDecay'], f,
                                         given, register, note)
    chiff = (_clamp(period*1.5, 2, 20)*.001*p['chiffAttack'], decay, sustain,
             _clamp(period*2, 10, 50)*.001*p['chiffRelease'])
    half = .5*rate/f
    release_damp = math.exp(-bore/(_clamp(6/f, .012, .06)*rate))
    rise = 2*TOE/((1+TOE)*foot)

    out = JetCoefficients()
    out.k = np.array((
        crossing, amp, offset, source, z, mass, drag, band, foot,
        TURBULENCE_SCALE*c['turbulence'], amp*p0/OUTPUT_PA*4*width, attenuation, c['node_hole'],
        radiation, pole, 1/max(.05, p['windSustain']), _clamp(int(rise/16), 1, 8), release_damp,
        int(half), half - int(half), closed, attack*p['excitationScale'], p['outputLevel'],
        *wind, *chiff, *tone), dtype=float)
    out.b, out.a, out.bore = lb, la, bore
    out.bore_size = _power_of_two(math.ceil(bore) + 6, 16)
    out.bore_k, out.bore_c = delay_coefficients(bore, out.bore_size)
    out.slots = _power_of_two(min(8*tau*rate + 8, MAX_SLOTS), 16)
    out.hole_size = _power_of_two(int(half) + 4, 8) if c['node_hole'] > 0 else 1
    # Release: the envelopes, then the free decay of the resonator down to -60 dB.
    shortest, longest, slope = release_limits(max(1., wind[3]*rate, chiff[3]*rate)/rate, sr)
    e = cmath.exp(-2j*math.pi*f/rate)
    loss = (lb[0] + lb[1]*e + lb[2]*e*e)/(1. + la[1]*e + la[2]*e*e)
    y = mass*(1. - e) + radiation*(1. - e)/(1. - pole*e)
    g = attenuation*abs(loss)*abs((z - y)/(z + y))
    if 0 < g < 1:
        ring = 60/(-20*math.log10(g)/bore)/factor
        if ring > .30*sr:
            longest = shortest + math.ceil(min(ring, RING*sr))
            if ring > RING*sr:
                slope = 1/max(1., RING_FADE*sr)
    out.limits = shortest, longest, slope
    return out


@njit(cache=True, nogil=True)
def _synthesize(out, level, factor, fs, gate, k, b, a, z, env, s, i, bore, bore_k, bore_c,
                phases, etas, hole, wind_factors, tail):
    """Jet-drive kernel at the internal rate; level receives the wind gain per output frame."""
    mask, bore_mask, hole_mask = len(phases)-1, len(bore)-1, len(hole)-1
    sign = 1. if k[K_CLOSED] > .5 else -1.
    c0, c1, c2, c3, c4 = bore_c[0], bore_c[1], bore_c[2], bore_c[3], bore_c[4]
    amp, offset, crossing, band = k[K_AMP], k[K_OFFSET], k[K_CROSSING], k[K_BAND]
    impedance, mass, drag = k[K_Z], k[K_MASS], k[K_LOSS]
    radiation, pole = k[K_RADIATION], k[K_POLE]
    zt = impedance + mass + radiation
    foot_step, foot, hole_k = int(k[K_FOOT_STEP]), k[K_FOOT], int(k[K_HOLE_K])
    count, emitted = i[COUNT], i[EMITTED]
    foot_left, foot_next, pos = i[FOOT_LEFT], i[FOOT_NEXT], i[BORE_POS]
    pressure, crossed, lowpass, entered = s[PRESSURE], s[CROSSED], s[LOWPASS], s[ENTERING]
    velocity, radiated = s[VELOCITY], s[RADIATED]
    speed, speed_step, speed_target = s[SPEED], s[SPEED_STEP], s[SPEED_TARGET]
    # Mouth tone: started by the key, off after its length.
    if gate and not i[TONE_GATE]:
        s[TONE_LEFT], s[TONE_1], s[TONE_2] = k[K_TONE_LENGTH], 0., 0.
        s[TONE_SWAYED] = s[TONE_PUSHED] = 0.
        if s[TONE_LEFT] > 0:
            # Its own noise source, so that the held note keeps the same noise.
            i[TONE_RNG] = i[RNG]
            xorshift(i, TONE_RNG)
            i[TONE_RNG] = (i[TONE_RNG] ^ 0x9e3779b9) or 1
            s[TONE_HIT] = 10**(TONE_HIT_DB*k[K_TONE_FLUTTER]*xorshift(i, TONE_RNG)/20)
            phase = k[K_TONE_PHASE] + TONE_HIT_PHASE*k[K_TONE_FLUTTER]*xorshift(i, TONE_RNG)
            s[TONE_COS], s[TONE_SIN] = math.cos(phase), math.sin(phase)
    i[TONE_GATE] = 1 if gate else 0
    tone_left, tone_1, tone_2 = s[TONE_LEFT], s[TONE_1], s[TONE_2]
    tone_limit, tone_length = k[K_TONE_LIMIT], k[K_TONE_LENGTH]
    a1, a2, a3 = k[K_TONE_A1], k[K_TONE_A2], k[K_TONE_A3]
    tone_cos, tone_sin, swayed, pushed = s[TONE_COS], s[TONE_SIN], s[TONE_SWAYED], s[TONE_PUSHED]
    slow = min(.5, 2*math.pi*TONE_WIDTH*crossing)   # slow noise of unit rms
    unit, flutter = math.sqrt(3*(2 - slow)/slow), k[K_TONE_FLUTTER]
    for frame in range(len(level)):
        if not gate:
            if tail <= 0:
                level[frame] = 1.
                for n in range(frame*factor, (frame+1)*factor):
                    out[n] = 0.
                continue
            tail -= 1
        wind_factor = 1. if wind_factors is None else wind_factors[frame]
        deviation = min(max(wind_factor - 1, -.5), .5)
        level[frame] = 1 + WIND_LEVEL*deviation + .5*WIND_LEVEL*(WIND_LEVEL - 1)*deviation*deviation
        for n in range(frame*factor, (frame+1)*factor):
            noise = xorshift(i, RNG)
            w = adsr_tick(env, 0, gate, fs, k[K_WA], k[K_WD], k[K_WS], k[K_WR])
            e = adsr_tick(env, 1, gate, fs, k[K_CA], k[K_CD], k[K_CS], k[K_CR])
            # Foot: filled through the toe hole, emptied by the flue (orifices), linearly
            # implicit; longer steps with an interpolated jet speed while the wind is held.
            held = env[0, 1] == 3
            if foot_left == 0 or not held:
                span = foot_next if held else 1
                before = pressure
                gap = (1+TOE)*w*k[K_CHEST]*wind_factor - pressure
                ga, q = abs(gap) + SMOOTH, pressure + SMOOTH
                sa, sq = math.sqrt(ga), math.sqrt(q)
                flow = gap/(sa*TOE_ROOT) - pressure/sq
                slope = (.5*abs(gap) + SMOOTH)/(ga*sa*TOE_ROOT) + (.5*pressure + SMOOTH)/(q*sq)
                step = foot*span
                pressure = max(0., pressure + step*flow/(1 + step*slope))
                foot_next = foot_step if held and abs(pressure - before) < FOOT_QUIET*span else 1
                speed_target = math.sqrt(pressure)
                speed_step = (speed_target - speed)/span
                foot_left = span
            foot_left -= 1
            speed = speed + speed_step if foot_left else speed_target
            u = speed
            breath = filter_tick(noise, b, a, z, 0)*k[K_NOISE]*e*u
            # Convection across the mouth, integrated over the varying jet speed.
            crossed += u*crossing
            at = count & mask
            phases[at] = crossed
            target = crossed - 1
            newest = count - 3 if count >= 3 else 0
            oldest = count - (mask - 4) if count > mask - 4 else 0
            if emitted < oldest:
                emitted = oldest
            while emitted < newest and phases[(emitted+1) & mask] <= target:
                emitted += 1
            ph0, ph1 = phases[emitted & mask], phases[(emitted+1) & mask]
            t = min(max((target - ph0)/(ph1 - ph0), 0.), 1.) if ph1 > ph0 else 0.
            tm, t1, t2 = t + 1, t - 1, t - 2
            deflection = (-t*t1*t2/6*etas[(emitted-1) & mask] + tm*t1*t2/2*etas[emitted & mask]
                          - tm*t*t2/2*etas[(emitted+1) & mask] + tm*t*t1/6*etas[(emitted+2) & mask])
            wc = band*u
            lowpass += wc/(1+wc)*(deflection - lowpass)
            # Flow split at the labium and its time derivative, the jet-drive source.
            split = fast_tanh(amp*lowpass - offset + breath)
            entering = u*(1 + split)
            tone = 0.
            if tone_left > 0:
                x = split - tone_2
                lows, base = a1*tone_1 + a2*x, tone_2 + a2*tone_1 + a3*x
                tone_1, tone_2 = 2*lows - tone_1, 2*base - tone_2
                # Turbulence of the jet on the loop phase and strength, and a broad-band part.
                swayed += slow*(xorshift(i, TONE_RNG) - swayed)
                pushed += slow*(xorshift(i, TONE_RNG) - pushed)
                high, mid = split - TONE_DAMPING*lows - base, TONE_DAMPING*lows
                turned = (high*tone_cos + mid*tone_sin
                          + TONE_SWAY*flutter*unit*swayed*(mid*tone_cos - high*tone_sin))
                push = max(0., 1 + TONE_PUSH*flutter*unit*pushed)
                left = tone_left/tone_length
                left = (1 - left)/TONE_SWELL if left > 1 - TONE_SWELL else left/(1 - TONE_SWELL)
                tone = (left*left*(3 - 2*left)*min(u, 1.)*tone_limit*s[TONE_HIT]
                        * (push*fast_tanh(k[K_TONE_GAIN]/tone_limit*turned)
                           + TONE_HISS*flutter*xorshift(i, TONE_RNG)))
                tone_left -= 1
            source = k[K_SOURCE]*(entering - entered)
            entered = entering
            # Returning wave of the bore.
            q0 = pos - bore_k
            tap = (c0*bore[q0 & bore_mask] + c1*bore[(q0-1) & bore_mask] + c2*bore[(q0-2) & bore_mask]
                   + c3*bore[(q0-3) & bore_mask] + c4*bore[(q0-4) & bore_mask])
            returning = k[K_ATTENUATION]*filter_tick(tap, b, a, z, 1)
            if k[K_HOLE] > 0:
                hp = i[HOLE_POS]
                hole[hp] = returning
                ha, hb = hole[(hp - hole_k) & hole_mask], hole[(hp - hole_k - 1) & hole_mask]
                i[HOLE_POS] = (hp+1) & hole_mask
                returning = (1 - k[K_HOLE])*returning + k[K_HOLE]*(ha + k[K_HOLE_FRAC]*(hb - ha))
            if not gate and k[K_RELEASE_DAMP] < 1:
                returning *= 1 - min(max(1 - pressure*5, 0.), 1.)*(1 - k[K_RELEASE_DAMP])
            incoming = sign*returning
            # Mouth junction: inertance, radiation and vena contracta loss in closed form.
            drive = source - 2*incoming + mass*velocity + radiation*velocity - pole*radiated
            mouth = 2*drive/(zt + math.sqrt(zt*zt + 4*drag*abs(drive)))
            radiated = radiation*(mouth - velocity) + pole*radiated
            velocity = mouth
            bore[pos] = impedance*mouth + incoming
            pos = (pos+1) & bore_mask
            etas[at] = mouth/max(u, JET_FLOOR) + tone + k[K_TURBULENCE]*min(u, 1.)*xorshift(i, RNG)
            count += 1
            out[n] = fast_tanh(filter_tick(filter_tick(k[K_OUTPUT]*mouth, b, a, z, 2), b, a, z, 3))*k[K_LEVEL]
    i[COUNT], i[EMITTED] = count, emitted
    i[FOOT_LEFT], i[FOOT_NEXT], i[BORE_POS] = foot_left, foot_next, pos
    s[PRESSURE], s[CROSSED], s[LOWPASS], s[ENTERING] = pressure, crossed, lowpass, entered
    s[VELOCITY], s[RADIATED] = velocity, radiated
    s[SPEED], s[SPEED_STEP], s[SPEED_TARGET] = speed, speed_step, speed_target
    s[TONE_LEFT], s[TONE_1], s[TONE_2] = tone_left, tone_1, tone_2
    s[TONE_SWAYED], s[TONE_PUSHED] = swayed, pushed


class JetPipe:
    """State of one sounding jet-drive pipe. compact: buffers of the exact size (organ pipes);
    otherwise large ones, so that an edited voice keeps sounding while its values change."""
    FLOOR = 1 << 14

    def __init__(self, compact=False):
        self.compact = compact
        self.s, self.i = np.zeros(17), np.zeros(9, dtype=np.int64)
        self.env, self.z = np.zeros((2, 4)), np.zeros((4, 2))
        self.b, self.a = np.zeros((4, 3)), np.zeros((4, 3))
        self.bore = self.phases = self.etas = self.hole = np.zeros(0)
        self.level = np.empty(0)
        self.coefficients = None
        self.pending = True

    def reset(self):
        self.pending = True

    def _resize(self, name, size):
        current = len(getattr(self, name))
        if self.compact:
            change = current != size
        else:
            size = max(size, self.FLOOR)
            change = current < size
        if change:
            setattr(self, name, np.zeros(size))
            self.pending = True

    def prepare(self, engine):
        """Coefficients at the values of the engine; its filters are up to date."""
        c = prepare(engine.sr, engine.factor, float(engine.freq),
                    tuple(float(getattr(engine, name)) for name in PARAMETERS),
                    tuple(engine.character.items()), engine.register, engine.pipe_note)
        if c is not self.coefficients:
            self.coefficients = c
            self._resize('bore', c.bore_size)
            self._resize('phases', c.slots)
            self._resize('etas', c.slots)
            self._resize('hole', c.hole_size)
        return c

    def _clear(self, seed):
        for array in (self.s, self.i, self.env, self.z, self.bore, self.phases, self.etas, self.hole):
            array.fill(0)
        self.i[FOOT_NEXT] = 1
        self.i[RNG] = seed
        self.pending = False

    def synthesize(self, engine, work, frames, wind_factors):
        """Fill work at the internal rate; return the wind gain of each output frame."""
        c, gate, runtime = self.prepare(engine), bool(engine.gate), engine.runtime
        runtime.begin(gate, c.limits, engine.rng, True)
        if self.pending:
            self._clear(runtime.seed)
        wind_factors = runtime.wind(engine.character, engine.sr, frames, wind_factors)
        # Excitation, bore loss, output high-pass, radiation low-pass.
        for row, (b, a) in enumerate(((engine.b[0], engine.a[0]), (c.b, c.a),
                                      (engine.b[3], engine.a[3]), (engine.b[4], engine.a[4]))):
            self.b[row], self.a[row] = b, a
        if len(self.level) < frames:
            self.level = np.empty(frames)
        level = self.level[:frames]
        _synthesize(work, level, engine.factor, float(engine.sr*engine.factor), gate, c.k, self.b,
                    self.a, self.z, self.env, self.s, self.i, self.bore, c.bore_k, c.bore_c, self.phases,
                    self.etas, self.hole, wind_factors, runtime.tail)
        return level
