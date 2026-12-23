# Flue voicing along the compass

Changes of December 2026 to the jet-drive flue pipes and the example organs: balance and
timbre between bass and treble, speed of speech, pitch at attack and release, and the
harmonic flutes. Reeds: `REED_LEVELS.md`.

## Sources

- C. E. Pykett, "The tonal structure of organ flutes", "How the flue pipe speaks", "Mixtures
  and the Silbermann organ" (pykett.org.uk): measured Silbermann principals lose about 6 dB of
  fundamental over four octaves (about 1.5 dB per octave); the upper spectral slope steepens
  from about -17 dB per octave in the bass to -22 dB in the treble; H2 is stronger in the bass.
  Small pipes speak in 10 to 50 cycles; at release the pitch of small pipes can move by up to
  a semitone during a few tens of milliseconds while the wind pressure falls.
- N. H. Fletcher and T. D. Rossing, "The Physics of Musical Instruments", ch. 17: attack
  transients of flue pipes, jet-drive growth, pressure dependence of the jet regime.
- Audsley, "The Art of Organ Building", and Pykett on harmonic flutes: double-length pipes
  with a small hole bored about half way up.

## Balance (item: treble too loud)

`flue_level_curve.py` holds perceived level constant up to C4 (MIDI 60, was 66) and lets it
fall by 3 dB per octave above (was 1.5). Perceived level is weighted with ISO 226 at 70 phon,
so the treble, where the ear is most sensitive, is not overstated.

## Timbre (item: treble too rich, bass too poor)

Before: the H2-H4 levels of the Principal were nearly the same at every pitch (H2 -7 to
-10 dB, H3 -15 to -18 dB, H4 -20 to -24 dB re H1). `jet_drive_trims.py` now adds a compass tilt
to the residual trims: partial k receives s·log2(k) dB with s = 1.5 dB per octave below C4
(positive in the bass, negative in the treble, limited to ±6 dB). Bass pipes are richer, treble
pipes closer to the fundamental, as in the Silbermann measurements. Open pipes only: tilted,
the Rohrflute C2 had its twelfth 6 dB above the fundamental (the regime check of
`test_jet_drive_voicing.py` failed), while the bass of stopped pipes stays dominated by its
fundamental.

Since the note-by-note revision of December 2026, `python/compass_spectrum.py` adds the scale
progression of each family to this common tilt, and gives reeds a tilt of their own: see
`COMPASS_SPECTRUM.md`.

## Speech (item: flue pipes too slow)

The attack time is set by the growth of the jet loop (about 1.5 dB per period at the default
`jet_growth` 0.3), not by the wind envelope; chiff, foot rise and turbulence barely change it.
Principals (`pipe_character._JET_PRINCIPAL`, bass and wooden variants) now use `jet_growth` 0.5.
Time to -1 dB of the steady level, Principal: C4 127 to 53 ms, C3 259 to 126 ms, C2 610 to
320 ms. A sweep from C1 to F#7 found no pipe that locks on its octave.

After 0.7.5 the speech was slowed again on request, by family (`pipe_character.JET_SPEECH`), with
the held tone kept: see `FLUE_ATTACK_SPEED.md`.

## Pitch at attack and release (item: glide too strong and too slow)

Before: at attack the pitch started 30 to 50 cents sharp at low level for about 70 ms; at
release the pitch first fell (Principal C4 -13 to -35 cents) while the wind pressure decayed
over up to 200 ms, then the pipe rang freely and sharp (+9 to +23 cents) for more than 140 ms;
the Open Flute fell by up to 100-180 cents in the treble.

- `dsp/PipeModel.h`: the flue wind release lasts `bound(period * 4, 12, 80)` ms (was
  `bound(period * 8, 30, 200)`), and once the key is up the wave returning in the bore is damped
  as the pressure falls (`releaseDamp`, time constant 6 periods within 12-60 ms).
- Faster jets (above) shorten the attack glide.

Principal C4: -30 dB reached in about 66 ms after release (was more than 146 ms), no release
dip.

## Harmonic flutes (item: hole, not overblowing)

The treble pipes of a harmonic flute are twice as long as their sounding pitch and have a small
hole half way up. The hole sits at a pressure maximum of the odd modes (the fundamental of the
long pipe, H3, ...) and at a node of the even ones, so it drains the odd modes and the pipe
speaks its octave with a sparse spectrum.

- Character field `node_hole` (0 to 0.5, schema count 25): fraction of the returning wave
  replaced by the wave half a period of the long pipe earlier, which is 1 at the even harmonics
  of the long pipe and 1 - 2·`node_hole` at the odd ones (0 at 0.5).
- `pipe_character._JET_HARMONIC_FLUTE`: `speaking_mode` 2 and `node_hole` 0.5 with the mouth of
  the open flutes (was a shortened cut-up 0.7 and `fundamental_lock` 0.5, which overblew the
  pipe). The fundamental of the long pipe is 78 to 94 dB below the octave from C4 to F#7, with no
  pitch error.

The original (non jet-drive) loop has no hole and still overblows (`harmonic_flute.py`).

## Regeneration

`python jet_drive_trims.py fit --workers 8`, then the style pipeline of `MAINTAINER_GUIDE.md`
(`style_levels.py fit`, exports, `pipe_character.py`, `revoice_flues.py table`, exports,
`tune_catalogue.py --update`), then `reed_levels.py fit` and `export_presets.py`. Run
`attack_speed.py revert` before `jet_drive_trims.py fit` and `attack_speed.py apply` after it.
