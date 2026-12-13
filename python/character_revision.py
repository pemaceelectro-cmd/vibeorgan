"""Conservative, post-oscillator voicing revision for the calibrated factory.

The corrections are editorial dB trims, not measured historical spectra.
Only the radiation equalizer is changed: delay, wind, reed mechanics, chiff,
and detuning remain intact. Weak high partials are not artificially created.
Run once on the pre-revision factory, then regenerate the example library.
"""
from pathlib import Path
import argparse
import numpy as np
from bank_io import validate_bank
from harmonic_voicing import VOICING_NAMES, VOICING_TOOL_DB
from json_io import read_json, write_json_atomic

# H2 through H8. Distinguish solo reeds from the more brilliant chorus reeds.
# Keep stopped-flute corrections on odd partials, since the model is symmetric.
TRIMS = {
    'Principal': (0, 1, 1, 1, 0, 0, 0),
    'Bourdon': (0, -2, 0, -2, 0, -1, 0),
    'Octave': (0, 1, 1, 1, 0, 0, 0),
    'Open Flute': (-2, -1, -2, -2, -2, -2, -2),
    'Subbass': (0, -2, 0, -3, 0, -2, 0),
    'Super Octave': (0, 1, 1, 0, 0, 0, 0),
    'Principal Bass': (1, 1, 0, 0, -1, -1, -1),
    'Gedackt': (0, 1, 0, 1, 0, 0, 0),
    'Flute 4': (-1, 0, -1, -2, -2, -2, -2),
    'Nazard': (-1, 1, -1, 0, -1, 0, -1),
    'Tierce': (-1, 0, -1, 0, -1, -1, -1),
    'Larigot': (-1, 0, -1, -1, -1, -1, -1),
    'Piccolo': (-1, 0, -1, -1, -1, -1, -1),
    'Twelfth': (0, 1, 1, 0, 0, 0, 0),
    'Principal 1 1/3': (0, 1, 0, 0, 0, 0, 0),
    'Principal 1': (0, 1, 0, 0, 0, 0, 0),
    'Salicional': (0, 1, 1, 1, 1, 0, 0),
    'Gambe': (0, 1, 2, 3, 3, 1, 0),
    'Trompette': (0, 1, 2, 2, 2, 1, 1),
    'Bombarde': (1, 1, 0, 0, -1, -2, -2),
    'Clairon': (0, 1, 1, 2, 2, 1, 1),
    'Hautbois': (-2, 1, -1, 2, 0, -2, -3),
    'Cromorne': (-2, 1, -2, 2, -2, 1, -2),
    'Basson': (1, 0, -1, -2, -3, -3, -4),
    'Clarinette': (-3, 1, -3, 1, -3, 0, -2),
    # Vox humana already has a dedicated, pitch-dependent formant model.
    'Vox humana': (0, 0, 0, 0, 0, 0, 0),
}


def revise_factory(document):
    """Apply bounded trims to the calibrated source bank, preserving its schema."""
    for record in document['presets']:
        name = record['register']
        bank = np.asarray(record['values'], dtype=float)
        columns = [record['parameters'].index(key) for key in VOICING_NAMES]
        bank[:, columns] = np.clip(bank[:, columns] + TRIMS[name],
                                   -VOICING_TOOL_DB, VOICING_TOOL_DB)
        record['values'] = validate_bank(record['type'], bank).tolist()
    return document


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('source', type=Path, help='Pre-revision factory JSON')
    parser.add_argument('destination', type=Path, help='New factory JSON')
    args = parser.parse_args()
    if args.source.resolve() == args.destination.resolve():
        parser.error('Use a separate source file to avoid applying the trims twice.')
    write_json_atomic(args.destination, revise_factory(read_json(args.source)))
