"""Editorial style-specific radiation voicing, independent of oscillator tuning.

Profiles are relative corrections in dB, not measured historical pipe spectra.
A smooth frequency-dependent fade is already provided by harmonic_voicing.
"""
from dataclasses import dataclass
from pathlib import Path
import numpy as np
from bank_io import MODELS, encode_bank
from pipe_character import apply_to_voice, character_for, offset_trims
from style_levels import correction_db
from harmonic_voicing import VOICING_NAMES, VOICING_TOOL_DB
from preset_catalog import CATALOG
from stop_io import Voice
from pitch import sounding_freq
from vox_humana_profile import style_corrections
from example_names import english_file_label


@dataclass(frozen=True)
class Tone:
    partials: tuple[float, ...]
    level_db: float = 0.


# Chorus principals, stopped flutes, open flutes/mutations, strings, chorus reeds,
# solo reeds and short-resonator reeds are deliberately not voiced alike.
PROFILES = {
    'classical': {
        'Principal': Tone((2, 4, 5, 6, 6, 6, 6), 0),
        'Stopped flute': Tone((0, 3, 0, 3, 0, 2, 0), -1),
        'Open flute': Tone((2, 2, 2, 2, 2, 2, 2), -1),
        'Flute mutation': Tone((1, 3, 2, 2, 2, 2, 2), 0),
        'String': Tone((-1, -2, -3, -3, -3, -3, -3), -2),
        'Chorus reed': Tone((0, 2, 2, 3, 3, 4, 4), -1),
        'Solo reed': Tone((-1, 2, -1, 3, -1, 2, 0), -1),
        'Short-resonator reed': Tone((0, 2, 0, 3, 0, 2, 0), -1),
    },
    'romantic': {
        'Principal': Tone((-2, -4, -5, -6, -7, -7, -7), 1),
        'Stopped flute': Tone((0, -3, 0, -4, 0, -5, 0), 1),
        'Open flute': Tone((-3, -4, -5, -5, -6, -6, -6), 1),
        'Flute mutation': Tone((-1, -2, -3, -4, -4, -5, -5), -1),
        'String': Tone((2, 3, 3, 4, 4, 4, 4), -1),
        'Chorus reed': Tone((3, 3, 2, 1, 0, -1, -2), 2),
        'Solo reed': Tone((1, 2, 1, 1, 0, -1, -2), 0),
        'Short-resonator reed': Tone((0, 0, 0, 0, 0, -1, -2), 0),
    },
}
# Speech of the flue pipes (docs/PIPE_CHARACTER.md, "Attack transient"). The foot
# pressure overshoot after the pallet opens speeds up the jet, which favours the next
# mode (octave, or twelfth when stopped) before the fundamental settles. Classical
# voicing (open toes, little or no nicking) gives a large, quick overshoot and a fast
# rise; Romantic voicing (closed toes, nicks) almost none and a slower rise.
# windSustain is the held fraction of the peak pressure; pressure is rescaled so the
# held pressure, hence the steady tone, is unchanged. The jet drive takes its held
# pressure from pressure alone (its foot reaches pressure / windSustain at the peak),
# so for a jet voice pressure is kept as it is (docs/jet_drive/JET_DRIVE_REPORT.md).
SPEECH = {
    'classical': {'windSustain': .6, 'windDecay': 2., 'windAttack': .5},
    'romantic': {'windSustain': .95, 'windDecay': 1., 'windAttack': 2.},
}
FAMILIES = {p.name: p.family for p in CATALOG}
FAMILIES.update({'Quint 5 1/3': 'Principal', 'Gross Quint 10 2/3': 'Principal',
                 'Principal 2/3': 'Principal', 'Principal 1/2': 'Principal',
                 'Principal 1/3': 'Principal'})


def voiced_speech(bank, style, jet=False):
    """Flue bank with the style's foot-pressure overshoot and rise; steady tone kept.

    jet: the voice uses the jet drive, whose held pressure is pressure itself."""
    speech = SPEECH.get(style)
    if not speech:
        return bank
    model = MODELS['flue']
    ix = model.PARAM_INDEX
    bank = np.array(bank, dtype=float)
    held = bank[:, ix['pressure']] * bank[:, ix['windSustain']]
    bank[:, ix['windSustain']] = speech['windSustain']
    if not jet:
        bank[:, ix['pressure']] = np.clip(held / speech['windSustain'], 0, 4)
    for name in ('windDecay', 'windAttack'):
        lo, hi = model.PARAMS[ix[name]][2:4]
        bank[:, ix[name]] = np.clip(bank[:, ix[name]] * speech[name], lo, hi)
    return bank


def uses_jet(voice):
    """True when the voice speaks with the jet drive, now or once the factory character
    is applied (pipe_character.py)."""
    factory = character_for(voice.kind, voice.name).get('jet_drive')
    return float(dict(voice.character).get('jet_drive', factory or 0)) == 1


def styled_voice(voice, style, level_fit=True):
    """Change the post-oscillator gains and, for flues, the speech (foot pressure
    overshoot and rise); the steady pitch and tone are unchanged. A jet-drive voice then
    keeps the perceived level change the style had on the original loop
    (``style_levels.py``; ``level_fit=False`` leaves it out, for that tool)."""
    if style == 'neutral':
        return voice
    family = FAMILIES[voice.name]
    tone = PROFILES[style]['Principal' if family == 'Principal mutation' else family]
    bank = voice.bank.copy()
    model = MODELS[voice.kind]
    columns = [model.PARAM_INDEX[name] for name in VOICING_NAMES]
    corrections = (np.stack([style_corrections(sounding_freq(m, voice.voice_ratio), style) for m in range(128)])
                   if voice.name == "Vox humana" else np.asarray(tone.partials))
    # The profile is the change of the compiled H2-H8 response, solved per note (the
    # trim sections overlap, so their values do not add up exactly).
    per_note = np.broadcast_to(corrections, (128, len(columns)))
    character = dict(voice.character)
    for m in range(128):
        f = sounding_freq(m, voice.voice_ratio)
        if 20 <= f < .45 * 48000:
            bank[m, columns] = offset_trims(list(bank[m, columns]), character, f, list(per_note[m]))
        else:
            bank[m, columns] = bank[m, columns] + per_note[m]
    bank[:, columns] = np.clip(bank[:, columns], -VOICING_TOOL_DB, VOICING_TOOL_DB)
    gain = model.PARAM_INDEX['outputLevel']
    # Conservative headroom for positive EQ corrections; no per-note jumps.
    bank[:, gain] = np.clip(bank[:, gain] * 10**((tone.level_db - max(0., float(np.max(corrections)))*.35)/20), 0, 2)
    if voice.kind == 'flue':
        jet = uses_jet(voice)
        bank = voiced_speech(bank, style, jet)
        correction = correction_db(voice.name, style) if jet and level_fit else None
        if correction is not None:
            bank[:, gain] = np.clip(bank[:, gain] * 10 ** (correction / 20), 0, 4)
    name = f'{voice.name} [{style.title()}]'
    # Keep the parent character: its formant matches the compensated trims.
    data = encode_bank((voice.kind, name), bank, tuple(voice.references), voice.voice_ratio,
                       dict(voice.character))
    apply_to_voice(data)  # style-specific character (Vox humana formant)
    round_styled(data)
    return Voice.from_data(data, english_file_label(name) + '.voice.organ')


# The iterative trim solves (offset_trims, and compensated_trims for the Vox humana formant)
# differ in their last bits (up to about 1e-10 dB) from one platform (NumPy, libm) to another.
# The loudness table (flue_level_curve.voice_key) is keyed by the exact values, so unrounded
# styled voices made the examples differ between Windows and Linux. A step of 0.001 dB is far
# above that noise and far below audibility. The level scaling was found identical on both.
TRIM_DECIMALS = 3


def round_styled(data):
    names = data['parameters']
    trims = [names.index(name) for name in VOICING_NAMES]
    for row in data['values']:
        for c in trims:
            row[c] = round(float(row[c]), TRIM_DECIMALS)


def styled_stop(stop, voices):
    """Replace each embedded voice once, retaining all pipe references."""
    for key, voice in tuple(stop.library.items()):
        stop.replace_voice(key, voices[voice.name])
    return stop


def style_library(voices, style):
    return {name: styled_voice(voice, style) for name, voice in voices.items()}


def export_styles(root, voices, stops):
    from json_io import write_json_atomic, read_json
    from section_stop import Stop
    for style in PROFILES:
        library = style_library(voices, style)
        voice_dir = root / style / 'voice_banks'
        stop_dir = root / style / 'stop_library'
        voice_dir.mkdir(parents=True, exist_ok=True)
        stop_dir.mkdir(parents=True, exist_ok=True)
        for voice in library.values():
            write_json_atomic(voice_dir / voice.source, voice.encode())
        from flue_level_curve import follow_level_curve
        for path in stops:
            stop = follow_level_curve(styled_stop(Stop.decode(read_json(path)), library))
            stop.name += f' [{style.title()}]'
            stop.save(stop_dir / path.name)
