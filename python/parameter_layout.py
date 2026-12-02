"""Editing priority, independent of the fixed DSP and JSON parameter order."""
from harmonic_voicing import VOICING_NAMES

GROUPS = {
    'flue': (
        ('1. Main voicing', ('outputLevel', 'pressure', 'boreDiameter', 'boreTaper', 'jetRatio', 'driveAmt', 'loopBoost', 'lossRatio', 'jetBias', 'radiationCutoff')),
        ('2. Radiation harmonic voicing (dB)', VOICING_NAMES),
        ('3. Pitch and acoustic delays', ('lengthRatio', 'lengthOffset', 'jetOffset')),
        ('4. Attack, release and breath', ('windAttack', 'windRelease', 'windSustain', 'windDecay', 'noiseAttack', 'noiseSustain', 'chiffAttack', 'chiffDecay', 'chiffRelease')),
        ('5. Advanced filters and coupling', ('lossMaxCutoff', 'excCutoff', 'feedbackHighpassRatio', 'feedbackScale', 'excitationScale', 'outputHighpass')),
    ),
    'reed': (
        ('1. Main voicing', ('outputLevel', 'pressure', 'boreDiameter', 'boreTaper', 'reedGap', 'reedCurvature', 'reedDamping', 'aeroGain', 'coupling', 'radiationCutoff', 'directMix')),
        ('2. Radiation harmonic voicing (dB)', VOICING_NAMES),
        ('3. Pitch and acoustic delays', ('reedRatio', 'reedOffset', 'lengthRatio', 'lengthOffset')),
        ('4. Attack, release and breath', ('windAttack', 'windRelease', 'noiseLevel', 'flowGain')),
        ('5. Advanced mechanics and losses', ('reedStiffness', 'contactStiffness', 'contactDamping', 'reflection', 'lossRatio')),
    ),
}


def display_rows(kind, names):
    """Return group header positions and a row for every visible parameter."""
    rows, headings = {}, []
    row = 0
    for label, group in GROUPS[kind]:
        headings.append((row, label))
        row += 1
        for name in group:
            if name in rows:
                raise ValueError(f'Duplicate parameter: {name}')
            rows[name] = row
            row += 1
    if set(rows) != set(names) - {'closed'}:
        raise ValueError('Parameter layout does not match model')
    return headings, rows
