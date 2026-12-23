"""Additional rank models for the historical catalogue.
Spectral corrections follow the oscillator; they do not represent
measured geometry. Octave ranks reuse parameters at the same sounding
frequency, never a simple audio transposition.
"""
import numpy as np
import attack_speed
from bank_io import MODELS, encode_bank
from pipe_character import apply_to_voice
from stop_io import Voice
from harmonic_voicing import VOICING_NAMES, VOICING_TOOL_DB
from export_presets import StopRecipe, section, chorus, native_references
from tonal_styles import FAMILIES
from example_names import english_file_label

# Name, parent, octave shift, family, H2..H8 correction in dB.
DERIVED = (
 ('Rohrflute', 'Gedackt', 0, 'Stopped flute', (5, 2, 3, 1, 2, 0, 0)),
 ('Rohrflute4', 'Rohrflute', 1, 'Stopped flute', (0, 0, 0, 0, 0, 0, 0)),
 ('Quintadena', 'Bourdon', 0, 'Stopped flute', (-2, 11, -2, 2, -2, 1, -2)),
 ('Quintadena16', 'Quintadena', -1, 'Stopped flute', (0, 0, 0, 0, 0, 0, 0)),
 ('Spitzflute4', 'Flute 4', 0, 'Open flute', (4, 2, 2, 1, 0, 0, 0)),
 ('Gemshorn2', 'Spitzflute4', 1, 'Open flute', (1, 0, 0, 0, 0, 0, 0)),
 ('HarmonicFlute', 'Open Flute', 0, 'Open flute', (-2, 5, -2, 1, -2, 0, -2)),
 ('HarmonicFlute4', 'HarmonicFlute', 1, 'Open flute', (0, 0, 0, 0, 0, 0, 0)),
 ('Harmonic Trumpet', 'Trompette', 0, 'Chorus reed', (1, 2, 2, 2, 1, 1, 0)),
 ('German Trumpet', 'Trompette', 0, 'Chorus reed', (-1, 1, 1, 0, -1, -1, -2)),
 ('German Trombone', 'Bombarde', 0, 'Chorus reed', (0, 1, 1, 0, -1, -2, -2)),
 ('Gambe16', 'Gambe', -1, 'String', (0, 0, 0, 0, 0, 0, 0)),
 ('Gambe4', 'Gambe', 1, 'String', (0, 0, 0, 0, 0, 0, 0)),
 ('Tierce 4/5', 'Tierce', 1, 'Flute mutation', (0, 0, 0, 0, 0, 0, 0)),
)

def extend_voices(voices, derived=DERIVED):
    for name, parent, octaves, family, eq in derived:
        v = voices[parent]
        bank = v.bank[np.clip(np.arange(128)+12*octaves, 0, 127)].copy()
        ratio = v.voice_ratio*2**octaves
        cols = [MODELS[v.kind].PARAM_INDEX[p] for p in VOICING_NAMES]
        bank[:, cols] = np.clip(bank[:, cols]+np.array(eq), -VOICING_TOOL_DB, VOICING_TOOL_DB)
        slower = attack_speed.corrections(name)
        if slower:
            bank[:, cols] = np.clip(bank[:, cols]+slower[0], -VOICING_TOOL_DB, VOICING_TOOL_DB)
            bank[:, MODELS[v.kind].PARAM_INDEX['outputLevel']] *= slower[1]
        data = encode_bank((v.kind, name), bank, native_references(ratio), ratio, dict(v.character))
        apply_to_voice(data)  # the derived voice's own family character
        voices[name] = Voice.from_data(data, english_file_label(name)+'.voice.organ')
        FAMILIES[name] = family
    return voices

# Editorial break schemes where the published dispositions omit them.
SPECIAL = {
 'German Cornett III': StopRecipe('Cornett III', (section(60, ('Nazard', 0.), ('Piccolo', -2.), ('Tierce', -2.)), section(102)), -7.),
 'German Mixtur IV': chorus('Mixtur IV', ((36, (4, 6, 8, 12)), (48, (3, 4, 6, 8)), (72, (2, 3, 4, 6)), (84, (1, 2, 3, 4)))),
 'German Mixtur III': chorus('Mixtur III', ((36, (4, 6, 8)), (60, (3, 4, 6)), (84, (2, 3, 4)))),
 'German Zimbel II': chorus('Zimbel II', ((36, (12, 16)), (48, (8, 12)), (60, (6, 8)), (72, (4, 6)), (84, (3, 4)))) ,
 # Here Sesquialtera denotes a single tierce rank with a break, as listed.
 'German Sesquialtera': StopRecipe('Sesquialtera', (section(36, ('Tierce 4/5',)), section(60, ('Tierce',)), section(102)), -6.),
 'Plein-Jeu V': chorus('Plein-Jeu V', ((36, (4, 6, 8, 12, 16)), (48, (3, 4, 6, 8, 12)), (60, (2, 3, 4, 6, 8)), (84, (1, 2, 3, 4, 6)))) ,
 'Harmonic mixture II-IV': chorus('Plein-Jeu II-IV', ((36, (4, 6)), (48, (4, 6, 8)), (72, (2, 3, 4, 6)), (84, (1, 2, 3, 4)))) ,
 'Harmonic mixture II-V': chorus('Plein-Jeu II-V', ((36, (4, 6)), (48, (4, 6, 8)), (60, (3, 4, 6, 8)), (72, (2, 3, 4, 6, 8)), (84, (1, 2, 3, 4, 6)))) ,
 'BourdonFlute': StopRecipe('Bourdon + Flûte', (section(0, ('Bourdon',), ('Flute 4', -2.)),), -5.),
 'Chamade': StopRecipe('Chamade', (section(0, ('Clairon',)), section(60, ('Trompette',))), -3.),
}

# Exact documented mixtures at Houdan (inventory restoration report, p. 66).
# MIDI 36 = Ut 1, 53 = Fa 2. Positive Fourniture + Cymbale are
# one physical stop control. Duplicate unisons are separate pipes.
def houdan_fourniture(note, positive=False):
    if note < 53:
        ranks = (16, 12, 8, 6)
    elif note < 65:
        ranks = (8, 6, 4, 3)
    else:
        ranks = (4, 3, 2, 1.5)
    return ranks[:3] if positive else ranks

def houdan_cymbale(note):
    for start, ranks in reversed(((36, (24, 24)), (48, (24, 16)), (53, (16, 12)),
                                 (60, (12, 8)), (65, (8, 6)), (72, (6, 4)), (77, (4, 3)))):
        if note >= start:
            return ranks
    raise ValueError('Houdan compass starts at MIDI 36')

def houdan_recipe(positive):
    from export_presets import CHORUS_RANKS
    names = {**CHORUS_RANKS, 1.5: 'Quint 5 1/3'}
    starts = (36, 48, 53, 60, 65, 72, 77) if positive else (36, 53, 65)
    regions = []
    for start in starts:
        ranks = houdan_fourniture(start, positive)
        if positive:
            ranks += houdan_cymbale(start)
        regions.append(section(start, *((names[r], -4. if r >= 6 else -2.) for r in ranks)))
    return StopRecipe('Houdan Plein-Jeu V' if positive else 'Houdan Fourniture IV',
                      tuple(regions)+(section(102),), -9.)

SPECIAL.update({'Houdan Fourniture IV': houdan_recipe(False),
                'Houdan Plein-Jeu V': houdan_recipe(True)})
