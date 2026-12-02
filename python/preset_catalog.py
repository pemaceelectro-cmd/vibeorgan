"""Ordered, research-informed *voicing targets*, not measured pipe dimensions.

The normalized physical-model controls are empirical. Footages follow organ
registration convention; real organ builders vary their scaling and voicing.
"""
from dataclasses import dataclass, replace

@dataclass(frozen=True)
class Preset:
    kind: str
    name: str
    multiplier: float
    family: str
    description: str
    controls: dict
    decay_db: float = 0.6

F = 'flue'
R = 'reed'
# Foundation voices first, then chorus, pedal, solo colour and mutations.
CATALOG = (
    Preset(F, 'Principal', 1., 'Principal', 'Medium-scale, firm foundation; balanced partials.', dict(lengthRatio=.475, jetRatio=.42, lossRatio=2.4, driveAmt=2.5, loopBoost=5.8, jetBias=.20, pressure=.65, radiationCutoff=7800, outputLevel=.55)),
    Preset(F, 'Bourdon', 1., 'Stopped flute', 'Stopped foundation; round, odd-partial emphasis.', dict(closed=1, lengthRatio=.40, jetRatio=.32, lossRatio=1.45, driveAmt=1.8, loopBoost=7.6, jetBias=0., pressure=.62, radiationCutoff=3900, outputLevel=.47)),
    Preset(F, 'Octave', 2., 'Principal', '4-foot principal, clear chorus reinforcement.', dict(lengthRatio=.48, jetRatio=.41, lossRatio=2.65, driveAmt=2.7, loopBoost=5.8, jetBias=.24, pressure=.65, radiationCutoff=8500, outputLevel=.43)),
    Preset(F, 'Open Flute', 1., 'Open flute', 'Wide-scale, mild fundamental and soft onset.', dict(lengthRatio=.38, jetRatio=.42, lossRatio=1.15, driveAmt=1.45, loopBoost=8.0, jetBias=.045, pressure=.58, radiationCutoff=4400, outputLevel=.40, windAttack=1.25)),
    Preset(F, 'Super Octave', 4., 'Principal', '2-foot chorus principal, bright but not dominant.', dict(lengthRatio=.49, jetRatio=.41, lossRatio=3.0, driveAmt=2.75, loopBoost=5.7, jetBias=.25, pressure=.65, radiationCutoff=10500, outputLevel=.32)),
    Preset(F, 'Subbass', .5, 'Stopped flute', '16-foot pedal foundation; subdued upper spectrum.', dict(closed=1, lengthRatio=.39, jetRatio=.32, lossRatio=1.25, driveAmt=1.7, loopBoost=8.0, jetBias=0., pressure=.64, radiationCutoff=2700, outputLevel=.57, windAttack=1.65)),
    Preset(F, 'Principal Bass', .5, 'Principal', '16-foot open foundation, firm lower partials.', dict(lengthRatio=.47, jetRatio=.42, lossRatio=2.1, driveAmt=2.4, loopBoost=6.2, jetBias=.18, pressure=.67, radiationCutoff=6500, outputLevel=.57, windAttack=1.4)),
    Preset(F, 'Gedackt', 1., 'Stopped flute', 'Stopped flute with an articulate chiff.', dict(closed=1, lengthRatio=.45, jetRatio=.38, lossRatio=2.1, driveAmt=2.3, loopBoost=6.3, jetBias=.015, pressure=.60, radiationCutoff=6100, outputLevel=.41, noiseAttack=.575, chiffDecay=.075)),
    Preset(F, 'Flute 4', 2., 'Open flute', '4-foot open flute, light and clear.', dict(lengthRatio=.39, jetRatio=.42, lossRatio=1.25, driveAmt=1.6, loopBoost=7.5, jetBias=.07, pressure=.59, radiationCutoff=5700, outputLevel=.34)),
    Preset(F, 'Salicional', 1., 'String', 'Soft narrow-scale string; developed upper partials.', dict(lengthRatio=.51, jetRatio=.42, lossRatio=3.4, driveAmt=2.8, loopBoost=4.2, jetBias=.26, pressure=.56, radiationCutoff=9600, outputLevel=.26, windAttack=1.8)),
    Preset(F, 'Gambe', 1., 'String', 'Keen narrow-scale string, stronger than Salicional.', dict(lengthRatio=.53, jetRatio=.42, lossRatio=4.5, driveAmt=3.6, loopBoost=3.5, jetBias=.36, pressure=.60, radiationCutoff=13000, outputLevel=.33, windAttack=1.6)),
    Preset(F, 'Nazard', 3., 'Flute mutation', '2 2/3-foot pure third harmonic of the 8-foot note.', dict(lengthRatio=.39, jetRatio=.42, lossRatio=1.65, driveAmt=1.8, loopBoost=7.2, jetBias=.10, pressure=.58, radiationCutoff=6600, outputLevel=.30)),
    Preset(F, 'Tierce', 5., 'Flute mutation', '1 3/5-foot pure fifth harmonic.', dict(lengthRatio=.40, jetRatio=.42, lossRatio=1.55, driveAmt=1.75, loopBoost=7.4, jetBias=.085, pressure=.58, radiationCutoff=7200, outputLevel=.25)),
    Preset(F, 'Twelfth', 3., 'Principal mutation', '2 2/3-foot principal mutation for the chorus.', dict(lengthRatio=.48, jetRatio=.41, lossRatio=2.7, driveAmt=2.7, loopBoost=5.7, jetBias=.23, pressure=.64, radiationCutoff=9700, outputLevel=.30)),
    Preset(F, 'Larigot', 6., 'Flute mutation', '1 1/3-foot flute mutation.', dict(lengthRatio=.39, jetRatio=.42, lossRatio=1.35, driveAmt=1.65, loopBoost=7.5, jetBias=.065, pressure=.58, radiationCutoff=7800, outputLevel=.22)),
    Preset(F, 'Piccolo', 4., 'Open flute', '2-foot clear solo flute.', dict(lengthRatio=.38, jetRatio=.42, lossRatio=1.12, driveAmt=1.4, loopBoost=8.0, jetBias=.04, pressure=.58, radiationCutoff=6800, outputLevel=.25)),
    Preset(F, 'Principal 1', 8., 'Principal', '1-foot chorus/mixture component.', dict(lengthRatio=.49, jetRatio=.41, lossRatio=2.9, driveAmt=2.65, loopBoost=5.8, jetBias=.22, pressure=.64, radiationCutoff=11000, outputLevel=.23)),
    Preset(F, 'Principal 1 1/3', 6., 'Principal mutation', '1 1/3-foot chorus/mixture component.', dict(lengthRatio=.49, jetRatio=.41, lossRatio=2.8, driveAmt=2.65, loopBoost=5.8, jetBias=.22, pressure=.64, radiationCutoff=10300, outputLevel=.25)),
    Preset(R, 'Trompette', 1., 'Chorus reed', 'Full-length flared resonator; bright chorus reed.', dict(pressure=1.0, reedGap=.40, contactStiffness=3.0, contactDamping=.25, aeroGain=.52, reflection=.72, lossRatio=6., coupling=.045, flowGain=.85, radiationCutoff=11500, directMix=.48, windAttack=.026, outputLevel=.49)),
    Preset(R, 'Bombarde', .5, 'Chorus reed', '16-foot powerful bass reed; weight and brilliance.', dict(pressure=1.25, reedGap=.38, contactStiffness=3.6, contactDamping=.27, aeroGain=.55, reflection=.78, lossRatio=7.5, coupling=.045, flowGain=1.05, radiationCutoff=11500, directMix=.46, windAttack=.048, outputLevel=.62)),
    Preset(R, 'Hautbois', 1., 'Solo reed', 'Gentler, reedy/nasal solo colour.', dict(pressure=.72, reedGap=.68, contactStiffness=1.8, aeroGain=.45, lengthRatio=.90, reflection=.68, lossRatio=3.5, coupling=.045, flowGain=.58, radiationCutoff=5200, directMix=.33, windAttack=.047, outputLevel=.32)),
    Preset(R, 'Clairon', 2., 'Chorus reed', '4-foot reed with a prompt, bright speech.', dict(pressure=.91, reedGap=.40, contactStiffness=3.1, aeroGain=.50, lengthRatio=.90, reflection=.65, lossRatio=7.0, coupling=.04, flowGain=.74, radiationCutoff=14000, directMix=.52, windAttack=.019, outputLevel=.39)),
    Preset(R, 'Cromorne', 1., 'Solo reed', 'Short cylindrical resonator; buzzy, nasal colour.', dict(pressure=.82, reedGap=.34, contactStiffness=2.3, aeroGain=.47, lengthRatio=.50, reflection=.76, lossRatio=4.7, coupling=.035, flowGain=.67, radiationCutoff=6800, directMix=.58, windAttack=.034, outputLevel=.36)),
    Preset(R, 'Basson', .5, 'Solo reed', '16-foot bassoon-like reed; dark and restrained.', dict(pressure=.77, reedGap=.58, contactStiffness=2.0, aeroGain=.46, lengthRatio=.95, reflection=.71, lossRatio=3.3, coupling=.04, flowGain=.72, radiationCutoff=4300, directMix=.36, windAttack=.060, outputLevel=.40)),
    Preset(R, 'Vox humana', 1., 'Short-resonator reed', 'Short resonator and nasal vowel-like colour; no automatic tremulant.', dict(pressure=.67, reedGap=.40, contactStiffness=1.6, contactDamping=.22, aeroGain=.49, lengthRatio=.36, reflection=.74, lossRatio=3.0, coupling=.035, flowGain=.62, noiseLevel=.009, radiationCutoff=3800, directMix=.30, windAttack=.052, outputLevel=.29)),
    Preset(R, 'Clarinette', 1., 'Solo reed', 'Cylindrical-resonator inspired, mellow and hollow.', dict(pressure=.70, reedGap=.52, contactStiffness=1.8, aeroGain=.46, lengthRatio=.52, reflection=.79, lossRatio=3.2, coupling=.035, flowGain=.58, radiationCutoff=4700, directMix=.36, windAttack=.040, outputLevel=.30)),
)
# Illustrative dimensions, not measurements of historical specimens.
# diameter at 440 Hz, outlet/inlet taper, relative reed curvature (if reed).
GEOMETRY = {
    'Principal': (24., 1.), 'Bourdon': (46., 1.), 'Octave': (22., 1.),
    'Open Flute': (44., 1.), 'Subbass': (52., 1.), 'Super Octave': (19., 1.),
    'Trompette': (11., 5., .60), 'Principal Bass': (27., 1.),
    'Gedackt': (40., 1.), 'Flute 4': (38., .72), 'Bombarde': (15., 6., .67),
    'Nazard': (36., .72), 'Salicional': (13., 1.), 'Gambe': (9., 1.),
    'Hautbois': (8., 3., .43), 'Clairon': (9., 5., .56),
    'Tierce': (34., .8), 'Twelfth': (20., 1.), 'Cromorne': (16., 1., .56),
    'Basson': (10., 2., .45), 'Piccolo': (32., .8), 'Larigot': (32., .75),
    'Principal 1 1/3': (19., 1.), 'Principal 1': (18., 1.),
    'Vox humana': (18., 1., .48), 'Clarinette': (14., 1., .38),
}
CATALOG = tuple(replace(p, controls={**p.controls,
    'boreDiameter': GEOMETRY[p.name][0], 'boreTaper': GEOMETRY[p.name][1],
    **({'reedCurvature': GEOMETRY[p.name][2]} if p.kind == R else {})}) for p in CATALOG)


def scaled_diameter(preset, frequency):
    # Approximate scaling: diameter halves every 16 semitones, using actual
    # sounding frequency so mutations and octave ranks share consistent scale.
    return max(.3, min(600., GEOMETRY[preset.name][0]*(440./frequency)**.75))

# Practical priority for a general-purpose church organ. It is not a universal
# historical ranking. The editor retains this order within each model.
PRIORITY = (
    'Principal', 'Bourdon', 'Octave', 'Open Flute', 'Subbass', 'Super Octave',
    'Trompette', 'Principal Bass', 'Gedackt', 'Flute 4', 'Bombarde', 'Nazard',
    'Salicional', 'Gambe', 'Hautbois', 'Clairon', 'Tierce', 'Twelfth',
    'Cromorne', 'Basson', 'Piccolo', 'Larigot', 'Principal 1 1/3',
    'Principal 1', 'Vox humana', 'Clarinette',
)
PRIORITY_INDEX = {name: index for index, name in enumerate(PRIORITY, 1)}
CATALOG = tuple(sorted(CATALOG, key=lambda preset: PRIORITY_INDEX[preset.name]))


# Default flue voicing used to initialize the DSP and rebuild the factory.
FLUE_DEFAULTS = dict(closed=0., lengthRatio=.48, lengthOffset=0., jetRatio=.42,
            jetOffset=0., pressure=.6, lossRatio=1.3, lossMaxCutoff=5000.,
            excCutoff=1000., driveAmt=1.8, loopBoost=6., outputLevel=.5,
            jetBias=0., feedbackHighpassRatio=.1, noiseAttack=.4,
            noiseSustain=.08, windAttack=1., windRelease=1.,
            radiationCutoff=6000., windSustain=.85, windDecay=1.,
            chiffAttack=1., chiffDecay=.1, chiffRelease=1.,
            feedbackScale=.33, excitationScale=.33, outputHighpass=12.)
FLUE_REGISTERS = {p.name: dict(FLUE_DEFAULTS, **p.controls) for p in CATALOG if p.kind == 'flue'}
