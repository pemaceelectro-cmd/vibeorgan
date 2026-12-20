"""One church, a shared listener and a bounded set of source zones.
All distances are metres; VibeVerb's source/mic x and y are normalized.
No old schemas or per-stop room parameters are accepted.
"""
from dataclasses import dataclass, asdict, fields, replace
from pathlib import Path
import math
from json_io import read_json
from pipe_stereo import LAYOUTS
from division_routing import zone_id, split_zone, key_zone
from legacy_spaces import upgrade_legacy_room
from vibeverb_dsp import (Params, BANDS, PARAM_LIMITS, ROOM_OPTIONAL, LATE_NETWORKS,
                          default_late_network, make_targets)

ROOT = Path(__file__).resolve().parent
PRESET_DIR = ROOT.parent / 'examples/presets' / 'reverb'
ORGAN_EXTENSION = '.organ.json'
MAX_SOURCE_WIDTH = 20.  # schema::maximumSourceWidth
MAX_ZONES = 10  # organ::maxZones: five divisions, C and C-sharp sides
ORGAN_FORMAT = "organ-studio-organ"
ORGAN_VERSION = 6
SOURCE_FIELDS = {"sx", "sy", "sz"}


def number(value, low, high, label):
    if type(value) not in (int, float) or not math.isfinite(value) or not low <= value <= high:
        raise ValueError(f'{label}: expected a number in [{low}, {high}]')
    return float(value)


def label(value):
    if not isinstance(value, str) or not value.strip() or len(value) > 120:
        raise ValueError('Enter a non-empty name (maximum 120 characters)')
    return value


def with_room_defaults(data):
    """Fill the optional fields of older documents and drop the retired ones (legacy_spaces.py)."""
    if not isinstance(data, dict):
        return data
    filled = upgrade_legacy_room(data)
    for key, (_, _, default) in ROOM_OPTIONAL.items():
        filled.setdefault(key, default)
    if 'late_network' not in filled and all(type(filled.get(k)) in (int, float) for k in ('width', 'depth', 'height')):
        filled['late_network'] = default_late_network(filled['width'], filled['depth'], filled['height'])
    return filled


def decode_room(data):
    data = with_room_defaults(data)
    if not isinstance(data, dict) or set(data) != {f.name for f in fields(Params)}:
        raise ValueError('Incomplete or unexpected VibeVerb parameters')
    p = Params(**{**data, 'rt60_bands': tuple(data['rt60_bands']), 'band_gain_db': tuple(data['band_gain_db'])})
    for key, bounds in PARAM_LIMITS.items():
        number(getattr(p, key), *bounds, key)
    for key, (low, high, _) in ROOM_OPTIONAL.items():
        number(getattr(p, key), low, high, key)
    if p.late_network not in LATE_NETWORKS:
        raise ValueError('late_network: expected "single" or "coupled"')
    if not .1 <= p.mz < p.height or not .1 <= p.sz < p.height:
        raise ValueError('Source and listener height must be inside the room')
    make_targets(p, 48000)
    return p


def preset_names():
    return tuple(p.name.removesuffix(ORGAN_EXTENSION)
                 for p in sorted(PRESET_DIR.glob('*'+ORGAN_EXTENSION)))


def load_preset_layout(name):
    if name not in preset_names():
        raise ValueError('Unknown church preset')
    document = read_json(PRESET_DIR / (name + ORGAN_EXTENSION))
    if document.get('format') != ORGAN_FORMAT or document.get('version') != ORGAN_VERSION or document.get('stops') != []:
        raise ValueError('Unsupported church organ template')
    return Layout.decode(document['acoustics'])


def load_preset(name):
    return load_preset_layout(name).room


def shared_room(room):
    """The actual source position is owned solely by each Zone."""
    return replace(room, sx=.5, sy=.12, sz=min(5.5, 34., room.height-.1))


def encode_shared_room(room):
    return {key: value for key, value in asdict(room).items() if key not in SOURCE_FIELDS}


def decode_shared_room(data):
    data = with_room_defaults(data)
    if not isinstance(data, dict) or set(data) != {f.name for f in fields(Params)} - SOURCE_FIELDS:
        raise ValueError('Invalid shared room parameters; source coordinates belong to zones')
    height = number(data['height'], *PARAM_LIMITS['height'], 'Room height')
    return decode_room({**data, 'sx': .5, 'sy': .12, 'sz': min(5.5, 34., height-.1)})


@dataclass(frozen=True)
class Zone:
    id: str
    name: str
    x: float
    y: float
    z: float
    gain_db: float = 0.
    stereo_width: float = 100.
    pipe_layout: str = 'Centered'
    pipe_positions: tuple[float, ...] = ()
    rank_offsets: tuple[float, ...] = ()
    # Width of the windchest along the microphone axis, m: its two ends have their own image
    # sources. None: the distance to the other side of the division (0.5 to 6 m).
    source_width: float | None = None

    def __post_init__(self):
        if not isinstance(self.pipe_positions, (list, tuple)) or not isinstance(self.rank_offsets, (list, tuple)):
            raise ValueError('Pipe positions and rank offsets must be arrays')
        object.__setattr__(self, 'pipe_positions', tuple(self.pipe_positions))
        object.__setattr__(self, 'rank_offsets', tuple(self.rank_offsets))

    def validate(self, room):
        zone_id(self.id)
        label(self.name)
        number(self.x, .05, room.width-.05, 'Source X (m)')
        number(self.y, .05, room.depth-.05, 'Source Y (m)')
        number(self.z, .1, min(34., room.height-.05), 'Source Z (m)')
        number(self.gain_db, -60., 12., 'Zone gain (dB)')
        number(self.stereo_width, 0., 100., 'Zone stereo width (%)')
        if self.source_width is not None:
            number(self.source_width, 0., MAX_SOURCE_WIDTH, 'Source width (m)')
        if self.pipe_layout not in LAYOUTS or len(self.pipe_positions) not in (0, 128) or len(self.rank_offsets) > 32:
            raise ValueError('Invalid pipe layout, MIDI positions or rank offsets')
        for position in self.pipe_positions + self.rank_offsets:
            number(position, -1., 1., 'Pipe position')
        return self

    def params(self, room):
        self.validate(room)
        return replace(room, sx=self.x/room.width, sy=self.y/room.depth, sz=self.z)


def division_pair(room, key, name, x_offset, y_fraction, height):
    """Two diatonic halves, C on plan-left by default. Positions may be reversed."""
    zone_id(key)
    if len(key) > 37:
        raise ValueError('Division ID: maximum 37 characters')
    return tuple(Zone(f'{key}_{side}', f'{name} / {caption}',
                      room.width*(.5+sign*x_offset), room.depth*y_fraction,
                      min(height, room.height-.1, 34.))
                 for side, caption, sign in (('c', 'C', -1), ('cs', 'C-sharp', 1)))


# Local room frame: y=0 is the rear wall behind the main case, +y is
# toward its audience. Default microphones look back along -y. Case offsets
# are in metres, not fractions of the entire church's length or width.
CASE_PLACEMENTS = {
    'great': ('Great', 1.5, 2.8, 5.5),
    'swell': ('Swell', 1.2, 1.3, 7.5),
    'pedal': ('Pedal', 2.8, 1.9, 3.5),
    'positive': ('Positive', .8, 4.5, 4.),
}


# Standard compositions always include Great; the other three
# divisions are independent. JSON identifiers are unchanged.
STANDARD_COMPOSITIONS = {
    'Great': ('great',),
    'Great + Pedal': ('great', 'pedal'),
    'Great + Positive': ('great', 'positive'),
    'Great + Swell': ('great', 'swell'),
    'Great + Positive + Pedal': ('great', 'positive', 'pedal'),
    'Great + Swell + Pedal': ('great', 'swell', 'pedal'),
    'Great + Swell + Positive': ('great', 'swell', 'positive'),
    'Great + Swell + Positive + Pedal': ('great', 'swell', 'positive', 'pedal'),
}


def composition_zones(room, divisions, existing=()):
    """Create only the requested divisions without moving the retained ones.

    Each division always has two C/C-sharp sources.
    Retain acoustic settings only for a complete and valid pair.
    """
    divisions = tuple(divisions)
    if (not 1 <= len(divisions) <= MAX_ZONES // 2
            or len(set(divisions)) != len(divisions)
            or any(d not in CASE_PLACEMENTS for d in divisions)):
        raise ValueError('Choose one to four distinct standard divisions')
    previous = {z.id: z for z in existing}
    zones = []
    for key in divisions:
        pair = tuple(previous.get(f'{key}_{side}') for side in ('c', 'cs'))
        if all(z is not None for z in pair):
            for z in pair:
                z.validate(room)
        else:
            pair = case_pair(room, key, *CASE_PLACEMENTS[key])
        zones.extend(pair)
    return tuple(zones)


def case_pair(room, key, name, half_width, depth, height):
    """Place a pair using local metre offsets, shrinking only in small rooms."""
    x_offset = min(half_width / room.width, .4)
    y_fraction = depth * min(1., room.depth / 12.) / room.depth
    return division_pair(room, key, name, x_offset, y_fraction, height)


def standard_zones(room, layout='gallery'):
    """Illustrative divided windchests, not measured historical positions."""
    if layout == 'single':
        return case_pair(room, 'great', 'Great', 1., 1.8, 3.5)
    if layout not in ('gallery', 'classical', 'antiphonal'):
        raise ValueError('Unknown layout template')
    keys = ('great', 'swell', 'pedal')
    if layout == 'classical':
        keys += ('positive',)
    zones = tuple(z for key in keys for z in case_pair(room, key, *CASE_PLACEMENTS[key]))
    if layout == 'antiphonal':
        zones += division_pair(room, 'antiphonal', 'Antiphonal', min(1.5/room.width, .4), .88, 3.)
    return zones


@dataclass(frozen=True)
class Layout:
    room: Params
    zones: tuple[Zone, ...]
    preset: str = 'Custom'
    stereo_width: float = 0.

    def pitch_channels(self, live=False):
        return tuple(z.id for z in self.zones) + tuple(
            (z.id, 'side') for z in self.zones
            if z.pipe_layout != 'Centered' and (live or self.stereo_width and z.stereo_width))

    def differs_only_in_width(self, other):
        if len(self.zones) != len(other.zones):
            return False
        return replace(self, stereo_width=other.stereo_width,
                       zones=tuple(replace(z, stereo_width=q.stereo_width)
                                   for z, q in zip(self.zones, other.zones))) == other

    def __post_init__(self):
        object.__setattr__(self, 'room', shared_room(self.room))
        object.__setattr__(self, 'zones', tuple(self.zones))

    def validate(self):
        decode_room(asdict(self.room))
        label(self.preset)
        number(self.stereo_width, 0., 100., 'Stereo width (%)')
        if not 2 <= len(self.zones) <= MAX_ZONES or len({z.id for z in self.zones}) != len(self.zones):
            raise ValueError('Provide 2–10 zones in C/C-sharp pairs with unique IDs')
        for z in self.zones:
            z.validate(self.room)
        for division in self.divisions:
            self.require_division(division)
        return self

    def get(self, key):
        for z in self.zones:
            if z.id == key:
                return z
        raise ValueError(f'Zone {key!r} is not defined in this organ')

    @property
    def divisions(self):
        return tuple(dict.fromkeys(split_zone(z.id)[0] for z in self.zones))

    def require_division(self, division):
        zone_id(division)
        self.get(division+'_c')
        self.get(division+'_cs')
        return division

    def zone_for(self, division, midi):
        return self.get(key_zone(division, midi))

    def encode(self):
        self.validate()
        return {'engine': 'VibeVerb 5.1', 'bands_hz': list(BANDS), 'preset': self.preset,
                'room': encode_shared_room(self.room), 'stereo_width': self.stereo_width,
                'zones': [{key: value for key, value in asdict(z).items()
                           if key != 'source_width' or value is not None} for z in self.zones]}

    @classmethod
    def decode(cls, data):
        if (not isinstance(data, dict)
                or set(data) - {'stereo_width'} != {'engine', 'bands_hz', 'preset', 'room', 'zones'}
                or data.get('engine') != 'VibeVerb 5.1'
                or data.get('bands_hz') != list(BANDS)):
            raise ValueError('Unsupported acoustic layout')
        return cls(decode_shared_room(data['room']), tuple(Zone(**z) for z in data['zones']), data['preset'],
                   data.get('stereo_width', 0.)).validate()


def default_layout():
    name = '03 Parish Church Stone'
    return load_preset_layout(name)

