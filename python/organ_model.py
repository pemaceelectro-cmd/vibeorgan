"""Portable instrument document; the only persisted owner of church acoustics."""
from dataclasses import dataclass
from pathlib import Path

from json_io import require_number, read_json, write_json_atomic, normalize_suffix
from organ_layout import (Layout, default_layout, label, ORGAN_FORMAT,
                          ORGAN_VERSION, ORGAN_EXTENSION)
from section_stop import Stop
from stop_io import check_gain
from pitch import validate_midi_note
from wind_supply import validate_wind

MAX_STOPS = 64
ORGAN_FILETYPES = [('Organ', '*' + ORGAN_EXTENSION)]
ORGAN_EXAMPLES = Path(__file__).resolve().parent.parent / 'examples' / 'organs'
# The 50 documented catalogue organs (export_organs.py), outside the repository (.gitignore).
CATALOGUE_ORGANS = Path(__file__).resolve().parent.parent / 'bonus' / 'organs'


@dataclass
class RegistrationEntry:
    stop: Stop
    enabled: bool = True

    def __post_init__(self):
        if type(self.enabled) is not bool:
            raise ValueError('Invalid registration flag')

    def encode(self):
        if type(self.enabled) is not bool:
            raise ValueError('Invalid registration flag')
        return {'enabled': self.enabled, 'stop': self.stop.encode()}


def default_compass(division):
    # Standard modern manual: 61 keys; pedal: 32 keys, from MIDI C2.
    return (36, 67 if division == 'pedal' else 96)


def check_compass(value):
    if not isinstance(value, (tuple, list)) or len(value) != 2:
        raise ValueError('Expected two MIDI compass endpoints')
    low, high = map(validate_midi_note, value)
    if low > high:
        raise ValueError('Reversed division compass')
    return low, high


# Persistent model: registration, MIDI compasses and acoustic layout.
# This document does not contain recursive audio engine states.
class Organ:
    def __init__(self, name='New organ', layout=None):
        self.name = name
        self.layout = default_layout() if layout is None else layout.validate()
        self.compasses = {d: default_compass(d) for d in self.layout.divisions}
        self.master = .5
        self.couplers = frozenset()  # (played division, sounding division), unison
        self.registration: list[RegistrationEntry] = []
        self.wind_supply = None

    def validate_layout(self, layout):
        layout.validate()
        for entry in self.registration:
            layout.require_division(entry.stop.division_id)
        return layout

    def set_couplers(self, pairs):
        """Set direct unison couplers atomically; no recursive transmission."""
        validated = set()
        for pair in pairs:
            if not isinstance(pair, (list, tuple)) or len(pair) != 2:
                raise ValueError('Expected played and sounding divisions')
            played, sounding = pair
            self.layout.require_division(played)
            self.layout.require_division(sounding)
            if played == sounding or tuple(pair) in validated:
                raise ValueError('Self-coupling or duplicate coupler')
            validated.add(tuple(pair))
        self.couplers = frozenset(validated)

    def sounding_divisions(self, midi, division):
        midi = validate_midi_note(midi)
        low, high = self.compass(division)
        if not low <= midi <= high:
            return ()
        targets = {division} | {s for p, s in self.couplers if p == division}
        return tuple(d for d in self.layout.divisions if d in targets
                     and self.compass(d)[0] <= midi <= self.compass(d)[1])

    def compass(self, division):
        self.layout.require_division(division)
        return check_compass(self.compasses.get(division, default_compass(division)))

    def set_layout(self, layout):
        self.validate_layout(layout)
        self.compasses = {d: self.compasses.get(d, default_compass(d)) for d in layout.divisions}
        if self.wind_supply is not None and set(self.wind_supply["division_reservoirs"]) != set(layout.divisions):
            self.wind_supply = None
        self.layout = layout
        self.couplers = frozenset((p, s) for p, s in self.couplers if p in layout.divisions and s in layout.divisions)

    def stops_for_key(self, midi, division=None):
        """One manual in normal use; None is an explicit tutti diagnostic."""
        midi = validate_midi_note(midi)
        targets = None if division is None else self.sounding_divisions(midi, division)
        for stop in self.enabled_stops():
            if targets is not None and stop.division_id not in targets:
                continue
            low, high = self.compass(stop.division_id)
            if low <= midi <= high and stop.master > 0:
                yield stop

    def add_stops(self, stops, enabled=True):
        """Validate the entire import before changing the registration."""
        stops = tuple(stops)
        if len(self.registration) + len(stops) > MAX_STOPS:
            raise ValueError('Maximum 64 stops')
        entries = []
        for stop in stops:
            self.layout.require_division(stop.division_id)
            entries.append(RegistrationEntry(Stop.decode(stop.encode()), enabled))
        self.registration.extend(entries)

    def add_stop(self, stop, enabled=True):
        self.add_stops((stop,), enabled)

    def replace_stop(self, index, stop):
        """Replace an edited stop atomically, retaining its registration flag."""
        self.layout.require_division(stop.division_id)
        replacement = Stop.decode(stop.encode())
        self.registration[index].stop = replacement

    def remove_stop(self, index):
        return self.registration.pop(index)

    def assign_division(self, index, division):
        self.registration[index].stop.division_id = self.layout.require_division(division)

    def enabled_stops(self):
        return (entry.stop for entry in self.registration if entry.enabled)

    def encode(self):
        if len(self.registration) > MAX_STOPS:
            raise ValueError('Maximum 64 stops')
        self.validate_layout(self.layout)
        data = {'format': ORGAN_FORMAT, 'version': ORGAN_VERSION,
                'name': label(self.name), 'master_gain': check_gain(self.master),
                'acoustics': self.layout.encode(),
                'compasses': {d: list(self.compass(d)) for d in self.layout.divisions},
                'couplers': [list(pair) for pair in sorted(self.couplers)],
                'stops': [entry.encode() for entry in self.registration]}
        if self.wind_supply is not None:
            data['wind_supply'] = validate_wind(self.wind_supply, self.layout.divisions)
        return data

    @classmethod
    def decode(cls, data):
        if (not isinstance(data, dict)
                or set(data) - {'wind_supply'} != {'format', 'version', 'name', 'master_gain', 'acoustics', 'compasses', 'couplers', 'stops'}
                or data['format'] != ORGAN_FORMAT or type(data['version']) is not int
                or data['version'] != ORGAN_VERSION):
            raise ValueError('Unsupported organ format; use version 6')
        items = data['stops']
        if not isinstance(items, list) or len(items) > MAX_STOPS:
            raise ValueError('Invalid registration')
        organ = cls(label(data['name']), Layout.decode(data['acoustics']))
        organ.master = check_gain(require_number(data['master_gain']))
        organ.wind_supply = validate_wind(data.get('wind_supply'), organ.layout.divisions)
        compasses = data['compasses']
        if not isinstance(compasses, dict) or set(compasses) != set(organ.layout.divisions):
            raise ValueError('Provide a compass for each division')
        organ.compasses = {d: check_compass(c) for d, c in compasses.items()}
        if not isinstance(data['couplers'], list):
            raise ValueError('Invalid couplers')
        organ.set_couplers(data['couplers'])
        for item in items:
            if not isinstance(item, dict) or set(item) != {'enabled', 'stop'}:
                raise ValueError('Invalid registration entry')
            stop = Stop.decode(item['stop'])
            organ.layout.require_division(stop.division_id)
            organ.registration.append(RegistrationEntry(stop, item['enabled']))
        return organ

    @classmethod
    def load(cls, path):
        return cls.decode(read_json(path))

    def save(self, path):
        return write_json_atomic(normalize_suffix(path, ORGAN_EXTENSION, 'organ'),
                                 self.encode(), final_newline=True)
