"""English filesystem labels, independent of historical stop/model names.

The model keys and organ drawknob labels are deliberately not translated.
Never use a translated filename as a synthesis model identifier.
"""

ENGLISH_LABELS = {
    'Trompette': 'Trumpet', 'Bombarde': 'Bombard', 'Hautbois': 'Oboe',
    'Clairon': 'Clarion', 'Cromorne': 'Cremona', 'Basson': 'Bassoon',
    'Clarinette': 'Clarinet', 'Gambe': 'Gamba', 'Gedackt': 'Stopped Flute',
    'Tierce': 'Tierce', 'Fourniture III': 'Fourniture Mixture III',
    'Fourniture IV': 'Fourniture Mixture IV', 'Cymbale II': 'Cymbal Mixture II',
    'Cymbale III': 'Cymbal Mixture III', 'Scharf IV': 'Sharp Mixture IV',
    'Rauschquinte II': 'Rauschquinte Mixture II',
    'Quint 5 1/3': 'Quint 5 1/3', 'Gross Quint 10 2/3': 'Great Quint 10 2/3',
    'Rohrflute': 'Chimney Flute', 'Rohrflute4': 'Chimney Flute 4',
    'Spitzflute4': 'Spire Flute 4', 'Gemshorn2': 'Gemshorn 2',
    'HarmonicFlute': 'Harmonic Flute', 'HarmonicFlute4': 'Harmonic Flute 4',
    'Gambe16': 'Gamba 16', 'Gambe4': 'Gamba 4', 'Quintadena16': 'Quintadena 16',
}


def english_file_label(name):
    """Keep the style suffix while translating the underlying filename label."""
    base, separator, style = name.partition(' [')
    return (ENGLISH_LABELS.get(base, base) + separator + style).replace('/', '-')
