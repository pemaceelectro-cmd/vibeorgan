"""Typed, validated organ bank format."""
from pitch import check_voice_multiplier
from engine_utils import validate_parameter_bank
from json_io import normalize_suffix, read_json, require_number, require_list
import math
from pathlib import Path
import numpy as np
import flue_tuning as flue
import reed_tuning as reed

MODELS = {'flue': flue, 'reed': reed}
DEFAULT_REFERENCES = set(range(0, 128, 12))|{69, 127}
FORMAT = 'organ-studio-bank'
VOICE_EXTENSION = '.voice.organ'
VOICE_FILETYPES = [('Organ voice', '*.voice.organ')]

# Optional voice-wide pipe character, mirrored from OrganDocumentInternal.h.
# Every default is an exact bypass; a voice without the object sounds as before.
CHARACTER_BOUNDS = {
    'formant_hz': (0., 8000.),       # fixed formant at a sounding pitch of 139 Hz; 0 disables
    'formant_slope': (0., 1.),       # F = formant_hz * (f / 139) ** formant_slope
    'formant_gain_db': (-24., 24.),
    'formant_q': (.5, 20.),
    'wander_depth': (0., .05),       # peak fraction of the wind pressure
    'wander_rate_hz': (.05, 20.),
    'wind_sensitivity': (0., 2.),    # response to tremulant and reservoir pressure
    'wind_pitch_cents': (-5., 5.),   # flue pitch rise per 1 % of wind pressure
    'chiff_db': (-12., 12.),         # flue attack noise change; steady breath noise kept
    'chiff_periods': (0., 200.),     # chiff length in periods of the pitch; 0 keeps chiffDecay
    'chiff_spread_db': (0., 6.),     # range of a fixed per-pipe chiff increase
    'fundamental_lock': (0., 1.),    # open flue loop: 1 keeps the fundamental peak, 0 lets it overblow
    # Jet drive (docs/jet_drive/02_JET_MODEL.md): jet_drive = 1 selects the physical jet
    # model; the other fields act only then (their defaults are physical values).
    'jet_drive': (0., 1.),           # 0 original loop, 1 jet drive
    'jet_height': (.05, 1.),         # jet thickness h / mouth height W
    'cut_up': (.2, 3.),              # mouth height W, relative to the authored jet length
    'labium_offset': (-1., 1.),      # labium offset y0 / h
    'jet_convection': (.2, .7),      # convection speed of the perturbations / jet speed
    'jet_growth': (.05, 1.),         # spatial growth rate alpha_i * h
    'foot_pressure_rise': (.2, 200.),  # foot time constant (ms)
    'mouth_loss': (0., 10.),         # 1 / alpha_vc^2 (vena contracta)
    'turbulence': (0., 1.),          # jet turbulence
    'mouth_width': (.1, .4),         # mouth width / pipe circumference
    'speaking_mode': (1., 3.),       # resonance the pipe speaks on (2: harmonic flute octave)
    'cut_up_slope': (-.5, .5),       # cut-up x (f / C4)^-slope above C4 (treble cut lower)
    'node_hole': (0., .5),           # share drained by a hole at mid-length (harmonic flutes)
    'mouth_tone_periods': (0., 100.),  # jet whistle of the attack: length in periods; 0 = off
    'mouth_tone_db': (-80., 20.),    # its strength at C4, relative to the held fundamental
    'mouth_tone_slope': (-24., 24.),   # its change in dB per octave above C4
    'jet_growth_slope': (0., 1.),    # jet_growth x (C4 / f)^slope below C4, at most 1
    'mouth_tone_bass': (0., 60.),    # extra mouth tone (dB): full from C3 down, none from C5 up
    'chiff_bass': (0., 12.),         # rise of the attack noise in dB per octave below C4
}


def validate_character(value):
    """Return a validated copy of a voice character object ({} when absent)."""
    if value is None:
        return {}
    if not isinstance(value, dict) or set(value) - set(CHARACTER_BOUNDS):
        raise ValueError('Invalid voice character')
    out = {}
    for key, raw in value.items():
        lo, hi = CHARACTER_BOUNDS[key]
        number = require_number(raw)
        if not lo <= number <= hi:
            raise ValueError(f'Voice character {key} out of range')
        out[key] = float(number)
    if 0 < out.get('formant_hz', 0) < 200:
        raise ValueError('Voice formant frequency out of range')
    if out.get('jet_drive', 0.) not in (0., 1.):
        raise ValueError('Voice jet_drive must be 0 or 1')
    if out.get('speaking_mode', 1.) != int(out.get('speaking_mode', 1.)):
        raise ValueError('Voice speaking_mode must be a whole number')
    return dict(sorted(out.items()))  # canonical key order


def chiff_noise(attack, sustain, chiff_db):
    """Compiled (noiseAttack, noiseSustain) for a chiff change, as in PipeCompiler.cpp:
    the attack peak is scaled and attack * sustain, the steady breath, is kept."""
    scaled = min(max(2., attack), attack * 10 ** (chiff_db / 20))
    return scaled, (min(1., attack * sustain / scaled) if scaled > 0 else sustain)


def register_hash(name):
    """FNV-1a of the register name: the seed of the per-pipe chiff spread."""
    h = 2166136261
    for byte in name.encode('utf-8'):
        h = ((h ^ byte) * 16777619) & 0xffffffff
    return h


def chiff_spread(name, note):
    """Fixed fraction in [0, 1) for one pipe, as chiffShape in PipeCompiler.cpp."""
    h = ((register_hash(name) ^ note) * 16777619) & 0xffffffff
    h ^= h >> 16
    h = (h * 0x85ebca6b) & 0xffffffff
    h ^= h >> 13
    h = (h * 0xc2b2ae35) & 0xffffffff
    h ^= h >> 16
    return h / 4294967296.


def chiff_shape(attack, sustain, decay, frequency, character, register=None, note=0):
    """Compiled (noiseAttack, noiseSustain, chiffDecay) of one flue pipe, as chiffShape in
    PipeCompiler.cpp. register=None (a preview pipe) has no per-pipe spread."""
    db, d = character.get('chiff_db', 0.), decay
    periods = character.get('chiff_periods', 0.)
    if periods > 0:
        d = min(decay, max(.03, periods / frequency))
        db += 15 * math.log10(decay / d)
    spread = character.get('chiff_spread_db', 0.)
    if spread > 0 and register is not None:
        db += spread * chiff_spread(register, note)
    db += character.get('chiff_bass', 0.) * max(0., math.log2(261.6255653 / frequency))
    return (*chiff_noise(attack, sustain, db), d)


def voice_character(data):
    return validate_character(data.get('character'))


def factory_characters():
    """Voice character of each factory preset that defines one."""
    data = read_json(Path(__file__).with_name('factory_presets.json'))
    return {(rec['type'], rec['register']): validate_character(rec['character'])
            for rec in data['presets'] if rec.get('character')}


def voice_save_path(path):
    return normalize_suffix(path, VOICE_EXTENSION, 'voice')


def validate_bank(kind, bank):
    return validate_parameter_bank(MODELS[kind].PARAMS, bank,
                                   flue.CLOSED_INDEX if kind == 'flue' else None)

def load_factory_catalog():
    """Return banks, native footages and metadata in the catalog's order."""
    data = read_json(Path(__file__).with_name('factory_presets.json'))
    if data['format'] != 'organ-studio-factory' or data['version'] != 5:
        raise ValueError('Invalid factory format')
    banks, multipliers, details = {}, {}, {}
    from preset_catalog import PRIORITY_INDEX
    for rec in sorted(data['presets'], key=lambda record: PRIORITY_INDEX[record['register']]):
        kind = rec['type']
        key = (kind, rec['register'])
        if key in banks or kind not in MODELS:
            raise ValueError('Invalid or duplicate factory preset')
        if rec['parameters'] != [p[0] for p in MODELS[kind].PARAMS] or rec['offset_unit'] != 'ms':
            raise ValueError('Invalid factory parameter schema')
        banks[key] = validate_bank(kind, rec['values'])
        multipliers[key] = check_voice_multiplier(rec['frequency_multiplier'])
        details[key] = (rec['family'], rec['description'])
    return banks, multipliers, details


def validate_refs(refs):
    if not isinstance(refs, (list, set, tuple)) or any(type(m) != int or not 0 <= m <= 127 for m in refs) or len(set(refs)) < 2:
        raise ValueError('Invalid reference notes')
    return set(refs)

def voice_multiplier(data):
    return check_voice_multiplier(data["frequency_multiplier"])

def encode_bank(key, bank, refs, frequency_multiplier=1., character=None):
    kind, name = key
    data = {'format': FORMAT, 'version': 7, 'type': kind, 'model': 'jet_drive' if kind == 'flue' else 'organ_reed', 'register': name, 'frequency_multiplier': check_voice_multiplier(frequency_multiplier), 'offset_unit': 'ms', 'parameters': [p[0] for p in MODELS[kind].PARAMS], 'values': validate_bank(kind, bank).tolist(), 'references': sorted(validate_refs(refs))}
    character = validate_character(character)
    if character:
        data['character'] = character
    return data

def decode_bank(data):
    if not isinstance(data, dict) or set(data) - {'character'} != {'format', 'version', 'type', 'model', 'register', 'frequency_multiplier', 'offset_unit', 'parameters', 'values', 'references'} or data.get('format') != FORMAT or type(data.get('version')) is not int or data.get('version') != 7 or data.get('type') not in MODELS:
        raise ValueError('Unsupported voice format; create a current version 7 voice')
    kind = data['type']
    if data.get('model') != ('jet_drive' if kind == 'flue' else 'organ_reed'):
        raise ValueError('Pipe type and model do not match')
    require_number(data["frequency_multiplier"])
    voice_multiplier(data)
    if data.get('offset_unit') != 'ms':
        raise ValueError('Unknown delay offset unit')
    names = [p[0] for p in MODELS[kind].PARAMS]
    if data.get('parameters') != names:
        raise ValueError('Parameters do not match the selected model')
    name = data['register']
    if not isinstance(name, str) or not name.strip():
        raise ValueError('Invalid register name')
    refs = validate_refs(require_list(data['references'], 128))
    voice_character(data)
    for row in require_list(data['values'], 128):
        for value in require_list(row, len(names)):
            require_number(value)
    return (kind, name), validate_bank(kind, data['values']), refs


def propagated_bank(kind, row, reference_midi, decay_db_per_octave=0.):
    row = np.asarray(row, dtype=float)
    decay = float(decay_db_per_octave)
    if type(reference_midi) != int or not 0 <= reference_midi <= 127 or not math.isfinite(decay) or decay < 0:
        raise ValueError('Invalid propagation settings')
    result = validate_bank(kind, np.tile(row, (128, 1)))
    model = MODELS[kind]
    j = model.PARAM_INDEX['outputLevel']
    gain = row[j]
    diameter = model.PARAM_INDEX['boreDiameter']
    result[:, diameter] = np.clip(row[diameter]*2.**(-(np.arange(128)-reference_midi)/16.),
                               model.PARAMS[diameter][2], model.PARAMS[diameter][3])
    if decay == 0 or gain == 0:
        return result
    hi = model.PARAMS[j][3]
    with np.errstate(over='ignore', under='ignore'):
        logs = math.log(gain)-math.log(10)/20*decay*(np.arange(128)-reference_midi)/12
        result[:, j] = np.exp(np.minimum(logs, math.log(hi)))
    result[reference_midi, j] = gain
    return result
