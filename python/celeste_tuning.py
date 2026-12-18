"""Detuning of celeste ranks: a beat rate that changes slowly along the compass.

A fixed detune in cents doubles the beat at every octave: the former +5 cents beat 0.4 Hz at
C3 and 6 Hz at C7. Celestes are usually tuned note by note to a nearly even beat within the
0.5-5 Hz range, slower in the bass (Pykett, "Undulating stops in the pipe organ",
https://colinpykett.org.uk/undulating-stops-in-the-pipe-organ.htm). Here the beat is 2 Hz at
C4, falls as (f / C4)^0.75 below it (1.2 Hz at C3) and rises as (f / C4)^0.25 above it
(2.8 Hz at C6). An Unda maris is tuned flat and beats more slowly (0.6 times).

The stop format keeps one detune per pipe and section, so a celeste rank gets one section
every three semitones (at most 1 dB of beat-rate step); the cents of a section are those of
its middle note. Editorial values, not measurements of a named instrument.
"""
import math

BEAT_C4_HZ = 2.
BASS_EXPONENT, TREBLE_EXPONENT = .75, .25
UNDA_FACTOR = .6
SECTION_SEMITONES = 3
LAST_SECTION = 108  # one section from here to the top of the compass
C4_HZ = 440 * 2 ** (-9 / 12)


def beat_hz(frequency, flat=False):
    ratio = frequency / C4_HZ
    beat = BEAT_C4_HZ * ratio ** (BASS_EXPONENT if ratio < 1 else TREBLE_EXPONENT)
    return beat * (UNDA_FACTOR if flat else 1.)


def detune_cents(midi, ratio=1., flat=False):
    """Detune (cents) of the celeste pipe of a key, sharp or (Unda maris) flat."""
    f = 440 * 2 ** ((midi - 69) / 12) * ratio
    b = beat_hz(f, flat)
    cents = 1200 * math.log2((f - b) / f if flat else (f + b) / f)
    return round(cents, 2)


def celeste_sections(start, ratio=1., flat=False):
    """(first key, cents) of the celeste sections from `start` to the top of the compass."""
    keys = list(range(start, LAST_SECTION, SECTION_SEMITONES)) + [LAST_SECTION]
    return [(k, detune_cents(k + 1, ratio, flat)) for k in keys if k >= start]
