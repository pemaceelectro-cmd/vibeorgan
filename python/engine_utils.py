"""Shared parameter handling and cancellation for the physical voice engines."""
import numpy as np
from pitch import check_voice_multiplier, playable_notes, validate_midi_note

SAMPLE_RATE = 48000
BLOCK_SIZE = 256


def apply_parameters(engine, specs, row):
    for spec, value in zip(specs, row):
        setattr(engine, spec[0], float(value))


def validate_parameter_bank(specs, bank, closed_index=None):
    bank = np.asarray(bank, dtype=float)
    if bank.shape != (128, len(specs)) or not np.isfinite(bank).all():
        raise ValueError('Invalid bank shape or non-finite parameters')
    for j, spec in enumerate(specs):
        if np.any(bank[:, j] < spec[2]) or np.any(bank[:, j] > spec[3]):
            raise ValueError('Parameter out of range: ' + spec[0])
    if closed_index is not None and not np.isin(bank[:, closed_index], (0., 1.)).all():
        raise ValueError('Pipe termination must be 0 (open) or 1 (stopped)')
    return bank


def tuning_inputs(specs, bank, notes, multiplier, full, single, subset, closed_index=None):
    bank = validate_parameter_bank(specs, bank, closed_index)
    multiplier = check_voice_multiplier(multiplier)
    allowed = set(playable_notes(multiplier, SAMPLE_RATE))
    requested = {validate_midi_note(m) for m in notes}
    notes = sorted(allowed if full else requested & allowed)
    if not notes:
        raise ValueError('No playable notes selected')
    if single and (full or len(notes) != 1):
        raise ValueError('Select exactly one note for single-note tuning')
    if not (single or subset or full) and len(notes) < 2:
        raise ValueError('Select at least two playable reference notes')
    return bank, notes, multiplier, allowed


def render_cancellable(engine, count, cancelled):
    parts = []
    while count > 0:
        if cancelled():
            raise InterruptedError('Tuning cancelled')
        size = min(count, SAMPLE_RATE // 4)
        parts.append(engine.process(size))
        count -= size
    return np.concatenate(parts)
