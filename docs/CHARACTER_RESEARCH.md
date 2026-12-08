# Pipe character and radiation voicing

The goal of this release is to improve the audible distinction between registers without losing pitch and adjacent-note continuity. The numerical targets are editorial estimates inspired by published observations, not extracted measurements of a named historical organ.

## Research and resulting decisions

- Colin Pykett, [Novel observations on organ pipe sounds and frequency spectra](https://www.colinpykett.org.uk/observations-on-organ-pipe-sounds-frequency-spectra.htm): harmonic groups and spectral envelopes differ across flutes, principals, strings and reeds. Narrow string pipes can support many prominent upper partials. Principal ranks benefit from a prominent second harmonic. The profiles retain resemblance within the principal chorus rather than arbitrarily separating every octave rank.
- Colin Pykett, [The Tonal Structure of Organ Principals](https://www.colinpykett.org.uk/principals1.htm) and [The Tonal Structure of Organ Flutes](https://www.colinpykett.org.uk/the_tonal_structure_of_organ_flutes.htm): balance of low-order partials is important to perceived character. Open flutes are voiced gently; stopped flutes preserve odd-partial emphasis.
- University of New South Wales, [What is a Sound Spectrum?](https://phys.unsw.edu.au/music/sound.spectrum.html): an ideal closed pipe emphasizes odd partials, but spectral amplitudes alone do not describe the complete identity of an instrument.
- [Gamba](https://www.organstops.com/g/Gamba.html) and [Salicional](https://www.organstops.com/s/Salicional.html), Encyclopedia of Organ Stops: string tonal colours vary with builder; this project chooses a softer Salicional and keener Gambe.
- [French Trumpet](https://www.organstops.com/f/French_Trumpet.html), [Bombarde](https://www.organstops.com/b/Bombarde.html), [Oboe / Hautbois](https://www.organstops.com/o/Oboe.html): chorus reeds should have stronger high partials than soft flues; the Hautbois is a more restrained solo reed. A French/classical Hautbois can resemble a softer trumpet, so this preset chooses a more contrasting solo colour.
- [Clarinet](https://www.organstops.com/c/Clarinet.html): half-length cylindrical resonators often reinforce odd harmonics. The Clarinette is deliberately hollow, unlike the Trompette.
- [Vox Humana](https://www.organstops.com/v/Vox_Humana.html): short resonators, varied construction, and the importance of room acoustics and tremulant. The preset uses a stronger fifth partial as a vowel-like colour, not an actual vocal-tract model; no tremulant is automatically added.
- [Aspects of Sound Structure in Historic Organs of Europe](https://link.springer.com/chapter/10.1007/978-3-031-57892-2_13): geometry, scaling and voicing shape the sound. Reed pipes can radiate many dozens of harmonics, beyond this release's explicitly controlled H2–H8 range.

## Implementation

`character_profiles.py` specifies 26 target envelopes at a sounding frequency of 440 Hz, relative to H1. These are **not measurements**. Each profile is progressively darkened with rising sounding pitch, constrained by the existing harmonic energy and the available sample-rate band. The least-squares fit in `revoice_characters.py` works on measured raw spectra, not on assumed sine-wave harmonic amplitudes. An attainable lower envelope limits adjacent target changes to 3 dB per semitone. Fits use bounded gains and give low-order harmonics more importance. Stopped pipes do not receive positive even-partial correction. An analytical RMS compensation preserves the previous rank level. An empty harmonic analysis (the highest fundamentals can lie above its 0.43-sample-rate band) leaves gain unchanged.

`harmonic_voicing.py` provides a stateful, shared cascade of seven optional peaking biquads at 2f through 8f. Each is a linear radiation trim outside the nonlinear feedback loop; gains fade toward zero between 0.14 and 0.45 times the sample rate. No new oscillator, additive signal, pitch shifter or harmonic folding is used. Zero gains are an exact bypass. Gains are exposed as H2–H8 radiation trim (dB) in Organ Studio. A positive trim cannot produce a missing harmonic from silence. Frequency and all filter coefficients track actual pipe pitch, including fine detune.

The new profiles are stored per MIDI row. All 26 standalone voices and 32 stops embed the updated factory data. Similar footages of the same family intentionally retain a coherent sound. The biggest limitation is that this is empirical spectral voicing after the physical model, not an accurate bore transfer-function measurement. Where the raw waveform lacks high partials, the fitting procedure deliberately relaxes targets rather than greatly boosting noise. A narrow string or reed with rich energy above H8 may still require a better nonlinear source, mouth model, or a more complete resonator. Attacks are still produced by the existing physical engines.

## Reproduction

The delivered factory was built from the v16 factory and its independently measured, uncoloured spectra:

```sh
python revoice_characters.py --source ../organ_studio_v16/factory_presets.voice.json --baseline ../organ_studio_v16/factory_independent_validation.json
python export_presets.py
python test_continuity.py --workers 4 --seed 32452843
```

This explicit offline build command is not runtime compatibility with v16. The normal full factory builder calibrates uncoloured oscillators, fits character profiles, then validates coloured audio before replacing the factory. The full fresh physical search was not repeated for this release. No claim is made that every future full search will succeed. `factory_independent_validation.json` contains the latest full validation (now v21), and `character_comparison_v17.json` contains the v16/v17 summaries and sampled spectra (different random seeds).

For a listening comparison, `python render_comparison.py --output .` creates two mono PCM WAV files, with the same sequence of eleven 8-foot voices and the same 440 Hz note. The before file bypasses the new voicing layer; the after file uses it. Both are approximately level-matched and dry. Order: Open Flute, Bourdon, Gedackt, Principal, Salicional, Gambe, Trompette, Hautbois, Cromorne, Clarinette, Vox humana. Each slot is 1.9 seconds. These are synthetic previews, not recordings of real organs.

## Wind behaviour

Steady-state wind fluctuation, wind-dependent flue pitch (tremulant vibrato), per-voice tremulant response and the Vox humana formant are described in `PIPE_CHARACTER.md`. They use the optional voice `character` object and leave the H2-H8 profiles above unchanged.
