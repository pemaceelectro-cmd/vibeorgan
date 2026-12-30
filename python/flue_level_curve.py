"""Keyboard level curve of flue stops, shared by the revoicing tool and the example generators.

Perceived level is constant up to C4 (MIDI 60), then falls 3 dB per octave (docs/FLUE_COMPASS_VOICING.md:
the treble was heard too loud against the bass with the former 1.5 dB per octave above F#4). Voices are revoiced towards it once (``revoice_flues.py``). The generators then correct
what remains for each stop as a whole (several ranks, mixture breaks, tonal styles) through the
pipes' ``note_gains``, using the perceived level of every flue voice stored in
``flue_loudness.json`` (measured by ``revoice_flues.py table``).
"""
import hashlib
import json
import math
from pathlib import Path

import numpy as np

KNEE_KEY = 60              # C4.
FALL_DB_PER_OCTAVE = 3.
ANCHOR_KEYS = range(60, 72)  # The C4 octave keeps its level.
USED_KEYS = range(24, 109)   # C1-C8: every compass and rank of the examples lies inside.
TABLE = Path(__file__).with_name('flue_loudness.json')
_table = None


def target_db(key):
    return -FALL_DB_PER_OCTAVE * max(0, key - KNEE_KEY) / 12


def voice_key(multiplier, values, character=None):
    """Identity of a voice's acoustic content, as stored in documents. A jet-drive voice
    (docs/jet_drive/04_VOICING.md) also depends on its character; other voices keep the
    key of their bank alone. The mouth tone and the bass rise of the chiff end before the held
    note, so they do not count."""
    # 12 significant digits: the last bits of a generated value differ from one platform
    # (NumPy, libm) to another, and the same voice must keep the same key everywhere.
    content = (float(multiplier), [[float(f'{float(v):.12g}') for v in row] for row in values])
    if character and character.get('jet_drive'):
        content += (sorted((k, float(v)) for k, v in character.items()
                           if not k.startswith('mouth_tone_') and k != 'chiff_bass'),)
    return hashlib.sha1(repr(content).encode()).hexdigest()


def local_fit(levels, half_width=6):
    """Levels smoothed by a local linear fit over +/- half_width notes."""
    keys = sorted(levels)
    out = {}
    for k in keys:
        near = [j for j in keys if abs(j - k) <= half_width]
        if len(near) < 3:
            out[k] = levels[k]
            continue
        slope, intercept = np.polyfit(near, [levels[j] for j in near], 1)
        out[k] = float(slope * k + intercept)
    return out


def loudness_table():
    global _table
    if _table is None:
        _table = json.loads(TABLE.read_text(encoding='utf-8')) if TABLE.exists() else {}
    return _table


def follow_level_curve(stop, low=USED_KEYS.start, high=USED_KEYS.stop - 1):
    """Scale the note_gains of a flue stop so that the stop as a whole follows the curve.

    The stop keeps the level of its C4 octave. Notes are never raised above the local trend of
    their current level, so the correction fixes steps (breaks, rank changes) without raising
    the bass again. Stops containing reeds, and voices missing from the table, are left as they
    are. Applying it twice gives the same gains (within rounding).
    """
    table = loudness_table()
    if not table:
        return stop
    keys = {}
    for voice_id, voice in stop.library.items():
        if voice.kind != 'flue':
            return stop
        data = voice.encode()
        keys[voice_id] = voice_key(data['frequency_multiplier'], data['values'], data.get('character'))
        if keys[voice_id] not in table:
            return stop
    starts = sorted(stop.sections)
    loud = {}
    for note in range(low, high + 1):
        section = stop.sections[max(s for s in starts if s <= note)]
        power = 0.
        for pipe in section.pipes:
            level = table[keys[pipe.voice_id]].get(str(note))
            gain = pipe.gain * pipe.curve[note] * section.gain
            if level is not None and gain > 0:
                power += gain * gain * 10 ** (level / 10)
        if power > 0:
            loud[note] = 10 * math.log10(power)
    if len(loud) < 2:
        return stop
    anchor = [k for k in loud if k in ANCHOR_KEYS] or list(loud)
    offset = sum(loud[k] - target_db(k) for k in anchor) / len(anchor)
    trend = local_fit(loud)
    for note, level in loud.items():
        factor = 10 ** ((min(offset + target_db(note), trend[note]) - level) / 20)
        section = stop.sections[max(s for s in starts if s <= note)]
        for pipe in section.pipes:
            pipe.curve[note] = min(16., round(float(pipe.curve[note] * factor), 6))
    return stop
