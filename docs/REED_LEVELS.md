# Reed levels relative to the principals

The reed stops of the example organs are raised so that their perceived level, relative to the
Principal or Montre 8 of their division, matches the levels measured in two real organs. The
tool is `python/reed_levels.py`; the gains are in `python/reed_levels.json` and are applied by
`export_organs.build_organ` (stop master gain). Reeds are only raised, never lowered.

## Sources

Few sources publish measured levels of single stops. Most organ literature only says that the
chorus reeds are the loudest stops of the organ (for example [Wikipedia, List of pipe organ
stops](https://en.wikipedia.org/wiki/List_of_pipe_organ_stops)), that a Cornopean is softer than
a Trumpet, and that loudness depends on wind pressure, tongue, shallot and resonator ([Martin
Ott, Reed stops](https://martinottpipeorgan.com/reed-stops/)). Colin Pykett's articles on
[flutes](https://www.colinpykett.org.uk/the_tonal_structure_of_organ_flutes.htm) and [reeds](http://www.colinpykett.org.uk/reedpipetones.htm)
give spectra but no reed-to-flue level.

The numbers used here come from the [BYU Organ Stop Library](https://organstoplibrary.byu.edu/about).
It recorded every stop of several organs from one audience position (centred, less than half-way
back) and publishes a per-stop "Volume". The library warns that these values are approximate and
can only be compared within one organ.

- [Schnitger, St. Jacobi Hamburg](https://organstoplib.byu.edu/JacobiSchnitger/JacStops.html).
  Volumes in dB shifted by a constant. Trommet 8 minus Principal 8: -1.0 dB (Rückpositiv),
  +2.7 dB (Oberwerk). Trommet 16 minus Principal 16 (Hauptwerk): +1.3 dB. Posaune 16 minus
  Octava 16 (pedal): +0.8 dB. Vox humana 8 minus Principal 8 (Oberwerk): -3.3 dB. Dulcian 16
  minus Principal 8 (Rückpositiv): -4.5 dB.
- [Cavaillé-Coll, Santa María del Coro](https://organstoplib.byu.edu/CavCollCoro/CoroStops.html)
  (spreadsheet `CavCollCoro.xlsx`, 14 notes per stop). Here the values grow linearly with the
  sound, not in dB; the ratios below are read as amplitude ratios (20 log10). Middle of the
  compass (c3-g4): Positif Trompette 8 about +6.5 dB above the Positif Montre 8, Clairon 4 about
  +2 dB, Clarinette 8 about +3.5 dB. Récit (enclosed, compared with the Grand-Orgue Montre 8):
  Trompette 8 about +4 dB, Basson-Hautbois 8 about 0 dB, Voix humaine 8 about -4.7 dB.
  Grand-Orgue Bombarde 16 about +12 dB. The bass of these reeds is much stronger still (+7 to
  +13 dB at C1-G2), the treble close to the Montre. If the values were powers rather than
  amplitudes, every difference would be halved.

## Targets

Level relative to the principal 8, middle of the compass (C3-C5), perceived level of the dry
engine output (ISO 226 weighting at 70 phon, as for the flue level curve).

| Family (voice) | French, English Romantic, Alsatian | German Baroque, Dutch, English Chamber, Neo-Baroque |
| --- | --- | --- |
| Trompette, Harmonic and German Trumpet | +4 dB | +1 dB |
| Bombarde, German Trombone (16') | +5 dB | +2 dB |
| Clairon (4') | +2 dB | 0 dB |
| Hautbois, Basson-Hautbois, Oboe | 0 dB | 0 dB |
| Clarinette, Cromorne, Krummhorn | -1 dB | -1 dB |
| Basson 16 | -1 dB | -1 dB |
| Vox humana, Voix humaine, Regal | -4 dB | -4 dB |

The generic Iberian and German romantic organs have their own schools (`SCHOOLS` in
`reed_levels.py`; reasons in [GENERIC_ORGANS.md](GENERIC_ORGANS.md), "Relative levels"):

| Family | Iberian | German Romantic |
| --- | --- | --- |
| Trompette, Trumpet | +5 dB | +2 dB |
| Bombarde, Trombone (16') | +6 dB | +3 dB |
| Clairon (4') | +3 dB | +1 dB |
| Hautbois, Oboe | 0 dB | -1 dB |
| Clarinette, Cromorne | -1 dB | -2 dB |
| Basson 16 | -1 dB | -2 dB |
| Vox humana, Regal | -4 dB | -5 dB |

Some corrections apply to a whole division of one organ type (`ORGAN_DIVISION_OFFSET_DB`):

- German romantic Oberwerk -3 dB and Schwellwerk -4 dB.
- Iberian Cadereta -2 dB.
- English Choir -3 dB.

Others apply to stop names (`NAME_OFFSET_DB`):

- Tuba +7 dB, a high-pressure stop.
- Spanish reeds en chamade (batalla, Bajoncillo) +3 dB.
- Cornopean -1.5 dB.

Pedal chorus reeds (Trompette, Bombarde, Clairon families) get 2 dB more. The French targets
take the lower end of the Cavaillé-Coll values because the scale of that spreadsheet is
uncertain.

## Level along the compass

In the Cavaillé-Coll figures the Trompette is 7 to 13 dB above the Montre at C1-G2, about
6 dB in the middle and 0 to 4 dB above it in the top octave; Pykett notes that reeds
historically tended to be loud in the bass and weak in the treble. `fit` measures the gap to
the principal from C1 to C6 (9 notes) and fits its slope in dB per octave. Each reed stop is
then tilted, through its note gains, so that the gap falls by the wanted slope per octave
upwards around C4 (unchanged at C4, limited to ±4 dB per octave):

| Family | Slope (dB per octave, stronger downwards) |
| --- | --- |
| Trompette, Bombarde, Clairon | 2 |
| Hautbois, Clarinette, Cromorne, Basson | 1 |
| Vox humana | 0 |

The slope is stored per stop in `reed_levels.json` (`slope_db`) and applied by
`reed_levels.apply` in `export_organs.build_organ`.

## Upper spectrum of the reeds

The beating reed of the model is close to sinusoidal; the voice rests on the H2-H8 radiation
trims, so the spectrum used to fall by 20 to 30 dB at H9 (Trompette C4: H8 -23 dB, H9 -50 dB).
Real reed stops keep their upper partials (a Trompette radiates strongly up to 5 kHz and
beyond). For reed voices the equalizer now continues H9-H16 at the mean of the H7 and H8 trims
(`PipeCompiler.cpp`, `harmonic_voicing.sections(tail=True)`), except for voices with a formant:
Trompette C4 H9-H12 now -23 to -30 dB.

## Cromorne and Clarinette

Research (Pykett; Benade on cylindrical pipes; Audsley): the Cromorne/Krummhorn has a
cylindrical resonator of about half the length of an open pipe at its pitch; a stopped
cylinder favours the odd partials, so the even ones are weak up to about H10 and the tone is
hollow and nasal; above, both odd and even partials return. Measured on the example voices,
odd partials H1-H9 lie 14 to 16 dB above the even ones (Clarinette 23 to 24 dB) at every pitch,
which matches. The change is the upper tail above: Cromorne C4 H9-H12 were -34 to -44 dB, now
-16 to -26 dB, which restores the buzz of the beating reed.

## Vox humana

Research: the resonator is short (about 1/8 to 1/2 of the speaking length), the fundamental
is weak and the tone is dominated by a vowel-like formant: about 1.8 kHz at tenor C# rising to
4.4 kHz in the treble (Gabler, Weingarten), about 1850 Hz nearly constant in theatre organs
(Wurlitzer, fundamental "almost absent"); it is meant to be played with the tremulant.

The example voice already follows this design: an equivalent short resonator tuned to the
formant (`vox_humana_profile.py`, 1.8 kHz at 139 Hz rising with slope 0.44, so about 4.4 kHz
at C6) and a fixed formant filter in its character. Its level is set 4 dB below the principals
(table above), and it is unchanged otherwise. Two attempts to strengthen the formant were
dropped:

- A stronger character formant has no effect below H9: when the character is applied
  (`pipe_character.apply_to_voice`) the H2-H8 trims are re-solved to keep the H2-H8 response.
- Stronger spectral targets in `vox_humana_profile.spectral_targets` (peak 26 or 30 dB instead
  of 22) push the trims to their bounds: the level then jumps by up to 4 dB between neighbouring
  notes and the period estimator fails on 3 to 12 notes (`test_vox_humana.py`). A stronger
  formant needs a revoicing that calibrates the level with the formant, not a target change.

The H9-H16 extension of the reed equalizer (above) is not applied to voices with a formant:
there the H7-H8 trims shape the formant, and extending them raised the note-to-note level
deviation of the styled Vox humana to 1.2 dB (limit 0.5 dB).

`tune_catalogue.py`: when a period estimate is a ratio p/q of the target (p, q <= 8), the
tuner measures the fundamental partial in the spectrum instead; formant-dominated notes made
the estimator lock on 5, 5/4 or 3/2 times the pitch (9 notes, all within 0.04 cents in fact).
In `--update` mode, entries that failed are measured again.

## Full organ level

The reed gains took the full-registration peak of organ 06 (Paris, Notre-Dame choir organ) to
1.33 (`test_full_registrations.py` limit 1). Its master level is lowered from 7 to 3.5 dB
(`documented_organs.py`); every other organ stays below 1.

## Regeneration

From `python/`: `python reed_levels.py fit`, then `python export_presets.py` and
`python export_compositions.py`. `fit` subtracts the gain already applied, so it can be run
again after any voicing change; run it after `revoice_flues.py table` in the style pipeline of
`MAINTAINER_GUIDE.md`.
