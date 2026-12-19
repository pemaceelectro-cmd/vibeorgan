"""Generic example organs: complete instruments typical of a style, not copies of one organ.

The examples in examples/organs are these generic organs. The 50 documented catalogue organs
(export_organs.RECIPES) are exported to bonus/organs, which the repository ignores.

Stop lists, compasses, rooms and voicing choices are editorial syntheses of the style; the
research and the measurements are in docs/GENERIC_ORGANS.md. Rank models are the factory
voices and stops of examples/voices and examples/stops, voiced by tonal_styles (spectrum,
foot-pressure speech, chiff) and leveled by flue_level_curve and reed_levels.

Pipeline (from python/), after a change of the factory voices, stops or of this file:
    python generic_organs.py                # writes examples/organs/<name>.organ.json
    python reed_levels.py fit               # reed levels -> reed_levels.json
    python generic_organs.py
    python generic_organs.py fit-levels     # flue levels -> generic_levels.json
    python generic_organs.py
    python generic_organs.py tune           # pitch check and corrections, docs/GENERIC_TUNING.json
Without such a change, ``python generic_organs.py`` then ``tune`` reproduce the examples.

The export and ``fit-levels`` take an optional list of organ numbers ('04,05') to work on some
organs only; ``reed_levels.py fit --organs <folder>`` fits the organs of a folder, so copy only
the organs to fit there. A fit reads the gains already applied: run it on files exported with
the current tables. ``tune`` always processes the ten organs.
"""
from dataclasses import dataclass, replace
from pathlib import Path

from documented_organs import DivisionSpec, InstrumentSpec
from instrument_placement import Placement

ROOT = Path(__file__).resolve().parent.parent / 'examples'


def division(key, rows, keys, low=36):
    """rows: 'Label|model' separated by ';'."""
    return DivisionSpec(key, keys, tuple(tuple(r.split('|')) for r in rows.split(';')), low)


@dataclass(frozen=True)
class GenericOrgan:
    spec: InstrumentSpec
    placement: Placement
    pipe_layout: str            # stereo order of the pipes on each windchest
    sdn_space: str              # SDN graph of the room (family_character)
    # Lowers every flue stop when a reed could not reach its level target at the +12 dB cap
    # of reed_levels ("SHORT" in its fit); spec.master_db is raised by the same amount.
    flue_trim_db: float = 0.
    # (division, dB) applied to every stop of a division before the reed fit.
    division_trim_db: tuple[tuple[str, float], ...] = ()
    # Couplers drawn in the delivered document, (played, sounding): the pull-down pedal of
    # the Italian organ.
    couplers: tuple[tuple[str, str], ...] = ()


GERMAN = GenericOrgan(
    InstrumentSpec(
        '01 Central German Baroque - 1740 - Three manuals', '', '09 Lutheran Gallery Church', (
            division('great',
                     'Bordun 16|Subbass;Principal 8|Principal;Viola di Gamba 8|Gambe;'
                     'Rohrflöte 8|Rohrflute;Octava 4|Octave;Spitzflöte 4|Spitzflute4;'
                     'Quinta 2 2/3|Twelfth;Octava 2|Super Octave;Cornett III|German Cornett III;'
                     'Mixtur IV|German Mixtur IV;Zimbel II|German Zimbel II;'
                     'Trompete 8|German Trumpet', 49),
            division('positive',
                     'Gedackt 8|Gedackt;Quintadena 8|Quintadena;Principal 4|Octave;'
                     'Rohrflöte 4|Rohrflute4;Nasat 2 2/3|Nazard;Octava 2|Super Octave;'
                     'Tertia 1 3/5|Tierce;Mixtur III|German Mixtur III;Krummhorn 8|Cromorne', 49),
            division('swell',
                     'Spillpfeife 8|Rohrflute;Salicional 8|Salicional;'
                     'Unda maris 8|Unda:Salicional;Principal 4|Octave;Waldflöte 2|Piccolo;'
                     'Sesquialtera II|German Sesquialtera;Scharf IV|Scharf IV;'
                     'Vox humana 8|Vox humana', 49),
            division('pedal',
                     'Principalbass 16|Principal Bass;Subbass 16|Subbass;Violon 16|Gambe16;'
                     'Octavbass 8|Principal;Octavbass 4|Octave;'
                     'Mixtur VI|Freiberg Pedalmixtur VI;Posaune 16|German Trombone;'
                     'Trompete 8|German Trumpet;Clarin 4|Clairon', 25)),
        'Generic Central German organ of about 1740 (Silbermann, Hildebrandt, Trost): '
        'Hauptwerk, Rückpositiv, Oberwerk and Pedal, manuals C-c3, pedal C-c1. A440, equal '
        'temperament (choose a well temperament in the settings).', -1, 'classical'),
    Placement((('great', 1.5, 2.8, 5.5), ('swell', 1.2, 1.6, 8.), ('pedal', 2.8, 1.9, 3.5),
               ('positive', .8, 4.5, 4.))),
    'C / C-sharp sides', 'church_clear', -2.)

SYMPHONIC = GenericOrgan(
    InstrumentSpec(
        '02 French Symphonic - 1880 - Three manuals', '', '05 Gothic Cathedral Occupied', (
            division('great',
                     'Montre 16|Principal Bass;Bourdon 16|Subbass;Montre 8|Principal;'
                     'Bourdon 8|Bourdon;Flûte harmonique 8|HarmonicFlute;'
                     'Viole de gambe 8|Gambe;Prestant 4|Octave;'
                     'Flûte octaviante 4|HarmonicFlute4;Doublette 2|Super Octave;'
                     'Fourniture IV|Fourniture IV;Cymbale III|Cymbale III;'
                     'Cornet V|Cornet V (treble);Bombarde 16|Bombarde;Trompette 8|Trompette;'
                     'Clairon 4|Clairon', 56),
            division('positive',
                     'Quintaton 16|Quintadena16;Principal 8|Principal;Flûte 8|Open Flute;'
                     'Bourdon 8|Bourdon;Salicional 8|Salicional;'
                     'Unda maris 8|Unda:Salicional;Prestant 4|Octave;Flûte douce 4|Flute 4;'
                     'Octavin 2|Piccolo;Plein-Jeu III|Fourniture III;Trompette 8|Trompette;'
                     'Clarinette 8|Clarinette', 56),
            division('swell',
                     'Bourdon 16|Subbass;Diapason 8|Principal;Cor de nuit 8|Gedackt;'
                     'Flûte traversière 8|HarmonicFlute;Viole de gambe 8|Gambe;'
                     'Voix céleste 8|Celeste:Gambe;Flûte octaviante 4|HarmonicFlute4;'
                     'Octavin 2|Piccolo;Basson 16|Basson;'
                     'Trompette harmonique 8|Harmonic Trumpet;Basson-Hautbois 8|Hautbois;'
                     'Voix humaine 8|Vox humana;Clairon 4|Clairon', 56),
            division('pedal',
                     'Soubasse 32|Resultant 32;Contrebasse 16|Principal Bass;'
                     'Soubasse 16|Subbass;Flûte 8|Principal;Violoncelle 8|Gambe;'
                     'Flûte 4|Octave;Bombarde 16|Bombarde;Basson 16|Basson;'
                     'Trompette 8|Trompette;Clairon 4|Clairon', 30)),
        'Generic French symphonic organ of about 1880 (Cavaillé-Coll): Grand-Orgue, Positif, '
        'Récit expressif and Pédale, manuals C-g3, pedal C-f1. A440, equal temperament.',
        -1.5, 'romantic'),
    # Positif inside the main case, below the Grand-Orgue; Récit box behind and above.
    Placement((('great', 1.6, 2.6, 6.), ('swell', 1.3, 1.2, 8.5), ('pedal', 3., 1.6, 4.),
               ('positive', 1.1, 3.4, 3.6))),
    'Chromatic', 'cathedral_warm', -1.5)

CLASSICAL = GenericOrgan(
    InstrumentSpec(
        '03 French Classical - 1750 - Four manuals', '', '12 Baroque Abbey Church', (
            division('positive',
                     'Montre 8|Principal;Bourdon 8|Bourdon;Prestant 4|Octave;Flûte 4|Flute 4;'
                     'Nazard 2 2/3|Nazard;Doublette 2|Super Octave;Quarte de nazard 2|Piccolo;'
                     'Tierce 1 3/5|Tierce;Larigot 1 1/3|Larigot;Fourniture III|Fourniture III;'
                     'Cymbale II|Cymbale II;Cromorne 8|Cromorne', 51),
            division('great',
                     'Montre 16|Principal Bass;Bourdon 16|Subbass;Montre 8|Principal;'
                     'Bourdon 8|Bourdon;Prestant 4|Octave;Nazard 2 2/3|Nazard;'
                     'Doublette 2|Super Octave;Quarte de nazard 2|Piccolo;Tierce 1 3/5|Tierce;'
                     'Fourniture IV|Fourniture IV;Cymbale III|Cymbale III;'
                     'Grand Cornet V|Cornet V (treble);Trompette 8|Trompette;Clairon 4|Clairon;'
                     'Voix humaine 8|Vox humana', 51),
            division('swell', 'Cornet V|Cornet V (treble);Trompette 8|Trompette;'
                              'Hautbois 8|Hautbois', 27, 60),
            division('echo', 'Bourdon 8|Bourdon;Flûte 4|Flute 4;Cornet III|Cornet III;'
                             'Trompette 8|Trompette', 39, 48),
            division('pedal',
                     'Flûte 16|Principal Bass;Flûte 8|Principal;Flûte 4|Octave;'
                     'Bombarde 16|Bombarde;Trompette 8|Trompette;Clairon 4|Clairon', 30)),
        'Generic Parisian classical organ of about 1750 (Clicquot, Dom Bedos): Positif de dos, '
        'Grand-Orgue, Récit (c1-d3), Écho (c-d3) and Pédale, manuals C-d3, pedal C-f1. A440, '
        'equal temperament (choose a meantone or Rameau-type temperament in the settings).',
        -1, 'classical'),
    # Positif de dos at the gallery rail; Récit high in the main case; Écho box low inside it.
    Placement((('great', 1.5, 2.8, 5.5), ('swell', .9, 2.2, 8.), ('pedal', 2.6, 1.8, 3.5),
               ('positive', .8, 4.6, 4.), ('echo', .9, 1.6, 3.))),
    'C / C-sharp sides', 'church_clear', -2., (('echo', -4.),))

# Split (medio registro) ranks of the Iberian organ: the bass half (bajos) ends at c1, the
# treble half (tiples) starts at c-sharp1 (MIDI 61), as on Spanish organs of the 18th century.
SPLIT_MODELS = {
    'Iberian Trompeta tiples': ('Trompette', 61, 127),
    'Iberian Bajoncillo bajos': ('Clairon', 0, 60),
    'Iberian Magna tiples': ('Bombarde', 61, 127),
}

NORTH_GERMAN = GenericOrgan(
    InstrumentSpec(
        '04 North German Baroque - 1690 - Three manuals', '', '13 Gothic Collegiate Church', (
            division('great',
                     'Quintadena 16|Quintadena16;Principal 8|Principal;Rohrflöte 8|Rohrflute;'
                     'Octava 4|Octave;Spitzflöte 4|Spitzflute4;Nasat 2 2/3|Nazard;'
                     'Octava 2|Super Octave;Rauschpfeife II|Rauschquinte II;'
                     'Mixtur IV|German Mixtur IV;Zimbel II|German Zimbel II;'
                     'Trompete 16|German Trombone;Trompete 8|German Trumpet', 49),
            division('positive',
                     'Principal 8|Principal;Gedackt 8|Gedackt;Quintadena 8|Quintadena;'
                     'Octava 4|Octave;Rohrflöte 4|Rohrflute4;Octava 2|Super Octave;'
                     'Waldflöte 2|Piccolo;Sesquialtera II|German Sesquialtera;Scharf IV|Scharf IV;'
                     'Dulcian 16|Basson;Trechterregal 8|Chamber Regal', 49),
            division('swell',
                     'Holzgedackt 8|Gedackt;Octava 4|Octave;Blockflöte 4|Flute 4;'
                     'Octava 2|Super Octave;Sifflöte 1|Principal 1;'
                     'Tertian II|Tertian II (flute-coloured);Scharf III|German Mixtur III;'
                     'Krummhorn 8|Cromorne;Regal 8|Vox humana', 49),
            division('pedal',
                     'Principal 16|Principal Bass;Subbass 16|Subbass;Octava 8|Principal;'
                     'Octava 4|Octave;Nachthorn 2|Piccolo;Rauschpfeife II|Rauschquinte II;'
                     'Mixtur VI|Freiberg Pedalmixtur VI;Posaune 16|German Trombone;'
                     'Trompete 8|German Trumpet;Cornet 4|Clairon', 25)),
        'Generic North German organ of about 1690 (Schnitger: Norden, Hamburg, Lüdingworth): '
        'Hauptwerk, Rückpositiv, Brustwerk and Pedal, manuals C-c3, pedal C-c1. A440, equal '
        'temperament (choose a meantone or Werckmeister temperament in the settings).',
        -1, 'classical'),
    # Rückpositiv at the gallery rail; Brustwerk low in the main case above the console.
    Placement((('great', 1.6, 2.9, 6.), ('swell', 1., 1.8, 3.6), ('pedal', 3.2, 2.2, 4.),
               ('positive', .9, 4.6, 4.))),
    'C / C-sharp sides', 'church_neutral')

FRENCH_ROMANTIC = GenericOrgan(
    InstrumentSpec(
        '05 French Romantic - 1850 - Two manuals', '', '03 Parish Church Stone', (
            division('great',
                     'Montre 16|Principal Bass;Bourdon 16|Subbass;Montre 8|Principal;'
                     'Bourdon 8|Bourdon;Flûte harmonique 8|HarmonicFlute;'
                     'Viole de gambe 8|Gambe;Prestant 4|Octave;'
                     'Flûte octaviante 4|HarmonicFlute4;Doublette 2|Super Octave;'
                     'Plein-Jeu IV|Fourniture IV;Trompette 8|Trompette;Clairon 4|Clairon', 54),
            division('swell',
                     'Flûte traversière 8|HarmonicFlute;Bourdon 8|Gedackt;'
                     'Viole de gambe 8|Gambe;Voix céleste 8|Celeste:Gambe;'
                     'Flûte octaviante 4|HarmonicFlute4;Octavin 2|Piccolo;'
                     'Trompette harmonique 8|Harmonic Trumpet;Basson-Hautbois 8|Hautbois;'
                     'Voix humaine 8|Vox humana', 54),
            division('pedal',
                     'Contrebasse 16|Principal Bass;Flûte 8|Principal;Bombarde 16|Bombarde;'
                     'Trompette 8|Trompette', 27)),
        'Generic French romantic organ of about 1850 (early Cavaillé-Coll, Merklin): '
        'Grand-Orgue, Récit expressif and Pédale, manuals C-f3, pedal C-d1. A440, equal '
        'temperament.', -5, 'romantic'),
    # One case on the gallery; the Récit box behind and above the Grand-Orgue. The master is
    # 4 dB lower than the others: in the small stone church the full Grand-Orgue reached 1.25.
    Placement((('great', 1.4, 2.4, 5.), ('swell', 1.1, 1.3, 7.), ('pedal', 2.6, 1.6, 3.5))),
    'Chromatic', 'church_warm', -1.5)

GERMAN_ROMANTIC = GenericOrgan(
    InstrumentSpec(
        '06 German Romantic - 1890 - Three manuals', '',
        '32 SDN Allemagne - Johanneskirche Stuttgart', (
            division('great',
                     'Principal 16|Principal Bass;Bordun 16|Subbass;Principal 8|Principal;'
                     'Doppelflöte 8|Bourdon;Flûte harmonique 8|HarmonicFlute;Gamba 8|Gambe;'
                     'Octave 4|Octave;Rohrflöte 4|Rohrflute4;Quinte 2 2/3|Twelfth;'
                     'Octave 2|Super Octave;Cornett III|German Cornett III;'
                     'Mixtur IV|Mixture IV;Trompete 8|German Trumpet', 54),
            division('positive',
                     'Quintatön 16|Quintadena16;Geigenprincipal 8|Principal;'
                     'Lieblich Gedackt 8|Gedackt;Konzertflöte 8|Open Flute;'
                     'Salicional 8|Salicional;Dolce 8|Chamber Dulciana;Fugara 4|Gambe4;'
                     'Flauto dolce 4|Flute 4;Piccolo 2|Piccolo;Progressio II|Rauschquinte II;'
                     'Clarinette 8|Clarinette', 54),
            division('swell',
                     'Lieblich Gedackt 16|Subbass;Stentorphon 8|Principal;Viola 8|Gambe;'
                     'Aeoline 8|Salicional;Vox coelestis 8|Celeste:Salicional;'
                     'Traversflöte 8|HarmonicFlute;Gedackt 8|Rohrflute;'
                     'Traversflöte 4|HarmonicFlute4;Harmonia aetherea III|Swell Mixture IV;'
                     'Oboe 8|Hautbois;Trompete 8|Harmonic Trumpet', 54),
            division('pedal',
                     'Untersatz 32|Resultant 32;Principalbass 16|Principal Bass;'
                     # A soft stopped bass rather than a 16' string: the romantic Gambe16
                     # is up to 2.1 cents flat at C1-E1, which the tuning pass cannot
                     # correct on a jet-drive voice.
                     'Zartbass 16|Quintadena16;Subbass 16|Subbass;'
                     'Quintbass 10 2/3|Gross Quint 10 2/3;'
                     'Octavbass 8|Principal;Violoncello 8|Gambe;Bassflöte 8|Bourdon;'
                     'Posaune 16|German Trombone;Trompete 8|German Trumpet', 30)),
        'Generic German romantic organ of about 1890 (Sauer, Walcker, Ladegast): Hauptwerk, '
        'Oberwerk, Schwellwerk and Pedal, manuals C-f3, pedal C-f1. A440, equal temperament.',
        -1.5, 'romantic'),
    # Three divisions stacked in one gallery case; the Schwellwerk box behind and above.
    Placement((('great', 1.6, 2.6, 6.), ('swell', 1.3, 1.3, 8.5), ('pedal', 3., 1.6, 4.),
               ('positive', 1.2, 2.2, 8.))),
    # The Schwellwerk is the softest division: its Trompete would stay 4 dB above its target,
    # since reeds are only raised, so the whole division starts 4 dB lower.
    'C / C-sharp sides', 'church_neutral', 0., (('swell', -4.),))

ITALIAN = GenericOrgan(
    InstrumentSpec(
        '07 Italian Renaissance - 1600 - One manual', '', '11 Southern Single-Nave Church', (
            division('great',
                     'Principale 8|Principal;Ottava 4|Octave;Quintadecima 2|Super Octave;'
                     'Decimanona 1 1/3|Principal 1 1/3;Vigesimaseconda 1|Principal 1;'
                     'Vigesimasesta 2/3|Principal 2/3;Vigesimanona 1/2|Principal 1/2;'
                     'Trigesimaterza 1/3|Principal 1/3;Flauto in ottava 4|Flute 4;'
                     'Flauto in duodecima 2 2/3|Nazard;Fiffaro 8|Celeste:Principal', 46),
            division('pedal', 'Contrabbassi 16|Principal Bass', 17)),
        'Generic Italian organ of about 1600 (Antegnati, L\'arte organica 1608): one manual '
        'C-a2 with the ripieno as separate ranks, two flutes and the Fiffaro, pull-down pedal '
        'C-e with its own Contrabbassi 16. A440, equal temperament (choose a meantone '
        'temperament in the settings).', -1, 'classical'),
    # One case on the side wall gallery; the Contrabbassi stand at the back of the case.
    Placement((('great', 1.3, 2.4, 5.), ('pedal', 1.6, 1.6, 4.))),
    'C / C-sharp sides', 'church_neutral', couplers=(('pedal', 'great'),))

IBERIAN = GenericOrgan(
    InstrumentSpec(
        '08 Iberian Baroque - 1750 - Two manuals', '', '38 SDN Espagne - Cathédrale de Murcie', (
            division('great',
                     'Flautado 8|Principal;Violón 8|Bourdon;Octava 4|Octave;Tapadillo 4|Flute 4;'
                     'Docena 2 2/3|Twelfth;Nasardo en 12ª 2 2/3|Nazard;Quincena 2|Super Octave;'
                     'Nasardo en 17ª 1 3/5|Tierce;Lleno IV|Fourniture IV;Címbala III|Cymbale III;'
                     'Corneta VI (tiples)|Cornet V (treble);Trompeta real 8|Trompette;'
                     'Trompeta magna 16 (tiples)|Iberian Magna tiples;'
                     'Clarín de batalla 8 (tiples)|Iberian Trompeta tiples;'
                     'Bajoncillo 4 (bajos)|Iberian Bajoncillo bajos', 49),
            division('positive',
                     'Violón 8|Gedackt;Flautado 4|Octave;Tapadillo 4|Rohrflute4;'
                     'Nasardo en 12ª 2 2/3|Nazard;Quincena 2|Super Octave;'
                     'Nasardo en 17ª 1 3/5|Tierce;Lleno III|Fourniture III;Címbala II|Cymbale II;'
                     'Corneta III (tiples)|Cornet III;Cromorno 8|Cromorne;Voz humana 8|Vox humana',
                     49),
            division('pedal', 'Contras 16|Subbass;Contras 8|Principal', 12)),
        'Generic Spanish organ of about 1750 (Echevarría, Ortega, Fernández Dávila): Órgano '
        'mayor with horizontal reeds en chamade, Cadereta and Contras, manuals C-c3 with split '
        'registers (bajos to c1, tiples from c-sharp1), pedal C-B. A440, equal temperament '
        '(choose a meantone temperament in the settings).', -1, 'classical'),
    # The Cadereta exterior hangs at the gallery rail behind the organist.
    Placement((('great', 1.6, 2.6, 6.), ('pedal', 2.6, 1.6, 4.), ('positive', .8, 4.4, 4.))),
    'C / C-sharp sides', 'cathedral_neutral', -1.5)

ENGLISH = GenericOrgan(
    InstrumentSpec(
        '09 English Romantic - 1900 - Three manuals', '', '07 Bath Abbey Inspired', (
            division('great',
                     'Double Open Diapason 16|Principal Bass;Open Diapason I 8|Principal;'
                     'Open Diapason II 8|Principal;Hohl Flute 8|Open Flute;'
                     'Stopped Diapason 8|Bourdon;Principal 4|Octave;'
                     'Harmonic Flute 4|HarmonicFlute4;Twelfth 2 2/3|Twelfth;'
                     'Fifteenth 2|Super Octave;Mixture III|English 15-19-22;'
                     'Trumpet 8|Trompette;Clarion 4|Clairon', 61),
            division('swell',
                     'Lieblich Bourdon 16|Subbass;Open Diapason 8|Principal;'
                     'Lieblich Gedackt 8|Gedackt;Salicional 8|Salicional;'
                     'Vox Angelica 8|Celeste:Salicional;Principal 4|Octave;'
                     'Lieblich Flute 4|Flute 4;Fifteenth 2|Super Octave;'
                     'Mixture III|English 19-22-26;Contra Fagotto 16|Basson;Cornopean 8|Trompette;'
                     'Oboe 8|Hautbois;Vox Humana 8|Vox humana', 61),
            division('positive',
                     'Claribel Flute 8|Open Flute;Stopped Diapason 8|Bourdon;'
                     'Dulciana 8|Chamber Dulciana;Viol d\'Orchestre 8|Gambe;'
                     'Gemshorn 4|Spitzflute4;Concert Flute 4|HarmonicFlute4;Piccolo 2|Piccolo;'
                     'Clarinet 8|Clarinette;Orchestral Oboe 8|Hautbois;Tuba 8|Harmonic Trumpet',
                     61),
            division('pedal',
                     'Acoustic Bass 32|Resultant 32;Open Wood 16|Principal Bass;'
                     # Echo Bourdon rather than a Violone, as in the German romantic organ.
                     'Bourdon 16|Subbass;Echo Bourdon 16|Quintadena16;'
                     'Quint 10 2/3|Gross Quint 10 2/3;'
                     'Octave 8|Principal;Bass Flute 8|Bourdon;Fifteenth 4|Octave;'
                     'Ophicleide 16|Bombarde;Trumpet 8|Trompette', 30)),
        'Generic English romantic organ of about 1900 (Willis, Hill, Harrison): Great, Swell, '
        'Choir with a high-pressure Tuba, and Pedal, manuals C-c4, pedal C-f1. A440, equal '
        'temperament.', -1.5, 'romantic'),
    # Case on the choir screen; the Swell box behind the Great, the Choir low in front.
    Placement((('great', 1.5, 2.5, 6.), ('swell', 1.3, 1.2, 8.), ('pedal', 3., 1.6, 4.),
               ('positive', 1.1, 3.2, 3.8))),
    'Chromatic', 'church_neutral')

NEOCLASSICAL = GenericOrgan(
    InstrumentSpec(
        '10 French Neoclassical - 1960 - Three manuals', '', '04 Romanesque Abbey', (
            division('great',
                     'Bourdon 16|Subbass;Montre 8|Principal;Flûte harmonique 8|HarmonicFlute;'
                     'Bourdon 8|Bourdon;Prestant 4|Octave;Quinte 2 2/3|Twelfth;'
                     'Doublette 2|Super Octave;Fourniture IV|Fourniture IV;'
                     'Cymbale III|Cymbale III;Cornet V|Cornet V (treble);Trompette 8|Trompette;'
                     'Clairon 4|Clairon', 56),
            division('positive',
                     'Bourdon 8|Gedackt;Montre 4|Octave;Flûte à cheminée 4|Rohrflute4;'
                     'Nazard 2 2/3|Nazard;Doublette 2|Super Octave;Tierce 1 3/5|Tierce;'
                     'Larigot 1 1/3|Larigot;Piccolo 1|Principal 1;Cymbale II|Cymbale II;'
                     'Cromorne 8|Cromorne;Trompette 8|Trompette', 56),
            division('swell',
                     'Flûte 8|Open Flute;Viole de gambe 8|Gambe;Voix céleste 8|Celeste:Gambe;'
                     'Principal 4|Octave;Flûte 4|Flute 4;Plein-Jeu IV|Swell Mixture IV;'
                     'Basson 16|Basson;Trompette 8|Trompette;Hautbois 8|Hautbois;'
                     'Voix humaine 8|Vox humana', 56),
            division('pedal',
                     'Soubasse 16|Subbass;Flûte 16|Principal Bass;Flûte 8|Principal;'
                     'Flûte 4|Octave;Bombarde 16|Bombarde;Trompette 8|Trompette;'
                     'Clairon 4|Clairon', 32)),
        'Generic French neoclassical organ of about 1960 (Gonzalez, Beuchet-Debierre, '
        'Haerpfer-Erman): Grand-Orgue, Positif, Récit expressif and Pédale, manuals C-g3, '
        'pedal C-g1. A440, equal temperament.', -1, 'classical'),
    # Positif in its own case at the gallery rail; Récit box high in the main case.
    Placement((('great', 1.5, 2.8, 5.5), ('swell', 1.1, 1.6, 8.), ('pedal', 2.8, 1.9, 3.5),
               ('positive', .9, 4.5, 4.))),
    'C / C-sharp sides', 'church_clear', -1.)

GENERIC = (GERMAN, SYMPHONIC, CLASSICAL, NORTH_GERMAN, FRENCH_ROMANTIC, GERMAN_ROMANTIC, ITALIAN,
           IBERIAN, ENGLISH, NEOCLASSICAL)

# Reed speech of the generic organs (docs/GENERIC_ORGANS.md, "Attack and release"), set on the
# embedded voices only: the factory voices and the catalogue organs are unchanged. Values are
# absolute; ('x', k) scales the factory value. Measured at C3-C5 (dry): Hautbois, Basson and
# Vox humana needed 110-200 ms to reach 90 % of their tone, far slower than the chorus reeds
# (40-80 ms); the 16' Bombarde and Posaune rose 6 to 9 dB above their held level; the Clarinette
# started with a 2-6 ms click 11-14 dB above it (its direct reed radiation, before the bore).
SPEECH_FIXES = {
    'Hautbois': {'windAttack': .012},
    'Basson': {'windAttack': .012},
    'Vox humana': {'windAttack': .012},
    'Bombarde': {'windAttack': .12, 'aeroGain': ('x', .85)},
    'German Trombone': {'windAttack': .12, 'aeroGain': ('x', .85)},
    # A slower wind rise alone leaves the reed flat for a second; less direct reed radiation
    # removes most of the click while the pitch settles within 0.85 s.
    'Clarinette': {'windAttack': .15, 'directMix': .25},
}

# Flue levels: target perceived level (dB, dry, C3-C5, ISO 226 weighting as reed_levels) of a
# stop relative to the principal 8 of its division (of the Great when it has none). Sources:
# per-stop volumes of the BYU Organ Stop Library (docs/GENERIC_ORGANS.md, "Relative levels"):
# Schnitger, St. Jacobi Hamburg for the German organ, Cavaille-Coll, Santa Maria del Coro for
# the symphonic organ, Clicquot, Poitiers for the classical organ. Mixtures and cornets are set
# about 2-3 dB below the measured values, which include the room's response to their treble.
# Stops not listed keep their factory level. ``python generic_organs.py fit-levels`` measures
# the exported organs and stores the gains in generic_levels.json.
LEVEL_TARGETS = {
    GERMAN.spec.name: {
        'great: Rohrflöte 8': -3.5, 'great: Octava 2': -3., 'great: Cornett III': -2.,
        'great: Mixtur IV': 1., 'great: Zimbel II': -2.,
        'positive: Gedackt 8': -4.5, 'positive: Quintadena 8': -5.5,
        'positive: Mixtur III': 0.,
        'swell: Spillpfeife 8': -3.5, 'swell: Salicional 8': -6.5, 'swell: Unda maris 8': -7.,
        'swell: Waldflöte 2': -3., 'swell: Sesquialtera II': -2.5, 'swell: Scharf IV': 1.,
        'pedal: Principalbass 16': 3., 'pedal: Subbass 16': -3., 'pedal: Violon 16': -4.,
        'pedal: Octavbass 8': 1., 'pedal: Mixtur VI': 3.,
    },
    SYMPHONIC.spec.name: {
        'great: Montre 16': -3., 'great: Bourdon 16': -5., 'great: Bourdon 8': -3.,
        'great: Flûte harmonique 8': 0., 'great: Viole de gambe 8': -2.5,
        'great: Prestant 4': -1., 'great: Flûte octaviante 4': -1.5, 'great: Doublette 2': -2.,
        'great: Fourniture IV': -1., 'great: Cymbale III': -3., 'great: Cornet V': 3.,
        'positive: Quintaton 16': -6., 'positive: Bourdon 8': -4., 'positive: Salicional 8': -2.5,
        'positive: Unda maris 8': -4., 'positive: Prestant 4': -1., 'positive: Flûte douce 4': -4.,
        'positive: Octavin 2': -4., 'positive: Plein-Jeu III': -2.,
        'swell: Bourdon 16': -5., 'swell: Flûte traversière 8': -1., 'swell: Cor de nuit 8': -4.,
        'swell: Viole de gambe 8': -4., 'swell: Voix céleste 8': -5.,
        'swell: Flûte octaviante 4': -3., 'swell: Octavin 2': -3.5,
        'pedal: Soubasse 32': -4., 'pedal: Contrebasse 16': 1., 'pedal: Soubasse 16': -2.,
        'pedal: Violoncelle 8': -2.,
    },
    CLASSICAL.spec.name: {
        'great: Montre 16': -2.5, 'great: Bourdon 16': -3.5, 'great: Bourdon 8': -4.5,
        'great: Prestant 4': -2., 'great: Nazard 2 2/3': -2.5, 'great: Doublette 2': -4.5,
        'great: Quarte de nazard 2': -4., 'great: Tierce 1 3/5': -3.5,
        'great: Fourniture IV': 1., 'great: Cymbale III': -1., 'great: Grand Cornet V': 4.5,
        'positive: Bourdon 8': -2., 'positive: Prestant 4': -1.5, 'positive: Nazard 2 2/3': -3.,
        'positive: Doublette 2': -3.5, 'positive: Tierce 1 3/5': -2.,
        'positive: Fourniture III': 2., 'positive: Cymbale II': 0.,
        'swell: Cornet V': 2.,
        'echo: Bourdon 8': -8.5, 'echo: Flûte 4': -10., 'echo: Cornet III': -6.,
        'pedal: Flûte 16': -1., 'pedal: Flûte 8': 2., 'pedal: Flûte 4': 2.,
    },
    # Organs 04 to 10: the measured families of the three organs above, read for each style
    # (docs/GENERIC_ORGANS.md, "Relative levels").
    # North German: Schnitger's St. Jacobi measurements, as the Central German organ. The
    # Brustwerk has no principal 8, so its stops are relative to the Hauptwerk Principal.
    NORTH_GERMAN.spec.name: {
        'great: Quintadena 16': -5., 'great: Rohrflöte 8': -3.5, 'great: Spitzflöte 4': -3.,
        'great: Nasat 2 2/3': -4., 'great: Octava 2': -3., 'great: Rauschpfeife II': -1.,
        'great: Mixtur IV': 1., 'great: Zimbel II': -2.,
        'positive: Gedackt 8': -4.5, 'positive: Quintadena 8': -5.5, 'positive: Rohrflöte 4': -4.,
        'positive: Waldflöte 2': -4., 'positive: Sesquialtera II': -2.5, 'positive: Scharf IV': 1.,
        'swell: Holzgedackt 8': -6., 'swell: Octava 4': -3., 'swell: Blockflöte 4': -6.,
        'swell: Octava 2': -5., 'swell: Sifflöte 1': -7., 'swell: Tertian II': -5.,
        'swell: Scharf III': -2.,
        'pedal: Principal 16': 3., 'pedal: Subbass 16': -3., 'pedal: Octava 8': 1.,
        'pedal: Rauschpfeife II': 0., 'pedal: Mixtur VI': 3.,
    },
    # French romantic: the Cavaillé-Coll values of the symphonic organ.
    FRENCH_ROMANTIC.spec.name: {
        'great: Montre 16': -3., 'great: Bourdon 16': -5., 'great: Bourdon 8': -3.,
        'great: Flûte harmonique 8': 0., 'great: Viole de gambe 8': -2.5,
        'great: Prestant 4': -1., 'great: Flûte octaviante 4': -1.5, 'great: Doublette 2': -2.,
        'great: Plein-Jeu IV': -1.,
        'swell: Flûte traversière 8': -1., 'swell: Bourdon 8': -4., 'swell: Viole de gambe 8': -4.,
        'swell: Voix céleste 8': -5., 'swell: Flûte octaviante 4': -3., 'swell: Octavin 2': -3.5,
        'pedal: Contrebasse 16': 1., 'pedal: Flûte 8': 0.,
    },
    # German romantic: a dynamic gradation from the Hauptwerk to the soft Schwellwerk, the
    # range the Walze crescendo runs through. Divisions II and III have no principal named
    # for the reference, so their stops are relative to the Hauptwerk Principal 8.
    GERMAN_ROMANTIC.spec.name: {
        'great: Principal 16': -3., 'great: Bordun 16': -5., 'great: Doppelflöte 8': -2.,
        'great: Flûte harmonique 8': -1., 'great: Gamba 8': -2.5, 'great: Octave 4': -1.,
        'great: Rohrflöte 4': -4., 'great: Quinte 2 2/3': -5., 'great: Octave 2': -3.,
        'great: Cornett III': -1., 'great: Mixtur IV': -1.5,
        'positive: Quintatön 16': -8., 'positive: Geigenprincipal 8': -3.,
        'positive: Lieblich Gedackt 8': -6., 'positive: Konzertflöte 8': -4.,
        'positive: Salicional 8': -6., 'positive: Dolce 8': -9., 'positive: Fugara 4': -6.,
        'positive: Flauto dolce 4': -8., 'positive: Piccolo 2': -8., 'positive: Progressio II': -6.,
        'swell: Lieblich Gedackt 16': -9., 'swell: Stentorphon 8': -4., 'swell: Viola 8': -5.,
        'swell: Aeoline 8': -11., 'swell: Vox coelestis 8': -12., 'swell: Traversflöte 8': -5.,
        'swell: Gedackt 8': -7., 'swell: Traversflöte 4': -7., 'swell: Harmonia aetherea III': -8.,
        'pedal: Untersatz 32': -4., 'pedal: Principalbass 16': 1., 'pedal: Zartbass 16': -6.,
        'pedal: Subbass 16': -2., 'pedal: Quintbass 10 2/3': -6., 'pedal: Octavbass 8': 0.,
        'pedal: Violoncello 8': -3., 'pedal: Bassflöte 8': -3.,
    },
    # Italian: a ripieno of separate principal ranks, each a little gentler than the one below.
    ITALIAN.spec.name: {
        'great: Ottava 4': -1., 'great: Quintadecima 2': -2.5, 'great: Decimanona 1 1/3': -4.,
        'great: Vigesimaseconda 1': -4.5, 'great: Vigesimasesta 2/3': -5.5,
        'great: Vigesimanona 1/2': -6., 'great: Trigesimaterza 1/3': -7.,
        'great: Flauto in ottava 4': -3., 'great: Flauto in duodecima 2 2/3': -4.5,
        'great: Fiffaro 8': -1.5,
        'pedal: Contrabbassi 16': 1.,
    },
    # Iberian: a bright lleno and a strong cornet; the Cadereta is quieter than the Órgano
    # mayor and has no flautado 8, so its stops are relative to the Flautado 8 of the great.
    # The Contras (C-B) have no note in C3-C5 and keep their factory level.
    IBERIAN.spec.name: {
        'great: Violón 8': -4., 'great: Octava 4': -1., 'great: Tapadillo 4': -4.,
        'great: Docena 2 2/3': -3., 'great: Nasardo en 12ª 2 2/3': -4., 'great: Quincena 2': -2.5,
        'great: Nasardo en 17ª 1 3/5': -4.5, 'great: Lleno IV': .5, 'great: Címbala III': -1.,
        'great: Corneta VI (tiples)': 3.,
        'positive: Violón 8': -5., 'positive: Flautado 4': -3., 'positive: Tapadillo 4': -6.,
        'positive: Nasardo en 12ª 2 2/3': -6., 'positive: Quincena 2': -5.,
        'positive: Nasardo en 17ª 1 3/5': -6.5, 'positive: Lleno III': -2.,
        'positive: Címbala II': -3., 'positive: Corneta III (tiples)': -1.,
    },
    # English romantic: heavy diapasons, restrained mixtures, a soft Choir (no diapason 8,
    # relative to the Great's).
    ENGLISH.spec.name: {
        'great: Double Open Diapason 16': -3., 'great: Open Diapason II 8': -2.5,
        'great: Hohl Flute 8': -2., 'great: Stopped Diapason 8': -4., 'great: Principal 4': -1.5,
        'great: Harmonic Flute 4': -2.5, 'great: Twelfth 2 2/3': -5., 'great: Fifteenth 2': -3.,
        'great: Mixture III': -3.,
        'swell: Lieblich Bourdon 16': -6., 'swell: Lieblich Gedackt 8': -5.,
        'swell: Salicional 8': -6., 'swell: Vox Angelica 8': -7., 'swell: Principal 4': -1.5,
        'swell: Lieblich Flute 4': -5., 'swell: Fifteenth 2': -3., 'swell: Mixture III': -2.,
        'positive: Claribel Flute 8': -5., 'positive: Stopped Diapason 8': -6.,
        'positive: Dulciana 8': -10., 'positive: Viol d\'Orchestre 8': -6.,
        'positive: Gemshorn 4': -6., 'positive: Concert Flute 4': -6., 'positive: Piccolo 2': -7.,
        'pedal: Acoustic Bass 32': -4., 'pedal: Open Wood 16': 3., 'pedal: Bourdon 16': -2.,
        'pedal: Echo Bourdon 16': -6., 'pedal: Quint 10 2/3': -6., 'pedal: Octave 8': 1.,
        'pedal: Bass Flute 8': -2., 'pedal: Fifteenth 4': -1.,
    },
    # French neoclassical: the classical plein-jeu and jeu de tierce values. The Positif and
    # the Récit have no montre 8, so their stops are relative to the Grand-Orgue Montre.
    NEOCLASSICAL.spec.name: {
        'great: Bourdon 16': -4., 'great: Flûte harmonique 8': -1.5, 'great: Bourdon 8': -4.,
        'great: Prestant 4': -1.5, 'great: Quinte 2 2/3': -3., 'great: Doublette 2': -3.,
        'great: Fourniture IV': 1., 'great: Cymbale III': -1., 'great: Cornet V': 4.,
        'positive: Bourdon 8': -4., 'positive: Montre 4': -2.5,
        'positive: Flûte à cheminée 4': -5., 'positive: Nazard 2 2/3': -4.,
        'positive: Doublette 2': -4., 'positive: Tierce 1 3/5': -4., 'positive: Larigot 1 1/3': -5.,
        'positive: Piccolo 1': -6., 'positive: Cymbale II': 0.,
        'swell: Flûte 8': -3., 'swell: Viole de gambe 8': -5., 'swell: Voix céleste 8': -6.,
        'swell: Principal 4': -3., 'swell: Flûte 4': -5., 'swell: Plein-Jeu IV': -1.,
        'pedal: Soubasse 16': -2., 'pedal: Flûte 16': 0., 'pedal: Flûte 8': 1.,
        'pedal: Flûte 4': 1.,
    },
}
LEVELS = Path(__file__).resolve().parent / 'generic_levels.json'
TUNING = Path(__file__).resolve().parent.parent / 'docs' / 'GENERIC_TUNING.json'
# The weighting discounts the very high ranks of the small mixtures (Zimbel, Cymbale, Scharf)
# that the audience measurements include; a larger gain would make their treble harsh.
MAX_LEVEL_GAIN_DB = 9.


def level_gain_db(organ_name, key):
    from json_io import read_json
    if not hasattr(level_gain_db, 'table'):
        level_gain_db.table = read_json(LEVELS) if LEVELS.exists() else {}
    return float(level_gain_db.table.get(organ_name, {}).get(key, 0.))


def measure_levels(path):
    """Perceived level (dB) of every stop and of its reference principal, dry, C3-C5."""
    import numpy as np
    from native_engine import NativeEngine
    from organ_model import Organ
    from reed_levels import REFERENCE, perceived_db
    sr = 48000
    organ = Organ.load(Path(path))
    engine = NativeEngine(organ, workers=1)
    engine.set_balance(0., -80., -80.)
    levels = {}
    try:
        for i in range(len(organ.registration)):
            engine.call('stop', i, 0)
        for i, entry in enumerate(organ.registration):
            stop = entry.stop
            low, high = organ.compass(stop.division_id)
            division = engine.divisions[stop.division_id]
            engine.call('stop', i, 1)
            values = []
            # Short pedalboards without a note in C3-C5 are measured at C1 and G1, as the
            # pedal reeds in reed_levels.
            notes = ([n for n in (48, 55, 60, 67, 72) if low <= n <= high]
                     or [n for n in (36, 43) if low <= n <= high])
            for note in notes:
                if low <= note <= high:
                    engine.call('all_off')
                    engine.render(sr // 2)
                    engine.call('note', division, note, 1)
                    engine.render(int(sr * .8))
                    y = engine.render(sr // 2)
                    if np.max(np.abs(y)) > 1e-7:
                        values.append(perceived_db(y[:, 0] + y[:, 1]))
            engine.call('stop', i, 0)
            levels[i] = float(np.mean(values))
    finally:
        engine.close()
    refs = {}
    for i, entry in enumerate(organ.registration):
        stop = entry.stop
        if (stop.division_id not in refs and REFERENCE.search(stop.name)
                and all(v.kind != 'reed' for v in stop.library.values())):
            refs[stop.division_id] = i
    result = {}
    for i, entry in enumerate(organ.registration):
        stop = entry.stop
        ref = refs.get(stop.division_id, refs.get('great'))
        result[f'{stop.division_id}: {stop.name}'] = levels[i] - levels[ref]
    return organ.name, result


def select(numbers=None):
    """The generic organs whose two-digit numbers are listed ('04,05'), all when None."""
    if not numbers:
        return GENERIC
    wanted = set(numbers.split(','))
    return tuple(g for g in GENERIC if g.spec.name[:2] in wanted)


def fit_levels(folder=ROOT / 'organs', workers=3, organs=GENERIC):
    from concurrent.futures import ProcessPoolExecutor
    from json_io import read_json, write_json_atomic
    table = read_json(LEVELS) if LEVELS.exists() else {}
    paths = [Path(folder) / (g.spec.name + '.organ.json') for g in organs]
    with ProcessPoolExecutor(workers) as pool:
        for organ_name, measured in pool.map(measure_levels, paths):
            gains = table.setdefault(organ_name, {})
            for key, target in LEVEL_TARGETS.get(organ_name, {}).items():
                base = measured[key] - gains.get(key, 0.)
                gains[key] = round(min(MAX_LEVEL_GAIN_DB, target - base), 2)
                print(f'{organ_name[:30]:30} {key:32} {base:+6.1f} -> {target:+5.1f}'
                      f'  gain {gains[key]:+5.1f} dB', flush=True)
    write_json_atomic(LEVELS, table)


def finish_layout(generic):
    def finish(layout):
        room = replace(layout.room, sdn_space=generic.sdn_space, sdn_decay='room')
        zones = []
        for zone in layout.zones:
            mode, width = generic.pipe_layout, 50. if generic.pipe_layout != 'Chromatic' else 32.
            if zone.id.startswith('pedal_'):
                mode, width = 'C / C-sharp sides', 50.
            elif mode == 'Chromatic' and zone.id.endswith('_cs'):
                mode = 'Reverse chromatic'
            zones.append(replace(zone, pipe_layout=mode, stereo_width=width,
                                 rank_offsets=(0., -.08, .08, -.16, .16)))
        return replace(layout, room=room, zones=tuple(zones), stereo_width=75.)
    return finish


def fix_speech(stop, voices):
    """Replace the embedded voices listed in SPEECH_FIXES (in place)."""
    import re
    from bank_io import MODELS
    for key, voice in tuple(stop.library.items()):
        base = re.sub(r'\s*\[.*\]$', '', voice.name)
        if base not in SPEECH_FIXES:
            continue
        index = MODELS[voice.kind].PARAM_INDEX
        bank = voice.bank.copy()
        for name, value in SPEECH_FIXES[base].items():
            column = index[name]
            if isinstance(value, tuple):
                bank[:, column] = voices[base].bank[:, column] * value[1]
            else:
                bank[:, column] = value
        bank.flags.writeable = False
        stop.replace_voice(key, replace(voice, bank=bank))


# Wind capacity of each division (cm2 of aperture): twice the aperture held by a chord with
# every stop of the division drawn (C3 E3 G3 C4 E4 G4, pedal C2 G2), rounded to 5 cm2, as
# measured by measure_wind(). That chord dips the bellows by about 9 % and holds 1.6 % low.
WIND_CAPACITY = {
    '01': {'great': 115, 'positive': 50, 'swell': 25, 'pedal': 165},
    '02': {'great': 170, 'positive': 125, 'swell': 135, 'pedal': 200},
    '03': {'positive': 45, 'great': 145, 'swell': 10, 'echo': 30, 'pedal': 45},
    '04': {'great': 100, 'positive': 55, 'swell': 30, 'pedal': 165},
    '05': {'great': 160, 'swell': 45, 'pedal': 40},
    '06': {'great': 160, 'positive': 115, 'swell': 135, 'pedal': 325},
    '07': {'great': 25, 'pedal': 30},
    '08': {'great': 50, 'positive': 30, 'pedal': 120},
    '09': {'great': 85, 'swell': 115, 'positive': 60, 'pedal': 325},
    '10': {'great': 140, 'positive': 30, 'swell': 30, 'pedal': 160},
}


def measure_wind(path):
    """{division: suggested capacity in cm2} of an organ document (see WIND_CAPACITY)."""
    from midi_render import OfflineEngine
    from organ_model import Organ
    organ = Organ.load(Path(path))
    organ.wind_supply = None
    for entry in organ.registration:
        entry.enabled = True
    engine = OfflineEngine(organ, -80)
    result = {}
    try:
        for d in organ.layout.divisions:
            low, high = organ.compass(d)
            chord = [n for n in ((36, 43) if d == 'pedal' else (48, 52, 55, 60, 64, 67)) if low <= n <= high]
            for note in chord:
                engine.on((d, note), d, note)
            engine.render(480)
            held = sum(e.aperture for voices in engine.active.values() for e, _, z in voices
                       if engine.zone_div[z] == d)
            result[d] = max(10, 5*round(2*held/5))
            engine.all_off()
            engine.render(480)
    finally:
        engine.close()
    return result


def register_models():
    """Add the split ranks of SPLIT_MODELS to the stop models of export_organs."""
    from catalogue_additions import limit
    from export_organs import SPECIAL
    for name, (voice, low, high) in SPLIT_MODELS.items():
        SPECIAL.setdefault(name, limit(name, voice, low, high))


def build(generic, files, voices):
    from export_organs import build_organ
    from gain_ui import db_to_gain
    register_models()
    organ = build_organ(generic.spec, files, voices, generic.placement, finish_layout(generic),
                        (), generic.flue_trim_db)
    if generic.couplers:
        organ.set_couplers(generic.couplers)
    from wind_supply import bellows_wind
    capacities = WIND_CAPACITY[generic.spec.name[:2]]
    organ.wind_supply = bellows_wind({d: capacities[d] for d in organ.layout.divisions})
    trims = dict(generic.division_trim_db)
    for entry in organ.registration:
        stop = entry.stop
        fix_speech(stop, voices)
        gain = trims.get(stop.division_id, 0.)
        gain += level_gain_db(generic.spec.name, f'{stop.division_id}: {stop.name}')
        stop.master *= db_to_gain(gain)
    return organ


def export(root=ROOT, organs=GENERIC, output=None):
    """Stops and voices are read from root; the organs are written to output (root/organs)."""
    from catalogue_additions import DERIVED
    from catalogue_voicing import extend_voices
    from json_io import read_json
    from stop_io import load_voice
    output = Path(output) if output else root / 'organs'
    output.mkdir(parents=True, exist_ok=True)
    files = {read_json(p)['name'].replace('/', '-'): p for p in (root / 'stops').glob('*.stop.json')}
    voices = {v.name: v for v in map(load_voice, (root / 'voices').glob('*.voice.organ'))}
    extend_voices(voices)
    extend_voices(voices, DERIVED)
    for generic in organs:
        build(generic, files, voices).save(output / generic.spec.name)
    return len(organs)


if __name__ == '__main__':
    import sys
    # Optional last argument: the organs to process, by number ('04,05,06'); default all.
    if sys.argv[1:2] == ['fit-levels']:
        fit_levels(organs=select(sys.argv[2] if len(sys.argv) > 2 else None))
    elif sys.argv[1:2] == ['measure-wind']:
        for g in select(sys.argv[2] if len(sys.argv) > 2 else None):
            print(g.spec.name[:2], measure_wind(ROOT / 'organs' / (g.spec.name + '.organ.json')))
    elif sys.argv[1:2] == ['tune']:
        from tune_catalogue import tune
        tune([ROOT / 'organs' / (g.spec.name + '.organ.json') for g in GENERIC], TUNING)
    else:
        print(f'Exported {export(organs=select(sys.argv[1] if len(sys.argv) > 1 else None))} '
              'generic organs.')
