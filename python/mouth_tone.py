"""Mouth tone of the example flues: the jet's own whistle at the start of a note.

The engine makes the tone (docs/ATTACK_TRANSIENTS.md): the flow at the upper lip pushes the jet
back at the flue exit, so the jet whistles for the first periods of the note and the pipe takes
over. The voice character sets its length in periods of the pitch (mouth_tone_periods), its
strength at C4 (mouth_tone_db) and the change per octave (mouth_tone_slope). How loud the tone
comes out depends on the pipe, so this tool measures it: for each voice of the examples it
renders notes with and without the tone, and fits the strength and the slope so that the peak of
the tone lies near the target of the style, while every pipe keeps its speech and its regime.

    python mouth_tone.py            # fit every example voice, write mouth_tone.json (minutes)
    python mouth_tone.py --keep D   # after a change of the jet: keep the slope and the length, and
                                    # shift the strength so that the tone stays as loud as in the
                                    # older examples of folder D (git archive of a release)
    python mouth_tone.py --soften D # softer treble: from the voices of the examples of folder D,
                                    # keep the tone up to C4 and let it fall above (minutes)
    python mouth_tone.py --levels F # write the level of the tone of every note to the file F, then
    python mouth_tone.py --match F  # after a change of the engine: keep the slope and the length,
                                    # and shift the strength to find the levels of F again
    python mouth_tone.py --bass     # fit the extra strength in the bass (mouth_tone_bass) of every
                                    # voice on recorded pipes, the rest of the table is kept
    python mouth_tone.py --check    # every note of the stored table: levels and speech

Then run pipe_character.py, which copies the table into the examples.
"""
import argparse
import json
import math
import re
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent
TABLE = ROOT / 'mouth_tone.json'
SR = 48000
# Peak of the tone relative to the held fundamental (dB) and its length (periods), by style:
# light for the Classical (Baroque) voices, very light for the Romantic and symphonic ones,
# whose nicked languids suppress the mouth tones [voiced; sources in ATTACK_TRANSIENTS.md].
TARGETS = {'classical': (-20., 20.), None: (-24., 20.), 'romantic': (-34., 14.)}
STRENGTHS = np.arange(-78., 13., 6.)
NOTES = range(36, 109, 4)  # the keyboards start at C2
ROUNDS = 8  # fits of a voice: each caps the strength of the notes the full check refused
FIELDS = ('mouth_tone_periods', 'mouth_tone_db', 'mouth_tone_slope', 'mouth_tone_bass')
# A voice whose tone would exceed the target by more than this on a note gets none: its jet is
# close to another regime (the narrow Romantic strings, whose nicking kills the tone anyway).
EXCESS_DB = 15.
# A note is safe when the held level moves by less than 0.3 dB and the fundamental does not
# speak later by more than 30 % and 4 ms (10 % and 1.5 ms before the speech was slowed).
# The tone differs from one attack to the next: the delay is the median of the attacks, and
# LATE times that limit bounds the slowest one.
HELD_DB, DELAY, DELAY_MS, LATE = .3, .3, 4., 3.
# Softer treble [voiced]: fall of the tone above C4 (dB per octave), and how far under the plain
# attack a bass tone is hidden (dB). One slope serves the whole compass, so the bass rises a little.
FALL, HIDDEN_DB = 5., 6.
# Strength and slope chosen by listening; the other voices follow the rule of soften().
HEARD = {'Principal [Classical]': (-46., 6.), 'Bourdon [Classical]': (-41., 3.5),
         'Open Flute [Classical]': (-33., 2.5), 'Gambe [Classical]': (-62., 9.),
         'Principal [Romantic]': (-62., 9.)}


# Bass chiff [recorded pipes of three organs, then chosen by listening]: power between the partials
# at the attack, A weighted, re the held note (dB), at C2 and from C3 to C4; other styles lower.
BASS_TARGETS = {'open': (-18., -21.), 'stopped': (-14., -22.), 'string': (-20., -20.)}
BASS_STYLE = {'classical': 0., None: -4., 'romantic': -8.}
# Wished strengths (dB) nearer to the trial heard by the user: a few loud pipes (F#2, A2) hold the
# fit of these ranks back. The safety checks still lower them.
BASS_HEARD = {'Bourdon': 8., 'Bourdon [Classical]': 12., 'Gambe': 39., 'Principal [Romantic]': 3.}
BASS_STEPS = np.arange(0., 55., 6.)
# A voice without mouth tone gets one that stays inaudible above C4.
BASS_ONLY = {'romantic': (14., -80., 9.), None: (20., -80., 9.)}


def example_voices(examples):
    """The jet-drive voices of the examples, one per register."""
    found = {}

    def walk(node):
        if isinstance(node, dict):
            if (node.get('format') == 'organ-studio-bank' and node['type'] == 'flue'
                    and node.get('character', {}).get('jet_drive')):
                found.setdefault(node['register'], node)
            for value in node.values():
                walk(value)
        elif isinstance(node, list):
            for value in node:
                walk(value)

    for path in sorted(examples.rglob('*.json')) + sorted(examples.rglob('*.voice.organ')):
        if 'calibration' not in path.parts:
            walk(json.loads(path.read_text(encoding='utf-8')))
    return dict(sorted(found.items()))


def sounding(voice, note):
    """Frequency of the pipe and sounding pitch (the octave of an overblown harmonic flute)."""
    f = 440*2**((note - 69)/12)*voice['frequency_multiplier']
    return f, f*voice['character'].get('speaking_mode', 1.)


def render(voice, note, seed, seconds, tone=None, wind=None):
    from native_pipe import NativePipe
    character = {k: v for k, v in voice['character'].items() if k not in FIELDS}
    if tone:
        character.update(zip(FIELDS, tone))
    pipe = NativePipe('flue', voice['values'][note], sounding(voice, note)[0], seed, character)
    pipe.gate = True
    out = np.empty(int(seconds*SR))
    return pipe.process_into(out, None if wind is None else np.full(len(out), wind))


def fundamental(x, f):
    """Envelope of the fundamental, over two periods."""
    width = int(2*SR/f)
    total = np.cumsum(np.r_[0, x*np.exp(-2j*np.pi*f*np.arange(len(x))/SR)])
    return 2*np.abs(total[width:] - total[:-width])/width


def measure(plain, toned, f):
    """Peak of the added tone (dB re the held fundamental), its frequency / f and its length
    (ms above -12 dB), change of the held level (dB), speech without and with the tone (ms).

    The tone is the power that the plain attack does not have, two frames earlier or later
    either: the difference of the two signals would also count the partials of the pipe, whose
    phase and timing change a little with the tone."""
    before, after = fundamental(plain, f), fundamental(toned, f)
    tail = int(.1*SR)
    held = np.median(before[-tail:])
    size = max(512, int(6*SR/f))
    window, padded = np.hanning(size), max(4096, 2*size)
    hop = max(48, size//8)
    starts = range(0, min(len(plain) - size, int(30/f*SR) + size), hop)
    before_power, after_power = (
        np.array([np.abs(np.fft.rfft(y[i:i+size]*window, padded))**2 for i in starts])
        for y in (np.r_[np.zeros(size//2), x] for x in (plain, toned)))
    around = np.pad(before_power, ((2, 2), (0, 0)), 'edge')
    around = np.max([around[k:k+len(before_power)] for k in range(5)], axis=0)
    spectra = np.sqrt(np.maximum(after_power - around, 0))*4/size
    axis = np.fft.rfftfreq(padded, 1/SR)
    band = (axis > 3.4*f) & (axis < min(10*f, 16000))
    peaks = spectra[:, band].max(1)/held
    top = peaks.argmax()
    speech = [np.argmax(e > held/2)/SR*1000 for e in (before, after)]
    return (20*math.log10(peaks[top] + 1e-9), axis[band][spectra[top][band].argmax()]/f,
            np.count_nonzero(peaks > peaks[top]/4)*hop/SR*1000,
            20*math.log10(np.median(after[-tail:])/held + 1e-9), *speech)


def safe(runs):
    """Whether one note keeps its held level and its speech, from several attacks."""
    late = [(m[5] - m[4])/(DELAY*m[4] + DELAY_MS) for m in runs]
    return (all(abs(m[3]) < HELD_DB for m in runs) and np.median(late) <= 1 and max(late) <= LATE)


def usable(voice, note):
    pipe, pitch = sounding(voice, note)
    return pipe > 21 and 30 < pitch < 3000


def scan(job):
    """Median level and safety of one note against the strength."""
    voice, note, periods = job
    f = sounding(voice, note)[1]
    seconds = max(.35, 40/f)
    plain = {seed: render(voice, note, seed, seconds) for seed in (1, 2)}
    rows = []
    for strength in STRENGTHS:
        found = [measure(plain[s], render(voice, note, s, seconds, (periods, strength, 0.)), f)
                 for s in plain]
        rows.append((np.mean([m[0] for m in found]), safe(found)))
    return f, rows


def fit(target, rows, caps):
    """Strength at C4 and slope: levels nearest the target among those safe on every note.
    caps holds the strengths allowed on the notes that failed the full check."""
    best = None
    octaves = np.array([math.log2(f/261.6255653) for f, _ in rows])
    levels = np.array([[level for level, _ in r] for _, r in rows])
    # Safe up to a strength: every weaker one is safe too.
    limits = np.array([STRENGTHS[np.argmin(ok)] - 6 if not all(ok) else STRENGTHS[-1]
                       for ok in ([s for _, s in r] for _, r in rows)])
    limits = np.minimum(limits, caps)
    for slope in np.arange(-6., 15.1, .5):
        for db in np.arange(-78., 12.1, 1.):
            strength = np.clip(db + slope*octaves, -78, 12)
            if np.any(strength > limits):
                continue
            got = np.array([np.interp(s, STRENGTHS, row) for s, row in zip(strength, levels)])
            error = got - target
            cost = np.mean(np.where(error > 0, 1.5*error, -error)**2)
            if best is None or cost < best[0]:
                best = cost, float(db), float(slope), got
    return best


def check(job):
    """One note with the stored tone, at three wind pressures; None when it is not used."""
    voice, note, tone = job
    f = sounding(voice, note)[1]
    # An overblown harmonic flute takes longer to settle on its octave.
    seconds = max(.5, 60/f)*(3 if voice['character'].get('speaking_mode', 1.) > 1 else 1)
    out = []
    for seed, wind in ((1, None), (2, None), (3, None), (4, None), (5, .94), (9, 1.06)):
        plain = render(voice, note, seed, seconds, None, wind)
        out.append(measure(plain, render(voice, note, seed, seconds, tone, wind), f))
    return note, f, out


def loudness_of_tone(job):
    """Median peak of the tone of one note (dB) and whether the note is safe at every wind."""
    _, _, results = check(job)
    return float(np.median([m[0] for m in results])), safe(results)


def level_table(pool, voices):
    """Median level of the tone of every other note, by voice."""
    found = {}
    for register, voice in voices.items():
        tone = tuple(voice['character'].get(k, 0.) for k in FIELDS)
        if tone[0]:
            notes = [n for n in range(36, 109) if usable(voice, n)][::2]
            found[register] = [[n, r[0]] for n, r in zip(
                notes, pool.map(loudness_of_tone, [(voice, n, tone) for n in notes]))]
    return found


def match(pool, voices, wanted):
    """Table whose tones have the levels of an older engine (level_table()), on safe notes only."""
    table = {}
    for register, rows in wanted.items():
        voice = voices[register]
        old = tuple(voice['character'].get(k, 0.) for k in FIELDS)
        table[register] = shifted(pool, register, voice, old, *zip(*rows))
    return {register: tone for register, tone in table.items() if tone}


def shifted(pool, register, voice, old, some, wanted):
    """Settings old with the strength that gives the wanted levels on the notes some, lowered
    until every note is safe; None if there is none."""
    notes = [n for n in range(36, 109) if usable(voice, n)]
    db = old[1]
    for _ in range(5):
        got = [r[0] for r in pool.map(loudness_of_tone, [(voice, n, (old[0], db, *old[2:])) for n in some])]
        error = float(np.median(np.array(got) - wanted))
        if abs(error) < 1:
            break
        db = float(np.clip(round(db - error), -80, 20))
    for _ in range(ROUNDS):
        results = list(pool.map(loudness_of_tone, [(voice, n, (old[0], db, *old[2:])) for n in notes],
                                chunksize=4))
        unsafe = [n for n, r in zip(notes, results) if not r[1]]
        if not unsafe or db <= -80:
            break
        db = max(-80., db - 3)
    print(f'{register:34s} {old[1]:5.0f} -> {db:4.0f} dB {old[2]:+5.1f} dB/oct  tone '
          f'{np.median(wanted):.0f} -> {np.median([r[0] for r in results]):.0f} dB',
          f'left out: {unsafe}' if unsafe else '', flush=True)
    return None if unsafe else dict(zip(FIELDS, (old[0], db, *old[2:])))


def keep(pool, voices, older):
    """Table whose tones are as loud as those of the older voices, on safe notes only."""
    table = {}
    for register, before in older.items():
        old = tuple(before['character'].get(k, 0.) for k in FIELDS)
        if not old[0] or register not in voices:
            continue
        voice = voices[register]
        notes = [n for n in range(36, 109) if usable(voice, n)]
        some = notes[::5]
        wanted = [r[0] for r in pool.map(loudness_of_tone, [(before, n, old) for n in some])]
        tone = shifted(pool, register, voice, old, some, wanted)
        if tone:
            table[register] = tone
    return table


def attack_peak(x, f):
    """Strongest partial of an attack in the band of the tone (dB re the held fundamental)."""
    held = np.median(fundamental(x, f)[-int(.1*SR):])
    size = max(512, int(6*SR/f))
    window, padded = np.hanning(size), max(4096, 2*size)
    axis = np.fft.rfftfreq(padded, 1/SR)
    band = (axis > 3.4*f) & (axis < min(10*f, 16000))
    x = np.r_[np.zeros(size//2), x]
    top = max(np.abs(np.fft.rfft(x[i:i+size]*window, padded))[band].max()
              for i in range(0, min(len(x) - size, int(30/f*SR) + size), max(48, size//8)))
    return 20*math.log10(top*4/size/held + 1e-9)


def soften_scan(job):
    """Level of the tone of one note at its present strength, then against the strength; level of
    the plain attack; strongest safe setting."""
    voice, note = job
    f = sounding(voice, note)[1]
    seconds = max(.35, 40/f)
    periods, db, slope, _ = (voice['character'].get(k, 0.) for k in FIELDS)
    now = float(np.clip(db + slope*math.log2(f/261.6255653), -80, 20))
    plain = {seed: render(voice, note, seed, seconds) for seed in (1, 2)}
    rows = []
    for strength in (now, *STRENGTHS):
        found = [measure(plain[s], render(voice, note, s, seconds, (periods, float(strength), 0.)), f)
                 for s in plain]
        rows.append((np.mean([m[0] for m in found]), safe(found)))
    unsafe = [s for s, (_, ok) in zip(STRENGTHS, rows[1:]) if not ok and s > now]
    return (f, rows[0][0], [level for level, _ in rows[1:]],
            np.mean([attack_peak(x, f) for x in plain.values()]),
            max(now, unsafe[0] - 6) if unsafe else STRENGTHS[-1])


def soften_fit(rows, caps):
    """Strength at C4 and slope: the tone keeps its level up to C4 and falls above."""
    octaves = np.array([math.log2(f/261.6255653) for f, *_ in rows])
    now, hidden, limits = (np.array([r[k] for r in rows]) for k in (1, 3, 4))
    hidden = hidden - HIDDEN_DB
    near = np.abs(octaves) < .7
    # A mixture rank that lies wholly above starts from its lowest notes.
    middle = np.median(now[near] if np.any(near) else now[:len(now)//3 + 1])
    want = np.where(octaves <= 0, now, np.minimum(now, middle - FALL*octaves))
    low = octaves < -.5
    weight = np.select([low, octaves < .7, octaves > 1.95], [1., 4., .5], 1.)
    best = None
    for slope in np.arange(-6., 15.1, .5):
        for db in np.arange(-80., 12.1, 1.):
            strength = np.clip(db + slope*octaves, -80, 20)
            if np.any(strength > limits) or any(db + slope*o > cap for o, cap in caps):
                continue
            got = np.array([np.interp(s, STRENGTHS, r[2]) for s, r in zip(strength, rows)])
            error = np.where(low, np.maximum(got, hidden) - np.maximum(want, hidden), got - want)
            cost = np.sum(weight*np.where(error > 0, .7*error, -error)**2)
            if best is None or cost < best[0]:
                best = cost, float(db), float(slope)
    return best


def soften(pool, voices):
    """Table with a softer tone in the treble, from the voices' present one."""
    table = {}
    for register, voice in voices.items():
        old = tuple(voice['character'].get(k, 0.) for k in FIELDS)
        if not old[0]:
            continue
        notes = [n for n in range(36, 109) if usable(voice, n)]
        rows, caps = None, []
        for _ in range(ROUNDS):
            if register in HEARD:
                tone = (old[0], *HEARD[register], *old[3:])
            else:
                rows = rows or list(pool.map(soften_scan, [(voice, n) for n in notes[::4]]))
                best = soften_fit(rows, caps)
                if best is None:
                    tone, results = old, None
                    break
                tone = (old[0], *best[1:], *old[3:])
            results = list(pool.map(check, [(voice, n, tone) for n in notes], chunksize=4))
            unsafe = [f for _, f, r in results if not safe(r)]
            if not unsafe:
                break
            octaves = [math.log2(f/261.6255653) for f in unsafe]
            caps += [(o, tone[1] + tone[2]*o - 3) for o in octaves]
        else:
            tone = old  # no safe setting: unchanged
        table[register] = dict(zip(FIELDS, tone))
        print(f'{register:34s} {old[1]:5.0f} dB {old[2]:+5.1f} -> {tone[1]:5.0f} dB {tone[2]:+5.1f} dB/oct',
              'unchanged' if tone == old else '', flush=True)
    return table


def bass_level(x, f, settled):
    """Power between the partials at the attack (dB A re the held note): the whistle and the
    breath, without the partials, which overshoot in their own way. settled: held part (s)."""
    size = int(8*SR/f)
    axis = np.fft.rfftfreq(max(8192, 2*size), 1/SR)
    h = axis/f
    band = (h > 3.4) & (axis < min(20*f, 9000)) & (np.abs(h - np.round(h)) > .32)
    a = axis**2
    weight = (12194.**2*a**2/((a + 20.6**2)*np.sqrt((a + 107.7**2)*(a + 737.9**2))*(a + 12194.**2)))**2
    x = np.r_[np.zeros(size), x]
    window = np.hanning(size)

    def powers(start, stop):
        i = np.arange(start, min(stop, len(x) - size), max(48, size//12))
        frames = x[i[:, None] + np.arange(size)]*window
        return np.abs(np.fft.rfft(frames, 2*(len(axis) - 1), axis=1))**2*weight
    held = powers(size + int(settled*SR), len(x))
    attack = powers(0, size + int((.2 + 30/f)*SR))[:, band].sum(1).max()
    return 10*math.log10(max(attack - np.median(held[:, band].sum(1)), 0)/np.median(held.sum(1)) + 1e-9)


def bass_scan(job):
    """Bass chiff of one note against the extra strength."""
    voice, note, tone = job
    f = sounding(voice, note)[1]
    settled = .25 + 60/f
    return [np.mean([bass_level(render(voice, note, seed, settled + .3, (*tone[:3], step)), f, settled)
                     for seed in (1, 2)]) for step in BASS_STEPS]


def lost_attacks(job):
    """Attacks that miss the fundamental, or bring it late, where the same note without the extra
    strength does not: how many at +/-6 % of wind, then at +/-10 % (of 10 each)."""
    voice, note, tone = job
    f = sounding(voice, note)[1]
    seconds = max(.7, 60/f)
    lost = []
    for winds in ((.94, 1.06), (.9, 1.1)):
        count = 0
        for wind in winds:
            runs = []
            for extra in (0., tone[3]):
                envelopes = [fundamental(render(voice, note, seed, seconds, (*tone[:3], extra), wind), f)
                             for seed in range(1, 6)]
                held = [np.median(e[-int(.1*SR):]) for e in envelopes]
                runs.append([(h, np.argmax(e > h/2)/SR) for h, e in zip(held, envelopes)])
            level, speech = np.median(runs[0], axis=0)
            bad = [sum(h < level*.63 or t > 1.5*speech + .02 for h, t in run) for run in runs]
            count += max(0, bad[1] - bad[0])
        lost.append(count)
    return lost


def bass(pool, voices, stored):
    """The stored table with the extra strength of the bass: nearest the targets, on safe notes."""
    from pipe_character import split_register
    table = {}
    for register, voice in voices.items():
        style = split_register(register)[1]
        old = stored.get(register)
        tone = tuple(old[k] for k in FIELDS[:3]) if old else BASS_ONLY.get(style, BASS_ONLY[None])
        octave = {n: math.log2(sounding(voice, n)[1]/261.6255653) for n in range(24, 109) if usable(voice, n)}
        low = [n for n in octave if n >= 36 and octave[n] < 0]
        if not low:  # a high rank keeps its table
            if old:
                table[register] = dict(zip(FIELDS, (*tone, 0.)))
            continue
        closed = voice['values'][60][25] > .5
        family = 'stopped' if closed else 'string' if voice['character'].get('cut_up') == .37 else 'open'
        first, rest = BASS_TARGETS[family]
        some = low[::max(1, round(len(low)/8))]
        got = np.array(list(pool.map(bass_scan, [(voice, n, tone) for n in some])))
        want = np.array([np.interp(octave[n], (-2., -1.), (first, rest)) for n in some]) + BASS_STYLE[style]
        want = np.maximum(want, got[:, 0])
        steps = np.arange(0., BASS_STEPS[-1] + 1)
        error = np.array([[np.interp(k, BASS_STEPS, row) for row in got] for k in steps]) - want
        share = np.array([min(1., -octave[n] + .2) for n in some])  # near C4 the rise is partial
        # Absolute errors: one pipe that is loud by nature does not hold back the others.
        cost = (share*np.where(error > 0, 1.5*error, -error)).sum(1)
        wished = extra = BASS_HEARD.get(register, float(steps[cost.argmin()]))
        notes = [n for n in octave if n >= 36 and (octave[n] < 1 or not old)]
        while extra > 0:
            results = pool.map(check, [(voice, n, (*tone, extra)) for n in notes], chunksize=2)
            unsafe = [n for n, _, r in results if not safe(r)]
            if not unsafe:
                lost = pool.map(lost_attacks, [(voice, n, (*tone, extra)) for n in low])
                unsafe = [n for n, (near, far) in zip(low, lost) if near > 0 or far > 1]
            if not unsafe:
                break
            print(f'  {register}: {extra:.0f} dB unsafe at', unsafe, flush=True)
            extra = max(0., extra - 3)
        if old or extra > 0:
            table[register] = dict(zip(FIELDS, (*tone, extra)))
        level = [np.interp(extra, BASS_STEPS, row) for row in got]
        print(f'{register:34s} {family:8s} bass +{extra:.0f} dB (wished {wished:.0f})  chiff',
              ' '.join(f'{b:.0f}>{a:.0f}({w:.0f})' for b, a, w in zip(got[:, 0], level, want)), flush=True)
    return table


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--examples', type=Path, default=ROOT.parent / 'examples')
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--bass', action='store_true')
    parser.add_argument('--only', help='with --bass: voices whose name matches this pattern')
    parser.add_argument('--keep', type=Path, metavar='D')
    parser.add_argument('--soften', type=Path, metavar='D')
    parser.add_argument('--levels', type=Path, metavar='F')
    parser.add_argument('--match', type=Path, metavar='F')
    args = parser.parse_args()
    from pipe_character import split_register
    voices = example_voices(args.examples)
    table = {} if not args.check else json.loads(TABLE.read_text(encoding='utf-8'))
    with ProcessPoolExecutor() as pool:
        if args.check:
            wrong = 0
            for register, tone in table.items():
                voice = voices[register]
                tone = tuple(tone.get(k, 0.) for k in FIELDS)
                jobs = [(voice, n, tone) for n in range(36, 109) if usable(voice, n)]
                results = list(pool.map(check, jobs, chunksize=4))
                bad = [n for n, _, r in results if not safe(r)]
                wrong += len(bad)
                levels = [np.median([m[0] for m in r]) for _, _, r in results]
                print(f'{register:34s} tone {np.median(levels):5.0f} dB '
                      f'({min(levels):.0f} to {max(levels):.0f})', 'unsafe notes' if bad else 'ok', bad or '')
            print(f'{wrong} unsafe notes')
            return int(wrong > 0)
        if args.levels:
            args.levels.write_text(json.dumps(level_table(pool, voices)), encoding='utf-8')
            return 0
        if args.match:
            table = match(pool, voices, json.loads(args.match.read_text(encoding='utf-8')))
        if args.bass:
            stored = json.loads(TABLE.read_text(encoding='utf-8'))
            table = bass(pool, {k: v for k, v in voices.items() if re.search(args.only or '', k)}, stored)
            if args.only:
                table = dict(sorted({**stored, **table}.items()))
        if args.keep:
            table = keep(pool, voices, example_voices(args.keep))
        if args.soften:
            table = soften(pool, example_voices(args.soften))
        for register, voice in voices.items() if not (args.keep or args.soften or args.match or args.bass) else ():
            target, periods = TARGETS.get(split_register(register)[1], TARGETS[None])
            notes = [n for n in range(36, 109) if usable(voice, n)]
            scanned = [n for n in NOTES if n in notes]
            rows = list(pool.map(scan, [(voice, n, periods) for n in scanned]))
            caps = [math.inf]*len(rows)
            for _ in range(ROUNDS):
                best = fit(target, rows, caps)
                if best is None or max(best[3]) > target + EXCESS_DB:
                    best = None
                    break
                tone = (periods, best[1], best[2], 0.)
                failed = [(n, f) for n, f, r in pool.map(check, [(voice, n, tone) for n in notes], chunksize=4)
                          if not safe(r)]
                if not failed:
                    break
                rows += pool.map(scan, [(voice, n, periods) for n, _ in failed])
                caps += [best[1] + best[2]*math.log2(f/261.6255653) - 3 for _, f in failed]
            else:
                best = None
            if best is None:
                print(f'{register:34s} no safe tone: left out', flush=True)
                continue
            table[register] = dict(zip(FIELDS, tone))
            print(f'{register:34s} {best[1]:5.0f} dB {best[2]:+5.1f} dB/oct  tone '
                  f'{np.median(best[3]):.0f} dB ({min(best[3]):.0f} to {max(best[3]):.0f})', flush=True)
    TABLE.write_text(json.dumps(table, indent=2, ensure_ascii=False) + '\n', encoding='utf-8')
    return 0


if __name__ == '__main__':
    raise SystemExit(main())
