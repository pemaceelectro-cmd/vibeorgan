"""Harmonic flutes (Flûte harmonique, Flûte octaviante) for the examples.

The treble pipes of a harmonic flute have double length and a small hole bored half way
up, so that they sound their octave; the bass keeps ordinary pipes. With the jet drive the
hole is modelled (character ``node_hole``, pipe_character.py): it drains the odd resonances
of the long pipe. The original loop, which has no hole, overblows instead (below). The examples follow
this: each harmonic flute stop gets a break at the sounding note BREAK, the bass
keeps the original voice and the treble uses an overblown voice registered as
'<register> Overblown'. Its pipes run at half the sounding frequency
(frequency_multiplier halved), the open-flue loop is freed with the
`fundamental_lock` character field (docs/PIPE_CHARACTER.md), the bore losses are
lowered, the jet shortened, and each note is retuned so that the octave regime
lands on the sounding pitch.

The search renders native pipes, so it runs once (``python harmonic_flute.py
table``) and is stored in harmonic_flute_overblow.json by sounding MIDI note,
with the break. The example generator applies the stored values
(``overblow_stop``), so the examples stay reproducible. Rerun the table when the
Open Flute bank, the HarmonicFlute derivation or the flue model changes.
"""
import json
import math
import sys
from pathlib import Path

import numpy as np

from bank_io import MODELS
from harmonic_voicing import HARMONICS
from stop_io import Pipe, Voice

ROOT = Path(__file__).resolve().parent
TABLE = ROOT / 'harmonic_flute_overblow.json'
REGISTERS = ('HarmonicFlute', 'HarmonicFlute4')
SUFFIX = ' Overblown'
LOCK = .5          # fundamental_lock of the overblown voices (pipe_character.py)
LOSS_RATIO = 12.   # bore loss low-pass at 12 f instead of about 1.2 f
LOSS_MAX_CUTOFF = 24000.
JETS = (.05, .08, .03, .11, .14)   # jet ratios tried, shortest regime first
MEASURED_KEYS = range(36, 109)     # sounding notes measured (examples use C2-C8)
MAX_SETTLE = .25                   # seconds for the overblown pitch to settle
SETTLE_CENTS = 5.
SR = 48000
# Jet drive: the octave regime of the overblown pipes holds up to about 3.1 kHz sounding
# (docs/jet_drive/04_VOICING.md); higher, the pipe falls to its fundamental. As in the
# smallest pipes of real harmonic flutes, the treble from this sounding note returns to
# ordinary pipes (only the 4' reaches it within the example compasses).
JET_TOP_SOUNDING = 104      # G#7, 3322 Hz
_table = None


def _split(name):
    from pipe_character import split_register
    return split_register(name)


def is_harmonic_flute(voice):
    return voice.kind == 'flue' and _split(voice.name)[0] in REGISTERS


def remapped_trims(row, ix):
    """H2-H8 trims count partials of the pipe. A pipe at half the sounding pitch has the
    sounding partial k at its harmonic 2k: old H2-H4 move to H4, H6, H8, the sounding
    fundamental (new H2) and the half partials (H3, H5, H7) get no trim."""
    old = {h: row[ix[f'harmonic{h}Gain']] for h in HARMONICS}
    for h in HARMONICS:
        row[ix[f'harmonic{h}Gain']] = old[h // 2] if h % 2 == 0 and h // 2 >= 2 else 0.
    return row


def overblown_row(row, ix, jet, offset, level_scale):
    row = remapped_trims(np.array(row, dtype=float), ix)
    row[ix['lossRatio']] = LOSS_RATIO
    row[ix['lossMaxCutoff']] = LOSS_MAX_CUTOFF
    row[ix['jetRatio']] = jet
    row[ix['lengthOffset']] = offset
    row[ix['outputLevel']] = min(4., row[ix['outputLevel']] * level_scale)
    return row


def table():
    global _table
    if _table is None:
        data = json.loads(TABLE.read_text(encoding='utf-8'))
        _table = {'break': data['break'], 'notes': {int(k): v for k, v in data['notes'].items()}}
    return _table


def shift(voice):
    return round(12 * math.log2(voice.voice_ratio))


def overblown_voice(voice):
    """The overblowing treble version of a (possibly styled) harmonic flute voice."""
    from pipe_character import character_for
    ix = MODELS['flue'].PARAM_INDEX
    notes = table()['notes']
    keys = sorted(notes)
    bank = np.array(voice.bank, dtype=float)
    for note in range(128):
        t = notes[min(max(note + shift(voice), keys[0]), keys[-1])]
        bank[note] = overblown_row(bank[note], ix, t['jet'], t['offset'], t['level'])
    base, style = _split(voice.name)
    name = base + SUFFIX + (f' [{style.title()}]' if style else '')
    data = voice.encode()
    data['register'] = name
    data['values'] = [[float(v) for v in row] for row in bank]
    data['frequency_multiplier'] = voice.voice_ratio / 2
    data['character'] = character_for('flue', name)
    if data['character'].get('jet_drive'):
        # Jet drive: the overblown pipe keeps the jet transit of the ordinary pipe of the
        # same sounding pitch (half the jet ratio of a pipe at half that pitch); the
        # table's short jets and retuned lengths serve the original loop only.
        for note in range(128):
            data['values'][note][ix['jetRatio']] = float(voice.bank[note][ix['jetRatio']]) / 2
    stem = voice.source.removesuffix('.voice.organ')
    head, bracket, tail = stem.partition(' [')
    source = f'{head} overblown{bracket}{tail}.voice.organ'
    return Voice.from_data(data, source)


def _split_at(stop, note):
    if note not in stop.sections:
        below = stop.section_at(note)
        stop.add_break(note)
        stop.sections[note].gain = below.gain
        for pipe in below.pipes:
            stop.add_pipe(note, pipe.voice_id, pipe.gain, pipe.curve.copy(), pipe.detune_cents)


def overblow_stop(stop, high=127):
    """Split each harmonic flute stop at the break; the treble pipes use the overblown
    voice. Gains, note gains and detuning are kept, so the level curve already applied
    to the stop still holds (the overblown notes are level-matched). With the jet drive,
    the keys from JET_TOP_SOUNDING up to ``high`` (the last key of the division) return
    to ordinary pipes."""
    targets = {k: v for k, v in stop.library.items() if is_harmonic_flute(v)}
    if not targets:
        return stop
    for key, voice in targets.items():
        brk = table()['break'] - shift(voice)
        if not 0 < brk < 128:
            continue
        _split_at(stop, brk)
        overblown = overblown_voice(voice)
        top = JET_TOP_SOUNDING - shift(voice) if dict(overblown.character).get('jet_drive') else 128
        if brk < top <= high:
            _split_at(stop, top)
        new_key = stop.add_voice(overblown)
        for start, section in stop.sections.items():
            if start < brk or start >= top:
                continue
            for i, pipe in enumerate(section.pipes):
                if pipe.voice_id == key:
                    section.pipes[i] = Pipe(new_key, stop.library[new_key], pipe.gain,
                                            pipe.curve.copy(), pipe.detune_cents)
        if not any(p.voice_id == key for s in stop.sections.values() for p in s.pipes):
            stop.remove_voice(key)
    return stop


# --- Table measurement (native pipes) ---

def _render(row, f, character, seconds=2.):
    # Bass notes may glide for more than a second before their pitch settles.
    from native_pipe import NativePipe
    pipe = NativePipe('flue', row, f, seed=7, character=character)
    pipe.gate = True
    x = pipe.process(int(SR * seconds))
    pipe.close()
    return x


def _pitch(x):
    from pitch_estimator import estimate_pitch
    a = estimate_pitch(x[-int(SR * .4):-int(SR * .2)], SR)
    b = estimate_pitch(x[-int(SR * .2):], SR)
    if not a or not b or abs(1200 * math.log2(a / b)) > 15:
        return None
    return math.sqrt(a * b)


def _rms(x):
    return float(np.sqrt(np.mean(x[-int(SR * .4):] ** 2)))


def _settle(x, target):
    """Seconds until every 100 ms window stays within SETTLE_CENTS of the final pitch."""
    from pitch_estimator import estimate_pitch
    w, hop = SR // 10, SR // 20
    times, cents = [], []
    for i in range(0, len(x) - w + 1, hop):
        p = estimate_pitch(x[i:i + w], SR)
        times.append(i / SR)
        cents.append(None if not p else 1200 * math.log2(p / target))
    final = cents[-1]
    if final is None:
        return None
    settled = None
    for t, c in zip(times, cents):
        if c is None or abs(c - final) > SETTLE_CENTS:
            settled = None
        elif settled is None:
            settled = t
    return settled


def measure_note(row, target, character):
    """Jet ratio, length offset (ms), level factor and settling time for one sounding
    pitch, or None when no steady octave regime is found."""
    ix = MODELS['flue'].PARAM_INDEX
    pipe = target / 2
    free = dict(character, fundamental_lock=LOCK)
    reference = _rms(_render(np.array(row, float), target, character))

    def error(candidate):
        p = _pitch(_render(candidate, pipe, free))
        if not p or not 1.6 < p / pipe < 2.4:   # not the octave regime
            return None
        return 1200 * math.log2(p / target)

    j = ix['lengthOffset']
    for jet in JETS:
        base = overblown_row(row, ix, jet, row[j], 1.)
        x0, e0 = base[j], error(base)
        if e0 is None:
            continue
        x1 = x0 + 50 / pipe
        base[j] = x1
        e1 = error(base)
        for _ in range(10):
            if e1 is None or abs(e1) < .5 or e1 == e0:
                break
            x0, e0, x1 = x1, e1, float(np.clip(x1 - e1 * (x1 - x0) / (e1 - e0), -125, 125))
            base[j] = x1
            e1 = error(base)
        if e1 is None or abs(e1) > abs(e0):
            x1, e1 = x0, e0
        if abs(e1) > 3:
            continue
        base[j] = x1
        x = _render(base, pipe, free)
        return {'jet': jet, 'offset': round(float(x1), 9),
                'level': round(reference / _rms(x), 6), 'cents': round(e1, 2),
                'settle': _settle(x, target)}
    return None


def build_table():
    from catalogue_voicing import extend_voices
    from pitch import sounding_freq
    from stop_io import load_voice
    voices = {v.name: v for v in map(load_voice, (ROOT.parent / 'examples/voices').glob('*.voice.organ'))}
    extend_voices(voices)
    voice = voices['HarmonicFlute']
    assert voice.voice_ratio == 1
    character = dict(voice.character)
    notes = {}
    for note in MEASURED_KEYS:
        notes[note] = measure_note(np.array(voice.bank[note], float), sounding_freq(note), character)
        print(note, notes[note], flush=True)
    good = lambda n: notes[n] is not None and notes[n]['settle'] is not None \
        and notes[n]['settle'] <= MAX_SETTLE
    brk = min(n for n in MEASURED_KEYS if all(good(m) for m in MEASURED_KEYS if m >= n))
    kept = {n: notes[n] for n in MEASURED_KEYS if n >= brk}
    data = {'about': 'harmonic_flute.py: jet ratio, length offset (ms), output level factor, '
                     'tuning error (cents) and settling time (s) of the overblown harmonic '
                     'flute, by sounding MIDI note from the break.',
            'lock': LOCK, 'loss_ratio': LOSS_RATIO, 'break': brk,
            'rejected_below_break': {str(n): notes[n] for n in MEASURED_KEYS if n < brk},
            'notes': {str(k): kept[k] for k in sorted(kept)}}
    TABLE.write_text(json.dumps(data, indent=1) + '\n', encoding='utf-8', newline='\n')
    return brk


if __name__ == '__main__':
    if sys.argv[1:] != ['table']:
        raise SystemExit('usage: python harmonic_flute.py table')
    print('break (sounding MIDI):', build_table())
