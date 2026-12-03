"""Source-based dispositions and editorial rank choices for organs 41–50.

Stop labels are typographically normalised, not translated. Rank models,
mixture breaks and relative levels are editorial estimates. See
docs/CATALOGUE_50_ADDITIONS.md.
"""
from catalogue_30 import GERMAN, FRENCH
from documented_organs import InstrumentSpec, DivisionSpec, div
from export_presets import chorus

SILBERMANN = 'https://silbermann.org/orgel/'
INVENTORY = 'https://inventaire-des-orgues.fr/detail/'

# Labels that do not occur in organs 11–40.
EXTRA_GERMAN = {
    'Viola di Gamba 8': 'Gambe', 'Superoctava 2': 'Super Octave',
    'Cornet V': 'Cornet V (treble)', 'Echo V': 'Cornet V (treble)',
    'Zimbel III': 'Cymbale III', 'Trompete 8': 'German Trumpet', 'Clarin 4': 'Clairon',
    'Quintadena 16': 'Quintadena16', 'Flachflöte 1': 'Principal 1',
    'Krummhorn 8': 'Cromorne', 'Untersatz 32': 'Resultant 32',
    'Octavbass 4': 'Octave', 'Pedalmixtur VI': 'Freiberg Pedalmixtur VI',
    'Trompetenbass 8': 'German Trumpet', 'Clarinbass 4': 'Clairon',
    'Posaune 16': 'German Trombone',
}
EXTRA_FRENCH = {
    'Quarte 2': 'Piccolo', 'Subbass 16': 'Subbass', 'Octavbass 8': 'Principal',
    'Fourniture III-V': 'Harmonic mixture II-V', 'Violoncelle 8': 'Gambe',
    'Cor de nuit 4': 'Flute 4', 'Piccolo 1': 'Principal 1', 'Cor anglais 8': 'Hautbois',
    'Dulciane 4': 'Gambe4', 'Bourdon 32': 'Resultant 32', 'Montre 16': 'Principal Bass',
}

STOP_MODELS = {
    # Ranks are not published. A Silbermann-type pedal mixture from 4 feet.
    'Freiberg Pedalmixtur VI': chorus('Pedalmixtur VI', ((0, (2, 3, 4, 6, 8, 12)),), -10.),
}

# Manuals and pedals documented as C, D – c3 / C, D – c1: no low C-sharp.
ABSENT_KEYS = {'41': (37,), '42': (37,), '44': (37,)}


def german_div(key, labels, keys, low=36):
    models = {**GERMAN, **EXTRA_GERMAN}
    return div(key, '\n'.join(f'{name}|{models[name]}' for name in labels.split(';')), keys, low)


def german(number, place, slug, divisions, notes, church='03 Parish Church Stone'):
    return InstrumentSpec(
        f'{number} German Baroque - {place}', SILBERMANN+slug+'/', church,
        tuple(german_div(*d) for d in divisions),
        'Disposition published by the Gottfried Silbermann Society. '
        'Common A440 pitch, equal temperament. ' + notes, -3, 'classical')


def french_div(key, labels, keys=56, low=36):
    models = {**FRENCH, **EXTRA_FRENCH}
    if not labels:
        return DivisionSpec(key, keys, (), low)
    rows = (f"{name}|{models[name.removesuffix(' (B+D)')]}" for name in labels.split(';'))
    return div(key, '\n'.join(rows), keys, low)


def french(number, tradition, name, slug, style, divisions, notes,
           church='03 Parish Church Stone'):
    return InstrumentSpec(
        f'{number} {tradition} - {name}', INVENTORY+slug+'/', church,
        tuple(french_div(*d) for d in divisions),
        'Disposition from the French national organ inventory; A440, equal temperament, '
        'generic acoustics. ' + notes, -3, style)


EXTRA = (
    german(41, 'Freiberg - Dom Silbermann 1714', 'freibergdom-grosse-orgel', (
        ('great', 'Bourdun 16;Principal 8;Viola di Gamba 8;Rohrflöte 8;Octava 4;Quinta 2 2/3;'
                  'Superoctava 2;Tertia 1 3/5;Cornet V;Mixtur IV;Zimbel III;Trompete 8;Clarin 4', 49),
        ('swell', 'Quintadena 16;Principal 8;Gedackt 8;Quintadena 8;Octava 4;Spitzflöte 4;'
                  'Superoctava 2;Flachflöte 1;Echo V;Mixtur III;Zimbel II;Krummhorn 8;Vox humana 8', 49),
        ('positive', 'Gedackt 8;Principal 4;Rohrflöte 4;Nasat 2 2/3;Octava 2;Tertia 1 3/5;'
                     'Quinta 1 1/3;Sufflet 1;Mixtur III', 49),
        ('pedal', 'Untersatz 32;Principalbass 16;Subbass 16;Octavbass 8;Octavbass 4;'
                  'Pedalmixtur VI;Posaunenbass 16;Trompetenbass 8;Clarinbass 4', 25)),
        'Hauptwerk on great, Oberwerk on swell, Brustwerk on positive. Low C-sharp is silent. '
        'Untersatz 32 is a 16 + 10 2/3 resultant; Echo V shares the Cornet model; '
        'Pedalmixtur ranks are editorial.', church='05 Gothic Cathedral Occupied'),
    german(42, 'Glauchau - St Georgen Silbermann 1730', 'glauchau-georgenkirche', (
        ('great', 'Bourdun 16;Principal 8;Rohrflöte 8;Octava 4;Spitzflöte 4;Quinta 2 2/3;'
                  'Octava 2;Tertia 1 3/5;Cornett III;Mixtur III;Zimbel II', 49),
        ('swell', 'Principal 8;Gedackt 8;Quintadena 8;Octava 4;Rohrflöte 4;Nasat 2 2/3;Octava 2;'
                  'Quinta 1 1/3;Sufflet 1;Sesquialtera 4/5 - 1 3/5;Mixtur III;Vox humana 8', 49),
        ('pedal', 'Principalbass 16;Octavbass 8;Posaunenbass 16;Trompete 8', 25)),
        'Disposition after the 1997/98 Eule reconstruction. Low C-sharp is silent.'),
    german(43, 'Crostau - Silbermann 1732', 'crostau', (
        ('great', 'Principal 8;Quintadena 8;Rohrflöte 8;Octava 4;Spitzflöte 4;Quinta 2 2/3;'
                  'Octava 2;Cornett III;Mixtur IV', 51),
        ('swell', 'Gedackt 8;Rohrflöte 4;Nasat 2 2/3;Octava 2;Tertia 1 3/5;Quinta 1 1/3;'
                  'Sufflet 1;Zimbel II', 51),
        ('pedal', 'Subbass 16;Octavbass 8;Posaunenbass 16', 25)),
        'Hinterwerk on swell. Chromatic C–d3 manuals and C–c1 pedal as published.',
        church='02 Parish Church Occupied'),
    german(44, 'Rotha - St Georgen Silbermann 1721', 'roetha-georgenkirche', (
        ('great', 'Bourdun 16;Principal 8;Rohrflöte 8;Octava 4;Spitzflöte 4;Quinta 2 2/3;'
                  'Octava 2;Cornett III;Mixtur III;Zimbel II', 49),
        ('swell', 'Gedackt 8;Quintadena 8;Principal 4;Rohrflöte 4;Nasat 2 2/3;Octava 2;'
                  'Tertia 1 3/5;Quinta 1 1/3;Sufflet 1;Mixtur III', 49),
        ('pedal', 'Principalbass 16;Posaune 16;Trompete 8', 25)),
        'Oberwerk compass assumed equal to the Hauptwerk. Low C-sharp is silent.'),
    french(45, 'French Classical', 'Marmoutier - Andreas Silbermann 1710',
           'orgue-marmoutier-eglise-saint-etienne-fr-67283-marmo-stetie1-x', 'classical', (
        ('great', 'Bourdon 16;Montre 8;Bourdon 8;Prestant 4;Nasard 2 2/3;Doublette 2;Tierce 1 3/5;'
                  'Cornet V (D);Fourniture III;Cymbale III;Trompette 8 (B+D);Voix humaine 8;'
                  'Clairon 4 (B+D)', 49),
        ('positive', 'Bourdon 8;Prestant 4;Nasard 2 2/3;Doublette 2;Tierce 1 3/5;Fourniture III;'
                     'Cromorne 8', 49),
        ('swell', 'Bourdon 8;Prestant 4;Cornet III', 25, 60),
        ('pedal', 'Flûte 16;Flûte 8;Prestant 4;Bombarde 16;Trompette 8', 27)),
        'Bass and treble halves grouped under one stop. The inventory gives A392.'),
    french(46, 'French Classical', 'Ebersmunster - Andreas Silbermann 1732',
           'orgue-ebersmunster-eglise-saint-maurice-fr-67116-ebers-stmaur1-x', 'classical', (
        ('great', 'Bourdon 16;Montre 8;Bourdon 8;Prestant 4;Nazard 2 2/3;Quarte 2;Tierce 1 3/5;'
                  'Cornet V (D);Fourniture III;Cymbale III;Trompette 8 (B+D);Clairon 4 (B+D);'
                  'Voix humaine 8', 49),
        ('positive', 'Bourdon 8;Prestant 4;Nazard 2 2/3;Doublette 2;Tierce 1 3/5;Fourniture III;'
                     'Cromorne 8', 49),
        ('swell', 'Bourdon 8;Prestant 4;Cornet III;Trompette 8', 25, 60),
        ('pedal', 'Subbass 16;Octavbass 8;Bombarde 16;Trompette 8;Clairon 4', 25)),
        'Echo on swell. Bass and treble halves grouped under one stop. '
        'The inventory gives A392 and an unequal temperament.'),
    french(47, 'French Romantic', 'Paris - Saint Antoine des Quinze Vingts',
           'orgue-paris-eglise-saint-antoine-des-quinze-vingts-fr-75056-paris-stanto1-t', 'romantic', (
        ('great', 'Bourdon 16;Montre 8;Bourdon 8;Flûte harmonique 8;Salicional 8;Prestant 4;'
                  'Flûte octaviante 4;Doublette 2;Fourniture III-V;Bombarde 16;Trompette 8;Clairon 4', 61),
        ('positive', 'Quintaton 16;Bourdon 8;Flûte traversière 8;Violoncelle 8;Unda Maris 8;'
                     'Cor de nuit 4;Viole d\'amour 4;Nazard 2 2/3;Octavin 2;Tierce 1 3/5;Piccolo 1;'
                     'Trompette 8;Cor anglais 8;Clairon 4', 61),
        ('swell', 'Cor de nuit 8;Flûte harmonique 8;Viole de gambe 8;Voix céleste 8;Dulciane 4;'
                  'Fourniture III;Basson 16;Trompette harmonique 8;Basson-Hautbois 8;Clarinette 8;'
                  'Voix humaine 8', 61),
        ('pedal', 'Bourdon 32;Flûte 16;Soubasse 16;Bourdon 8;Flûte 8;Violoncelle 8;Flûte 4;'
                  'Bombarde 16;Trompette 8;Clairon 4', 32)),
        'Cavaillé-Coll 1894 material installed by Merklin in 1909. The expressive Positif uses '
        'the positive ID. Bourdon 32 is a 16 + 10 2/3 resultant.'),
    french(48, 'French Romantic', 'Decazeville - Cavaille Coll 1874',
           'orgue-decazeville-eglise-notre-dame-fr-12089-decaz-ndamev1-x', 'romantic', (
        ('great', 'Bourdon 16;Montre 8;Flûte harmonique 8;Salicional 8;Prestant 4;Flûte douce 4', 54),
        ('swell', 'Viole de gambe 8;Voix céleste 8;Flûte octaviante 4;Plein-Jeu harmonique II-V;'
                  'Basson-Hautbois 8;Trompette 8', 54),
        ('pedal', '', 20)),
        'The 20-note pedal has no ranks; Great-to-Pedal coupler enabled.'),
    french(49, 'French Romantic', 'Bayeux - Cathedral choir Cavaille Coll 1861',
           'orgue-bayeux-cathedrale-notre-dame-fr-14047-bayeu-ndamev1-c', 'romantic', (
        ('great', 'Bourdon 16;Montre 8;Bourdon 8;Flûte harmonique 8;Prestant 4;Doublette 2;'
                  'Plein-Jeu harmonique II-V', 54),
        ('swell', 'Gambe 8;Voix céleste 8;Flûte octaviante 4;Trompette 8;Basson-Hautbois 8', 54),
        ('pedal', '', 30)),
        'The 2003 pedalboard has no ranks; Great-to-Pedal coupler enabled.'),
    french(50, 'French Romantic', 'Les Andelys - Notre Dame',
           'orgue-les-andelys-eglise-notre-dame-fr-27016-andel-ndamev1-t', 'romantic', (
        ('great', 'Montre 16;Bourdon 16;Montre 8;Flûte harmonique 8;Bourdon 8;Prestant 4;'
                  'Quinte 2 2/3;Doublette 2;Cornet V;Basson 16;Trompette 8;Clairon 4'),
        ('swell', 'Cor de nuit 8;Viole de gambe 8;Voix céleste 8;Flûte octaviante 4;Octavin 2;'
                  'Trompette 8;Basson-Hautbois 8;Voix humaine 8'),
        ('pedal', 'Contrebasse 16;Soubasse 16;Flûte 8;Bombarde 16', 30)),
        'Cavaillé-Coll rebuild of 1891–92 in the historic case.'),
)
