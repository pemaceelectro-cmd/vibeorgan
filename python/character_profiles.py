"""Editorial harmonic targets at 440 Hz (H2–H8, dB relative to H1).

Research-informed estimates, not measured spectra of specific instruments.
Similar octave ranks intentionally retain family resemblance. The higher
partials of flutes are weak; stopped flutes suppress even harmonics; reeds
and strings have more developed upper partials. See CHARACTER_RESEARCH.md.
"""
PROFILES = {
    'Principal':      (-9, -17, -23, -25, -31, -34, -38),
    'Bourdon':        (-70, -12, -70, -28, -70, -42, -70),
    'Octave':         (-7, -13, -20, -23, -28, -32, -36),
    'Open Flute':     (-23, -32, -43, -49, -55, -59, -62),
    'Subbass':        (-75, -20, -75, -38, -75, -53, -75),
    'Super Octave':   (-6, -12, -18, -22, -27, -31, -35),
    'Trompette':      (-5, -4, -8, -9, -13, -15, -20),
    'Principal Bass': (-12, -19, -25, -29, -36, -39, -43),
    'Gedackt':        (-53, -7, -56, -20, -59, -31, -65),
    'Flute 4':        (-16, -24, -35, -40, -48, -51, -56),
    'Bombarde':       (-3, -5, -9, -12, -15, -18, -23),
    'Nazard':         (-17, -12, -31, -34, -45, -49, -55),
    'Salicional':     (-9, -10, -15, -19, -24, -29, -33),
    'Gambe':          (-3, -6, -9, -13, -16, -20, -24),
    # Conical resonator: every partial, even ones included (oboe_voicing.py).
    'Hautbois':       (1, 1, 0, -6, -8, -10, -13),
    'Clairon':        (-4, -6, -8, -10, -12, -15, -18),
    'Tierce':         (-21, -19, -37, -37, -49, -52, -58),
    'Twelfth':        (-10, -14, -20, -25, -30, -33, -38),
    'Cromorne':       (-12, -5, -19, -8, -23, -14, -28),
    'Basson':         (-10, -8, -15, -15, -24, -28, -34),
    'Piccolo':        (-18, -34, -40, -50, -54, -60, -64),
    'Larigot':        (-22, -16, -37, -39, -50, -54, -60),
    'Principal 1 1/3': (-8, -14, -21, -25, -30, -34, -39),
    'Principal 1':    (-7, -13, -19, -24, -29, -33, -38),
    'Vox humana':     (-13, -6, -20, -4, -23, -17, -24),
    'Clarinette':     (-26, -5, -30, -12, -34, -20, -40),
}

# Keep offline spectral fitting consistent with the calibrated factory revision.
from character_revision import TRIMS
PROFILES = {name: tuple(a + b for a, b in zip(profile, TRIMS[name]))
            for name, profile in PROFILES.items()}
