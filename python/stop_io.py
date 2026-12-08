"""Read-only voice pitch, independent pipe gains, and current stop primitives."""
from dataclasses import dataclass, field
import math
from pathlib import Path
import numpy as np
import bank_io as io
from json_io import normalize_suffix, read_json
from pitch import midi_freq, frequency_status, validate_midi_note

FORMAT = 'organ-studio-stop'
EXTENSION = '.stop.json'
MAX_PIPES = 32
MAX_GAIN = 16.
MAX_DETUNE_CENTS = 50.


def check_detune(value):
    if isinstance(value, bool):
        raise ValueError('Invalid detune')
    cents = float(value)
    if not math.isfinite(cents) or abs(cents) > MAX_DETUNE_CENTS:
        raise ValueError('Detune must be between -50 and +50 cents')
    return cents


def check_gain(value):
    if isinstance(value, bool):
        raise ValueError('Invalid gain')
    gain = float(value)
    if not math.isfinite(gain) or not 0 <= gain <= MAX_GAIN:
        raise ValueError('Invalid linear gain (range 0–16)')
    return gain


def stop_path(path):
    return normalize_suffix(path, EXTENSION, 'stop')


def check_curve(values):
    curve = np.asarray(values, dtype=float)
    if curve.shape != (128,) or not np.isfinite(curve).all() or np.any(curve < 0) or np.any(curve > MAX_GAIN):
        raise ValueError('Invalid pipe attenuation curve')
    return curve.copy()


@dataclass(frozen=True, eq=False)
class Voice:
    """Validated voice bank; serialize only when saving or exporting."""
    name: str
    kind: str
    bank: np.ndarray = field(repr=False)
    voice_ratio: float
    references: frozenset
    source: str = ''
    character: tuple = ()  # (key, value) pairs of the optional voice character, sorted

    @classmethod
    def from_data(cls, data, source=''):
        if not isinstance(source, str):
            raise ValueError('Invalid voice source')
        (kind, name), bank, refs = io.decode_bank(data)
        bank = bank.copy()
        bank.flags.writeable = False
        return cls(name, kind, bank, io.voice_multiplier(data), frozenset(refs), source,
                   tuple(sorted(io.voice_character(data).items())))

    def encode(self):
        return io.encode_bank((self.kind, self.name), self.bank, tuple(self.references),
                              self.voice_ratio, dict(self.character))

    def same_as(self, other):
        return (self.name == other.name and self.kind == other.kind
                and self.source == other.source and self.voice_ratio == other.voice_ratio
                and self.references == other.references
                and self.character == other.character
                and np.array_equal(self.bank, other.bank))


@dataclass(frozen=True)
class ResolvedPipe:
    """One read-only playback description; never modifies the editable stop."""
    pipe: "Pipe"
    midi: int
    frequency: float | None
    gain: float
    output_gain: float
    reason: str = ''

    @property
    def audible(self):
        return self.frequency is not None and self.output_gain > 0

    @property
    def slot(self):
        # Keep the actual object alive instead of relying on a recycled id().
        return self.pipe, self.pipe.definition, self.midi, self.frequency


@dataclass(eq=False)
class Pipe:
    """One assignment of a shared voice to a keyboard section."""
    voice_id: str
    definition: Voice
    gain: float = 1.
    curve: np.ndarray = field(default_factory=lambda: np.ones(128))
    detune_cents: float = 0.

    def __post_init__(self):
        self.gain = check_gain(self.gain)
        self.detune_cents = check_detune(self.detune_cents)
        self.curve = check_curve(self.curve)

    @property
    def name(self):
        return self.definition.name

    @property
    def source(self):
        return self.definition.source

    @property
    def kind(self):
        return self.definition.kind

    @property
    def bank(self):
        return self.definition.bank

    @property
    def ratio(self):
        return self.definition.voice_ratio

    def target(self, midi, sr=48000, cents=None):
        nominal = midi_freq(validate_midi_note(midi)) * self.ratio
        cents = check_detune(self.detune_cents if cents is None else cents)
        target = nominal * 2. ** (cents / 1200.)
        return target, frequency_status(nominal, sr) or frequency_status(target, sr)

    def resolve(self, midi, section_gain=1., sr=48000):
        midi = validate_midi_note(midi)
        target, reason = self.target(midi, sr)
        if reason:
            return ResolvedPipe(self, midi, None, 0., 0., reason)
        gain = check_gain(self.gain) * check_gain(section_gain) * float(self.curve[midi])
        output = gain * self.bank[midi, io.MODELS[self.kind].PARAM_INDEX['outputLevel']]
        return ResolvedPipe(self, midi, target, gain, float(output))


def load_voice(path):
    path = Path(path)
    data = read_json(path)
    return Voice.from_data(data, path.name)
