# Generic example organs

`examples/organs` holds ten generic organs. Each one is a complete instrument typical of its
style, not a copy of a particular organ. The 50 documented catalogue organs are no longer in the
repository: `python python/export_organs.py` writes them to `bonus/organs`, which git ignores.

| File | Style | Divisions | Stops | Room |
| --- | --- | --- | --- | --- |
| `01 Central German Baroque - 1740 - Three manuals` | Silbermann, Hildebrandt, Trost | Hauptwerk, Rückpositiv, Oberwerk, Pedal | 38 | 09 Lutheran Gallery Church, single volume |
| `02 French Symphonic - 1880 - Three manuals` | Cavaillé-Coll | Grand-Orgue, Positif, Récit expressif, Pédale | 50 | 05 Gothic Cathedral Occupied, coupled volumes |
| `03 French Classical - 1750 - Four manuals` | Clicquot, Dom Bedos | Positif de dos, Grand-Orgue, Récit, Écho, Pédale | 40 | 12 Baroque Abbey Church, coupled volumes |
| `04 North German Baroque - 1690 - Three manuals` | Schnitger | Hauptwerk, Rückpositiv, Brustwerk, Pedal | 42 | 13 Gothic Collegiate Church, coupled volumes |
| `05 French Romantic - 1850 - Two manuals` | early Cavaillé-Coll, Merklin | Grand-Orgue, Récit expressif, Pédale | 25 | 03 Parish Church Stone, coupled volumes |
| `06 German Romantic - 1890 - Three manuals` | Sauer, Walcker, Ladegast | Hauptwerk, Oberwerk, Schwellwerk, Pedal | 45 | 33 Neo-Gothic Town Church, coupled volumes |
| `07 Italian Renaissance - 1600 - One manual` | Antegnati | Manuale, Pedale | 12 | 11 Southern Single-Nave Church, single volume |
| `08 Iberian Baroque - 1750 - Two manuals` | Echevarría, Ortega | Órgano mayor, Cadereta, Contras | 28 | 37 Iberian Cathedral with Nave Choir, coupled volumes |
| `09 English Romantic - 1900 - Three manuals` | Willis, Hill, Harrison | Great, Swell, Choir, Pedal | 45 | 07 English Abbey Church, coupled volumes |
| `10 French Neoclassical - 1960 - Three manuals` | Gonzalez, Beuchet-Debierre | Grand-Orgue, Positif, Récit expressif, Pédale | 40 | 04 Romanesque Abbey, coupled volumes |

The stop lists, compasses, placements and corrections are in `python/generic_organs.py`. The
document IDs follow the editor's division names:

- `swell` is the Oberwerk (01), the Récit (03), the Brustwerk (04) and the Schwellwerk (06).
- `positive` is the Rückpositiv (01, 04), the Oberwerk (06), the Cadereta (08) and the Choir
  (09).
- `echo` is the Écho of the French Classical organ.

The French Classical organ has five divisions, so the engine limit was raised from four to five
divisions (ten zones).

## Dispositions

**Central German Baroque, 1740.** Manuals C–c3 (49 keys), pedal C–c1 (25 keys). The Hauptwerk
has a principal chorus from 8′ with Mixtur IV and Zimbel II, a Cornett III, a Viola di Gamba and
a Trompete 8. The Rückpositiv has a 4′ principal chorus and Sesquialtera elements, with a
Krummhorn 8. The Oberwerk has a Spillpfeife, a Salicional with its Unda maris, and a Vox humana
8. The Pedal has a principal chorus from 16′, a Mixtur VI and a Posaune 16, Trompete 8 and
Clarin 4. This is the Silbermann type of the large Saxon instruments (Freiberg Cathedral,
Dresden Hofkirche), with the Hildebrandt additions of Naumburg (string stops, Unda maris).

**French Symphonic, 1880.** Manuals C–g3 (56 keys), pedal C–f1 (30 keys). The Grand-Orgue has
foundations 16-8-4 (Montre, Bourdon, Flûte harmonique, Viole de gambe), a plein-jeu (Fourniture
IV, Cymbale III), a Cornet V and the reeds Bombarde 16, Trompette 8 and Clairon 4. The Positif
has a 16′ Quintaton, foundations, a Plein-Jeu III, a Trompette and a Clarinette. The Récit
expressif has a Flûte traversière, a Viole de gambe with its Voix céleste, a Basson 16, a
Trompette harmonique, a Basson-Hautbois, a Voix humaine and a Clairon. The Pédale has a 32′
resultant, foundations 16-8-4 and the reeds 16-8-4. The layout follows the Cavaillé-Coll
three-manual plan (Saint-Sulpice before 1862, Sainte-Clotilde, Santa María del Coro).

**French Classical, 1750.** Manuals C–d3 (51 keys); Récit c1–d3 (27 keys), Écho c–d3 (39
keys); pedal C–f1 (30 keys) with reeds and flutes. The Grand-Orgue and the Positif de dos each
carry a plein jeu (Fourniture and Cymbale on the Montre, Prestant and Doublette), a jeu de
tierce (Nazard, Quarte de nazard, Tierce, plus the Larigot on the Positif) and their reeds: a
Trompette, Clairon and Voix humaine on the Grand-Orgue, and a Cromorne on the Positif. The
Grand Cornet V is on the Grand-Orgue, the Cornet V of the Récit is accompanied by a Trompette and
a Hautbois, and the Écho has a small cornet and a Trompette. This is Dom Bedos' four-manual
plan as built by Clicquot (Poitiers, Versailles chapel, Saint-Gervais).

**North German Baroque, 1690.** Manuals C–c3, pedal C–c1. This is Arp Schnitger's
Werkprinzip: each division is a separate case with its own principal chorus. The Hauptwerk
stands on a Quintadena 16 and has a Rauschpfeife, a Mixtur and a Zimbel, with Trompete 16 and 8.
The Rückpositiv at the gallery rail has a full chorus on a Principal 8, a Sesquialtera, a Scharf,
a Dulcian 16 and a Trechterregal. The Brustwerk, low in the main case above the console, has
small flutes, a Tertian, a Scharf, a Krummhorn and a Regal. The independent Pedal has its own
chorus up to a Mixtur VI, with Posaune 16, Trompete 8 and Cornet. The plan follows Norden
(Ludgerikirche, 1686–1692, 46 stops on three manuals) and Hamburg (St. Jacobi).

**French Romantic, 1850.** Manuals C–f3 (54 keys), pedal C–d1 (27 keys). This is the early
two-manual organ of Cavaillé-Coll and Merklin. The Grand-Orgue has foundations 16-8-4 with
harmonic flutes and a Viole de gambe, a Doublette, a Plein-Jeu and the Trompette and Clairon.
The Récit expressif has harmonic flutes, a gambe and its Voix céleste, an Octavin, a Trompette
harmonique, a Basson-Hautbois and a Voix humaine. The pedal has a Contrebasse 16, a Flûte 8 and
the Bombarde 16 and Trompette 8.

**German Romantic, 1890.** Manuals C–f3, pedal C–f1. This is Sauer's and Walcker's organ
(Leipzig Thomaskirche, 1889, 63 stops on three manuals). The divisions decrease from the
Hauptwerk to the enclosed Schwellwerk, which lets the Walze crescendo run from the softest
stops to the full organ:

- The Hauptwerk has principals 16-8-4-2, a Doppelflöte, a Gamba, a Flûte harmonique, a
  Cornett, a Mixtur and a Trompete.
- The Oberwerk (II) has a Geigenprincipal, soft flutes and strings (Salicional, Dolce, Fugara),
  a Progressio and a Clarinette.
- The Schwellwerk (III) has a Stentorphon, a Viola, an Aeoline with its Vox coelestis,
  Traversflöten, a Harmonia aetherea, an Oboe and a Trompete.
- The Pedal goes from an Untersatz 32 to a Posaune 16.

The pedal has a Zartbass 16 (a soft stopped bass) rather than a Violonbass: the romantic 16′
string voice is up to 2.1 cents flat from C1 to E1. The tuning pass measures jet-drive voices
but does not correct them.

**Italian Renaissance, 1600.** One manual C–a2 (46 keys) and a pull-down pedal C–e (17 keys),
coupled to the manual. This is the Antegnati plan (Brescia, 1581 and 1636; Costanzo Antegnati,
*L'arte organica*, 1608). The ripieno is a set of separate principal ranks, one stop each:
Principale 8, Ottava, Quintadecima, Decimanona, Vigesimaseconda, Vigesimasesta, Vigesimanona and
Trigesimaterza. There are also two flutes (in ottava and in duodecima) and the Fiffaro, a second
principal tuned slightly sharp from c, to be drawn with the Principale only. The pedal has its
own Contrabbassi 16. There are no reeds, as in most of the Antegnati specifications.

**Iberian Baroque, 1750.** Manuals C–c3, pedal C–B (12 keys, the Spanish "contras"). This is the
18th-century Spanish organ (Echevarría, Tadeo Ortega, Fernández Dávila). Its keyboards have split
registers (medio registro): the bass half (bajos) ends at c1, and the treble half (tiples) starts
at c-sharp1. Both halves are separate stops:

- The Órgano mayor has a Flautado 8, a Violón, a lleno (Lleno IV, Címbala III) and the nasardos.
  Its treble stops are a Corneta VI and a Trompeta magna 16. The horizontal reeds en chamade
  are a Clarín de batalla 8 (tiples) and a Bajoncillo 4 (bajos), next to the Trompeta real 8.
- The Cadereta (here the cadereta exterior, at the gallery rail) has a 4′ flautado, a lleno,
  a Corneta III (tiples), a Cromorno and a Voz humana.

**English Romantic, 1900.** Manuals C–c4 (61 keys), pedal C–f1. This is the Willis, Hill and
Harrison organ (Lincoln Cathedral, Dublin St Patrick's, Bath):

- The Great stands on two Open Diapasons; the second is 3 dB softer, as on English organs.
  It adds a Hohl Flute, a Stopped Diapason, a restrained Mixture III, a Trumpet and a Clarion.
- The Swell is enclosed, with Lieblich Bourdon and Gedackt, a Salicional with its Vox Angelica,
  a Mixture, a Contra Fagotto 16, a Cornopean, an Oboe and a Vox Humana.
- The Choir has soft stops (Claribel Flute, Dulciana, Viol d'Orchestre), a Clarinet, an
  Orchestral Oboe and a high-pressure Tuba.
- The Pedal goes from an Acoustic Bass 32 and an Open Wood 16 to an Ophicleide 16. As in the
  German romantic organ, a soft Echo Bourdon 16 stands in for the 16′ string (Violone).

**French Neoclassical, 1960.** Manuals C–g3 (56 keys), pedal C–g1 (32 keys). This is the
"orgue néoclassique" of Victor Gonzalez's firm and of Beuchet-Debierre and Haerpfer-Erman, a
synthesis of the classical and symphonic organs:

- The Grand-Orgue has a classical plein-jeu (Fourniture IV, Cymbale III), a Cornet V and the
  Trompette and Clairon, with a Flûte harmonique from the symphonic organ.
- The Positif, in its own case at the gallery rail, has a complete jeu de tierce up to a
  Piccolo 1, a Cymbale, a Cromorne and a Trompette.
- The Récit expressif keeps the symphonic strings and Voix céleste, with a Plein-Jeu IV, a
  Basson 16, a Trompette, a Hautbois and a Voix humaine.
- The Pédale has flutes 16-8-4 and the reeds 16-8-4.

## Rooms and placement

The rooms are those of the factory presets (`examples/reverb`). They were chosen by the size
and reverberation of the churches the style was written for:

- Central German: a Lutheran gallery church of medium volume.
- Symphonic: a large Gothic cathedral (2.5 to 3 s full, occupied). In it the listener is about
  30 m from the Grand-Orgue, so the direct sound arrives after 88 ms.
- Classical: a stone abbey church.
- North German: a large Gothic collegiate church, like the brick hall churches of the Hanseatic
  towns (about 5 s at 500 Hz).
- French Romantic: a stone parish church (about 3 s).
- German Romantic: the Johanneskirche in Stuttgart, a neo-Gothic church of 1876 in Walcker's
  town (about 3.2 s).
- Italian: a southern single-nave church (about 3.8 s).
- Iberian: Murcia Cathedral (about 4.5 s).
- English: a large abbey church, after Bath Abbey (about 4.7 s).
- Neoclassical: a Romanesque abbey church (about 4.7 s).

The late reverberation is the one of the matching reverb preset: coupled volumes, or a single
volume for the gallery church and the single nave. Each zone enters it on its own inputs, and an
early diffuse field fills its start (0.7.2). `late_calibration.py` sets the clarity (C80) of each
organ with the fit on T30 of [REVERB_RESEARCH.md](REVERB_RESEARCH.md); after a change to the late
reverberation, run `python python/update_example_rooms.py` on Windows with a fresh `build/core`.

The positive divisions sit at the gallery rail (Rückpositiv, Positif de dos, Cadereta, the
neoclassical Positif). The exceptions are the Symphonic organ, whose Positif is inside the main
case below the Grand-Orgue, the German Romantic Oberwerk, stacked in the main case, and the
English Choir, low in the case. Swell boxes (Récit, Écho, Schwellwerk, Swell) and the Brustwerk
sit behind or inside the main case. The pipes are laid out on C and C-sharp sides in the
baroque, classical, Italian, Iberian, German romantic and neoclassical organs. They are laid
out chromatically in the French symphonic and romantic organs and in the English organ (reversed
on the C-sharp chest). The pedal is always on C and C-sharp sides.

## Relative levels

Every stop is set to a perceived level relative to the principal 8 of its division (the Great's
when the division has none). The level is measured on the dry engine output at C3–C5 with the
ISO 226 weighting of `reed_levels.py`. The targets come from the per-stop volumes of the [BYU
Organ Stop Library](https://organstoplibrary.byu.edu/about), which were recorded from one
audience position:

- [Schnitger, St. Jacobi Hamburg](https://organstoplib.byu.edu/JacobiSchnitger/JacStops.html)
  for the German organ.
- [Cavaillé-Coll, Santa María del Coro](https://organstoplib.byu.edu/CavCollCoro/CoroStops.html)
  for the symphonic organ.
- [Clicquot, Poitiers](https://organstoplib.byu.edu/ClicquotPoitiers/CliPoiStops.html) for the
  classical organ.

[REED_LEVELS.md](REED_LEVELS.md) explains how these values are read: decibels for Schnitger,
amplitudes for Santa María del Coro. Mixtures and cornets are set 2 to 3 dB below the measured
values, because the audience recordings include the room's strong response to their treble.

Reeds follow `reed_levels.py`:

- French chorus reeds: Trompette +4 dB, Clairon +2 dB, Bombarde 16 +5 dB (+7 in the pedal).
  This also applies to the French romantic and neoclassical organs and to the English organ.
- German Trompete: +1 dB, in the Central and North German baroque organs.
- Cromorne, Krummhorn and Clarinette: -1 dB.
- Voix humaine: -4 dB.
- The Écho division is 6 dB lower overall.

The new organs add schools and corrections to `reed_levels.py`:

- **Iberian.** Spanish chorus reeds stand above the French ones: Trompeta real +5 dB, Trompeta
  magna 16 +6 dB, Bajoncillo +3 dB. The reeds en chamade get 3 dB more (Clarín de batalla +8 dB,
  Bajoncillo +6 dB): a horizontal reed radiates straight into the nave and is much louder than
  the same stop inside the case. The Cadereta stops are 2 dB lower.
- **German romantic.** The reeds colour the foundations rather than dominate them: Trompete
  +2 dB, Posaune 16 +3 dB (+5 in the pedal), Oboe and Clarinette -1 and -2 dB. The Oberwerk
  reeds are 3 dB lower and the Schwellwerk reeds 4 dB lower. The Schwellwerk Trompete was louder
  than that, and the fit only raises reeds, so the whole Schwellwerk starts 4 dB lower and its
  flues are brought back to their targets.
- **English.** The Choir reeds are 3 dB lower. The Tuba, on high pressure, gets 7 dB more and
  stands at +8 dB; the Cornopean, softer than a Trumpet, is 1.5 dB lower (+2.5 dB).
- **Principal names.** The reference principal can also be a Principale (Italian) or a Flautado
  (Spanish).

When a reed could not reach its target within the +12 dB limit of the fit, all flue stops of the
organ were lowered: -2 dB for organs 01 and 03, -1.5 dB for 02, 05 and 08, and -1 dB for 10. The
master of the first three organs was raised by the same amount. The masters of the new organs
are set from the peak of the full Great in the room (below, "Tuning and levels of the whole
organ"). The flue gains are stored in
`python/generic_levels.json`, and the reed gains in `python/reed_levels.json` under each organ's
stop names.

The flue targets of organs 04 to 10 come from the measured families of the first three organs,
read for each style:

- North German: Schnitger's St. Jacobi values, as for the Central German organ.
- French Romantic: the Cavaillé-Coll values of the symphonic organ.
- French Neoclassical: the classical plein-jeu and jeu de tierce values.
- German Romantic: a gradation from the Hauptwerk to the Schwellwerk (-4 to -12 dB).
- Italian: a ripieno whose ranks are each a little gentler than the one below (Ottava -1 dB,
  Trigesimaterza -7 dB), as the aliquots of the Antegnati organs are gently voiced.
- English: Open Diapason II -2.5 dB, restrained mixtures (-2 to -3 dB) and a soft Choir.

The Contras of the Iberian pedal (C–B) have no note in C3–C5, so they keep their factory level.

The organs were regenerated with the impedance mouth coupling of the jet-drive flues
([jet_drive/07_GEOMETRY.md](jet_drive/07_GEOMETRY.md)). The coupling alone moved some flue stops
by up to +0.7 dB, and the Quintaton 16 of the symphonic Positif by +2.9 dB. After the new fit,
every stop is within 0.9 dB of its level before the change, measured the same way.

Measured result, dB relative to the division's principal 8:

| Family | German | Symphonic | Classical |
| --- | --- | --- | --- |
| Stopped flutes 8 (Rohrflöte, Gedackt, Bourdon, Cor de nuit) | -3.5 to -4.5 | -3 to -4 | -2 to -4.5 |
| Open and harmonic flutes 8 | | -3.6 to 0 | |
| Strings 8 (Gamba, Salicional, Viole) and celestes | -5.8 to -7 | -2.5 to -5 | |
| Octave 4 (Octava, Prestant) | -0.4 to +1.6 | -1 | -1.5 to -2 |
| Mutations (Quinte, Nazard, Tierce) | -2.1 to -5.1 | | -2 to -7.2 |
| Mixtures (Mixtur, Fourniture, Plein-jeu) | -2.3 to +0.9 | -2 to -1 | +1 to +2 |
| Cornets | -2.7 to -2 | +3 | +2 to +4.4 |
| Trumpets 8 (manuals) | +1 | +4 to +4.1 | +3.3 to +4 |
| Pedal reeds 16 | +5 | +7.3 | +8 |

The Mixtur IV and the Zimbel II of the German Hauptwerk, its Oberwerk Scharf IV, its Pedal
Mixtur VI and the classical Cymbale III stay 1 to 6 dB below their targets. Their fit is capped
at +9 dB because the weighting discounts the very high ranks of these mixtures, and a larger
gain would make their treble harsh.

In organs 04 to 10, every flue stop with a target is within 1 dB of it. The exceptions are the
high ranks capped at +9 dB:

- the North German Zimbel II (-1.9 dB);
- the Iberian Címbala III (-2.3 dB);
- the neoclassical Cymbale III (-4.1 dB);
- the Italian Trigesimaterza 1/3 (-6.1 dB).

Every reed is at its target within 0.1 dB, with its compass slope.

## Attack and release

Voicing literature agrees on the tendencies:

- Flue transients last a few tens of periods: 25–30 periods for flutes, about 50 for
  diapasons, over 40 for strings, according to Keeler's measurements ([Castellengo,
  1999](https://www.lam.jussieu.fr/Membres/Castellengo/publications/1999a1-Flute%20transients%20Analysis.pdf)).
- Baroque voicing (low pressure, open feet, few or no nicks) speaks quickly with a light chiff.
  Romantic voicing (higher pressure, nicked languids) speaks more slowly with almost no chiff
  ([Pykett, principals](https://colinpykett.org.uk/principals1.htm), [Pykett, Silbermann's flue
  work](https://colinpykett.org.uk/silfluewk.htm), [The Diapason, the sound of Gottfried
  Silbermann](https://thediapason.com/content/sound-gottfried-silbermann-part-1)).

`tonal_styles.py` already applies these profiles: foot-pressure overshoot and a chiff of -6 dB
in the classical style, -12 dB in the romantic style. The engine measurements confirm them.
They are made by `python/tests/generic_speech_report.py`: each stop alone, dry, at C3, C4 and
C5. Attack is the time from onset to 1 dB below the held level, and release the time from
note-off to 40 dB below it.

| Organ | Flue attack (periods, median and range) | Flue overshoot | Release |
| --- | --- | --- | --- |
| German | 8.5 (2–59) | median +0.4, max +2.2 dB | 55–358 ms |
| Symphonic | 21.6 (3–60) | median +0.5, max +3.7 dB | 110–415 ms |
| Classical | 7.8 (3–25) | median +0.3, max +2.1 dB | 80–382 ms |
| North German | 7.8 (2–28) | median +0.4, max +2.1 dB | 93–388 ms |
| French Romantic | 23.2 (6–60) | median +0.5, max +2.2 dB | 65–345 ms |
| German Romantic | 21.3 (6–60) | median +0.5, max +3.6 dB | 95–393 ms |
| Italian | 5.4 (1–25) | median +0.2, max +2.1 dB | 53–348 ms |
| Iberian | 6.9 (2–16) | median +0.3, max +1.3 dB | 128–318 ms |
| English | 19.9 (6–44) | median +0.4, max +3.6 dB | 85–390 ms |
| Neoclassical | 8.3 (3–46) | median +0.3, max +2.1 dB | 73–373 ms |

The organs in the classical style speak quickly with a light chiff (5 to 8 periods, median),
the romantic organs slowly with almost no chiff (20 to 23 periods). The Italian ripieno is the
fastest, since its small ranks speak in a few periods of the 8′ pitch. Measured on 2026-12-16 in
`build/listening/generic_organs/speech.json`.

With the legacy mouth coupling, the same measurement gave medians of 7.5, 19.0 and 6.5 periods
for the first three organs.
The impedance coupling slows the flue attacks by 1 to 3 periods, and leaves the overshoot and the
release unchanged. Reed speech is identical with both couplings.

The 16′ basses take 270–370 ms at C3, as large stopped pipes do. Some reeds spoke badly in the
factory voices. The corrections below apply only to the voices embedded in these organs; the
factory voices and the catalogue are unchanged.

- Hautbois, Basson and Vox humana took 110–200 ms to reach their held level, more than the
  chorus reeds (40–80 ms). Their wind rise is now 12 ms.
- The Bombarde 16 and Posaune 16 rose 6 to 9 dB above their held level. Their wind rise is now
  120 ms, and their aero gain is reduced by 15 %.
- The Clarinette started with a 2–6 ms click 11 to 14 dB above its held level, which is the
  direct radiation of its reed. Its direct mix is lowered from 0.36 to 0.25 and its wind rise
  set to 150 ms. A slower rise alone left the reed flat for a second.

After these corrections, reed attacks take 8 to 35 periods. Reed overshoot is +1.4 to +2.1 dB
(median) and at most +4.2 dB, except for the Clarinette (+5.7 dB for 8 ms at C5). In organs 04
to 10 the reeds behave the same: 16 to 22 periods (median), overshoot +1.0 to +1.6 dB (median).
The only overshoots above 4 dB come from the same Clarinette voice in the German romantic
Oberwerk and the English Choir (+5.2 to +6.1 dB, as in the symphonic Positif).

## Tuning and levels of the whole organ

`python generic_organs.py tune` measures every playable pipe and applies the validated pitch
corrections. For the ten organs: 3,966 distinct cases and 124 corrections. The report is
`docs/GENERIC_TUNING.json`: it has no failure and no pipe out of range.

With every stop of a division drawn, the peak is 0.11–0.50 (`test_full_registrations.py`, Python
path as in `run_regression.py`, without the master gain): 0.20–0.22 for the first three organs,
0.11 for the Italian and Iberian organs, 0.25–0.36 for the North German, German romantic and
English organs, and 0.45–0.50 for the French romantic and neoclassical organs.

With the room and the master gain, a five-note chord on the full Great peaks at 0.31–0.90
(native engine, `build/listening/generic_organs/`): 0.64–0.88 for the first three organs and
0.31–0.90 for the new ones. The French romantic organ reached 1.25 in its small stone church,
so its master is 4 dB lower than the others (-5 dB).

The levels are comparable with the catalogue organs of the same style.

## Regenerating

From `python/`:

```
python generic_organs.py                # examples/organs
python reed_levels.py fit --organs ../examples/organs   # after a change of voices, recipes or engine
python generic_organs.py
python generic_organs.py fit-levels     # likewise, flue levels
python generic_organs.py
python generic_organs.py tune
python test_generic_organs.py
```

`test_generic_organs.py` checks the dispositions and the tuning report. It also checks that
`generic_organs.py` rebuilds the delivered files exactly, apart from the corrected pitch offsets.

To work on some organs only, give their numbers. `reed_levels.py fit` fits every organ of a
folder, so copy the organs to fit into an empty folder. A fit reads the gains already applied,
so run it on files exported with the current tables:

```
python generic_organs.py 04,05          # export these organs only
python reed_levels.py fit --organs <folder with copies of 04 and 05>
python generic_organs.py 04,05
python generic_organs.py fit-levels 04,05
python generic_organs.py 04,05
python generic_organs.py                # every organ, before tune
python generic_organs.py tune
```

## Limits

- **Two tonal styles.** The tonal styles are `classical` (baroque, classical, Italian, Iberian
  and neoclassical organs) and `romantic` (French, German and English romantic organs). The
  Italian principals are voiced like the other classical principals. They are not specifically
  sweeter or on lower wind, and the English romantic diapasons are not heavier than the
  French ones. Differences between the schools come from the dispositions, the levels, the
  reeds, the rooms and the placement.
- **Short octaves.** The Italian and Iberian keyboards start at C with a chromatic bass. The
  historical short octaves are not modelled.
- **Split registers.** The Iberian split is at c1/c-sharp1, with bass and treble as separate
  stops. The cornets start at c1, from their factory model.
- **The Fiffaro** is made like the celestes, from c (MIDI 48), 5 cents sharp.

## Sources

- Silbermann and Hildebrandt dispositions: Naumburg Wenzelskirche (Hildebrandt 1746) on
  [die-orgelseite.de](https://die-orgelseite.de/disp/D_Naumburg_StWenzel.htm),
  [Pipedreams](https://pipedreams.org/profile/naumburg-wenzelskirche-hildebrandt), the
  [disposition sheet](https://musikkoffer-sachsen-anhalt.de/wp-content/uploads/Disposition_Hildebrandt-Orgel_St.-Wenzel.pdf)
  and the [Greifenberger Institut](https://greifenberger-institut.de/en/wissensvermittlung/orgel/mitteldeutschland/naumburg_text.php).
- Cavaillé-Coll: the Santa María del Coro stop list and recordings above;
  [Caen, Saint-Étienne](https://pipeorganmap.com/organ/caen-église-saint-étienne.pdf).
- French classical organ:
  - [Plein-jeu](https://fr.wikipedia.org/wiki/Plein_jeu) and Dom Bedos' registrations.
  - The Greifenberger Institut pages on
    [Poitiers](https://greifenberger-institut.de/en/wissenswertes/orgel/frankreich/poitiers_text.php),
    [Versailles](https://greifenberger-institut.de/en/wissenswertes/orgel/frankreich/versailles_text.php)
    and [Saint-Gervais](https://greifenberger-institut.de/en/wissenswertes/orgel/frankreich/paris_saint_gervais.php).
- North German organ:
  - [Organ of St. Ludgeri in Norden](https://en.wikipedia.org/wiki/Organ_of_St._Ludgeri_in_Norden)
    and [arpschnitger.nl](https://arpschnitger.nl/snorden.html).
  - [Schnitger organ, Hamburg](https://en.wikipedia.org/wiki/Schnitger_organ_(Hamburg)).
  - Schnitger voicing, open toes and nickless mouths: [The Diapason, the sound of D. A.
    Flentrop](https://www.thediapason.com/content/sound-d-flentrop-st-marks-episcopal-cathedral-seattle-wa).
- German romantic organ:
  - [Sauer organ, Thomaskirche Leipzig](https://www.leipzig.travel/en/poi/sauer-orgel-thomaskirche-leipzig)
    and [its disposition](https://www.bach-leipzig.de/sites/default/files/files/Disposition_Thomaskirche_Sauer_Orgel.pdf).
  - Soft stops and the Walze: [The Diapason, Reger's Phantasie und Fuge über
    B-A-C-H](https://thediapason.com/content/performance-practice-max-regers-phantasie-und-fuge-uber-b-c-h-opus-46).
- Italian organ:
  - [Antegnati](https://pipeorganmap.com/builder/antegnati.pdf) and
    [Brescia, San Carlo](https://pipeorganmap.com/organ/brescia-chiesa-di-san-carlo.pdf).
  - Low wind and voicing: [The Diapason, the historical Italian
    organ](https://www.thediapason.com/content/historical-italian-organ) and
    [Sonus Paradisi, Brescia](https://www.sonusparadisi.cz/en/organs/italy/brescia-st-carlo.html).
- Iberian organ:
  - [The Diapason, early Iberian organ design and
    disposition](https://www.thediapason.com/content/early-iberian-organ-design-and-disposition).
  - [Tadeo Ortega organ, 1776](https://www.organartmedia.com/en/tadeo-ortega) and
    [Segovia](https://www.sonusparadisi.cz/en/organs/spain/segovia.html).
  - [En chamade](https://en.wikipedia.org/wiki/En_chamade).
- English organ:
  - [Lincoln Cathedral, Father Willis](https://lincolncathedral.com/?p=47517),
    [St Patrick's Cathedral, Dublin](https://www.stpatrickscathedral.ie/wp-content/uploads/2016/05/Organ-2024.pdf)
    and [Bath, St Mary's](https://bathwickparishes.org/stmarys/organ).
- French neoclassical organ:
  - [Victor Gonzalez](https://pipeorganmap.com/builder/v-gonzalez.pdf) and
    [La maison Gonzalez](https://orguesdeparis.fr/index_htm_files/LA%20MAISON%20GONZALEZ.pdf).
- Room and organ: [Matching pipe organs to room acoustics](https://physicstoday.aip.org/quick-study/matching-pipe-organs-to-room-acoustics)
  (Physics Today).
- Levels: BYU Organ Stop Library (links above), [REED_LEVELS.md](REED_LEVELS.md).
- Speech: Castellengo (1999), Pykett (links above).
