# Flue revoicing (December 2026)

This pass revoiced the flue (`jet_drive`) stops of the factory catalogue and of every example
generated from it: voices, stops, both tonal libraries, the 50 catalogue organs and the eight
compositions. Reeds were not changed.

## Goals

1. Perceived level stays even from the bass to the middle of the keyboard, then falls gently
   towards the treble. There are no level steps from one note to the next.
2. The timbre changes smoothly from note to note.
3. The chiff (attack noise) is 1 dB louder.
4. Every pipe is within 0.1 cent of its target pitch. Intentional detuning (celestes) and
   mutation ratios are kept.

## References

- Colin Pykett, [Silbermann fluework](https://colinpykett.org.uk/silfluewk.htm). Measured
  Silbermann 8' principals fall about 6 dB over four octaves (about 1.5 dB per octave, measured
  as peak-to-peak voltage). Flutes fall about 5 dB. A Cavaillé-Coll Montre is almost flat. A
  1 dB difference is barely audible, 3 dB is noticeable and 6 dB is obvious.
- Colin Pykett, [The effect of organ pipe scale on harmonic
  spectra](https://colinpykett.org.uk/effect-of-organ-pipe-scale-on-harmonic-spectra.htm), and
  [The physics of voicing organ flue
  pipes](https://www.colinpykett.org.uk/physics-of-voicing-organ-flue-pipes.htm). Pipe scale
  and voicing set the spectrum, which changes progressively along a rank.
- [Organ flue pipe scaling](https://en.wikipedia.org/wiki/Organ_flue_pipe_scaling) (Wikipedia).
  The Normalmensur halves the diameter at the 17th pipe rather than the 13th, so the treble
  becomes progressively wider in scale and fluter in tone. It does not change abruptly.
- ISO 226:2003, *Normal equal-loudness-level contours*. The 70 phon contour is used to weight
  the partials of each note into a perceived level. This is a proxy, not a full ISO 532
  loudness model.

No published figure for chiff level relative to the steady tone was found. The +1 dB raise is
the user's specification.

## Method

`python/revoice_flues.py` changes only the sources. These are the 18 flue presets of
`python/factory_presets.json` and the low extension rows of `python/mutation_extensions.json`.
For each playable note it does four things:

1. **Chiff.** It multiplies `noiseAttack` by 1.122 (+1 dB) and divides `noiseSustain` by the
   same factor, so the steady breath noise is unchanged. A target of an attack peak 1 dB above
   the steady tone was tried first and is out of reach in this model. The jet saturation limits
   the peak to +0.1 dB (MIDI 36) to +0.8 dB (MIDI 84), even with `noiseAttack` at its maximum.
2. **Tuning.** It recalibrates `lengthOffset` when the steady pitch is more than 0.1 cent off.
   The error used is the larger of two noise seeds.
3. **Timbre.** When the spectral centroid differs by more than about 9 % between adjacent notes,
   it adjusts the post-pipe harmonic equalizer (`harmonic2Gain` to `harmonic8Gain`). The
   equalizer interpolates the partial balance over six notes on each side of the step. Partials
   more than 40 dB below the fundamental are left alone. The catalogue had three such steps,
   all in the Gedackt.
4. **Level.** It adjusts `outputLevel`, a linear gain after the pipe's non-linearity that leaves
   the timbre unchanged:
   - The perceived level follows `flue_level_curve.target_db`: constant up to MIDI 66, then
     −1.5 dB per octave.
   - The C4 octave keeps its level.
   - No note rises more than 6 dB above the local trend of its former level (a linear fit over
     one octave). As a result, the lowest notes of 16' stops, whose deep fundamentals count
     little for the ear, stay somewhat softer than the middle.

Derived voices inherit the result through the existing generators. Mutation ranks are their
parent's pipes transposed, and tonal styles are offsets on the base voices.

`python/flue_level_curve.py` then corrects each stop as a whole, through the pipes'
`note_gains`. This covers several ranks, mixture breaks, tonal styles and ranks played an
octave or more away from their parent. The correction uses the perceived level of each voice,
stored in `python/flue_loudness.json`. It is applied by:

- `export_presets.build_stop`;
- the tonal stop libraries;
- `export_organs.build_organ`, within each division's compass.

A note is never raised above the local trend of its current level, so this step fixes steps
without raising the bass again. Applying it twice gives the same gains.

Two organs exceeded full scale with every stop drawn, so their master gains were lowered by
1.5 dB in `documented_organs.py`: Sezanne (peak 0.93 → 1.006) and Chester (0.874 → 1.026).

### Regenerating

From `python/`:

```sh
python revoice_flues.py sources        # once only: the changes are relative
python export_presets.py && python export_compositions.py
python revoice_flues.py table          # after any change to a flue voice
python export_presets.py && python export_compositions.py
python tune_catalogue.py               # tuning report docs/CATALOGUE_TUNING.json
```

If `flue_loudness.json` lacks a voice (for example, after a voice was edited), the generators
leave that stop's gains unchanged. Run `table` again, then the generators.

## Results

The results come from an independent audit: single native pipes rendered at 48 kHz, with each
stop of the 50 catalogue organs summed over its compass (853 flue stops). Perceived level uses
the ISO 226 weighting.

| Measure | Before | After |
| --- | --- | --- |
| Bass octave minus C4 octave, median | −3.5 dB | 0.0 dB |
| Stops with bass more than 3 dB below the C4 octave | 435 | 206 (16' and 8' stops held by the 6 dB cap) |
| Top octave minus C4 octave, median | +0.3 dB | −2.4 dB |
| Stops whose top octave is louder than the C4 octave | 509 | 8 |
| Level discontinuity (step minus mean of neighbouring steps), median of stop maxima | 0.67 dB | 0.03 dB |
| Same, largest | 5.95 dB | 0.78 dB |
| Stops with a level discontinuity above 1 dB | 207 | 0 |
| Largest adjacent-note step anywhere | 3.3 dB | 1.9 dB (a steady slope in capped 16' basses) |
| Adjacent-note timbre steps above 1.5 (centroid, 12·log2), undetuned single-rank stops | 78 | 28 |
| Pitch error of the sources, MIDI 24–108 | up to 0.69 cent | at most 0.0999 cent (two-seed measurement) |

The full flue chorus is 3 to 6 dB louder on its loudest bass key (median about 5 dB). The C4
octave level is unchanged (median change 0.09 dB).

`docs/CATALOGUE_TUNING.json` was regenerated with `tune_catalogue.py`. It measures every
playable pipe of the 50 organs with the Python reference engine, using its own seed and window,
and corrects only errors above 2 cents. It found nothing to correct. The flue pipes are as
follows:

- undetuned pipes are within 0.155 cent;
- celeste pipes are within 0.25 cent of their detuned target;
- the largest reed error is 0.689 cent (reeds are unchanged).

The native engine gives the same values on the worst cases (for example, Gambe MIDI 56 in its
celeste rank: reference +0.244, native +0.247 cent).

### Limits

- Below MIDI 24, six source notes stay between 0.14 and 0.39 cent off: the Open Flute at
  21–26 Hz and the Piccolo's note 6. No compass of the examples uses them.
- Celestes reuse the row of their unison rank, which is tuned at the nominal pitch. Their
  detuned pipes therefore land up to 0.25 cent from the detuned target, which changes the beat
  rate by about 5 %.
- The derived and styled voices that the generators create (`catalogue_voicing.extend_voices`,
  tonal styles) are not timbre-smoothed themselves. Two steps remain there: Quintadena 8 at
  MIDI 44 (12 organs) and Salicional 8 at MIDI 89 (10 organs).
- The independent audit uses a single seed and a shorter window. It reads up to 0.26 cent, which
  is close to the estimator's noise: repeated seeds on one pipe spread by about ±0.05 cent.
- The chiff peak relative to the steady tone barely changes (median +0.06 dB), because the jet
  saturation flattens it (see Method, step 1).
- Timbre steps that are part of a stop's design remain:
  - mixture breaks (up to 2.8 on the centroid scale);
  - the celeste ranks that start at MIDI 48 or 60;
  - the Trouville Bourdon 8, which changes from a Bourdon to a chimney flute at MIDI 60 (6.2).
- Perceived levels come from ISO 226 at 70 phon and single-pipe renders. Room acoustics,
  listening level and loudspeakers change what is heard. The result should still be confirmed
  by listening.
