# Generic example organs

`examples/organs` holds three generic organs. Each one is a complete instrument typical of its
style, not a copy of a particular organ. The 50 documented catalogue organs are no longer in the
repository: `python python/export_organs.py` writes them to `bonus/organs`, which git ignores.

| File | Style | Divisions | Stops | Room |
| --- | --- | --- | --- | --- |
| `01 Central German Baroque - 1740 - Three manuals` | Silbermann, Hildebrandt, Trost | Hauptwerk, Rückpositiv, Oberwerk, Pedal | 38 | 09 Lutheran Gallery Church, SDN `church_clear` |
| `02 French Symphonic - 1880 - Three manuals` | Cavaillé-Coll | Grand-Orgue, Positif, Récit expressif, Pédale | 50 | 05 Gothic Cathedral Occupied, SDN `cathedral_warm` |
| `03 French Classical - 1750 - Four manuals` | Clicquot, Dom Bedos | Positif de dos, Grand-Orgue, Récit, Écho, Pédale | 40 | 12 Baroque Abbey Church, SDN `church_clear` |

The stop lists, compasses, placements and corrections are in `python/generic_organs.py`. The
document IDs follow the editor's division names: in the German organ, `swell` is the Oberwerk
and `positive` the Rückpositiv; in the classical organ, `swell` is the Récit and `echo` the
Écho. The French Classical organ has five divisions, so the engine limit was raised from four
to five divisions (ten zones).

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

## Rooms and placement

The rooms are those of the factory presets (`examples/reverb`). They were chosen by the size
and reverberation of the churches the style was written for:

- German: a Lutheran gallery church of medium volume.
- Symphonic: a large Gothic cathedral (2.5 to 3 s full, occupied). In it the listener is about
  30 m from the Grand-Orgue, so the direct sound arrives after 88 ms.
- Classical: a stone abbey church.

The late reverberation is the SDN of the matching family and character, with the room's own
decay (`sdn_decay: room`). The positive divisions sit at the gallery rail, Rückpositiv or
Positif de dos, except in the Symphonic organ, where the Positif is inside the main case below
the Grand-Orgue. Swell boxes (Récit, Écho) sit behind or inside the main case. Pipes are laid
out on C and C-sharp sides in the baroque and classical organs and chromatically in the
symphonic organ (reversed on the C-sharp chest). The pedal is always on C and C-sharp sides.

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
- German Trompete: +1 dB.
- Cromorne, Krummhorn and Clarinette: -1 dB.
- Voix humaine: -4 dB.
- The Écho division is 6 dB lower overall.

When a reed could not reach its target within the +12 dB limit of the fit, all flue stops of the
organ were lowered (-2, -1.5 and -2 dB) and the master raised by the same amount. The flue gains
are stored in `python/generic_levels.json`, and the reed gains in `python/reed_levels.json`
under each organ's stop names.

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

With the legacy mouth coupling, the same measurement gave medians of 7.5, 19.0 and 6.5 periods.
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
(median) and at most +4.2 dB, except for the treble of the Clarinette (+5.7 dB for 8 ms at C5).

## Tuning and levels of the whole organ

`python generic_organs.py tune` measures every playable pipe (2,993 distinct cases) and applies
the validated pitch corrections (73). The report is `docs/GENERIC_TUNING.json`: it has no
failure and no pipe out of range. With every stop of a division drawn, the peak is 0.12–0.32
(`test_full_registrations.py`). The levels are comparable with the catalogue organs of the same
style.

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
- Room and organ: [Matching pipe organs to room acoustics](https://physicstoday.aip.org/quick-study/matching-pipe-organs-to-room-acoustics)
  (Physics Today).
- Levels: BYU Organ Stop Library (links above), [REED_LEVELS.md](REED_LEVELS.md).
- Speech: Castellengo (1999), Pykett (links above).
