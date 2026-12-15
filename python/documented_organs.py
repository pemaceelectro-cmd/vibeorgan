"""Transcribed speaking-stop dispositions; see ORGAN_RESEARCH.md for provenance.

Each tuple is (published label, synthesis model). Model identifiers are not
historical pipe measurements. No additions beyond the published disposition.
"""
from dataclasses import dataclass, replace

@dataclass(frozen=True)
class DivisionSpec:
    id: str
    keys: int
    stops: tuple[tuple[str, str], ...]
    low: int = 36

@dataclass(frozen=True)
class InstrumentSpec:
    name: str
    url: str
    church: str
    divisions: tuple[DivisionSpec, ...]
    notes: str = ''
    master_db: float = 0.
    style: str = "neutral"


def div(id, rows, keys=None, low=36):
    return DivisionSpec(id, keys or (30 if id == 'pedal' else 56),
                        tuple(tuple(line.split('|')) for line in rows.strip().splitlines()), low)

BASE = 'https://inventaire-des-orgues.fr/detail/'
RECIPES = (
    InstrumentSpec('01 Harlton - Bishop and Starr 1869', 'https://harltonparish.gov.uk/church/churchorgan/', '01 Intimate Chapel', (
        div('great', '''Open Diapason 8|Principal
Stopped Diapason 8|Bourdon
Principal 4|Octave
Flute 4|Flute 4''', 54),), 'Historical disposition 1869–2004. The 29-key pedal was permanently coupled; no independent pedal ranks. Coupler not simulated.', -3),
    InstrumentSpec('02 Le Havre - Sacre Coeur', BASE+'orgue-le-havre-eglise-du-sacre-cur-fr-76351-havre-scoeur1-x/', '03 Parish Church Stone', (
        div('great', '''Bourdon 16|Subbass
Montre 8|Principal
Flûte harmonique 8|HarmonicFlute
Bourdon 8|Bourdon
Prestant 4|Octave
Quint 2 2/3|Twelfth'''),
        div('swell', '''Cor de nuit 8|Gedackt
Flûte traversière 8|Open Flute
Gambe 8|Gambe
Voix céleste 8|Celeste:Gambe
Flûte octaviante 4|HarmonicFlute4
Doublette 2|Super Octave
Fourniture III|Fourniture III
Basson-Hautbois 8|Hautbois
Trompette 8|Trompette
Clairon 4|Clairon'''),
        div('pedal', '''Soubasse 16|Subbass
Basse 8|Principal''')), 'Duputel 1914–18; inventory disposition after alterations. Source specifies split diatonic Great and Swell windchests, equal temperament, A440. Clairon upper octave flue substitution is not implemented.', 0),
    InstrumentSpec('03 Moulins - Notre Dame choir', BASE+'orgue-moulins-cathedrale-notre-dame-fr-03190-mouli-ndamev1-c/', '03 Parish Church Stone', (
        div('great', '''Bourdon 16|Subbass
Salicional 8|Salicional
Bourdon 8|Bourdon
Prestant 4|Octave'''),
        div('swell', '''Flûte harmonique 8|HarmonicFlute
Gambe 8|Gambe
Voix céleste 8|Celeste:Gambe
Flûte 4|Flute 4
Trompette harmonique 8|Harmonic Trumpet'''),
        div('pedal', 'Soubasse 16|Subbass')), 'Choir organ, Abbey / Debierre-Gloton. Equal temperament; A440 assumed.', 0),
    InstrumentSpec('04 Porto Vecchio - Saint Jean Baptiste', BASE+'orgue-porto-vecchio-eglise-saint-jean-baptiste-fr-2a247-p_vec-stjbap1-x/', '03 Parish Church Stone', (
        div('great', '''Montre 8|Principal
Gemshorn 8|Salicional
Prestant 4|Octave
Doublette 2|Super Octave
Fourniture III|Fourniture III
Cymbale II|Cymbale II
Trompette 8|Trompette
Clairon 4|Clairon'''),
        div('swell', '''Flûte 8|Open Flute
Flûte d'écho 4|Flute 4
Nazard 2 2/3|Nazard
Quarte de Nazard 2|Piccolo
Tierce 1 3/5|Tierce
Larigot 1 1/3|Larigot
Cornet V|Cornet V (treble)'''),
        div('pedal', '''Soubasse 16|Subbass
Basse 8|Principal
Octave 4|Octave
Trompette 8|Trompette''')), 'Kuhn 1990; equal temperament, A440. Cornet compass not specified; conventional treble assumed.', 0),
    InstrumentSpec('05 Lyon - Sacre Coeur', BASE+'orgue-lyon-eglise-du-sacre-cur-fr-69123-lyonn-scoeur2-x/', '02 Parish Church Occupied', (
        div('great', '''Bourdon 16|Subbass
Bourdon 8|Bourdon
Montre 8|Principal
Flûte harmonique 8|HarmonicFlute
Prestant 4|Octave
Plein-Jeu IV|Fourniture IV'''),
        div('swell', '''Gambe 8|Gambe
Voix céleste 8|Celeste:Gambe
Flûte traversière 8|Open Flute
Flûte octaviante 4|HarmonicFlute4
Nasard 2 2/3|Nazard
Trompette harmonique 8|Harmonic Trumpet
Basson-Hautbois 8|Hautbois'''),
        div('pedal', '''Soubasse 16|Subbass
Bourdon 8|Bourdon''')), 'Merklin & Kuhn 1927; inventory lists 15 controls, 13 independent stops. Shared ranks simulated independently. The physical instrument is reported unplayable; this is its listed disposition, not a current recording.', 0),
    InstrumentSpec('06 Paris - Notre Dame choir', BASE+'orgue-paris-cathedrale-notre-dame-fr-75056-paris-ndamev1-c/', '06 Gothic Cathedral Empty', (
        div('great', '''Bourdon 16|Subbass
Montre 8|Principal
Bourdon 8|Bourdon
Prestant 4|Octave
Nazard 2 2/3|Nazard
Doublette 2|Super Octave
Tierce 1 3/5|Tierce
Fourniture II|Fourniture II
Cymbale IV|Cymbale IV
Trompette 8|Trompette
Clairon 4|Clairon
Trompette en chamade 8 (D)|Treble:Trompette'''),
        div('swell', '''Bourdon 8|Bourdon
Viole 8|Gambe
Prestant 4|Octave
Flûte 4|Flute 4
Nazard 2 2/3|Nazard
Doublette 2|Super Octave
Tierce 1 3/5|Tierce
Larigot 1 1/3|Larigot
Cymbale IV|Cymbale IV
Cromorne 8|Cromorne'''),
        div('pedal', '''Flûte 16|Principal Bass
Soubasse 16|Subbass
Flûte 8|Open Flute
Flûte 4|Flute 4
Flûte 2|Piccolo
Bombarde 16|Bombarde
Trompette 8|Trompette
Clairon 4|Clairon''')), 'Choir organ, not the cathedral Grand Organ. Inventory disposition; D indicates treble, start C4 assumed. Exact mixture pitches/breaks not published. Acoustic preset is generic, not measured.', 3.5),  # was 7 dB: reed levels (reed_levels.py) took the full organ peak to 1.33
    InstrumentSpec('07 Sezanne - Saint Denis', BASE+'orgue-sezanne-eglise-saint-denis-fr-51535-sezan-stdeni1-x/', '04 Romanesque Abbey', (
        div('great', '''Montre 16|Principal Bass
Bourdon 16|Subbass
Montre 8|Principal
Flûte harmonique 8|HarmonicFlute
Bourdon à cheminée 8|Gedackt
Prestant 4|Octave
Flûte 4|Flute 4
Doublette 2|Super Octave
Cornet V|Cornet V (treble)
Fourniture IV|Fourniture IV
Cymbale III|Cymbale III
Trompette 8|Trompette
Clairon 4|Clairon'''),
        div('positive', '''Bourdon 8|Bourdon
Prestant 4|Octave
Doublette 2|Super Octave
Sesquialtera II|Sesquialtera II (flute-coloured)
Plein-Jeu IV|Mixture IV
Cromorne 8|Cromorne'''),
        div('swell', '''Quintaton 16|Subbass
Flûte harmonique 8|HarmonicFlute
Viole de gambe 8|Gambe
Voix céleste 8|Celeste:Gambe
Flûte 4|Flute 4
Flûte 2|Piccolo
Fourniture IV|Fourniture IV
Bombarde 16|Bombarde
Trompette 8|Trompette
Voix humaine 8|Vox humana
Clairon 4|Clairon'''),
        div('pedal', '''Flûte 16|Principal Bass
Soubasse 16|Subbass
Flûte 8|Open Flute
Flûte 4|Flute 4
Fourniture IV|Fourniture IV
Trompette 8|Trompette''')), 'Inventory disposition of 36 stops; source states dismantled, A435 equal temperament. Simulation uses A440; Cornet treble and mixture breaks inferred. Quintaton and open 16-foot flute timbres approximated.', 1.5),
    InstrumentSpec('08 Chester - St Werburgh', 'https://www.stwerburghchester.co.uk/about-st-werburghs/parish-music/technical-specifications/', '03 Parish Church Stone', (
        div('great', '''Double Open Diapason 16|Principal Bass
Open Diapason I 8|Principal
Open Diapason II 8|Principal
Hohl Flute 8|Open Flute
Principal 4|Octave
Flute Harmonic 4|Flute 4
Fifteenth 2|Super Octave
Mixture 19 22 26 III|English 19-22-26
Tromba (from 25) 8|Trompette''', 61),
        div('swell', '''Open Diapason 8|Principal
Stopped Diapason 8|Bourdon
Viol d'Orchestra 8|Gambe
Voix Celeste 8|Celeste:Gambe
Gemshorn 4|Octave
Suabe Flute 4|Flute 4
Mixture 15 19 22 III|English 15-19-22
Contra Faggotto 16|Basson
Oboe 8|Hautbois
Horn 8|Trompette''', 61),
        div('choir', '''Gamba 8|Gambe
Concert Flute 8|Open Flute
Flute Traverso 4|Flute 4
Fifteenth 2|Super Octave
Clarionet 8|Clarinette
Tromba (in main case) 8|Trompette''', 61),
        div('pedal', '''Harmonic Bass (fr 27) 32|Resultant 32
Open Diapason Wood 16|Principal Bass
Bourdon 16|Subbass
Violone (from 11) 16|Principal Bass
Quint (from 28) 10|Gross Quint 10 2/3
Octave Diapason (fr 27) 8|Principal
Geigen Diapason (fr 11) 8|Principal
Flute Bass (from 28) 8|Bourdon
Fifteenth (from 11) 4|Octave
Trombone 16|Bombarde''')), 'Binns/Sixsmith specification, 35 speaking controls; borrowing and extensions are rendered as independent pipes. Published 10-foot Quint interpreted as 10 2/3. Harmonic Bass is a 16 + 10 2/3 resultant approximation. Mixture lowest pitches follow published intervals; breaks inferred. Two diapasons share one generic model with different gains.', -1.5),
)

# Explicit editorial profiles, not assertions about measured historical spectra.
RECIPES = tuple(replace(recipe, style=style) for recipe, style in zip(RECIPES, (
    'romantic', 'romantic', 'romantic', 'classical', 'romantic', 'classical', 'neutral', 'romantic'
), strict=True)) + (
    InstrumentSpec('09 Lyon - Ahrend classical choir', BASE+'orgue-lyon-primatiale-saint-jean-baptiste-fr-69123-lyonn-stjbap1-4/', '04 Romanesque Abbey', (
        div('great', """Montre 8|Principal
Bourdon 8|Bourdon
Prestant 4|Octave
Nazard 2 2/3|Nazard
Doublette 2|Super Octave
Quarte de Nazard 2|Piccolo
Tierce 1 3/5|Tierce
Fourniture III|Fourniture III
Cymbale III|Cymbale III
Cornet V (D)|Cornet V (treble)
Trompette 8|Trompette
Voix humaine 8|Vox humana
Clairon 4|Clairon""", 51),
        div('positive', """Bourdon 8|Bourdon
Prestant 4|Octave
Nasard 2 2/3|Nazard
Doublette 2|Super Octave
Tierce 1 3/5|Tierce
Fourniture III|Fourniture III
Cromorne 8|Cromorne""", 51),
        div('swell', """Bourdon 8|Bourdon
Prestant 4|Octave
Cornet III|Cornet III
Trompette 8|Trompette""", 27, 60),
        div('pedal', """Soubasse 16|Subbass
Flûte 8|Open Flute
Flûte 4|Flute 4
Trompette 8|Trompette""", 27),
    ), 'Ahrend 1974, French classical design; published compass and 28 stops. Récit C3-D5 corresponds to MIDI 60–86. Mixture breaks and Cornet III composition inferred; actual chromatic windchests approximated by C/C-sharp zones.', 0, 'classical'),
    InstrumentSpec('10 Caen - Abbaye aux Dames romantic', BASE+'orgue-caen-abbaye-aux-dames-fr-14118-caenn-aux_da1-x/', '04 Romanesque Abbey', (
        div('great', """Bourdon 16|Subbass
Montre 8|Principal
Bourdon 8|Bourdon
Salicional 8|Salicional
Prestant 4|Octave
Quinte 2 2/3|Twelfth
Doublette 2|Super Octave
Plein-Jeu IV|Fourniture IV"""),
        div('swell', """Flûte harmonique 8|HarmonicFlute
Viole de gambe 8|Gambe
Voix céleste 8|Celeste:Gambe
Flûte octaviante 4|HarmonicFlute4
Basson 16|Basson
Trompette 8|Trompette
Basson-Hautbois 8|Hautbois
Clairon 4|Clairon"""),
        div('pedal', """Soubasse 16|Subbass
Basse 8|Principal
Basson 16|Basson
Trompette 8|Trompette"""),
    ), 'Cavaillé-Coll 1877, later alterations; 16 independent stops and 4 borrowed pedal controls, simulated independently. A440 equal temperament documented. No harmonic double-length pipe mechanism or swell enclosure simulation.', 0, 'romantic'),
)
