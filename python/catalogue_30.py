"""Additional dispositions transcribed from public inventories.
Stop labels are typographically normalised, not translated.
Division identifiers remain those of the engine. See CATALOGUE_30.md.
"""
from dataclasses import replace
from documented_organs import InstrumentSpec, div, RECIPES as ORIGINAL

# These values are sound models, not measurements of historical pipes.
GERMAN = {
    'Principal 8': 'Principal', 'Principal 4': 'Octave',
    'Rohrflöte 8': 'Rohrflute', 'Rohrflöte 4': 'Rohrflute4',
    'Quintadena 8': 'Quintadena', 'Octava 4': 'Octave',
    'Spitzflöte 4': 'Spitzflute4', 'Quinta 2 2/3': 'Twelfth',
    'Octava 2': 'Super Octave', 'Cornett III': 'German Cornett III',
    'Mixtur IV': 'German Mixtur IV', 'Mixtur III': 'German Mixtur III',
    'Gedackt 8': 'Gedackt', 'Nasat 2 2/3': 'Nazard',
    'Tertia 1 3/5': 'Tierce', 'Quinta 1 1/3': 'Principal 1 1/3',
    'Sufflet 1': 'Principal 1', 'Zimbel II': 'German Zimbel II',
    'Subbass 16': 'Subbass', 'Octavbass 8': 'Principal',
    'Posaunenbass 16': 'German Trombone', 'Principalbass 16': 'Principal Bass',
    'Bourdun 16': 'Subbass', 'Viol di Gambe 8': 'Gambe',
    'Gemshorn 2': 'Gemshorn2', 'Sesquialtera 4/5 - 1 3/5': 'German Sesquialtera',
    'Vox humana 8': 'Vox humana', 'Trompete 8': 'German Trumpet',
}
HW = 'Principal 8;Rohrflöte 8;Quintadena 8;Octava 4;Spitzflöte 4;Quinta 2 2/3;Octava 2;Cornett III;Mixtur IV'
OW = 'Gedackt 8;Rohrflöte 4;Nasat 2 2/3;Octava 2;Tertia 1 3/5;Quinta 1 1/3;Sufflet 1;Zimbel II'
PD = 'Subbass 16;Octavbass 8;Posaunenbass 16'

def german_div(key, labels, keys):
    return div(key, '\n'.join(f'{name}|{GERMAN[name]}' for name in labels.split(';')), keys)

def german(n, place, slug, hw=HW, ow=OW, pd=PD, pedal_keys=25, note=''):
    return InstrumentSpec(f'{n:02d} German Baroque - {place}',
        f'https://silbermann.org/orgel/{slug}/', '03 Parish Church Stone',
        (german_div('great', hw, 49), german_div('swell', ow, 49),
         german_div('pedal', pd, pedal_keys)),
        'Disposition published by the Gottfried Silbermann Society. '
        'Common A440 pitch, equal temperament; chromatic compass (low C-sharp added). '
        'Mixture breaks are modelled. ' + note, -3, 'classical')

GERMAN_ORGANS = (
    german(11, 'Reinhardtsgrimma - Silbermann 1731', 'reinhardtsgrimma'),
    german(12, 'Grosshartmannsdorf - Silbermann 1741', 'grosshartmannsdorf',
           ow=OW.replace('Tertia', 'Gemshorn 2;Tertia')),
    german(13, 'Fraureuth - Silbermann 1742', 'fraureuth',
           hw=HW.replace('Cornett', 'Tertia 1 3/5;Cornett'),
           ow=OW.replace('Tertia 1 3/5;', '').replace('Zimbel', 'Sesquialtera 4/5 - 1 3/5;Zimbel'),
           pd='Subbass 16;Posaunenbass 16'),
    german(14, 'Forchheim - Silbermann', 'forchheim', pd=PD.replace('Subbass', 'Principalbass'),
           note='The listing gives two contradictory pedal compasses; C–c1 was selected.'),
    german(15, 'Ponitz - Silbermann 1737', 'ponitz',
           hw='Bourdun 16;Principal 8;Viol di Gambe 8;Rohrflöte 8;Octava 4;Spitzflöte 4;Quinta 2 2/3;Octava 2;Tertia 1 3/5;Cornett III;Mixtur IV',
           ow='Principal 8;Gedackt 8;Quintadena 8;Octava 4;Rohrflöte 4;Nasat 2 2/3;Octava 2;Gemshorn 2;Quinta 1 1/3;Sufflet 1;Sesquialtera 4/5 - 1 3/5;Zimbel II;Vox humana 8',
           pd=PD.replace('Subbass', 'Principalbass'), note='Glockenspiel not simulated (percussion).'),
    german(16, 'Nassau - Silbermann 1748', 'nassau',
           ow=OW.replace('Tertia 1 3/5;', '').replace('Zimbel', 'Sesquialtera 4/5 - 1 3/5;Zimbel'),
           pd='Subbass 16;Posaunenbass 16'),
    replace(german(17, 'Zoblitz - Silbermann', 'zoeblitz'),
            church='02 Parish Church Occupied'),
    german(18, 'Oederan - Silbermann 1727', 'oederan',
           hw='Bourdun 16;'+HW.replace('Quintadena 8;', '').replace('Mixtur IV', 'Mixtur III;Zimbel II;Vox humana 8'),
           ow='Gedackt 8;Quintadena 8;Principal 4;Rohrflöte 4;Nasat 2 2/3;Octava 2;Tertia 1 3/5;Quinta 1 1/3;Sufflet 1;Mixtur III',
           pd=PD.replace('Subbass', 'Principalbass')+';Trompete 8', note='Vox humana added in 1997.'),
)

# French stop mapping. Special variants are assembled by the
# generator and the visible stop labels remain in French.
FRENCH = {
 'Montre 8': 'Principal', 'Principal 8': 'Principal', 'Diapason 8': 'Principal',
 'Montre 4': 'Octave', 'Prestant 4': 'Octave', 'Octave 4': 'Octave', 'Basse 8': 'Principal',
 'Bourdon 8': 'Bourdon', 'Bourdon 16': 'Subbass', 'Soubasse 16': 'Subbass', 'Soubass 16': 'Subbass',
 'Flûte 8': 'Open Flute', 'Flûte 4': 'Flute 4', 'Flûte 2': 'Piccolo', 'Flûte 16': 'Principal Bass',
 'Flûte harmonique 8': 'HarmonicFlute', 'Flûte traversière 8': 'Open Flute',
 'Flûte octaviante 4': 'HarmonicFlute4', 'Flûte douce 4': 'Flute 4',
 'Flûte à cheminée 8': 'Rohrflute', 'Flûte à cheminée 4': 'Rohrflute4',
 'Flûte amabile 4': 'Flute 4', 'Flûte Traversière 4': 'Flute 4', 'Octavin 2': 'Piccolo',
 'Cor de nuit 8': 'Gedackt', 'Viole de gambe 8': 'Gambe', 'Gambe 8': 'Gambe', 'Salicional 8': 'Salicional',
 'Voix céleste 8': 'Celeste:Gambe', 'Unda Maris 8': 'Celeste:Salicional', 'Dolce 8': 'Salicional',
 'Quintaton 16': 'Quintadena16', 'Geigenprincipal 8': 'Salicional', 'Gemshorn 4': 'Spitzflute4',
 'Violoncelle 16': 'Gambe16', 'Violonbasse 16': 'Gambe16', 'Cello 8': 'Gambe', 'Viole d\'amour 4': 'Gambe4',
 'Contrebasse 16': 'Principal Bass', 'Posaunbass 16': 'Bombarde',
 'Quinte 2 2/3': 'Twelfth', 'Nasard 2 2/3': 'Nazard', 'Nazard 2 2/3': 'Nazard', 'Doublette 2': 'Super Octave',
 'Quarte de Nazard 2': 'Piccolo', 'Tierce 1 3/5': 'Tierce', 'Larigot 1 1/3': 'Larigot',
 'Trompette 8': 'Trompette', 'Trompette harmonique 8': 'Harmonic Trumpet', 'Clairon 4': 'Clairon',
 'Basson 16': 'Basson', 'Bombarde 16': 'Bombarde', 'Tuba magna 16': 'Bombarde',
 'Basson-Hautbois 8': 'Hautbois', 'Voix humaine 8': 'Vox humana', 'Cromorne 8': 'Cromorne', 'Clarinette 8': 'Clarinette',
 'Grand Cornet V (D)': 'Cornet V (treble)', 'Cornet V (D)': 'Cornet V (treble)', 'Cornet V': 'Cornet V (treble)',
 'Cornet III': 'Cornet III', 'Plein-Jeu V': 'Plein-Jeu V', 'Plein-Jeu IV': 'Fourniture IV', 'Plein-Jeu III': 'Fourniture III',
 'Fourniture II': 'Fourniture II', 'Fourniture III': 'Fourniture III', 'Fourniture IV': 'Fourniture IV',
 'Cymbale II': 'Cymbale II', 'Cymbale III': 'Cymbale III', 'Plein-Jeu harmonique IV': 'Fourniture IV',
 'Plein-Jeu harmonique II-IV': 'Harmonic mixture II-IV', 'Plein-Jeu harmonique II-V': 'Harmonic mixture II-V',
 'Mixture II-IV': 'Harmonic mixture II-IV', 'Flûte 8 (D)': 'Treble:Open Flute',
 'Flûte allemande 8 (D)': 'Treble:Open Flute', 'Bourdon + Flûte 8 et 4': 'BourdonFlute',
 'Chamade 4-8': 'Chamade',
}

def french_div(key, labels, keys=56, low=36):
    rows = []
    for name in labels.split(';') if labels else []:
        base = name.removesuffix(' (B+D)')
        rows.append(f'{name}|{FRENCH[base]}')
    # div() does not handle divisions without independent ranks.
    if not rows:
        from documented_organs import DivisionSpec
        return DivisionSpec(key, keys, (), low)
    return div(key, '\n'.join(rows), keys, low)

def fr(n, name, slug, style, divisions, note='', category=None):
    category = category or ('French Classical' if style == 'classical' else 'French Romantic')
    return InstrumentSpec(f'{n:02d} {category} - {name}',
        'https://inventaire-des-orgues.fr/detail/'+slug+'/',
        '03 Parish Church Stone', tuple(french_div(*d) for d in divisions),
        'Disposition from the French national organ inventory; A440, equal temperament, generic acoustics. '+note, -3, style)

FRENCH_ORGANS = (
 fr(19, 'Houdan - Saint Jacques', 'orgue-houdan-eglise-saint-jacques-le-majeur-saint-christophe-fr-78310-houda-ssjrce1-t', 'classical', (
 ('great', 'Montre 8;Bourdon 8;Prestant 4;Nazard 2 2/3;Doublette 2;Quarte de Nazard 2;Tierce 1 3/5;Grand Cornet V (D);Fourniture IV;Trompette 8;Voix humaine 8;Clairon 4', 49),
 ('positive', 'Bourdon 8;Flûte 4;Nasard 2 2/3;Doublette 2;Tierce 1 3/5;Plein-Jeu V;Cromorne 8', 49), ('swell', 'Cornet V;Trompette 8', 25, 60), ('pedal', '', 25)), 'Permanent Great-to-Pedal coupler enabled; low C-sharp added.'),
 fr(20, 'Niedernai - Rinckenbach 1898', 'orgue-niedernai-eglise-saint-maximin-fr-67329-niede-stmaxi1-x', 'romantic', (
 ('great', 'Bourdon 16;Principal 8;Bourdon 8;Flûte harmonique 8;Dolce 8;Viole de gambe 8;Prestant 4;Flûte amabile 4;Mixture II-IV;Trompette 8'),
 ('swell', 'Quintaton 16;Geigenprincipal 8;Bourdon 8;Salicional 8;Voix céleste 8;Gemshorn 4;Flûte Traversière 4;Basson-Hautbois 8'), ('pedal', 'Violoncelle 16;Soubasse 16;Flûte 8;Cello 8;Posaunbass 16', 27)), category='Alsatian Romantic'),
 fr(21, 'Livarot - Saint Ouen', 'orgue-livarot-pays-dauge-eglise-saint-ouen-fr-14371-l_aug-stouen1-x', 'romantic', (
 ('great', 'Bourdon 16;Montre 8;Flûte harmonique 8;Bourdon 8;Prestant 4;Doublette 2'), ('swell', 'Cor de nuit 8;Viole de gambe 8;Voix céleste 8;Quinte 2 2/3;Plein-Jeu IV;Basson 16;Trompette 8;Basson-Hautbois 8'), ('pedal', 'Bourdon 16;Basse 8;Basson 16', 30))),
 fr(22, 'Le Havre - Notre Dame de Bonsecours', 'orgue-le-havre-eglise-notre-dame-de-bonsecours-fr-76351-havre-ndbons1-x', 'romantic', (
 ('great', 'Montre 8;Flûte harmonique 8;Bourdon 8;Prestant 4', 54), ('swell', 'Cor de nuit 8;Viole de gambe 8;Voix céleste 8;Flûte octaviante 4;Plein-Jeu harmonique IV;Trompette 8;Basson-Hautbois 8', 54), ('pedal', 'Soubasse 16', 30))),
 fr(23, 'Villefranche - Mongre 1869', 'orgue-villefranche-sur-saone-chapelle-du-college-de-mongre-fr-69264-v_sao-mongre1-x', 'romantic', (
 ('great', 'Bourdon 16;Bourdon 8;Flûte harmonique 8;Montre 8;Salicional 8;Prestant 4;Octave 4;Doublette 2;Plein-Jeu harmonique II-V;Basson 16;Trompette 8;Clairon 4'), ('swell', 'Viole de gambe 8;Voix céleste 8;Flûte traversière 8;Flûte octaviante 4;Octavin 2;Basson-Hautbois 8;Trompette harmonique 8;Voix humaine 8'), ('pedal', 'Soubass 16;Flûte 8;Trompette 8;Basson 16', 30)), 'Tacet excluded (no speaking rank).'),
 fr(24, 'Rouen - Saint Godard', 'orgue-rouen-eglise-saint-godard-fr-76540-rouen-stgoda1-t', 'romantic', (
 ('great', 'Bourdon 16;Violonbasse 16;Montre 8;Bourdon 8;Flûte harmonique 8;Salicional 8;Prestant 4;Flûte douce 4;Quinte 2 2/3;Doublette 2;Plein-Jeu V;Bombarde 16;Trompette 8;Clairon 4'), ('positive', 'Principal 8;Cor de nuit 8;Flûte 4;Nasard 2 2/3;Doublette 2;Tierce 1 3/5;Cromorne 8'), ('swell', 'Flûte traversière 8;Diapason 8;Voix céleste 8;Viole de gambe 8;Flûte octaviante 4;Octavin 2;Plein-Jeu III;Tuba magna 16;Trompette 8;Basson-Hautbois 8;Clairon 4'), ('pedal', 'Contrebasse 16;Soubasse 16;Flûte 8;Bombarde 16;Trompette 8;Clairon 4', 30))),
 fr(25, 'Vimoutiers - Notre Dame 1899', 'orgue-vimoutiers-eglise-notre-dame-fr-61508-vimou-ndamev1-t', 'romantic', (
 ('great', 'Bourdon 16;Montre 8;Flûte harmonique 8;Salicional 8;Prestant 4;Quinte 2 2/3;Doublette 2;Plein-Jeu III;Trompette 8;Clairon 4'), ('positive', 'Principal 8;Cor de nuit 8;Unda Maris 8;Flûte douce 4;Trompette 8;Clarinette 8'), ('swell', 'Flûte traversière 8;Gambe 8;Voix céleste 8;Flûte octaviante 4;Octavin 2;Basson 16;Trompette 8;Basson-Hautbois 8;Voix humaine 8;Clairon 4'), ('pedal', 'Contrebasse 16;Soubasse 16;Basse 8;Bombarde 16', 30))),
 fr(26, 'Saint Chinian - Micot 1772', 'orgue-saint-chinian-eglise-de-lassomption-de-notre-dame-fr-34245-sschi-assomp1-x', 'classical', (
 ('great', 'Montre 8;Bourdon 8;Flûte 8 (D);Prestant 4;Nazard 2 2/3;Doublette 2;Quarte de Nazard 2;Tierce 1 3/5;Cornet V (D);Fourniture IV;Cymbale III;Trompette 8;Voix humaine 8;Clairon 4', 51), ('positive', 'Bourdon 8;Montre 4;Nazard 2 2/3;Doublette 2;Quarte de Nazard 2;Tierce 1 3/5;Larigot 1 1/3;Plein-Jeu V;Cromorne 8', 51), ('swell', 'Cornet V;Trompette 8', 27, 60), ('pedal', 'Flûte 8;Flûte 4;Trompette 8;Clairon 4', 18)), 'Low C-sharp added.'),
 fr(27, 'Roquemaure - Saint Jean Baptiste', 'orgue-roquemaure-collegiale-saint-jean-baptiste-fr-30221-rqmau-stjbap1-t', 'classical', (
 ('great', 'Montre 8;Bourdon 8;Prestant 4;Flûte 4 (B+D);Nazard 2 2/3 (B+D);Doublette 2;Tierce 1 3/5 (B+D);Larigot 1 1/3 (B+D);Grand Cornet V (D);Fourniture II;Cymbale III;Trompette 8 (B+D);Cromorne 8 (B+D);Voix humaine 8 (B+D)', 49), ('swell', 'Bourdon + Flûte 8 et 4;Cornet III', 25, 60), ('pedal', 'Flûte 16;Bombarde 16', 12)), 'Bass and treble grouped under one stop; diatonic pedalboard rendered chromatically.'),
 fr(28, 'Rivesaltes - Grinda 1825', 'orgue-rivesaltes-eglise-saint-andre-fr-66164-rives-standr1-t', 'classical', (
 ('great', 'Montre 8;Flûte allemande 8 (D);Bourdon 8;Prestant 4;Nazard 2 2/3;Doublette 2;Tierce 1 3/5;Larigot 1 1/3;Cymbale II;Fourniture III;Cornet V;Trompette 8;Voix humaine 8;Chamade 4-8;Clairon 4', 54), ('positive', 'Montre 8;Prestant 4;Nazard 2 2/3;Doublette 2;Tierce 1 3/5;Cromorne 8', 35, 55), ('pedal', '', 30)), 'Echo uses the Positive ID; permanent Great-to-Pedal coupler enabled; Chamade 4-foot bass and 8-foot treble (assumed break).'),
 fr(29, 'Poligny - Cavaille Coll 1859', 'orgue-poligny-eglise-saint-hippolyte-fr-39434-polig-sthipp1-t', 'romantic', (
 ('great', 'Bourdon 16;Montre 8;Bourdon 8;Flûte harmonique 8;Salicional 8;Prestant 4;Octave 4;Quinte 2 2/3;Doublette 2;Plein-Jeu harmonique II-IV;Trompette 8;Clairon 4', 54), ('swell', 'Montre 8;Bourdon 8;Viole de gambe 8;Voix céleste 8;Flûte octaviante 4;Viole d\'amour 4;Octavin 2;Trompette 8;Basson-Hautbois 8;Voix humaine 8', 54), ('pedal', 'Flûte 16;Flûte 8;Bombarde 16;Trompette 8', 27))),
 fr(30, 'La Clusaz - Xavier Silbermann', 'orgue-la-clusaz-eglise-sainte-foy-fr-74080-clusa-stfoyy1-x', 'classical', (
 ('great', 'Montre 8;Flûte à cheminée 8;Prestant 4;Flûte à cheminée 4;Flûte 2;Fourniture III;Cornet V;Trompette 8'), ('positive', 'Bourdon 8;Flûte 4;Quinte 2 2/3;Doublette 2;Tierce 1 3/5;Plein-Jeu IV;Cromorne 8'), ('pedal', 'Soubasse 16;Flûte à cheminée 8;Octave 4', 30)), category='French Neoclassical'),
)

TYPES = ('English Romantic', 'French Romantic', 'French Romantic', 'Neo-Baroque', 'French Romantic', 'French Neoclassical', 'French Eclectic', 'English Romantic', 'French Classical', 'French Romantic')
RECIPES = tuple(replace(r, name=f'{r.name[:2]} {kind} - {r.name[3:]}') for r, kind in zip(ORIGINAL, TYPES)) + GERMAN_ORGANS + FRENCH_ORGANS

# The Boisseau restoration report (Orgues de l'Ile-de-France, p. 66)
# publishes exact break tables. Keep the two visible stop controls.
def houdan_mixtures(recipe):
    if not recipe.name.startswith('19 '):
        return recipe
    models = {('great', 'Fourniture IV'): 'Houdan Fourniture IV',
              ('positive', 'Plein-Jeu V'): 'Houdan Plein-Jeu V'}
    return replace(recipe, divisions=tuple(replace(d, stops=tuple(
        (label, models.get((d.id, label), model)) for label, model in d.stops))
        for d in recipe.divisions), notes=recipe.notes + ' Exact mixture breaks from restoration report, p. 66.')

RECIPES = tuple(houdan_mixtures(recipe) for recipe in RECIPES)
