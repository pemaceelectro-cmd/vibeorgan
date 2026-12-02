"""Shared keyboard-to-sounding pitch contract, independent of the DSP models."""
import math
from fractions import Fraction
from operator import index

FOOTAGES = {"32'": .25, "16'": .5, "10 2/3'": .75, "8'": 1., "5 1/3'": 1.5, "4'": 2., "3 1/5'": 2.5, "2 2/3'": 3., "2 2/7'": 3.5, "2'": 4., "1 3/5'": 5., "1 1/3'": 6., "1 1/7'": 7., "1'": 8., "8/9'": 9., "4/5'": 10., "2/3'": 12., "1/2'": 16., "1/3'": 24.}

NOTE_NAMES = ("C", "C♯", "D", "D♯", "E", "F", "F♯", "G", "G♯", "A", "A♯", "B")

def note_name(m):
    return NOTE_NAMES[m % 12] + str(m // 12 - 1)

def midi_freq(m):
    return 440.*2**((m-69)/12)

def check_voice_multiplier(value):
    if isinstance(value, bool):
        raise ValueError('Invalid frequency multiplier')
    f = float(value)
    if not math.isfinite(f) or not .25 <= f <= 64:
        raise ValueError('Voice multiplier must be between 1/4 and 64')
    return f

def parse_voice_multiplier(text):
    text = str(text).strip()
    return check_voice_multiplier(FOOTAGES[text] if text in FOOTAGES else float(Fraction(text.replace(',', '.'))))

def sounding_freq(m, multiplier=1.):
    return midi_freq(m)*multiplier

MIN_SOUNDING_HZ = 20.0
NYQUIST_FRACTION = .45

def frequency_status(freq, sr=48000):
    if not math.isfinite(sr) or sr < 8000:
        raise ValueError('Invalid sample rate')
    if not math.isfinite(freq):
        return 'Invalid frequency'
    if freq < MIN_SOUNDING_HZ:
        return 'Below 20 Hz'
    if freq >= NYQUIST_FRACTION*sr:
        return 'Nyquist guard'
    return ''

def validate_frequency(freq, sr=48000):
    reason = frequency_status(freq, sr)
    if reason:
        raise ValueError(reason)
    return freq

def playable_notes(multiplier=1., sr=48000):
    multiplier = check_voice_multiplier(multiplier)
    return tuple(m for m in range(128) if not frequency_status(sounding_freq(m, multiplier), sr))

def extreme_notes(multiplier=1., sr=48000):
    notes = playable_notes(multiplier, sr)
    return sorted(set(notes[:24]+notes[-32:]))


def validate_midi_note(note):
    if isinstance(note, bool):
        raise ValueError('MIDI note must be an integer from 0 to 127')
    try:
        note = index(note)
    except TypeError as exc:
        raise ValueError('MIDI note must be an integer from 0 to 127') from exc
    if not 0 <= note <= 127:
        raise ValueError('MIDI note out of range')
    return note
