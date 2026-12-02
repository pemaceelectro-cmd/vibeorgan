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

def encode_bank(key, bank, refs, frequency_multiplier=1.):
    kind, name = key
    return {'format': FORMAT, 'version': 7, 'type': kind, 'model': 'jet_drive' if kind == 'flue' else 'organ_reed', 'register': name, 'frequency_multiplier': check_voice_multiplier(frequency_multiplier), 'offset_unit': 'ms', 'parameters': [p[0] for p in MODELS[kind].PARAMS], 'values': validate_bank(kind, bank).tolist(), 'references': sorted(validate_refs(refs))}

def decode_bank(data):
    if not isinstance(data, dict) or set(data) != {'format', 'version', 'type', 'model', 'register', 'frequency_multiplier', 'offset_unit', 'parameters', 'values', 'references'} or data.get('format') != FORMAT or type(data.get('version')) is not int or data.get('version') != 7 or data.get('type') not in MODELS:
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
