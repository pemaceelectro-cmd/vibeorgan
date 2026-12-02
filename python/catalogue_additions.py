"""Source-based dispositions and editorial rank choices for organs 31–40."""
from documented_organs import InstrumentSpec, DivisionSpec, div
from export_presets import StopRecipe, section

WORKSHOP = 'https://www.goetzegwynn.co.uk/'
INVENTORY = 'https://inventaire-des-orgues.fr/detail/'

# Harmonic balance and relative levels are editorial estimates. The oscillator
# and tuned frequency rows come from the parent models.
DERIVED = (
    ('Chamber Holpijp', 'Bourdon', 0, 'Stopped flute', (-2, -2, -3, -4, -4, -4, -4)),
    ('Dutch Chamber Prestant', 'Principal', 0, 'Principal', (-1, -3, -4, -5, -5, -5, -6)),
    ('Dutch Chamber Prestant 4', 'Octave', 0, 'Principal', (-1, -3, -4, -5, -5, -5, -6)),
    ('Dutch Chamber Octaaf', 'Super Octave', 0, 'Principal', (-1, -3, -4, -5, -5, -5, -6)),
    ('Chamber Stopped Flute 4', 'Bourdon', 1, 'Stopped flute', (-2, -1, -3, -3, -4, -4, -4)),
    ('Chamber Wood Diapason', 'Open Flute', 0, 'Open flute', (2, 1, 0, -2, -3, -4, -4)),
    ('Chamber Wood Principal', 'Chamber Wood Diapason', 1, 'Open flute', (2, 2, 1, 0, -1, -1, -2)),
    ('Chamber Dulciana', 'Salicional', 0, 'String', (-2, -2, -3, -3, -4, -4, -4)),
    ('Chamber Regal', 'Vox humana', 0, 'Solo reed', (2, 3, 3, 2, 1, 0, 0)),
    ('Trouville Swell Clairon', 'Clairon', 0, 'Chorus reed', (1, 1, 0, -2, -3, -3, -4)),
)


def limit(name, voice, low, high, db=-4.):
    regions = [section(low, (voice,))]
    if high < 127:
        regions.append(section(high+1))
    return StopRecipe(name, tuple(regions), db)


STOP_MODELS = {}
for name, voice, low, high in (
    ('Holpijp bass', 'Chamber Holpijp', 0, 59),
    ('Holpijp treble', 'Chamber Holpijp', 60, 127),
    ('Dutch Prestant treble', 'Dutch Chamber Prestant', 60, 127),
    ('Dutch Fluit bass', 'Chamber Stopped Flute 4', 0, 59),
    ('Dutch octave treble', 'Dutch Chamber Prestant 4', 60, 127),
    ('Octaaf bass', 'Dutch Chamber Octaaf', 0, 59),
    ('Octaaf treble', 'Dutch Chamber Octaaf', 60, 127),
    ('Chamber Dulciana TC', 'Chamber Dulciana', 48, 127),
    ('Lillington bass', 'Bourdon', 0, 47),
    ('Lillington metal treble', 'Principal', 48, 127),
    ('Lillington wood treble', 'Chamber Wood Diapason', 48, 127),
    ('Morecambe Open treble', 'Principal', 55, 127),
    ('Morecambe stopped bass', 'Bourdon', 0, 54),
    ('Morecambe stopped treble', 'Bourdon', 55, 127),
    ('Morecambe principal bass', 'Octave', 0, 54),
    ('Morecambe principal treble', 'Octave', 55, 127),
    ('Massloh Wood Diapason bass', 'Chamber Wood Diapason', 0, 59),
    ('Massloh Wood Diapason treble', 'Chamber Wood Diapason', 60, 127),
    ('Massloh Wood Principal bass', 'Chamber Wood Principal', 0, 59),
    ('Massloh Wood Principal treble', 'Chamber Wood Principal', 60, 127),
    ('Massloh Fifteenth bass', 'Super Octave', 0, 59),
    ('Massloh Fifteenth treble', 'Super Octave', 60, 127),
    ('Massloh Regal bass', 'Chamber Regal', 0, 59),
    ('Massloh Regal treble', 'Chamber Regal', 60, 127),
    ('Massloh Twelfth treble', 'Twelfth', 60, 127),
):
    STOP_MODELS[name] = limit(name, voice, low, high)

STOP_MODELS.update({
    'Trouville Plein-Jeu': StopRecipe('Plein-Jeu II-V', (
        section(36, ('Super Octave', -2.), ('Principal 1 1/3', -4.)),
        section(48, ('Twelfth', -3.), ('Super Octave', -2.), ('Principal 1 1/3', -4.)),
        section(60, ('Octave', -2.), ('Twelfth', -3.), ('Super Octave', -2.), ('Principal 1 1/3', -4.)),
        section(72, ('Quint 5 1/3', -4.), ('Octave', -2.), ('Twelfth', -3.),
                ('Super Octave', -2.), ('Principal 1 1/3', -4.)),
    ), -9.),
    'Trouville Bourdon 8': StopRecipe('Bourdon 8', (
        section(0, ('Bourdon',)), section(60, ('Rohrflute',)),
    ), -4.),
    'Gray Sesquialtera bass': StopRecipe('Sesquialtera Bass III', (
        section(0, ('Twelfth',), ('Tierce', -2.), ('Principal 1 1/3', -4.)), section(61)), -8.),
    'Gray Sesquialtera treble': StopRecipe('Sesquialtera Treble III', (
        section(61, ('Octave',), ('Twelfth', -2.), ('Tierce', -4.)),), -8.),
    'Bureau Sesquialtera bass': StopRecipe('Sesquialtera bass II', (
        section(0, ('Twelfth',), ('Tierce', -2.)), section(60)), -7.),
    'Bureau Cornet treble': StopRecipe('Cornet II treble', (
        section(60, ('Nazard',), ('Tierce', -2.)),), -7.),
    'Barber Sesquialtra': StopRecipe('Sesquialtra/Cornett', (
        section(0, ('Twelfth',), ('Tierce', -2.)),
        section(57, ('Tierce',), ('Principal 1 1/3', -2.)),
        section(61, ('Principal 1 1/3',), ('Principal 1', -3.)),
    ), -8.),
})


def chamber(number, tradition, name, source, manuals, notes, pedal=0, room='01 Intimate Chapel'):
    divisions = manuals + ((DivisionSpec('pedal', pedal, ()),) if pedal else ())
    return InstrumentSpec(f'{number} {tradition} - {name}', WORKSHOP+source, room,
                          divisions, notes, -6., 'neutral')


def french(number, name, slug, great, swell, pedal, notes, keys=56, low=36, pedal_keys=30,
           style='romantic', tradition='French Romantic'):
    from catalogue_30 import FRENCH

    aliases = {
        'Dulciane 8': 'Chamber Dulciana',
        'Sesquialtera II': 'Sesquialtera II (flute-coloured)',
        'Violoncelle 8': 'Gambe',
    }
    divisions = []
    for key, labels, size, bottom in (
        ('great', great, keys, low), ('swell', swell, keys, low), ('pedal', pedal, pedal_keys, 36)
    ):
        stops = tuple((label, model if marked else aliases.get(label, FRENCH.get(label, label)))
                      for label, marked, model in (row.partition('|') for row in labels.split(';')))
        divisions.append(DivisionSpec(key, size, stops, bottom))
    return InstrumentSpec(f'{number} {tradition} - {name}', INVENTORY+slug+'/',
                          '03 Parish Church Stone', tuple(divisions), notes, -6., style)


ADDITIONS = (
    chamber(31, 'Dutch Chamber', 'Hogwood - Dutch chamber organ',
            'organ/restoration-late-18th-century-chamber-organ-c-hogwood/',
            (div('great', """Holpijp 8 bas|Holpijp bass
Holpijp 8 diskant|Holpijp treble
Prestant 8 diskant|Dutch Prestant treble
Fluit 4 bas|Dutch Fluit bass
Prestant 4 diskant|Dutch octave treble
Octaaf 2 bas|Octaaf bass
Octaaf 2 diskant|Octaaf treble""", 51),),
            'Stopped oak bass and documented division at B/C. Restored at A440 Werckmeister III.'),
    chamber(32, 'English Chamber', 'Robert Gray - Father Smith chamber organ',
            'organ/restoration-of-robert-gray-father-smith-chamber-organ/',
            (div('great', """Stop Diapason 8|Bourdon
Open Diapason 8|Principal
Principal 4|Octave
Twelfth 2 2/3|Twelfth
Fifteenth 2|Super Octave
Sesquialtera Bass III|Gray Sesquialtera bass
Sesquialtera Treble III|Gray Sesquialtera treble""", 58, 31),),
            'Documented C/C-sharp mixture division. Georgian common tuning is not a built-in temperament.'),
    chamber(33, 'English Chamber', 'Handel House - Snetzler bureau 1752',
            'organ/handel-house-museum-restoration-snetzler-bureau-organ/',
            (div('great', """Stop Diapason 8|Chamber Holpijp
Flute 4|Chamber Stopped Flute 4
Fifteenth 2|Super Octave
Sesquialtera bass II|Bureau Sesquialtera bass
Cornet II treble|Bureau Cornet treble""", 53),),
            'Stopped wood at 8 and 4 feet, open metal at 2 feet. Low C-sharp has no sounding pipes.'),
    chamber(34, 'English Chamber', 'Birmingham - Barber Institute Snetzler 1756',
            'organ/barber-institute-birmingham-university-restoration-of-1756-snetzler-chamber-organ/',
            (div('great', """St Diapason 8|Bourdon
Dulciama 8|Chamber Dulciana TC
Principal 4|Octave
Flute 4|Chamber Stopped Flute 4
Fifteenth 2|Super Octave
Sesquialtra/Cornett|Barber Sesquialtra""", 59, 31),),
            'Three documented compound-rank regions. GG-sharp omitted to fit 58 sounding keys.'),
    chamber(35, 'English Chamber', 'Morecambe - St Barnabas',
            'organ/',
            (div('great', """Stop Diapason Bass 8|Morecambe stopped bass
Open Diapason 8|Morecambe Open treble
Stop Diapason 8|Morecambe stopped treble
Dulciana 8|Chamber Dulciana TC
Principal Bass 4|Morecambe principal bass
Principal treble 4|Morecambe principal treble
Flute (wood) 4|Chamber Stopped Flute 4
Fifteenth 2|Super Octave""", 59, 31),),
            'Bass and treble divide at F-sharp/G. Restorers report A449 and 62 mm wind.',
            pedal=17, room='02 Parish Church Occupied'),
    chamber(36, 'English Chamber', 'Lillington - Bates and Son',
            'organ/lillington-dorset-bates-and-son-finger-and-barrel-organ/',
            (div('great', """Stop Diapason Bass 8|Lillington bass
Open Diapason TC 8|Lillington metal treble
Clarabella TC 8|Lillington wood treble
Principal 4|Octave""", 54),),
            'Finger keyboard and treble-C stops. Barrel mechanism omitted. Pedal pull-down is assumed.',
            pedal=13),
    chamber(37, 'English Chamber', 'Massloh - Goetze and Gwynn',
            'organ/chamber-organ-made-theodor-massloh/',
            (div('great', """Open Diapason bass 8|Massloh Wood Diapason bass
Open Diapason treble 8|Massloh Wood Diapason treble
Principal bass 4|Massloh Wood Principal bass
Principal treble 4|Massloh Wood Principal treble
Twelfth treble 2 2/3|Massloh Twelfth treble
Fifteenth bass 2|Massloh Fifteenth bass
Fifteenth treble 2|Massloh Fifteenth treble""", 54),
             div('swell', """Stopped Flute 4|Chamber Stopped Flute 4
Open Diapason 8|Chamber Wood Diapason
Recorder 2|Piccolo
Regal bass 8|Massloh Regal bass
Regal treble 8|Massloh Regal treble""", 54)),
            'Pine foundations, metal mutations and short-resonator Regal. The workshop specifies A415 and modified meantone.',
            pedal=27),
    french(38, 'Caen - Saint Michel', 'orgue-caen-eglise-saint-michel-fr-14118-caenn-stmich1-x',
           'Bourdon 16;Montre 8;Bourdon 8;Prestant 4;Doublette 2;Plein-Jeu IV;Sesquialtera II',
           'Dulciane 8;Bourdon 8;Flûte 4;Voix céleste 8;Trompette 8;Basson-Hautbois 8',
           'Soubasse 16', 'Cavaillé-Coll rebuilt by Haerpfer-Ermann. Inventory manual start is F.',
           keys=51, low=41, pedal_keys=32, style='classical', tradition='French Neoclassical'),
    french(39, 'Rouen - Sainte Madeleine choir', 'orgue-rouen-eglise-sainte-madeleine-fr-76540-rouen-stmade1-c',
           'Bourdon 16;Montre 8;Bourdon 8;Salicional 8;Flûte harmonique 8;Prestant 4;Doublette 2;Plein-Jeu III;Trompette 8',
           'Diapason 8;Viole de gambe 8;Bourdon 8;Voix céleste 8;Flûte octaviante 4;Nasard 2 2/3;Octavin 2;Tierce 1 3/5;Basson 16;Trompette 8;Basson-Hautbois 8;Clairon 4',
           'Contrebasse 16;Soubasse 16;Flûte 8;Bourdon 8;Violoncelle 8',
           'Current inventory disposition. A floor-level multi-builder romantic instrument.'),
    french(40, 'Trouville - Notre Dame des Victoires', 'orgue-trouville-sur-mer-eglise-notre-dame-des-victoires-fr-14715-t_mer-ndvict1-t',
           'Bourdon 16;Montre 8;Bourdon 8|Trouville Bourdon 8;Flûte harmonique 8;Prestant 4;Quinte 2 2/3;Doublette 2;Plein-Jeu II-V|Trouville Plein-Jeu;Trompette 8;Clairon 4',
           'Diapason 8;Cor de nuit 8;Gambe 8;Voix céleste 8;Flûte octaviante 4;Basson 16;Trompette harmonique 8;Basson-Hautbois 8;Voix humaine 8;Clairon 4|Trouville Swell Clairon',
           'Bourdon 16;Basse 8;Violoncelle 8;Flûte 4;Basson 16;Trompette 8',
           'Current inventory labels. The restoration report describes the Swell Clairon as Basson-like.'),
)

DEFAULT_TREBLE_STOPS = frozenset({
    'Holpijp treble', 'Morecambe stopped treble', 'Lillington metal treble',
    'Massloh Wood Diapason treble',
})

ABSENT_KEYS = {
    '32': (32, 34, 35, 37),
    '33': (37,),
    '34': (32,),
}

