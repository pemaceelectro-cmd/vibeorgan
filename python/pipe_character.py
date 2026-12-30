"""Factory pipe character: wind behaviour and the Vox humana formant.

Each voice document may carry an optional ``character`` object (see
``bank_io.CHARACTER_BOUNDS`` and ``sources/windows/VibeOrganPlugins/src/OrganDocumentInternal.h``):

* ``wander_depth`` / ``wander_rate_hz``: slow, per-pipe random wind
  fluctuation. Real pipes never speak with a perfectly steady pressure; the
  native model turns it into small pitch and level movement (about 0.4-1 cent
  and 0.1 dB peak to peak with the values below).
* ``wind_pitch_cents``: flue pitch rise per 1 % of pressure. A faster jet
  sharpens a flue pipe; Pykett measured about 0.65 cent per 1 % on a stopped
  pipe (https://colinpykett.org.uk/digitaltrems.htm). Without it the model's
  flues barely move in pitch, so a tremulant only changed their level.
* ``wind_sensitivity``: response to tremulant and reservoir pressure. Historic
  Vox humana stops used the gentle tremulant; a deep tremulant makes the upper
  partials of delicate colour reeds wobble too much (Pykett; Abadie 2019,
  https://www.voxhumanajournal.com/abadie2019.html).
* ``formant_*``: a fixed-frequency formant that moves slowly in absolute
  frequency while the H2-H8 trims follow the pitch. Pykett's Weingarten
  analysis reports one strong formant rising from about 1.8 kHz at tenor C#
  to 4.4 kHz at top A (https://www.colinpykett.org.uk/weingarten-vox-humana.htm);
  a 1930s Wurlitzer moves less (1.7 to 3.1 kHz over three octaves).

The values are editorial estimates informed by those sources, not
measurements of a named instrument. Run this module to apply them to the
examples and the factory catalogue; it is idempotent.
"""
import argparse
import functools
import json
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent
SR = 48000
HARMONICS = tuple(range(2, 9))

# Shared wind behaviour by family.
# chiff_db: the first table aimed at about -24 dB of median attack noise relative
# to the steady tone, at most +6 dB, with +12 dB for stopped flutes. By ear every
# value was then lowered, to +1 dB for most flues, +0.5 dB for strings and +7 dB for
# stopped flutes (docs/PIPE_CHARACTER.md).
# chiff_periods: measured flue transients last 10 to 50 periods and their mouth
# sounds 25 to 40 ms (Castellengo 1999), so the chiff lasts 20 periods (30 ms
# at least) instead of a fixed 100 ms; the compiler raises the peak so that the
# measured attack noise stays within 1 dB. Stopped flutes reach the noise bound
# earlier and keep 45 periods for the same level.
# chiff_spread_db: real pipes differ from one to the next; each pipe gets a fixed
# extra 0 to 2 dB, so no pipe falls below the family value.
# chiff_bass: below C4 recorded pipes hiss more and more (docs/ATTACK_TRANSIENTS.md); the
# attack noise of the stopped flutes is already loud there.
_CHIFF = dict(chiff_periods=20., chiff_spread_db=2., chiff_bass=3.)
_PRINCIPAL = dict(_CHIFF, wander_depth=.004, wander_rate_hz=1.3, wind_pitch_cents=.6, chiff_db=1.)
_MIXTURE = dict(_CHIFF, wander_depth=.004, wander_rate_hz=1.6, wind_pitch_cents=.55, chiff_db=1.)
_OPEN_FLUTE = dict(_CHIFF, wander_depth=.005, wander_rate_hz=1.1, wind_pitch_cents=.6, chiff_db=1.)
# Treble of the harmonic flutes, overblown to the octave: a freer flue loop (harmonic_flute.py).
_HARMONIC_FLUTE = dict(_OPEN_FLUTE, fundamental_lock=.5)
_STOPPED = dict(_CHIFF, wander_depth=.005, wander_rate_hz=1.0, wind_pitch_cents=.65, chiff_db=7.,
                chiff_periods=45., chiff_bass=1.5)
_BASS_WOOD = dict(_CHIFF, wander_depth=.004, wander_rate_hz=.8, wind_pitch_cents=.5, chiff_db=1.)
# The narrow strings leave their regime with a strong whistle: more breath instead.
_STRING = dict(_CHIFF, wander_depth=.006, wander_rate_hz=1.5, wind_pitch_cents=.75, chiff_db=.5,
               chiff_bass=6.)
# Classical (Baroque) voicing has little or no nicking and a franker speech; Romantic
# voicing nicks the languid and almost suppresses the chiff (The Diapason; Pykett).
# The added attack noise is kept low in both, much lower in Romantic voices.
# Unstyled voices keep the family values. See docs/CHIFF_VOICING.md.
# Two registers leave the family value of chiff_bass: the lowest Romantic principals keep their
# regime with more breath, not with a stronger whistle; the unstyled Gambe has more breath already.
REGISTER_CHIFF_BASS = {'Principal [Romantic]': 9., 'Gambe': 3.}
STYLE_CHIFF_DB = {'classical': -6., 'romantic': -12.}
CHIFF_KEYS = ('chiff_db', 'chiff_periods', 'chiff_spread_db', 'chiff_bass')
_REED = dict(wander_depth=.003, wander_rate_hz=1.4)
_SOLO_REED = dict(wander_depth=.004, wander_rate_hz=1.2)

FAMILIES = {
    'Principal': _PRINCIPAL, 'Octave': _PRINCIPAL, 'Super Octave': _PRINCIPAL,
    'Principal Bass': _PRINCIPAL, 'Dutch Chamber Octaaf': _PRINCIPAL,
    'Dutch Chamber Prestant': _PRINCIPAL, 'Dutch Chamber Prestant 4': _PRINCIPAL,
    'Chamber Wood Principal': _PRINCIPAL, 'Chamber Wood Diapason': _PRINCIPAL,
    'Gemshorn2': _PRINCIPAL,
    'Principal 1': _MIXTURE, 'Principal 1 1/3': _MIXTURE, 'Principal 1/2': _MIXTURE,
    'Principal 1/3': _MIXTURE, 'Principal 2/3': _MIXTURE, 'Twelfth': _MIXTURE,
    'Tierce': _MIXTURE, 'Tierce 4/5': _MIXTURE, 'Larigot': _MIXTURE, 'Nazard': _MIXTURE,
    'Quint 5 1/3': _MIXTURE, 'Gross Quint 10 2/3': _MIXTURE,
    'Open Flute': _OPEN_FLUTE, 'Flute 4': _OPEN_FLUTE, 'Piccolo': _OPEN_FLUTE,
    'HarmonicFlute': _OPEN_FLUTE, 'HarmonicFlute4': _OPEN_FLUTE,
    'HarmonicFlute Overblown': _HARMONIC_FLUTE, 'HarmonicFlute4 Overblown': _HARMONIC_FLUTE, 'Spitzflute4': _OPEN_FLUTE,
    'Bourdon': _STOPPED, 'Gedackt': _STOPPED, 'Rohrflute': _STOPPED, 'Rohrflute4': _STOPPED,
    'Quintadena': _STOPPED, 'Quintadena16': _STOPPED, 'Chamber Holpijp': _STOPPED,
    'Chamber Stopped Flute 4': _STOPPED,
    'Subbass': _BASS_WOOD,
    'Gambe': _STRING, 'Gambe16': _STRING, 'Gambe4': _STRING, 'Salicional': _STRING,
    'Chamber Dulciana': _STRING,
    'Trompette': _REED, 'Clairon': _REED, 'Bombarde': _REED, 'Basson': _REED,
    'German Trombone': _REED, 'German Trumpet': _REED, 'Harmonic Trumpet': _REED,
    'Trouville Swell Clairon': _REED,
    'Hautbois': _SOLO_REED, 'Cromorne': _SOLO_REED, 'Clarinette': _SOLO_REED,
    'Chamber Regal': _SOLO_REED,
}

# Jet drive (docs/jet_drive/04_VOICING.md): the physical jet model and its family voicing.
# The bank keeps the per-note voicing (scale, jet transit time, wind); these voice-wide
# ratios give each family its mouth: width as a fraction of the circumference, cut-up as a
# multiple of the voiced jet length, jet thickness h / W, convection speed, jet growth.
# Only values that differ from the physical defaults of the schema are written.
# JET_ENABLED = False returns every family to the original loop (with
# ``jet_drive_trims.py revert`` for the trims and levels of the flue sources).
JET_ENABLED = True
_JET = dict(jet_drive=1.)
# Principals: the physical defaults (step 3). A larger labium offset (y0 = 0.2 h) raises
# H2 by about 5 dB but slows the speech by 1.7 times (C2: 0.7 s); the residual trims
# (jet_drive_trims.py) give the rest of the even partials instead.
# Jet growth alpha_i h = 0.5 (the top of the measured 0.3-0.5): the default 0.3 needed 13 to
# 30 periods to come within 1 dB of the held level (C4 127 ms, C2 0.61 s), at the slow end of
# the 10-50 periods of real flue pipes; 0.5 halves it (C4 53 ms, C2 0.32 s) without octave
# regimes from C1 to F#7 (docs/FLUE_COMPASS_VOICING.md). The residual trims keep the tone.
_JET_PRINCIPAL = dict(_JET, jet_growth=.5)
# Large pedal principals and their quints: the same faster jet (C1 about 0.6 s).
_JET_PRINCIPAL_BASS = dict(_JET_PRINCIPAL)
# Flutes: wide mouth (2/9 of the circumference) and high cut-up; the treble is cut lower
# (cut_up_slope), as voicers do, so that the jet keeps up with the losses of small pipes.
# A faster growing jet (alpha_i h = 0.45, within the measured 0.3-0.5) keeps the smallest
# pipes speaking (without it the top of the Romantic Tierce, above 8.8 kHz, is mute).
_JET_OPEN_FLUTE = dict(_JET, mouth_width=.22, cut_up=.85, cut_up_slope=.1, jet_growth=.45)
# Wide-scaled cornet ranks (Nazard, Larigot, Tierce): their treble reaches 10 kHz and is
# cut lower still.
_JET_CORNET = dict(_JET_OPEN_FLUTE, cut_up_slope=.15)
# Treble of the harmonic flutes: double-length pipes with a small hole bored half way up
# (Pykett, "The tonal structure of organ flutes"). The hole drains the resonances with a
# pressure maximum there, the fundamental and the odd ones, so the pipe speaks its octave
# (speaking_mode 2, node_hole 0.5: odd resonances suppressed). The generator gives these
# pipes the jet of the ordinary pipe of the same sounding pitch
# (harmonic_flute.overblown_voice); the mouth is that of the open flutes: the hole, not a
# shortened jet, selects the octave (fundamental of the long pipe 80-94 dB down, C4-F#7).
_JET_HARMONIC_FLUTE = dict(_JET_OPEN_FLUTE, speaking_mode=2., node_hole=.5)
_JET_STOPPED = dict(_JET, mouth_width=.28, cut_up=.85)
_JET_QUINTADENA = dict(_JET, mouth_width=.2, cut_up=.55)
_JET_BASS_WOOD = dict(_JET, mouth_width=.28, cut_up=.85)
# Strings: narrow mouth and low cut-up, so a jet thick relative to the cut-up (h / W); its
# low-pass at U_j / h keeps the weakly damped upper modes of the narrow resonator from
# taking over (the role of the beards of real strings). Below 0.85 the bass may lock on
# its sixth mode (Salicional C1#), and a 16' string bass speaks in about a second.
# With the default mouth loss (2.8) the jet stays almost linear and the raw tone is close to a
# sine (H8 about -64 dB in C4). The harmonic bridge (frein) of real strings steadies the flow
# at the narrow mouth; here it is given as a smaller vena contracta loss (0.3, an editorial
# value: the bridge itself is not modelled) and a slower convection (0.4, within the measured
# 0.3-0.5), so the jet saturates and keeps the upper partials: H8 about -43 dB, H12 -62 dB in
# C4, with the same speech and a stable regime on every row from MIDI 19 to 120 of the Gambe
# and Salicional sources (docs/STRING_VOICING.md).
_JET_STRING = dict(_JET, mouth_width=.2, cut_up=.5, jet_height=.85, jet_growth=.5,
                   mouth_loss=.3, jet_convection=.4)
_JET_WOOD_PRINCIPAL = dict(_JET, mouth_width=.25, cut_up=.75, jet_growth=.5)
JET_FAMILIES = {
    'Principal': _JET_PRINCIPAL, 'Octave': _JET_PRINCIPAL, 'Super Octave': _JET_PRINCIPAL,
    'Principal Bass': _JET_PRINCIPAL_BASS, 'Dutch Chamber Octaaf': _JET_PRINCIPAL,
    'Dutch Chamber Prestant': _JET_PRINCIPAL, 'Dutch Chamber Prestant 4': _JET_PRINCIPAL,
    'Chamber Wood Principal': _JET_WOOD_PRINCIPAL, 'Chamber Wood Diapason': _JET_WOOD_PRINCIPAL,
    'Gemshorn2': _JET_PRINCIPAL,
    'Principal 1': _JET_PRINCIPAL, 'Principal 1 1/3': _JET_PRINCIPAL,
    'Principal 1/2': _JET_PRINCIPAL, 'Principal 1/3': _JET_PRINCIPAL,
    'Principal 2/3': _JET_PRINCIPAL, 'Twelfth': _JET_PRINCIPAL,
    'Quint 5 1/3': _JET_PRINCIPAL_BASS, 'Gross Quint 10 2/3': _JET_PRINCIPAL_BASS,
    # Wide-scaled mutations (cornet ranks) are flutes.
    'Tierce': _JET_CORNET, 'Tierce 4/5': _JET_CORNET, 'Larigot': _JET_CORNET,
    'Nazard': _JET_CORNET,
    'Open Flute': _JET_OPEN_FLUTE, 'Flute 4': _JET_OPEN_FLUTE, 'Piccolo': _JET_OPEN_FLUTE,
    'HarmonicFlute': _JET_OPEN_FLUTE, 'HarmonicFlute4': _JET_OPEN_FLUTE,
    'HarmonicFlute Overblown': _JET_HARMONIC_FLUTE,
    'HarmonicFlute4 Overblown': _JET_HARMONIC_FLUTE, 'Spitzflute4': _JET_OPEN_FLUTE,
    'Bourdon': _JET_STOPPED, 'Gedackt': _JET_STOPPED, 'Rohrflute': _JET_STOPPED,
    'Rohrflute4': _JET_STOPPED, 'Chamber Holpijp': _JET_STOPPED,
    'Chamber Stopped Flute 4': _JET_STOPPED,
    'Quintadena': _JET_QUINTADENA, 'Quintadena16': _JET_QUINTADENA,
    'Subbass': _JET_BASS_WOOD,
    'Gambe': _JET_STRING, 'Gambe16': _JET_STRING, 'Gambe4': _JET_STRING,
    'Salicional': _JET_STRING, 'Chamber Dulciana': _JET_STRING,
}

# Speed of the speech (docs/FLUE_ATTACK_SPEED.md), set on recordings of single pipes of three
# organs: the bass takes fewer periods than the treble, so the jet grows faster below C4
# (jet_growth_slope). One growth for the whole compass made C2 two to four times too slow, and
# the growths above alone make the stopped pipes and the flutes too quick from C4 up. These
# values replace those above. The trims and levels of the sources were compensated
# (attack_speed.py), so the held note keeps its partials and its level. Low Romantic
# principals and pedal principals leave their fundamental on some attacks when the wind falls
# by 10 % and the growth is above about 0.5: their slopes are small.
# A slow jet drives the mouth less hard and loses the upper partials; a smaller vena contracta
# loss (mouth_loss) keeps them near C4, where the trims stop at H8.
_SPEECH_PRINCIPAL = dict(jet_growth=.38, jet_growth_slope=.18, mouth_loss=1.2)
_SPEECH_PRINCIPAL_QUINT = dict(_SPEECH_PRINCIPAL, jet_growth_slope=0.)
_SPEECH_PRINCIPAL_BASS = dict(jet_growth=.42, jet_growth_slope=.05, mouth_loss=1.2)
_SPEECH_OPEN_FLUTE = dict(jet_growth=.38, jet_growth_slope=.3, mouth_loss=1.2)
# The small wide pipes (up to 10 kHz and more) fall silent below 0.36.
_SPEECH_HIGH_FLUTE = dict(jet_growth=.4, jet_growth_slope=.25, mouth_loss=1.6)
# The octave pipes of the harmonic flutes keep the partials of their source (_SPEECH_OPEN_FLUTE).
_SPEECH_HARMONIC_FLUTE = dict(jet_growth=.4, mouth_loss=1.6)
_SPEECH_STOPPED = dict(jet_growth=.2, jet_growth_slope=.5, labium_offset=.3, mouth_loss=1.8)
_SPEECH_BASS_WOOD = dict(jet_growth=.25, jet_growth_slope=.35, labium_offset=.2, mouth_loss=1.5)
# The lower mouth lets the octave of a string speak with its fundamental or before it. Below
# 0.36 the narrow Romantic strings lock on the octave when the wind rises by 10 %.
_SPEECH_STRING = dict(jet_growth=.5, jet_growth_slope=.45, cut_up=.37, mouth_loss=.5)
JET_SPEECH = {
    **{name: speech for name, jet in JET_FAMILIES.items()
       for family, speech in ((_JET_PRINCIPAL, _SPEECH_PRINCIPAL),
                              (_JET_PRINCIPAL_BASS, _SPEECH_PRINCIPAL),
                              (_JET_WOOD_PRINCIPAL, _SPEECH_OPEN_FLUTE),
                              (_JET_OPEN_FLUTE, _SPEECH_OPEN_FLUTE),
                              (_JET_CORNET, _SPEECH_HIGH_FLUTE),
                              (_JET_HARMONIC_FLUTE, _SPEECH_HARMONIC_FLUTE),
                              (_JET_STOPPED, _SPEECH_STOPPED),
                              (_JET_QUINTADENA, _SPEECH_BASS_WOOD),
                              (_JET_BASS_WOOD, _SPEECH_BASS_WOOD),
                              (_JET_STRING, _SPEECH_STRING)) if jet is family},
    # A derived voice takes the values of its parent, whose trims it copies.
    # The low quints share the rows of the Twelfth, and the lowest Romantic ones would leave their
    # fundamental when the wind falls: no slope for the three.
    'Twelfth': _SPEECH_PRINCIPAL_QUINT, 'Quint 5 1/3': _SPEECH_PRINCIPAL_QUINT,
    'Gross Quint 10 2/3': _SPEECH_PRINCIPAL_QUINT,
    'Principal Bass': _SPEECH_PRINCIPAL_BASS, 'Flute 4': _SPEECH_HIGH_FLUTE,
    'Piccolo': _SPEECH_HIGH_FLUTE, 'Spitzflute4': _SPEECH_HIGH_FLUTE, 'Gemshorn2': _SPEECH_HIGH_FLUTE,
}

# Vox humana: formant and gentle tremulant response, by tonal style.
_VOX_WIND = dict(wander_depth=.004, wander_rate_hz=1.2, wind_sensitivity=.6)
VOX_HUMANA = {
    # Close to the reported Weingarten (Gabler) trend: 1.8 -> 4.4 kHz.
    'classical': dict(_VOX_WIND, formant_hz=1800., formant_slope=.48, formant_gain_db=16.,
                      formant_q=5.),
    # Romantic and later examples move less and sound less pointed.
    'romantic': dict(_VOX_WIND, formant_hz=1750., formant_slope=.38, formant_gain_db=12.,
                     formant_q=4.),
    # Same trend as the existing resonator design (vox_humana_profile.py).
    None: dict(_VOX_WIND, formant_hz=1800., formant_slope=.44, formant_gain_db=15.,
               formant_q=5.),
}


def split_register(register):
    """Return the base register name and lower-case style suffix, if any."""
    match = re.fullmatch(r'(.*?)\s*\[(\w+)\]', register)
    return (match[1], match[2].lower()) if match else (register, None)


@functools.cache
def _mouth_tones():
    """Mouth tone of each flue register, measured and fitted by mouth_tone.py."""
    return json.loads((ROOT / 'mouth_tone.json').read_text(encoding='utf-8'))


def character_for(kind, register, speech=True):
    """Factory character for a voice register; {} keeps the voice unchanged.

    speech=False gives the faster jet that the trims were fitted with (attack_speed.py)."""
    base, style = split_register(register)
    if base == 'Vox humana':
        character = dict(VOX_HUMANA.get(style, VOX_HUMANA[None]))
    else:
        character = dict(FAMILIES.get(base, {}), **(JET_FAMILIES.get(base, {}) if JET_ENABLED else {}))
        if JET_ENABLED and speech:
            character.update(JET_SPEECH.get(base, {}))
        if style in STYLE_CHIFF_DB and 'chiff_db' in character:
            character['chiff_db'] = max(-12., character['chiff_db'] + STYLE_CHIFF_DB[style])
        if register in REGISTER_CHIFF_BASS:
            character['chiff_bass'] = REGISTER_CHIFF_BASS[register]
    if kind == 'flue' and character.get('jet_drive'):
        character.update(_mouth_tones().get(register, {}))
    if kind != 'flue':
        character.pop('wind_pitch_cents', None)
        for key in CHIFF_KEYS:
            character.pop(key, None)
    return dict(sorted(character.items()))  # canonical key order, as bank_io writes


def _peaking(center, db, q):
    """RBJ peaking section as (b, a); identical to PipeCompiler.cpp."""
    w0 = 2 * math.pi * center / SR
    a = 10 ** (db / 40)
    alpha = math.sin(w0) / (2 * q)
    return ((1 + alpha * a, -2 * math.cos(w0), 1 - alpha * a),
            (1 + alpha / a, -2 * math.cos(w0), 1 - alpha / a))


def _fade(center):
    """Native Nyquist fade of a radiation trim (smoothstep from 0.45 to 0.14 sr)."""
    x = min(max(math.log(.45 * SR / center) / math.log(.45 / .14), 0.), 1.)
    return x * x * (3 - 2 * x)


def _above(ratio):
    """Formant fade between 3 f and 1.5 f: it must lie above the fundamental."""
    x = min(max((ratio - 1.5) / 1.5, 0.), 1.)
    return x * x * (3 - 2 * x)


def _section_db(section, hz):
    b, a = section
    z = complex(math.cos(2 * math.pi * hz / SR), -math.sin(2 * math.pi * hz / SR))
    return 20 * math.log10(abs((b[0] + b[1] * z + b[2] * z * z)
                               / (a[0] + a[1] * z + a[2] * z * z)))


def voicing_sections(trims, character, frequency):
    """H2-H8 trims and the optional formant, as compiled for one pipe."""
    sections = []
    for h, db in zip(HARMONICS, trims):
        db *= _fade(h * frequency)
        if abs(db) >= 1e-10:
            sections.append(_peaking(h * frequency, db, 2.5 * h))
    hz, gain = character.get('formant_hz', 0.), character.get('formant_gain_db', 0.)
    if hz > 0 and gain != 0:
        center = hz * (frequency / 139.) ** character.get('formant_slope', 0.)
        db = gain * _fade(center) * _above(center / frequency)
        if abs(db) >= 1e-10:
            sections.append(_peaking(center, db, character.get('formant_q', 4.)))
    return sections


def voicing_db(trims, character, frequency, harmonic):
    """Total compiled voicing response (dB) at one harmonic of one pipe."""
    return sum(_section_db(s, harmonic * frequency)
               for s in voicing_sections(trims, character, frequency))


def formant_db(character, frequency, harmonic):
    """Response of the formant section alone at one harmonic."""
    return voicing_db((0.,) * len(HARMONICS), character, frequency, harmonic)


def compensated_trims(trims, old, new, frequency, iterations=12):
    """Trims that keep the compiled H2-H8 response when the formant changes.

    Only harmonics where a trim still acts (Nyquist fade of at least one half)
    are solved; the others keep their authored value.
    """
    active = [h for h in HARMONICS if _fade(h * frequency) >= .5]
    target = {h: voicing_db(trims, old, frequency, h) for h in active}
    out = list(trims)
    for _ in range(iterations):
        error = {h: target[h] - voicing_db(out, new, frequency, h) for h in active}
        out = [min(max(x + error[h] / _fade(h * frequency), -36.), 36.) if h in error else x
               for x, h in zip(out, HARMONICS)]
    return out


def offset_trims(trims, character, frequency, offsets, iterations=12):
    """Trims whose compiled H2-H8 response is the present one plus offsets (dB, one per
    harmonic), for the tonal styles. The peaking sections overlap, so adding the offsets
    to large trims would overshoot (up to 1.4 times); this solves them instead. Harmonics
    near Nyquist (fade below one half) take the offset as it is.
    """
    active = [h for h in HARMONICS if _fade(h * frequency) >= .5]
    target = {h: voicing_db(trims, character, frequency, h) + offsets[h - 2] for h in active}
    out = [min(max(x + d, -36.), 36.) for x, d in zip(trims, offsets)]
    for _ in range(iterations):
        error = {h: target[h] - voicing_db(out, character, frequency, h) for h in active}
        out = [min(max(x + error[h] / _fade(h * frequency), -36.), 36.) if h in error else x
               for x, h in zip(out, HARMONICS)]
    return out


def apply_to_voice(voice):
    """Set the factory character on one voice document in place.

    The H2-H8 trims were fitted without the formant, so they are re-solved to
    keep the compiled response at H2-H8 (any previous formant included),
    while the formant adds energy above H8 where the trims cannot reach.
    Returns True when the document changed.
    """
    character = character_for(voice['type'], voice['register'])
    previous = voice.get('character', {})
    if list(previous.items()) == list(character.items()):
        return False
    names = voice['parameters']
    columns = [names.index(f'harmonic{h}Gain') for h in HARMONICS]
    if 'formant_hz' in previous or 'formant_hz' in character:
        ratio = voice['frequency_multiplier']
        for midi, row in enumerate(voice['values']):
            f = 440 * 2 ** ((midi - 69) / 12) * ratio
            if not 20 <= f < .45 * SR:
                continue
            trims = compensated_trims([row[c] for c in columns], previous, character, f)
            for column, trim in zip(columns, trims):
                row[column] = trim
    if character:
        voice['character'] = character
    else:
        voice.pop('character', None)
    return True


def apply_tree(node):
    """Apply to every voice document nested in a JSON value; count changes."""
    changed = 0
    if isinstance(node, dict):
        if node.get('format') == 'organ-studio-bank':
            changed += apply_to_voice(node)
        for value in node.values():
            changed += apply_tree(value)
    elif isinstance(node, list):
        for value in node:
            changed += apply_tree(value)
    return changed


def apply_factory(data):
    """Factory records share the voice layout without the format header."""
    changed = 0
    for record in data['presets']:
        voice = dict(record, frequency_multiplier=record['frequency_multiplier'])
        if apply_to_voice(voice):
            record['values'] = voice['values']
            if 'character' in voice:
                record['character'] = voice['character']
            else:
                record.pop('character', None)
            changed += 1
    return changed


def _rewrite(path, transform):
    text = path.read_bytes().decode('utf-8')  # keep CRLF visible
    data = json.loads(text)
    changed = transform(data)
    if changed:
        # Keep the checked-out line endings (core.autocrlf) and final newline.
        newline = '\r\n' if '\r\n' in text else '\n'
        payload = json.dumps(data, indent=2, allow_nan=False, ensure_ascii=False)
        payload = payload.replace('\n', newline) + (newline if text.endswith(newline) else '')
        path.write_bytes(payload.encode('utf-8'))
    return changed


def main():
    parser = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    parser.add_argument('--examples', type=Path, default=ROOT.parent / 'examples')
    args = parser.parse_args()
    total = _rewrite(ROOT / 'factory_presets.json', apply_factory)
    # The calibration reference is an input of revoice_vox_humana.py.
    files = [path for path in sorted(args.examples.rglob('*.json'))
             + sorted(args.examples.rglob('*.voice.organ')) if 'calibration' not in path.parts]
    touched = 0
    for path in files:
        count = _rewrite(path, apply_tree)
        total += count
        touched += bool(count)
    print(f'{total} voices updated in {touched} example files and the factory catalogue')


if __name__ == '__main__':
    main()
