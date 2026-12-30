# Pipe character: wind behaviour, tremulant and the Vox humana formant

This revision adds an optional, voice-wide `character` object, a fixed-frequency formant for the Vox humana, slow wind fluctuation, a wind-dependent flue pitch, a per-voice tremulant response, an irregular tremulant swing and a flue chiff level. The values are editorial estimates informed by the sources below. They are not measurements of a named instrument, and no listening comparison with real organs was made.

## Research

- Colin Pykett, [Tremulant Simulation in Digital Organs](https://colinpykett.org.uk/digitaltrems.htm).
  - A tremulant swings the wind by roughly 75 % peak to peak of the static pressure.
  - Flue pipes become sharper and louder as pressure rises. A stopped pipe measured f = 0.0829 p + 170.2 Hz (p in mm wg), about 0.65 cent per 1 % of pressure near 80 mm.
  - Harmonic n moves n times as much as the fundamental.
  - Gentle tremulants are nearly sinusoidal, and the swing is ragged from cycle to cycle and from pipe to pipe.
  - A deep tremulant makes the upper partials of delicate colour reeds such as the Vox humana wobble too much.
- Colin Pykett, [The Vox Humana stop on the Gabler organ at Weingarten Abbey](https://www.colinpykett.org.uk/weingarten-vox-humana.htm).
  - Every analysed pipe has one strong formant. It rises from about 1.8 kHz at tenor C# to 4.4 kHz at top A, and its harmonic number falls from 13 to 5. That is close to F ∝ f^0.48.
  - The formant stands several tens of dB above the local level. A 1930s Wurlitzer moves less, from 1.7 to 3.1 kHz over three octaves (F ∝ f^0.29).
- Abadie, [Vocal Undulations and the Vox Humana Organ Stop](https://www.voxhumanajournal.com/abadie2019.html) (2019).
  - Mersenne (1636) describes a tremulant of about four beats per second.
  - German sources pair the Vox humana with the soft tremulant, because a strong one "would force such a subtle voice".
- Pykett, [Physical Modelling in Digital Organs](http://www.colinpykett.org.uk/physmod.htm): steady-state random fluctuations of frequency and amplitude are part of what makes pipes sound real, and physical models tend to lack them.
- Brackhane & Trouvain, [The organ stop "vox humana" as a model for a vowel synthesiser](https://www.isca-archive.org/interspeech_2013/brackhane13_interspeech.pdf) (Interspeech 2013): four organs all show vowel-like formant structure, and F2 varies more between organs than in human vowels. The PDF text could not be extracted, so its formant values were not used.

## Model and measurements

All measurements were made with the native engine at 48 kHz, dry, on the Le Havre example unless stated.

**Wind pitch (`wind_pitch_cents`, flue only).** Before this change the model's flues moved 0 to 0.15 cent per 1 % of pressure, so a tremulant changed only their level (tremolo without vibrato). Modulating the bore delay reached only 23 to 64 % of the intended pitch change, because the feedback's fundamental-mode filter holds the pitch. The jet delay is the physical cause instead: jet speed ∝ √p, so the jet delay ∝ p^-1/2.
- With the full law (exponent 1/2), the model rises about 2.1 cents per 1 % (spread 1.7 to 2.7 cents across principals, stopped flutes, open flutes and strings at MIDI 40 to 80).
- The parameter is scaled from that figure: the exponent is 0.5 × cents / 2.1, recomputed per output sample with a second-order expansion. At 0.65 cent per 1 % and tremulant depth 0.1, the measured vibrato was 11 to 19 cents peak to peak for a 13-cent target.

**Wind wander (`wander_depth`, `wander_rate_hz`).** Each pipe runs smooth value noise (a new random target every 1/rate seconds, joined by a smoothstep) from its own generator, multiplied into its wind. The excitation noise sequence is unchanged. With depth 0.004 a Principal moves about 0.4 cent and 0.1 dB peak to peak; with depth 0.01, about 1 cent. The pipe's bank index sets the sequence, so renders are reproducible.

**Wind sensitivity (`wind_sensitivity`).** The pipe's wind becomes 1 + s × (w − 1), where w is the division's tremulant and reservoir pressure. The value 0.6 gives the Vox humana a gentle tremulant on any division. The value 0 removes the tremulant entirely; the regression test checks that this case matches the render with the tremulant off exactly.

**Chiff (`chiff_db`, flue only).** The chiff is the breath noise burst of the attack: the excitation noise peaks at `noiseAttack` and decays in `chiffDecay` seconds to `noiseAttack` × `noiseSustain`, the steady breath. The compiler multiplies `noiseAttack` by 10^(chiff_db / 20), up to 2 (or the voice's own `noiseAttack` when it is set higher), and divides `noiseSustain` so that the steady breath is unchanged. The measure is the energy outside ±f/5 of every harmonic in the first max(60 ms, 6 periods), relative to the steady tone, with the native engine (median of MIDI 36 to 96). Before this change the median was about −30 dB for principals, −31 to −36 dB for mutations, −32 to −33 dB for open flutes, −34 to −36 dB for stopped flutes and the Subbass, and −23 to −26 dB for strings, so the chiff was barely audible on most stops. The first factory values (0.3.1 and 0.3.2) brought principals to about −24 dB; the 0.3.3 values left them at about −27 dB, and the current values about 2 dB lower (see below):
- The noise follows `noiseAttack` linearly (+6 dB gives +4 to +6 dB of attack noise).
- A longer `chiffDecay` adds less than 1 dB in this window, so it is not used.
- With the factory values the steady pitch changes by at most 0.013 cent and the steady level and breath noise by less than 0.1 dB.
- The pipe speaks slightly sooner: on the Principal at MIDI 60 the time to 90 % of the steady level falls from 39.5 ms without chiff to 37.8 ms with the 0.3.3 value of +3 dB (35 ms with +6 dB). The current value is +1 dB.

**Tremulant irregularity (all organs).** The swing of each tremulant cycle now varies by up to ±12 %. It is interpolated across the cycle so the pressure stays continuous, and the sequence is deterministic. Rate and depth controls are unchanged.

**Vox humana formant (`formant_hz`, `formant_slope`, `formant_gain_db`, `formant_q`).** The compiler adds one RBJ peaking section at F = formant_hz × (f / 139 Hz)^slope after the H2–H8 trims, with the same fade towards Nyquist. It is a coefficient change only, with no runtime cost. A formant always lies above the fundamental, so its gain fades out as the formant falls from 3 f to 1.5 f; otherwise it would boost the fundamental of the highest notes. Before this change the H2–H8 equaliser could not reach the formant in the bass, which lies near H13 to H20. The existing trims were fitted without the formant, so `pipe_character.py` re-solves them so that the compiled response at H2–H8 is unchanged: the maximum deviation is 0.03 dB over the compass. Only harmonics where a trim still acts (Nyquist fade of at least 0.5) are solved. Above MIDI 96 the formant overlaps H7, and on three notes the trim reaches its −36 dB bound.

Measured on the Sézanne Voix humaine 8 (factory variant, +15 dB, Q 5, slope 0.44):

| MIDI | Formant | Change at H2–H8 | Change above H8 | RMS |
| --- | --- | --- | --- | --- |
| 36 | ≈1.3 kHz | ≤0.1 dB | +12 to +16 dB at H19–H21 | 0.0 dB |
| 48 | ≈1.75 kHz | ≤0.1 dB | +12 to +13 dB at H13–H14 | 0.0 dB |
| 60 | ≈2.4 kHz | ≤1.2 dB | +14 dB at H9 | −0.1 dB |
| 72–84 | 3.2–4.4 kHz | about ±1 to 3 dB, mostly from the wind wander | — | −0.3 dB |

Style variants:
- Classical: 1.8 kHz, slope 0.48, +16 dB, Q 5 (the Weingarten trend).
- Romantic: 1.75 kHz, slope 0.38, +12 dB, Q 4.
- Factory: 1.8 kHz, slope 0.44, +15 dB, Q 5, matching the existing resonator design in `vox_humana_profile.py`.

## Factory values

`python/pipe_character.py` holds the table and applies it, idempotently, to `factory_presets.json` and every example voice, stop and organ (2,036 embedded voices). Run it again after regenerating examples. The generators (`export_presets`, `export_organs`, `tonal_styles`, `catalogue_voicing`, `mutation_ranks`) carry the parent's `character` through and then apply the table, so a compensated Vox humana is never compensated twice and regeneration reproduces the delivered files. After a change of the table, restore the examples, run this module, then copy the generator output over the 18 organs and 4 tonal files that embed styled Vox humana banks. The `test_zones` and `test_tonal_styles` regressions check that state. `python tune_catalogue.py --update` measures only the configurations missing from `docs/CATALOGUE_TUNING.json`: the 225 changed Vox humana configurations all measured within 2 cents, with no correction.

| Family | Wander depth / rate | Wind pitch (cent per 1 %) | Chiff (Classical style +1 dB) | Other |
| --- | --- | --- | --- | --- |
| Principals, octaves, wood principals | 0.004 / 1.3 Hz | 0.60 | +1 dB | |
| Mixture ranks and mutations | 0.004 / 1.6 Hz | 0.55 | +1 dB | |
| Open and harmonic flutes | 0.005 / 1.1 Hz | 0.60 | +1 dB | |
| Stopped flutes (Bourdon, Gedackt, Rohrflöte, Quintadena) | 0.005 / 1.0 Hz | 0.65 | +7 dB, 45 periods | |
| Subbass | 0.004 / 0.8 Hz | 0.50 | +1 dB | |
| Strings (Gambe, Salicional, Dulciana) | 0.006 / 1.5 Hz | 0.75 | +0.5 dB | |
| Chorus reeds | 0.003 / 1.4 Hz | — (reeds already follow the wind) | — | |
| Solo reeds (Hautbois, Cromorne, Clarinette, Regal) | 0.004 / 1.2 Hz | — | — | |
| Vox humana | 0.004 / 1.2 Hz | — | — | formant, wind sensitivity 0.6 |

The first chiff values (0.3.1 and 0.3.2) raised each family's median attack noise towards −24 dB, by at most 6 dB, so that the chiff is slightly audible. The Subbass gets less because some of its bass notes are already near −20 dB; strings were already near −24 dB. Stopped flutes get the maximum of the field: their bass notes are near −20 dB, but from MIDI 60 upwards they stayed at −30 to −37 dB with +5 dB, which was judged not audible enough by ear. With +12 dB the Bourdon reaches −25 to −31 dB there, close to the principals (−24 to −28 dB). The Gedackt, whose `noiseAttack` is higher, reaches the bound of 2 from about +10 dB.

After listening, release 0.3.3 lowered every chiff value by 3 dB: principals, mixtures and open flutes +3 dB, stopped flutes +9 dB, Subbass +1 dB and strings −1 dB, slightly below their original chiff. Attack noise with the 0.3.3 factory values, same measure (MIDI 36 to 96 in steps of 4):

| Factory voice | 10th percentile | Median | 90th percentile |
| --- | --- | --- | --- |
| Principal | −32.4 dB | −27.2 dB | −25.5 dB |
| Octave | −31.5 dB | −27.1 dB | −25.6 dB |
| Super Octave | −33.4 dB | −26.0 dB | −21.0 dB |
| Nazard | −34.4 dB | −31.5 dB | −29.6 dB |
| Tierce | −36.0 dB | −33.4 dB | −30.4 dB |
| Open Flute | −36.0 dB | −30.0 dB | −28.4 dB |
| Flute 4 | −32.0 dB | −29.2 dB | −27.7 dB |
| Bourdon | −32.0 dB | −29.3 dB | −20.2 dB |
| Gedackt | −29.4 dB | −25.6 dB | −18.1 dB |
| Subbass | −42.3 dB | −33.7 dB | −20.6 dB |
| Gambe | −28.6 dB | −24.2 dB | −20.9 dB |
| Salicional | −31.5 dB | −26.8 dB | −23.4 dB |

The high 90th percentiles of the stopped flutes and the Subbass come from their bass notes, whose chiff was already strong.

In 0.3.7, again after listening, the values were set 2 dB below their 0.3.3 value, with a minimum of +1 dB (the table above): principals, mixtures, open flutes and Subbass +1 dB, stopped flutes +7 dB. The strings were then set to +0.5 dB. The attack noise follows `noiseAttack` linearly, so for the principals, mixtures, flutes and stopped flutes it should lie about 2 dB below the table above, except on notes whose `noiseAttack` was held at its bound of 2 (the Gedackt). The Subbass keeps its 0.3.3 value (+1 dB) and the strings (−1 to +0.5 dB) should lie 1.5 dB above it. It was not measured again.

### Chiff length, style and pipe-to-pipe spread (0.3.7)

A second web study looked for a natural chiff level. No source gives the chiff level relative to the steady tone in dB, so the level stays the one set by ear above. The sources do describe its length, its variation and its dependence on voicing:

- M. Castellengo, [Acoustical analysis of initial transients in flute like instruments](https://www.lam.jussieu.fr/Membres/Castellengo/publications/1999a1-Flute%20transients%20Analysis.pdf), Acta Acustica 85 (1999). The mouth sounds of a flue pipe last about 25 to 40 ms (20 periods on a 513 Hz pipe), at a low level but between 3 and 5 kHz, where the ear is most sensitive. They "vary extremely from one attack to the other". Keeler's survey of 200 pipes, quoted there, gives mean transient times of 25 to 30 periods for flutes, 50 for principals and more than 40 for strings.
- C. Pykett, [How the flue pipe speaks](https://colinpykett.org.uk/how_the_flue_pipe_speaks.htm), [The physics of voicing organ flue pipes](https://colinpykett.org.uk/physics-of-voicing-organ-flue-pipes.htm) and [Baroque vs Romantic principals](https://www.colinpykett.org.uk/baroque-vs-romantic-principals.htm). The transient lasts 10 to 50 cycles of the fundamental. Nicking reduces it (5 or 6 nicks per cm on an open diapason, about 12 on a Salicional and 15 on a viol), and open-foot voicing makes it vary from pipe to pipe. Silbermann's principals "chuff" onto speech, the nicked Romantic diapason has almost none, and "an artistic modicum of audible transient" is more natural than the hissing of many neo-Baroque organs.
- [Britannica, Flue pipes](https://www.britannica.com/art/keyboard-instrument/Flue-pipes): light nicking or none, as before the 19th century, gives a vigorous chiff.
- Pages that could not be read (bot protection or scanned text): Rioux et al. on the perception of hiss in a flue pipe (HAL), Knoop's 2007 thesis on chiff synthesis (abstract only).

Three new flue-only character fields and values follow from this:

- `chiff_periods` (0 to 200, default 0 = keep the voice's `chiffDecay`). The chiff decays in that many periods of the sounding pitch, at least 30 ms and never longer than `chiffDecay` (100 ms in every factory voice). The factory value is 20 periods, 45 for stopped flutes: from about C4 upwards the chiff is now shorter (76 ms at C4, 30 ms from about 670 Hz) and the bass keeps 100 ms. A shorter burst carries less energy, so the compiler raises the peak by 15 log10 of the shortening (10 log10 would keep the injected energy; the jet's response needed more). The measured attack noise then stays within 1 dB of the previous chiff, except the stopped flutes, which reach the `noiseAttack` bound of 2 sooner and keep 45 periods for the same level.
- `chiff_spread_db` (0 to 6, default 0). Each pipe of an organ gets a fixed extra 0 to `chiff_spread_db` dB, drawn from its register name and note, so that the chiff varies from one pipe to the next and never falls below the family value. Factory value: 2 dB (1 dB on average). Single-pipe previews have no spread.
- Voices with the `[Classical]` style have the family chiff lowered by 6 dB, `[Romantic]` voices by 12 dB (almost no chiff); unstyled voices keep the table value (`STYLE_CHIFF_DB` in `pipe_character.py`).

Attack noise of the factory voices, same measure, before (0.3.6 values set by ear) and with the new length (no spread, which only exists in an organ):

| Factory voice | Median before | Median now | 90th percentile now |
| --- | --- | --- | --- |
| Principal | −29.9 dB | −29.9 dB | −25.1 dB |
| Octave | −29.4 dB | −29.8 dB | −25.0 dB |
| Super Octave | −28.9 dB | −29.4 dB | −22.5 dB |
| Nazard | −33.4 dB | −34.1 dB | −25.8 dB |
| Open Flute | −32.1 dB | −32.9 dB | −26.8 dB |
| Flute 4 | −31.3 dB | −32.0 dB | −25.9 dB |
| Bourdon | −30.6 dB | −31.3 dB | −14.3 dB |
| Stopped Flute | −27.9 dB | −28.8 dB | −12.8 dB |
| Subbass | −26.5 dB | −26.6 dB | −15.1 dB |
| Salicional | −25.3 dB | −25.5 dB | −20.8 dB |
| Gamba | −23.7 dB | −23.8 dB | −19.2 dB |

In an organ the spread adds 0 to 2 dB per pipe; the style lowers the chiff (−6 dB Classical, −12 dB Romantic). The measure is the energy over max(60 ms, 6 periods), a proxy for loudness: it does not show the timing, and the shorter, stronger burst was not compared with recordings of real pipes. The model still injects broadband noise; it does not reproduce the 3–5 kHz mouth tones or the octave precursor that Castellengo and Pykett describe.

The H2–H8 family profiles in `character_profiles.py` were checked against the sources above and the earlier research in `CHARACTER_RESEARCH.md`. No measured evidence justified changing them, so only the Vox humana trims changed, through the formant compensation.

## Overblowing (`fundamental_lock`, flue only) and wider pipe ranges

An open flue's feedback loop runs through a peak filter tuned to the fundamental (`feedback = 0.1 raw + 0.9 peak(raw)`). It keeps the pipe on its first mode. A sweep at C4 with the Principal and Open Flute rows showed that no value in the former ranges made the pipe overblow: `jetRatio` pulled the pitch between 0.8 and 1.35 f, and the pitch did not jump to another mode. The bore loss low-pass (`lossRatio`, formerly at most 6) also damps the second mode.

- `fundamental_lock` (0 to 1, default 1 = exact bypass) blends that loop filter towards a flat response: (1 − m) + m × peak, still one biquad, so the kernel is unchanged. It acts on open flues only; stopped flues have no such filter.
- To make a pipe sound its octave, lower the lock and raise `lossRatio`, then shorten the jet. Native single pipe at C4, `lossMaxCutoff` 24 kHz:

| Voice | Lock | `lossRatio` | `jetRatio` 0.05 / 0.1 / 0.2 |
| --- | --- | --- | --- |
| Open Flute | 1 | 12 | no steady tone / no steady tone / 1.15 f (pulled first mode) |
| Open Flute | 0.5 | 12 | 1.99 f / 1.80 f / 1.51 f |
| Open Flute | 0 | 24 | 2.06 f / 1.86 f / 4.72 f |
| Principal | 0.5 | 24 | 1.76 f / 1.62 f / 1.38 f |
| Principal | 0 | 12 | 1.75 f / 3.22 f / 2.77 f |

  The jet delay still pulls the pitch, so an overblown note is not an exact octave; retune it with `lengthOffset` or `jetOffset`. Listening examples: `build/listening/flue-overblow/` (not versioned).
- The flue and reed parameter bounds were widened at the same time, about twice the former span. Multipliers and cutoff frequencies were widened further. Fractions (`noiseSustain`, `windSustain`, `directMix`, `reedCurvature`, `closed`) keep 0 to 1. The bounds are in `OrganSchema.h`, the Python `PARAMS` tables and the kernel checks of `dsp/PipeModel.h`. The delay buffers grow with the new length bounds: flue sr/2 × 10 + 125 ms, reed 3 sr + 0.5 s. Native pipes only allocate what their delay needs. A one-at-a-time stress render of every bound (MIDI 24, 60 and 96, native) stays finite. A +48 dB harmonic trim can reach a peak of about 3.5.
- Harmonic flutes in the examples: the Flûte harmonique 8 and Flûte octaviante 4 stops of the 18 examples that have them split at sounding D3 (MIDI 50). The bass keeps the HarmonicFlute voice. The treble uses `HarmonicFlute Overblown` (or `HarmonicFlute4 Overblown`), with these settings:
  - pipes at half the sounding frequency;
  - `fundamental_lock` 0.5, `lossRatio` 12, `lossMaxCutoff` 24 kHz, `jetRatio` 0.05 or 0.08;
  - a `lengthOffset` and an output level factor per note;
  - the H2–H4 trims moved to H4, H6 and H8, because the pipe's harmonic 2k is the sounding partial k.

  `python/harmonic_flute.py table` measures these values on native pipes and stores them in `harmonic_flute_overblow.json`; the example generator only applies the stored values. From the break up, the pitch is within 0.5 cent and settles within 0.2 s. Below MIDI 50 the octave regime glides for 0.35 to 1.15 s before it settles, so the break sits where the 0.25 s limit is met throughout the treble. On Cavaillé-Coll's harmonic flutes, too, only the treble is harmonic. Steady levels match the former flute note by note, within about 0.7 dB at the break, so the stops keep their level curve.

  These settings belong to the original loop. With the jet drive (the examples since 0.4.0), the treble voices use the open flute mouth with `speaking_mode` 2 and `node_hole` 0.5 since 0.4.3: the fundamental of the long pipe is 78 to 94 dB below the octave from C4 to F#7, with no pitch error (`docs/FLUE_COMPASS_VOICING.md`).
- Compatibility: values inside the former ranges compile and sound exactly as before. A voice that uses a widened value or `fundamental_lock` does not load in an earlier VibeOrgan release.

## Attack transient: what the references say and what the model can do

References:
- Nolle and Finch, [Starting transients of flue organ pipes in relation to pressure rise time](https://pubs.aip.org/asa/jasa/article-abstract/91/4/2190/663246/Starting-transients-of-flue-organ-pipes-in?redirectedFrom=fulltext) (JASA 91, 1992).
  - A precursor is followed by a burst of the next mode above the fundamental: the octave in an open pipe, the twelfth in a stopped one.
  - Both are strongest when the foot pressure rises in 1 to 10 fundamental periods.
- Verge, Fabre et al., [Transient behavior of flue organ pipes](https://www.researchgate.net/publication/238990628_Transient_behavior_of_flue_organ_pipes); Castellengo, [Acoustical analysis of initial transients in flute-like instruments](https://www.researchgate.net/publication/233575480_Acoustical_Analysis_of_Initial_Transients_in_Flute_Like_Instruments); C. Pykett, [A second in the life of a Violone](https://www.colinpykett.org.uk/violone.htm).
  - The modes coexist, with no switch from one to the other.
  - The attack partials stay within about 2 Hz of their final frequencies.
  - The attack lasts 10 to 50 periods, and the transient varies from pipe to pipe.
- [The Diapason, The Sound of Samuel Green](https://www.thediapason.com/content/sound-samuel-green) and [The Sound of D. A. Flentrop](https://www.thediapason.com/content/sound-d-flentrop-st-marks-episcopal-cathedral-seattle-wa); Pykett, [How the flue pipe speaks](http://www.colinpykett.org.uk/how_the_flue_pipe_speaks.htm).
  - Chiff follows a fast pressure rise at the flueway, given by an open toe; a closed toe slows it.
  - Nicks reduce the transient and act like a higher cut-up.
  - Romantic voicing (nicks, closed toes, higher pressure) almost suppresses chiff. Classical voicing (open toes, little nicking) speaks franker.

### What was missing in the model

The flue model could not reproduce the next-mode lead with its settings. A sweep was made on Principal, Octave, Open Flute, Gambe, Bourdon, Gedackt and Rohrflöte, MIDI 36 to 79, with each case retuned to the same pitch. The lead is the time for H1 to reach half its steady amplitude minus that of H2 (open) or H3 (stopped).
- `windAttack`, the pressure overshoot, `driveAmt`, `noiseAttack`, `excCutoff` and `fundamental_lock` moved the median lead by −5 to +4 ms, never consistently from note to note.
- `jetRatio` had no effect once retuned.
- `lossRatio` mostly detuned the pipe and changed its timbre.
- No setting made H3 lead in a stopped pipe.

The reason was structural. The jet was a frequency-flat delay followed by a saturation, in the same loop as the resonator delay. Jet delay and pipe length were therefore interchangeable, every harmonic shared the same round trip, and the fundamental had the highest loop gain.

### Jet instability (flue kernel, no new setting)

The jet velocity follows the foot pressure (√p). A jet that is faster than at the held pressure amplifies higher frequencies more, which favours the next mode. This is how a pipe overblows when the wind is too high, and the foot pressure overshoots for a moment after the pallet opens. The kernel (`PipeModel.h`, mirrored in `flue_dsp.py`) applies this:
- While the gate is open and the wind envelope `w` is above its held level `s` (before the sustain stage), the jet signal gets a filtered copy of itself added with the weight K × (jet delay / period) × (√(w/s) − 1).
  - Open pipes: a high-pass (RBJ, Q 1/√2, at 1.5 f), K = 10.
  - Stopped pipes: the jet answers the twelfth with its own phase. A band-pass (RBJ, 0 dB peak, Q 4) at 3 f has zero phase at its centre, so the added part returns in phase with the third mode only and leaves H1, H5 and H7 alone. K = 15. In a sweep of Q 1–8 and K 20–120 on Bourdon, Gedackt, Rohrflöte, Quintadena and Subbass, stronger values make the twelfth hold for 100 to 200 ms, and the fundamental of the Gedackt then starts up to five times later.
- At the held pressure the weight is zero, so the steady state is that of the pipe.
- The jet length (`jetRatio`, `jetOffset`) sets the strength. The overshoot (`windSustain`, the held fraction of the peak pressure, and `windDecay`) and the rise (`windAttack`) set its depth and timing.
- Measured on the base voices, retuned or not, the steady pitch moves by at most 0.03 cent. The audible partials move by at most 0.1 dB. The only differences are in C2 notes that are still settling after 0.6 s, and in even partials of stopped pipes 50 to 80 dB below the fundamental.

### Voicing by style (`tonal_styles.SPEECH`)

The settings are existing ones. The held pressure is kept, so the steady tone does not change: for the original loop it is `pressure` × `windSustain` (pressure is rescaled), while a jet-drive voice takes its held pressure from `pressure` alone, which the style leaves as it is (docs/jet_drive/JET_DRIVE_REPORT.md § 6.5). The style's timbre profile (`tonal_styles.PROFILES`) is the change of the compiled H2–H8 response, solved per note (`pipe_character.offset_trims`).
- `[Classical]` (open toes, little or no nicking): `windSustain` 0.6 (a peak 1.7 times the held pressure), `windDecay` ×2, `windAttack` ×0.5. The foot pressure rises in about one period, then overshoots for about six.
- `[Romantic]` (closed toes, nicks): `windSustain` 0.95, `windAttack` ×2. The rise is slow and there is almost no overshoot. The speech is smooth and led by the fundamental.
- Unstyled voices keep `windSustain` 0.85.

### Strength of the precursor

The first version (K 20 open, 30 stopped, Classical `windSustain` 0.5) made the octave too prominent at listening. M. Castellengo, [Flute-like instrument transients: mouth-tone production versus pressure rise time](https://www.lam.jussieu.fr/Membres/Castellengo/publications/2004c-Transient_Pressure%20rise%20time-ISMA.pdf) (ISMA 2004), measured three pallet openings on a 475 Hz pipe:
- "slow", "short" and "impulsive" transients last 160, 45 and 26 ms, and cross the speaking threshold after 20, 4 and 2 periods;
- the "short" transient gives the most precise sensation, not the impulsive one, and there "the fundamental frequency of the pipe tone grows somewhat simultaneously with the two first mouth tones";
- in a regulated pipe the mouth tones are "extremely weak".

The target is therefore a precursor that leads by a few periods and stays weak. The values were chosen from a sweep over Principal, Octave, Open Flute, Gambe, Salicional, Bourdon, Gedackt and Subbass (MIDI 36–84). The burst is the peak of the next mode in the first 80 ms against its steady level.

| Setting | Open middle | Open treble | Stopped middle | Open bass lead |
|---|---|---|---|---|
| Unstyled (no instability) | +0.6 periods, +0.7 dB | +7.8 periods, +2.3 dB | +1.6 dB | −0.2 periods |
| First version | +3.7 periods, +5.5 dB | +2.4 periods, +12.2 dB | +4.8 dB | +6.1 periods |
| Current (K 10/15, `windSustain` 0.6) | +2.6 periods, +1.1 dB | +5.3 periods, +4.4 dB | +3.7 dB | −0.3 periods |

### Check of every flue pipe of the examples

All 87 flue voices of the 50 organs were measured on every third note from MIDI 24, up to 4 kHz: 2,027 notes, overblown harmonic flute trebles excluded. Each note is a native render of 1 s. The table gives the share of notes whose next mode (H2 open, H3 stopped) reaches half its steady amplitude before the fundamental, and the median lead. "Before" means without the jet instability and without the style speech.

| Voices | Pipes | Register | Before | After |
|---|---|---|---|---|
| Classical | open, H2 | bass C1–B2 | 53 %, +0.5 ms | 61 %, +2.2 ms (0.5 periods) |
| Classical | open, H2 | middle C3–B4 | 62 %, +1.4 ms | 75 %, +2.3 ms (2.9 periods) |
| Classical | open, H2 | treble C5+ | 86 %, +1.8 ms | 99 %, +2.1 ms (3.4 periods) |
| Classical | stopped, H3 | bass | 4 %, −15.1 ms | 19 %, −9.0 ms |
| Classical | stopped, H3 | middle | 0 %, −3.1 ms | 2 %, −2.1 ms |
| Classical | stopped, H3 | treble | 18 %, −0.6 ms | 13 %, −0.3 ms |
| Unstyled | open, H2 | middle | 84 %, +3.3 ms | 82 %, +3.9 ms |
| Romantic | open, H2 | middle | 43 %, −0.2 ms | 48 %, −0.1 ms |
| Romantic | stopped, H3 | bass | 8 %, −8.4 ms | 11 %, −7.0 ms |

- Classical open pipes speak with a short, weak octave first in the middle and treble, as in Castellengo's "short" transient. In the bass the octave and the fundamental start together.
- In stopped pipes the twelfth now leads only in a few bass notes, as a brief burst (Stopped Flute C2: 1.6 periods). In the middle and treble the twelfth and the fundamental settle within the same period: the model's stopped pipes reach half their steady amplitude in 1 to 3 periods.
  - The band-pass at the twelfth gives the jet its own phase per mode and touches only the third mode.
  - Stronger settings (K 30, `windSustain` 0.5) made the twelfth lead in half the bass notes. At K 30 the bass is bistable: either nothing, or a twelfth of about 18 periods (Gedackt, Rohrflöte at C2).
- Romantic voices keep a fundamental-led speech.
- The steady state of the same 2,027 notes is unchanged: pitch median 0.003 cent, level median 0.001 dB.
  - The largest differences after 1 s are on pipes below 66 Hz that are still settling; the slower Romantic rise delays them.
  - Over 4 s they match within 0.1 dB and 0.1 cent.

Listening: `build/listening/attaque-jet/` (not versioned), with A before and B after. Files 11-5 to 11-7 are the stopped stops: Rohrflöte 8, Gedackt 8 with Rohrflöte 4, Subbass 16.

## Format

- The voice document (`organ-studio-bank`, version 7) accepts an optional `character` object with the keys above. Every default is an exact bypass: the C++ test checks that explicit defaults and an empty object compile to the same coefficients and render the same audio as a voice without the object. Older VibeOrgan releases reject voices that carry the object.
- The fields, bounds and defaults are defined once for C++ in `sources/windows/VibeOrganPlugins/src/OrganSchema.h` (`schema::character`), used by the compiler and Studio Native, and mirrored in `python/bank_io.py` (`CHARACTER_BOUNDS`).
- The compiled native bank is now `ORGAN_NATIVE_5`: the wind-model flag follows the version word, and each pipe ends with four numbers (wander depth, wander rate, wind sensitivity, wind pitch). Versions 1 to 4 still load. `chiff_db` adds nothing to the bank: it changes the compiled `noiseAttack` and `noiseSustain`.
- `vo_pipe_open_character` takes the thirty-one character values in the order of `schema::character`, or the first eight, nine, eleven, twelve, twenty-one, twenty-four, twenty-five, twenty-eight or twenty-nine (missing fields take their bypass default). A preview pipe has no register, so it has no per-pipe chiff spread.
- `chiff_periods` and `chiff_spread_db` add nothing to the bank either: they change the compiled `noiseAttack`, `noiseSustain` and `chiffDecay` of each pipe.
- The voicing cascade holds up to eight sections: H2–H8 plus the formant.

## Air jet fields (jet drive)

Seventeen flue-only fields select and shape the physical jet-drive model: `jet_drive` (0 = original loop), `mouth_width`, `cut_up`, `cut_up_slope`, `jet_height`, `speaking_mode`, `node_hole` (0.4.3), then `labium_offset`, `jet_convection`, `jet_growth`, `foot_pressure_rise`, `mouth_loss` and `turbulence`, the three mouth tone fields and `jet_growth_slope` below. They act only when `jet_drive` is 1, and their defaults are physical values rather than bypasses. The model is described in `docs/jet_drive/02_JET_MODEL.md`. The family values used by the examples (`pipe_character.JET_FAMILIES`), the units and ranges, and the residual H2–H8 trims (`jet_drive_trims.py`) are described in `docs/jet_drive/04_VOICING.md`, with the way back to the original loop. `node_hole` (0 to 0.5) is a small hole at mid-length, as in harmonic flutes: it drains the odd resonances of the pipe, so that with `speaking_mode` 2 the pipe speaks its octave with a sparse spectrum; it is field 25 of the schema. The 0.4.3 changes to the family values (principals `jet_growth` 0.5, harmonic flutes with the hole) and the compass voicing are in `docs/FLUE_COMPASS_VOICING.md`.

`mouth_tone_periods` (0 to 100, 0 = off), `mouth_tone_db` and `mouth_tone_slope` let the jet whistle on the upper lip at the start of the note, as real flue pipes do. They are fields 26 to 28 of the schema. The length is a number of periods, so it follows the pitch; the tone swells, then fades into the note, over 1.4 times that length. It also varies from pipe to pipe and from one attack to the next, without any setting. The held note does not change. Model, sources and values of the examples: `docs/ATTACK_TRANSIENTS.md`.

`jet_growth_slope` (0 to 1, 0 = off), field 29 of the schema, makes the jet grow faster in the bass, so that low pipes speak in fewer periods: below C4 the growth is `jet_growth` × (261.6 Hz / f)^slope, at most 1. Nothing changes from C4 up. Versions up to 0.7.6 refuse documents that carry it. Measurements and values: `docs/FLUE_ATTACK_SPEED.md`.

`mouth_tone_bass` (0 to 60 dB, 0 = off) and `chiff_bass` (0 to 12 dB per octave below C4, 0 = off), the last two fields (count 31), strengthen the chiff of low pipes only. The first raises the mouth tone, in full from C3 down, by a third at C4 and not at all from C5. The second raises the added attack noise and leaves the steady breath alone; it also works without `jet_drive`. Versions up to 0.7.7 refuse documents that carry them. Measurements and values: `docs/ATTACK_TRANSIENTS.md`.

## Limitations

- Both voice editors show the character under the per-note parameters, as "6. Pipe character (whole voice)", "7. Air jet (jet drive, whole voice)" and "8. Air jet, advanced" in Studio (Python), and under the same headings without numbers in Studio Native. The air jet fields carry hover help. Default values are omitted from the document. "Factory character" and "Loaded character" restore the stored values; "No character" removes the object. Editing the formant does not re-solve the H2–H8 trims; only `pipe_character.py` does that.
- Single-pipe previews use `vo_pipe_open_character` (an additive ABI 2 function). Studio Native previews through the full engine.
- The Python reference DSP applies the same character fields, the jet drive included (`pipe_runtime.py`, `jet_drive.py`, `flue_dsp.py`, `organ_reed_numba.py`); `test_python_synthesis.py` compares it with the native engine sample by sample. Native DSP stays the production path. `tests/reference_compile_organ.py` applies the chiff (`bank_io.chiff_noise`) so that the coefficient comparison covers it.
- The chiff level is a broadband noise level in the attack window. It does not model the whistle of the jet in a real chiff (the mouth tone fields do), and the starting target (−24 dB) was not set by a listening test. The current levels were then adjusted by ear, without comparison with recordings of real organs.
- The formant is a linear radiation filter. It cannot create partials that the reed source lacks, and it does not model a capped or perforated resonator.
- Reed pipes keep the model's own pressure-to-pitch behaviour of about 0.4 to 0.8 cent per 1 %.
- Wind pitch is calibrated against the median of the model families. Individual pipes deviate by about ±25 %.
- No listening test was made against recordings of real organs.
