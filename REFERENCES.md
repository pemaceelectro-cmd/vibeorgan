# References

This page is an index of the techniques used by VibeOrgan and of their sources. For each
technique it names the code, the main sources and the project document that holds the
full list of sources, with what was taken from each. It does not repeat those lists.

Two kinds of sources appear below:

- **cited**: the source is cited in the code or in a project document, which records what
  was taken from it;
- **background**: a standard reference for the technique, given here for orientation.
  The code was not written from it line by line. These references were checked online
  (publisher, DOI or library records) on 2026-12-16.

Patents are in [PATENTS.md](PATENTS.md).

## Pipe synthesis

### Flue pipes: jet-drive model

Code: `src/dsp/PipeModel.h` (flue kernel), `src/PipeCompiler.cpp` (coefficients),
`src/ResonatorImpedance.h`.

- **Cited.** R. Auvray, A. Ernoult, S. Terrien, P.-Y. Lagrée, B. Fabre, C. Vergez, *Effect of
  changing the vocal tract shape on the sound production of the recorder*, Acta Acustica
  (2016), [arXiv 1601.05545](https://arxiv.org/abs/1601.05545): the jet-drive equations
  (Bickley jet profile, convected transverse perturbation, flow split at the labium,
  dipole pressure source, nonlinear losses at the mouth).
- **Cited.** S. Terrien, C. Vergez, B. Fabre, *Flute-like musical instruments: a toy model
  investigated through numerical continuation*, J. Sound Vib. (2013),
  [arXiv 1207.7136](https://arxiv.org/abs/1207.7136): delay model and regime parameter.
- **Cited.** N. H. Fletcher, *Jet-drive mechanism in organ pipes*, JASA 60 (1976); M.-P. Verge,
  A. Hirschberg, R. Caussé, *Sound production in recorderlike instruments II*, JASA 101
  (1997); B. Fabre et al., *Aeroacoustics of musical instruments*, Annu. Rev. Fluid Mech. 44
  (2012).
- **Cited.** Starting transients: M. Castellengo (1999, 2004), A. W. Nolle and T. L. Finch
  (1992), J. Angster and A. Miklós (Fraunhofer IBP), A. Ernoult and B. Fabre (2017).
- **Cited.** Mouth radiation impedance: the mouth is an unflanged piston of the mouth's area,
  with the end correction 0.6133·a of H. Levine and J. Schwinger, *On the radiation of sound
  from an unflanged circular pipe*, Phys. Rev. 73 (4), 383–406 (1948). A 2026 preprint
  ([arXiv 2612.01816](https://arxiv.org/abs/2612.01816), not peer-reviewed) gives 0.612701;
  the difference is below 0.1 %.

Documents: [docs/jet_drive/ACOUSTIC_REFERENCES.md](docs/jet_drive/ACOUSTIC_REFERENCES.md)
(full list, with the status of each source: read, secondary or not found),
[JET_DRIVE_REPORT.md](docs/jet_drive/JET_DRIVE_REPORT.md),
[05_RESONATOR_IMPEDANCE.md](docs/jet_drive/05_RESONATOR_IMPEDANCE.md),
[06_IMPEDANCE_COUPLING.md](docs/jet_drive/06_IMPEDANCE_COUPLING.md),
[07_GEOMETRY.md](docs/jet_drive/07_GEOMETRY.md) (in French).

### Resonators and delay lines

Code: `src/dsp/DspPrimitives.h` (fractional delays, filters), `src/dsp/PipeModel.h`.

- **Background.** J. O. Smith III, *Physical Audio Signal Processing for Virtual Musical
  Instruments and Audio Effects*, W3K Publishing (2010), ISBN 978-0-9745607-2-4, free online
  at [CCRMA](https://ccrma.stanford.edu/~jos/pasp/):
  digital waveguides, loss filters and nonlinear excitation.
- **Background.** T. I. Laakso, V. Välimäki, M. Karjalainen, U. K. Laine, *Splitting the unit
  delay*, IEEE Signal Processing Magazine 13 (1), 30–60 (1996),
  [doi 10.1109/79.482137](https://doi.org/10.1109/79.482137): Lagrange fractional delays
  (VibeOrgan uses five-point Lagrange coefficients).
- **Cited.** V. Välimäki et al., real-time flute model (1992), and the `Flute` class of the STK
  (P. Cook): real-time models with a jet delay and a nonlinearity (in
  [ACOUSTIC_REFERENCES.md](docs/jet_drive/ACOUSTIC_REFERENCES.md)).

### Reed pipes

Code: `src/dsp/PipeModel.h` (`reedTick`: normalised mass-spring reed, semi-implicit Euler
substeps, wind pressure and filtered acoustic feedback).

- **Background.** N. H. Fletcher and T. D. Rossing, *The Physics of Musical Instruments*,
  2nd ed., Springer, New York (1998),
  [doi 10.1007/978-0-387-21603-4](https://doi.org/10.1007/978-0-387-21603-4): reed generators
  and their coupling to the resonator.
- **Cited.** Reed levels above the foundations, by school: [docs/REED_LEVELS.md](docs/REED_LEVELS.md).
  Vox humana: [docs/VOX_HUMANA_RESEARCH.md](docs/VOX_HUMANA_RESEARCH.md) and
  [docs/PIPE_CHARACTER.md](docs/PIPE_CHARACTER.md) (formant, Weingarten Gabler organ).

Maintenance notes: [docs/MAINTENANCE.md](docs/MAINTENANCE.md) (in French), section
"Anches".

### Voicing, timbre and speech

Code: `python/generic_organs.py`, `tonal_styles.py`, `style_levels.py`, `reed_levels.py`,
`jet_drive_trims.py`; voice character stages in `src/dsp/PipeModel.h`.

- **Cited.** C. Pykett, articles on the tonal structure of principals and flutes, flue pipe
  speech, Silbermann fluework and physical modelling
  ([colinpykett.org.uk](https://www.colinpykett.org.uk/)); the stop encyclopedia
  [organstops.com](https://www.organstops.com/); N. Fletcher's spectra
  ([UNSW](https://phys.unsw.edu.au/music/sound.spectrum.html)).
- **Attack transients.** M. Castellengo (1999, 2004), N. Fletcher (1976) and C. Pykett; links and
  values in [ATTACK_TRANSIENTS.md](docs/ATTACK_TRANSIENTS.md).
- **Measured recordings.** Single pipes of St. Martinus, Heers
  ([Zenodo 22707773](https://zenodo.org/records/22707773)) and St. Jakobus, Ilmenau
  ([Zenodo 19497225](https://zenodo.org/records/19497225)), MusicSphere project, CC BY-NC-SA 4.0:
  speed of the attack ([FLUE_ATTACK_SPEED.md](docs/FLUE_ATTACK_SPEED.md)) and level of the bass
  chiff ([ATTACK_TRANSIENTS.md](docs/ATTACK_TRANSIENTS.md)). No recording is included.
- Documents: [CHARACTER_RESEARCH.md](docs/CHARACTER_RESEARCH.md),
  [TONAL_RESEARCH.md](docs/TONAL_RESEARCH.md) (classical and romantic profiles),
  [FLUE_COMPASS_VOICING.md](docs/FLUE_COMPASS_VOICING.md),
  [FLUE_REVOICING.md](docs/FLUE_REVOICING.md), [CHIFF_VOICING.md](docs/CHIFF_VOICING.md),
  [MIXTURE_RESEARCH.md](docs/MIXTURE_RESEARCH.md),
  [jet_drive/04_VOICING.md](docs/jet_drive/04_VOICING.md).

The levels, tuning and trims are fitted by rendering VibeOrgan's own model against numeric
targets from these sources. No recording of a real pipe is used.

## Wind, tremulant and console

- **Wind supply** (`src/dsp/WindSupply.h`): lumped quasi-static flow model with a first-order
  regulator. **Tremulant** (`src/dsp/Tremulant.h`): one per division, with a cycle-to-cycle
  irregularity. Sources: [docs/PIPE_CHARACTER.md](docs/PIPE_CHARACTER.md) (wind behaviour,
  tremulant, Vox humana).
- **Pipe placement and stereo** (`src/PipeStereo.h`): chromatic, diatonic (C / C-sharp sides)
  and symmetrical layouts. Sources: [PIPE_STEREO.md](docs/PIPE_STEREO.md),
  [LAYOUT_RESEARCH.md](docs/LAYOUT_RESEARCH.md),
  [CONSOLE_MANUAL_ORDER.md](docs/CONSOLE_MANUAL_ORDER.md).
- **Temperaments** (`src/PitchResampler.h`): eleven historical temperaments (equal, quarter-,
  fifth- and sixth-comma meantone, Werckmeister III, Vallotti, Pythagorean, Kirnberger III,
  Kellner, Young II, Lehman Bach). Measurements:
  [TUNING_AND_STABILITY_AUDIT.md](docs/TUNING_AND_STABILITY_AUDIT.md).

## Room acoustics

### Early reflections and placement

Code: `src/RoomCompiler.cpp` (image sources), `src/dsp/RoomAcoustics.h` (early paths,
input diffusers).

- **Background.** J. B. Allen and D. A. Berkley, *Image method for efficiently simulating
  small-room acoustics*, JASA 65 (4), 943–950 (1979),
  [doi 10.1121/1.382599](https://doi.org/10.1121/1.382599).
- **Background.** M. R. Schroeder, *Natural sounding artificial reverberation*, JAES 10 (3),
  219–223 (1962), [AES E-Library](https://aes2.org/publications/elibrary-page/?id=849):
  all-pass diffusers.
- **Cited.** ISO 9613-1:1993, air absorption; ISO 3382-1 and 3382-2, room-acoustic parameters;
  M. Barron, early, late and total levels; L. Beranek's bass ratio.

### Late reverberation: coupled volumes

Code: `src/reverb/`. Replaces the scattering delay network of versions 0.4 to 0.6.

- **Cited.** J. S. Anderson and M. Bratos-Anderson, *Acoustic coupling effects in St Paul's
  Cathedral, London*, Journal of Sound and Vibration (2000), 209–225: the decay of a
  church as the sum of the exponentials of its coupled volumes.
- **Background.** L. Cremer and H. A. Müller, *Principles and Applications of Room Acoustics*
  (1982): statistical theory of coupled rooms.
- **Background.** C. F. Eyring, *Reverberation time in "dead" rooms*, JASA 1 (2A), 217–241
  (1930), [doi 10.1121/1.1915175](https://doi.org/10.1121/1.1915175).
- **Data used in the study.** F. Zerwas and Kayku, impulse responses of Aachen Cathedral,
  [doi 10.5281/zenodo.20428705](https://doi.org/10.5281/zenodo.20428705), CC BY 4.0: used to
  check that two networks follow a measured cathedral better than one. No recording is included
  in VibeOrgan.

Documents: [REVERB_IMPLEMENTATION.md](docs/REVERB_IMPLEMENTATION.md),
[REVERB_RESEARCH.md](docs/REVERB_RESEARCH.md). The documents of the former SDN, including its
list of church measurements, remain in `docs/SDN_*.md`.

### Feedback delay network

Code: `src/reverb/FeedbackDelayNetwork.*`; `python/vibeverb_dsp.py` for the reference path.

- **Background.** J.-M. Jot and A. Chaigne, *Digital delay networks for designing artificial
  reverberators*, AES 90th Convention, paper 3030 (1991),
  [AES E-Library](https://aes2.org/publications/elibrary-page/?id=5663).
- Document: [SHARED_FDN.md](docs/SHARED_FDN.md).

## Signal processing utilities

- **Output rate conversion** (`src/OutputRateConverter.h`): causal rational polyphase FIR on
  the final stereo mix; the models run at 48 kHz.
- **Saturation** (`src/FastTanh.h`): tanh from Lambert's continued fraction (13 terms) as a
  rational function. Notes: [FAST_TANH_0.0.1.md](docs/FAST_TANH_0.0.1.md).

## Example organs

- Dispositions, rooms, levels and speech of the ten generic organs, with their sources
  (organ builders, historical dispositions, style studies):
  [GENERIC_ORGANS.md](docs/GENERIC_ORGANS.md), [examples/README.md](examples/README.md).
- Documented historical dispositions and divisions:
  [ORGAN_RESEARCH.md](docs/ORGAN_RESEARCH.md),
  [DIVISION_COMPOSITIONS.md](docs/DIVISION_COMPOSITIONS.md).

## Libraries and formats

| Component | Use | Licence |
| --- | --- | --- |
| [iPlug2](https://github.com/iPlug2/iPlug2) | CLAP, VST3 and standalone wrapper | WDL licence (zlib-like) |
| VST 3 SDK 3.8.1 (Steinberg) | VST3 plug-in | MIT |
| [CLAP](https://github.com/free-audio/clap) | CLAP plug-in | MIT |
| [PortAudio](https://portaudio.com/) | Audio of VPO and Studio Native | MIT |
| ASIO SDK 2.3.4 (Steinberg) | ASIO drivers in the Windows PortAudio DLL | GPLv3 option |
| [nlohmann/json](https://github.com/nlohmann/json) 3.12.0 | Documents and banks | MIT |
| Tcl/Tk | Studio Native interface (Windows) | Tcl/Tk licence (BSD-style) |
| Qt 6 Widgets | Linux interfaces | LGPLv3 (Debian packages) |

Licence notices shipped with the products: [sources/windows/VibeOrganVPO/README.md](sources/windows/VibeOrganVPO/README.md),
section "Third-party licenses and distribution", and the `licenses` folder of the
installers.
