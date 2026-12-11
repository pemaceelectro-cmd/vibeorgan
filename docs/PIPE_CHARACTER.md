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

**Chiff (`chiff_db`, flue only).** The chiff is the breath noise burst of the attack: the excitation noise peaks at `noiseAttack` and decays in `chiffDecay` seconds to `noiseAttack` × `noiseSustain`, the steady breath. The compiler multiplies `noiseAttack` by 10^(chiff_db / 20), up to its bound of 2, and divides `noiseSustain` so that the steady breath is unchanged. The measure is the energy outside ±f/5 of every harmonic in the first max(60 ms, 6 periods), relative to the steady tone, with the native engine (median of MIDI 36 to 96). Before this change the median was about −30 dB for principals, −31 to −36 dB for mutations, −32 to −33 dB for open flutes, −34 to −36 dB for stopped flutes and the Subbass, and −23 to −26 dB for strings, so the chiff was barely audible on most stops. The first factory values (0.3.1 and 0.3.2) brought principals to about −24 dB; the 0.3.3 values left them at about −27 dB, and the current values about 2 dB lower (see below):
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
- Voices with the `[Classical]` style get 1 dB more chiff (`CLASSICAL_CHIFF_DB` in `pipe_character.py`); `[Romantic]` and unstyled voices keep the table value.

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

In an organ the spread adds 0 to 2 dB per pipe and the Classical style 1 dB. The measure is the energy over max(60 ms, 6 periods), a proxy for loudness: it does not show the timing, and the shorter, stronger burst was not compared with recordings of real pipes. The model still injects broadband noise; it does not reproduce the 3–5 kHz mouth tones or the octave precursor that Castellengo and Pykett describe.

The H2–H8 family profiles in `character_profiles.py` were checked against the sources above and the earlier research in `CHARACTER_RESEARCH.md`. No measured evidence justified changing them, so only the Vox humana trims changed, through the formant compensation.

## Format

- The voice document (`organ-studio-bank`, version 7) accepts an optional `character` object with the keys above. Every default is an exact bypass: the C++ test checks that explicit defaults and an empty object compile to the same coefficients and render the same audio as a voice without the object. Older VibeOrgan releases reject voices that carry the object.
- The fields, bounds and defaults are defined once for C++ in `VibeOrganPlugins/src/OrganSchema.h` (`schema::character`), used by the compiler and Studio Native, and mirrored in `python/bank_io.py` (`CHARACTER_BOUNDS`).
- The compiled native bank is now `ORGAN_NATIVE_5`: the wind-model flag follows the version word, and each pipe ends with four numbers (wander depth, wander rate, wind sensitivity, wind pitch). Versions 1 to 4 still load. `chiff_db` adds nothing to the bank: it changes the compiled `noiseAttack` and `noiseSustain`.
- `vo_pipe_open_character` takes the eleven character values in the order of `schema::character`, or the first eight or nine (the missing chiff fields are 0). A preview pipe has no register, so it has no per-pipe chiff spread.
- `chiff_periods` and `chiff_spread_db` add nothing to the bank either: they change the compiled `noiseAttack`, `noiseSustain` and `chiffDecay` of each pipe.
- The voicing cascade holds up to eight sections: H2–H8 plus the formant.

## Limitations

- Both voice editors show the character under the per-note parameters, as "6. Pipe character (whole voice)" in Studio (Python) and "Pipe character (whole voice)" in Studio Native. Default values are omitted from the document. "Factory character" and "Loaded character" restore the stored values; "No character" removes the object. Editing the formant does not re-solve the H2–H8 trims; only `pipe_character.py` does that.
- Single-pipe previews use `vo_pipe_open_character` (an additive ABI 2 function). Studio Native previews through the full engine.
- The Python reference DSP implements the formant (`harmonic_voicing.formant_of`) but not the wind wander, sensitivity, wind pitch or chiff; native DSP is the production path. `tests/reference_compile_organ.py` applies the chiff (`bank_io.chiff_noise`) so that the coefficient comparison covers it.
- The chiff level is a broadband noise level in the attack window. It does not model the brief overblown partials of a real chiff, and the starting target (−24 dB) was not set by a listening test. The current levels were then adjusted by ear, without comparison with recordings of real organs.
- The formant is a linear radiation filter. It cannot create partials that the reed source lacks, and it does not model a capped or perforated resonator.
- Reed pipes keep the model's own pressure-to-pitch behaviour of about 0.4 to 0.8 cent per 1 %.
- Wind pitch is calibrated against the median of the model families. Individual pipes deviate by about ±25 %.
- No listening test was made against recordings of real organs.
