"""Pure division identifiers and C/C-sharp windchest routing."""
from pitch import validate_midi_note

DEFAULT_DIVISION = 'great'


def zone_id(value):
    if (not isinstance(value, str) or not 1 <= len(value) <= 40
            or not all(c.isascii() and (c.isalnum() or c in '-_') for c in value)):
        raise ValueError('Zone ID: use 1–40 ASCII letters, digits, hyphens or underscores')
    return value


def split_zone(key):
    division, sep, side = zone_id(key).rpartition('_')
    if not sep or side not in ('c', 'cs') or not division:
        raise ValueError('Zone IDs must end in _c or _cs')
    return division, side


def key_zone(division, midi):
    return zone_id(division) + ('_cs' if validate_midi_note(midi) % 2 else '_c')
