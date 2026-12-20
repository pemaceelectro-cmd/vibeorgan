# Architectural SDN: acoustic research, presets and calibration

> **Historical.** This document describes the scattering delay network of versions 0.4.0 to 0.6.6. Coupled
> feedback delay networks replaced it: see [REVERB_IMPLEMENTATION.md](REVERB_IMPLEMENTATION.md).

This note records the sources consulted for the 24 SDN presets, the conventions
taken from them, and what the calibration tool measures. Values are only
attributed to a source when they were read in it. Everything else is a design
choice of VibeOrgan and is labelled as such.

## Sources consulted

| Topic | Source | Used for |
| --- | --- | --- |
| Room-acoustic parameters | ISO 3382-1:2009, *Measurement of room acoustic parameters, Part 1: Performance spaces*, <https://www.iso.org/standard/40979.html> (scope and contents only; the text is paid) | Names and evaluation ranges: EDT (0 to −10 dB), T20 (−5 to −25 dB), T30 (−5 to −35 dB), C80, D50, onset from the impulse response |
| Reverberation time in ordinary rooms | ISO 3382-2:2008, <https://www.iso.org/standard/36201.html> (scope; Annex B defines a non-linearity and a curvature measure) | ξ = 1000 (1 − r²) ‰ is the formula commonly quoted for Annex B; the standard text was not checked |
| Air absorption | ISO 9613-1:1993, <https://www.iso.org/standard/17426.html>; Bass, Sutherland, Zuckerwar, Blackstock and Hester, *Atmospheric absorption of sound: Further developments*, J. Acoust. Soc. Am. 97 (1), 680–683 (1995), <https://calhoun.nps.edu/entities/publication/7290ffb8-0b89-42cc-8797-bd6ccdecc6cc>; summary page <https://www.acs.psu.edu/drussell/Demos/Absorption/Absorption.html> | Pure-tone attenuation from temperature, humidity and pressure (already in `SdnAtmosphere.cpp`); energy attenuation m = α / (10 log₁₀ e) in the 4mV term of the targets |
| Early, late and total levels | M. Barron, *Theory and measurement of early, late and total sound levels in rooms*, J. Acoust. Soc. Am. 137 (6), 2015; copy <https://www.akutek.info/Papers/MB_ConcertHall_SoundLevels.pdf>. It cites M. Barron and L.-J. Lee, *Energy relations in concert auditoriums, I*, J. Acoust. Soc. Am. 84, 618–628 (1988) | Revised theory, equations 9–10: d = 100/r², er = (31200 T/V) e^(−0.04 r/T)(1 − e^(−1.11/T)), l = (31200 T/V) e^(−0.04 r/T) e^(−1.11/T), C80 = 10 log((d + er)/l). Barron writes that the expression uses V, T and r only, avoids the Sabine/Eyring choice, and matches average behaviour in concert halls |
| Bass ratio | L. Beranek's definition as reported by H. V. Fuchs, *Considering the bass ratio in acoustically outstanding concert halls* (IOA), <https://www.ioa.org.uk/system/files/proceedings/hv_fuchs_considering_the_bass_ratio_in_acoustically_outstanding_concert_halls.pdf>; CCRMA course notes <https://ccrma.stanford.edu/CCRMA/Courses/152/auditorium_acoustics.html>; L. Beranek, *Concert hall acoustics: 25 years of experience* (IOA), <https://www.ioa.org.uk/system/files/publications/LL%20BERANEK%20CONCERT%20HALL%20ACOUSTICS%2025%20YEARS%20OF%20EXPERIENCE.pdf> | BR = (T125 + T250)/(T500 + T1000); in the halls rated best, BR is above 1 |
| Scattering delay networks | E. De Sena, H. Hacıhabiboğlu, Z. Cvetković and J. O. Smith III, *Efficient synthesis of room acoustics via scattering delay networks*, IEEE/ACM TASLP 23 (9), 1478–1492 (2015), <https://arxiv.org/abs/1502.05751>; reference implementation <https://github.com/enzodesena/sdn-matlab> | Nodes on the surfaces, physical line lengths, injection and output taps, scattering junctions (the basis of `SdnNetwork`) |
| SDN patent | E. De Sena, Z. Cvetković and H. Hacıhabiboğlu, *Electronic device with digital reverberator and method*, US 8,908,875 B2 (filed 2012-02-02, granted 2014-12-09, adjusted expiration 2032-11-28 according to Google Patents), <https://patents.google.com/patent/US8908875B2/en> | United States only. Claims, status and comparison with VibeOrgan: [SDN_IMPLEMENTATION.md](SDN_IMPLEMENTATION.md#us-patent-on-the-sdn) |
| Coupled-volume SDN | T. B. Atalay, Z. Sü Gül, E. De Sena, Z. Cvetković and H. Hacıhabiboğlu, *Scattering delay network simulator of coupled volume acoustics*, IEEE/ACM TASLP (2022), doi 10.1109/TASLP.2022.3143697, <https://users.metu.edu.tr/hhuseyin/Scattering_Delay_Network_Simulator_of_Coupled_Volume_Acoustics.pdf> | Coupled enclosures joined by an aperture with its own size control produce double-slope decays; motivation includes places of worship. Basis of the per-opening port weights of step 6 (`SdnCoupling.h`; the weight rule is ours, see Coupled volumes) |
| Echo density | J. S. Abel and P. Huang, *A simple, robust measure of reverberation echo density*, AES 121st Convention, paper 6985 (2006), <https://www.aes.org/e-lib/browse.cfm?elib=13819> | Normalised echo density: the fraction of samples outside one standard deviation in a window, normalised by the Gaussian expectation |
| Mixing time | A. Lindau, L. Kosanke and S. Weinzierl, *Perceptual evaluation of model- and signal-based predictors of the mixing time in binaural room impulse responses*, J. Audio Eng. Soc. 60 (11), 887–898 (2012), <https://www.aes.org/e-lib/browse.cfm?elib=16633> | The abstract reports that the Abel–Huang echo density profile can estimate the perceptual mixing time. Our estimator (first time the NED reaches 1) is a simple convention; the paper's regression formulas were not read |
| Churches and coupled volumes | F. Martellotta, papal basilicas of Rome as coupled volumes, J. Sound Vib. (2016), postprint <https://iris.poliba.it/bitstream/11589/79381/4/JSV_2016_postprint.pdf>; E. Cirillo and F. Martellotta, *Sound propagation and energy relations in churches*, J. Acoust. Soc. Am. 118, 232–248 (2005); U. Berardi, E. Cirillo and F. Martellotta, *A comparative analysis of acoustic energy models for churches*, J. Acoust. Soc. Am. 126, 1838–1849 (2009) (both cited by Barron 2015); A. P. O. Carvalho, reverberation time in 41 Portuguese churches, <https://paginas.fe.up.pt/~carvalho/asa129.pdf> | Large churches behave as coupled volumes (nave, aisles, transept, choir, chapels). The search summary of the 2016 paper reports 7.1 s at mid frequencies in St Peter's, lower than expected and explained by coupling. Energy models that are not a diffuse field |
| Multi-slope decays | N. Xiang and P. M. Goggans, J. Acoust. Soc. Am. 110, 1415–1424 (2001); N. Xiang, P. Goggans, T. Jasa and P. Robinson, *Bayesian characterization of multiple-slope sound energy decays in coupled-volume systems*, J. Acoust. Soc. Am. 129, 741–752 (2011); AES e-library entry <https://www.aes.org/e-lib/browse.cfm?elib=13109> | Coupled spaces produce decays with several slopes. We use a simpler two-line least-squares fit (see below), not Bayesian model selection |

No measurement from these sources is used as a target value. The targets are
computed from the preset itself, as described below.

## Presets

The 24 presets (`SdnPresets.cpp`) are eight families in three characters. A
family sets the architecture: volumes, openings, node positions on the
surfaces, connections (degree 3 to 5, never fully connected), base materials,
two measurement sources, three microphone pairs and the output diffusers. A
character treats the surfaces marked treatable:

| Family | Volumes | Nodes | V (m³) |
| --- | --- | --- | --- |
| Studio | one room 6.2 × 8.4 × 3.6 m | 6 | 187 |
| Small Room | one room 9.5 × 12.5 × 4.8 m | 8 | 570 |
| Chamber | chamber music hall 13 × 24 × 8.5 m, platform | 10 | 2 652 |
| Concert Hall | shoebox 22 × 44 × 17 m, stage canopy | 12 | 16 456 |
| Large Hall | 32 × 56 × 22 m, canopy, side terrace | 14 | 39 424 |
| Chapel | nave and sanctuary behind an arch | 8 | 1 608 |
| Church | nave, transept with the crossing, choir | 13 | 11 704 |
| Cathedral | nave, two aisles behind arcades, transept, choir, Lady chapel behind a narrow arch | 20 | 66 052 |

Characters are design conventions, not standard categories:

- **Clear**: thin panels over an air space (low-frequency absorbers), some
  porous absorber, no treble absorber. Lower bass ratio, more treble kept,
  shorter decay, higher C80.
- **Neutral**: fewer panels, a little light fabric.
- **Warm**: half of the base finish replaced by masonry, few panels, more light
  fabric (treble absorber). Higher bass ratio, treble lost faster, longer
  decay, lower C80.

The fractions (`SdnTreatment`) were chosen in an offline sweep of the Eyring
formula so that each family spans a plausible range. They are design values,
not measurements. The material coefficients in `SdnMaterials.h` are typical,
approximate textbook values.

### Targets

`sdnPresetTargetRt60` computes the target of each band from the preset itself:

T = 0.161 V / (−Σ Sᵢ ln(1 − αᵢ) + 4 m V)

- Sᵢ is the surface of a node: its volume's box surface, less its openings,
  shared equally by the nodes of that volume.
- αᵢ is the treated absorption of the node.
- m comes from ISO 9613-1 at the document's temperature and humidity (20 °C
  and 50 % in the calibration).

C80 and the late level come from Barron's revised theory, at each
source-to-microphone distance. Targets are never adjusted to the measurements.

## Calibration tool

`sources/windows/VibeOrganPlugins/tools/sdn_calibration/sdn_calibrate.cpp` (target `sdn_calibrate`):

```text
sdn_calibrate [--report file.json] [--table SdnPresetCalibration.inc] [--only key,...] [--strict]
```

For each preset, 2 sources × 3 microphone pairs:

1. **Rendering.** The SDN uses absolute propagation delays. The direct sound,
   10/r, is filtered by the air over r. Each response is rendered with the
   first-order weight f = 1 and f = 0, so any f is exactly y0 + f (y1 − y0).
2. **Decay calibration.** The decay fit input is scaled per band
   (`rt60Scale`) until the measured reverberation time meets the target:
   - the reverberation time is T30, or T20 when T30 is not usable, averaged
     over the six positions;
   - two corrections, then a final render;
   - the scale stays within 0.8..1.25. Below that, the eight-band line filters
     no longer follow. At 0.6, the simulation refinement of one microphone
     pair diverged (see `SDN_IMPLEMENTATION.md`, decay fit). The remaining
     error is reported.

   This compensates the non-exponential decay the energy model ignores, such
   as energy gathering on the least absorbing paths of the halls.
3. **C80 and level calibration, jointly.** The output gain g and the
   first-order weight f are fitted by least squares on C80 and the late level
   in the 500 Hz and 1 kHz octaves, over all positions, against Barron's
   theory.
4. **Measurements.** Each response is measured with `SdnRoomMetrics`.
   - Per octave band (63 Hz to 8 kHz):
     - EDT, T20 and T30, with their regression coefficients (slope, intercept,
       r², ξ);
     - usable decay range, C80 with its target and error, D50;
     - a two-slope fit.
   - Broadband:
     - the same parameters;
     - bass and treble ratios;
     - normalised echo density (20 ms Hann window), mixing time;
     - microphone correlation (zero lag and the largest value within ±1 ms,
       before and after 80 ms);
     - peak level and energy of the whole response and of the SDN alone.
5. **Validity.** The Schroeder curve is truncation-compensated: the energy of
   the last 50 ms is extrapolated with the T20 slope. A range is usable only
   when the curve's end lies at least 10 dB below the range: EDT needs
   20 dB, T20 35 dB, T30 45 dB. Unusable bands are listed in `invalidBands`.
6. **Orderings per family**, on the means of the six positions:
   - bass ratio Warm > Neutral > Clear;
   - treble ratio (T2000 + T4000)/(T500 + T1000) Clear > Neutral > Warm;
   - C80 Clear > Neutral > Warm. Positions are identical within a family;
     the report also counts the positions where the C80 order holds.

   `--strict` returns 1 if an ordering fails.
7. **Multiple slopes.** Two independent least-squares lines on either side of
   the best breakpoint, from −10 dB down to the usable end. A double slope is
   reported when the late slope is 15 % longer and the residual is halved.
   These thresholds are our choice.

The report is `docs/sdn_calibration_report.json`. The table
`src/sdn/SdnPresetCalibration.inc` is compiled into the library. CTest
`sdn_calibration_studio` runs the tool on the Studio family with `--strict`.

## Results (December 2026, 48 kHz, 20 °C, 50 %)

Full report: `docs/sdn_calibration_report.json`. Each row is the mean of
2 sources × 3 microphone pairs:

- **T mid**: measured (T30, else T20) at 500 Hz and 1 kHz.
- **Worst band**: the largest deviation from the Eyring target over the
  eight octaves.
- **C80**: at 500 Hz–1 kHz, measured (Barron target).
- **EDT**, **D50**: 500 Hz–1 kHz.
- **Mixing**: time at which the NED reaches 1.
- **Multi**: two slopes detected / bands evaluated.
- **g**, **f**: the calibrated output gain and first-order weight.

| Preset | V (m³) | T mid (s) | Worst band | BR | TR | C80 (dB) | EDT (s) | D50 | Mixing (ms) | Multi | g (dB) | f |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Studio Clear | 187 | 0.54 | +1.4 % (125 Hz) | 0.83 | 1.03 | 9.05 (8.96) | 0.50 | 0.75 | 59 | 0/18 | 42.3 | 0.88 |
| Studio Neutral | 187 | 0.60 | -0.4 % (125 Hz) | 1.02 | 0.94 | 7.92 (7.80) | 0.56 | 0.71 | 54 | 2/18 | 42.5 | 0.88 |
| Studio Warm | 187 | 0.74 | +0.1 % (125 Hz) | 1.36 | 0.82 | 5.96 (5.86) | 0.70 | 0.64 | 49 | 0/18 | 42.8 | 0.88 |
| Small Room Clear | 570 | 0.81 | +1.0 % (63 Hz) | 0.82 | 1.01 | 5.12 (5.17) | 0.77 | 0.63 | 65 | 0/18 | 40.9 | 0.95 |
| Small Room Neutral | 570 | 1.03 | +0.2 % (125 Hz) | 0.98 | 0.91 | 3.23 (3.31) | 0.98 | 0.54 | 60 | 0/18 | 41.3 | 0.94 |
| Small Room Warm | 570 | 1.26 | -0.3 % (125 Hz) | 1.19 | 0.81 | 1.80 (1.86) | 1.22 | 0.46 | 57 | 0/18 | 41.6 | 0.93 |
| Chamber Clear | 2652 | 1.20 | +1.1 % (8000 Hz) | 0.95 | 1.09 | 2.38 (2.36) | 1.09 | 0.47 | 84 | 8/18 | 39.8 | 0.71 |
| Chamber Neutral | 2652 | 1.31 | +1.1 % (8000 Hz) | 1.16 | 1.01 | 1.80 (1.78) | 1.17 | 0.44 | 80 | 16/18 | 40.2 | 0.70 |
| Chamber Warm | 2652 | 1.33 | +1.0 % (63 Hz) | 1.47 | 0.93 | 1.68 (1.66) | 1.19 | 0.44 | 91 | 18/18 | 40.3 | 0.69 |
| Concert Hall Clear | 16456 | 1.60 | +2.3 % (8000 Hz) | 1.06 | 1.06 | 1.34 (1.32) | 1.33 | 0.39 | 131 | 14/18 | 35.6 | 0.58 |
| Concert Hall Neutral | 16456 | 1.66 | +2.6 % (8000 Hz) | 1.31 | 1.00 | 1.14 (1.12) | 1.38 | 0.37 | 114 | 15/18 | 35.8 | 0.57 |
| Concert Hall Warm | 16456 | 1.68 | +3.1 % (8000 Hz) | 1.66 | 0.95 | 1.03 (1.01) | 1.39 | 0.36 | 107 | 18/18 | 36.1 | 0.56 |
| Large Hall Clear | 39424 | 1.75 | -11.0 % (63 Hz) | 1.13 | 1.05 | 1.10 (1.14) | 1.46 | 0.35 | 135 | 10/18 | 32.7 | 0.70 |
| Large Hall Neutral | 39424 | 1.81 | +2.8 % (63 Hz) | 1.46 | 1.00 | 0.92 (0.96) | 1.48 | 0.35 | 131 | 17/18 | 32.9 | 0.70 |
| Large Hall Warm | 39424 | 1.83 | +2.2 % (8000 Hz) | 1.78 | 0.96 | 0.83 (0.88) | 1.48 | 0.35 | 111 | 18/18 | 33.0 | 0.70 |
| Chapel Clear | 1608 | 2.16 | +0.5 % (8000 Hz) | 0.95 | 0.83 | -0.32 (-0.38) | 2.02 | 0.34 | 96 | 0/18 | 38.6 | 0.92 |
| Chapel Neutral | 1608 | 2.80 | +0.6 % (8000 Hz) | 1.10 | 0.71 | -1.77 (-1.84) | 2.66 | 0.28 | 85 | 0/18 | 39.0 | 0.90 |
| Chapel Warm | 1608 | 3.40 | +0.3 % (4000 Hz) | 1.30 | 0.59 | -2.76 (-2.85) | 3.19 | 0.24 | 85 | 4/18 | 39.4 | 0.87 |
| Church Clear | 11704 | 3.97 | +10.6 % (8000 Hz) | 0.98 | 0.73 | -4.07 (-4.06) | 3.59 | 0.14 | 127 | 1/18 | 36.3 | 0.95 |
| Church Neutral | 11704 | 5.04 | +9.8 % (8000 Hz) | 1.11 | 0.64 | -5.27 (-5.27) | 4.62 | 0.12 | 122 | 1/18 | 36.7 | 0.94 |
| Church Warm | 11704 | 6.20 | +3.5 % (8000 Hz) | 1.32 | 0.53 | -6.25 (-6.26) | 5.68 | 0.11 | 117 | 0/18 | 37.0 | 0.93 |
| Cathedral Clear | 66052 | 6.11 | +1.4 % (2000 Hz) | 0.96 | 0.67 | -5.86 (-5.74) | 5.63 | 0.07 | 238 | 1/18 | 31.2 | 1.09 |
| Cathedral Neutral | 66052 | 7.59 | +3.3 % (4000 Hz) | 1.13 | 0.59 | -6.94 (-6.81) | 7.04 | 0.07 | 192 | 1/18 | 31.7 | 1.04 |
| Cathedral Warm | 66052 | 8.37 | +3.1 % (4000 Hz) | 1.42 | 0.51 | -7.41 (-7.27) | 7.59 | 0.07 | 192 | 1/18 | 32.0 | 0.99 |

- **Orderings.** All 24 hold: in every family, the bass ratio is
  Warm > Neutral > Clear, the treble ratio is Clear > Neutral > Warm, and the
  mean C80 is Clear > Neutral > Warm. The C80 order holds at every position
  except one of the six in Large Hall.
- **Validity.** No band is invalid: every T30 or T20 had its decay range.
- **Decay.** 63 Hz to 2 kHz are within ±3.5 % of the target, except Large Hall
  Clear at 63 Hz (−11 %). This is a coherent low-frequency mode of the large
  hall; the 0.8..1.25 limit stops the correction.
- **Treble in churches.** The treble bands of Church Clear and Neutral stay
  long: +10 % at 8 kHz. The 4–8 kHz absorption these spaces need is 3.5 to
  18 times that of 2 kHz. The eight-band line filters do not resolve such a
  contrast, so the energy model already predicts less than the measured decay.
- **C80.** The fitted C80 is within 0.15 dB of Barron in every preset.
  - The fit residual (C80 and late level together, over all positions) is
    1.2–2.9 dB.
  - The late level follows Barron's linear decrease with distance only
    approximately.
- **Multiple slopes.**
  - Halls: often detected. The absorption is concentrated on the audience
    nodes, so the decay is curved.
  - Churches and cathedrals before step 6: at most 1 of 18, without an
    aperture model. With the aperture weights and the per-volume targets of
    step 6: Cathedral 18/18, Chapel 16–18/18, Church 3–11/18 (see Coupled
    volumes below).

## Use in the engine

`acoustics.room.sdn_decay` selects how the engine uses a space:

- **`"space"`.** The SDN uses the space at its own size, with the
  calibrated decay targets computed for the document's air. The zones and the
  microphones are mapped proportionally into the space's main volume. The
  output level follows the calibrated level of the character relative to the
  Neutral variant of its family.
- **`"room"`.** The SDN uses the document's RT60 bands, with the space scaled
  to the room box; with coupled volumes they are the targets of the volume
  holding the microphones, the other volumes keep their ratios. Documents
  without `sdn_decay` that were made for the retired FDN get this mode.

## Coupled volumes (step 6)

- Each opening has its own port weight, from its area and the surface of each
  volume it joins (`SdnCoupling.h`, after Atalay et al. 2022): a wave arriving
  at a node of a volume leaves through the opening with the probability a
  ray of statistical acoustics has of hitting it, area / surface.
- Each volume has its own Eyring target, its openings closed (the decoupled
  rooms of coupled-volume theory, Cremer and Müller; Xiang et al.). The
  calibration target `rt60` is that of volume 0 (the nave), where the
  measurement pairs mostly stand.
- Cathedral Neutral targets at 1 kHz: nave 6.8 s, aisles 5.7 s, transept
  9.7 s, choir 6.7 s, Lady chapel 8.3 s. The coupled network's slowest mode is
  8.5 s; the impulse at the first pair shows a 7.1 s early slope and an 8.4 s
  late slope with the break near −30 dB.

In both modes:

- the image sources render the direct sound and first-order reflections;
- the SDN leaves its first order out, so the first-order weight is not used;
- the C80 of the whole engine therefore depends on the document's image
  sources and is not the calibrated C80 of the preset.

## Limits

- The characters are conventions. Their measured differences come from
  materials and diffusion only, at the same geometry.
- Coupled volumes:
  - the aperture weight follows the statistical hitting probability, a
    design rule; it is not fitted to measured double slopes;
  - the volumes' graphs are coarse (two nodes per aisle), so the coupling of
    an aisle depends on its few connections; the weight never exceeds the
    topology's (x <= 1);
  - Church shows a double slope only in some bands and positions: its
    transept is only moderately longer than the nave;
  - the halls are detected as double-slope because their absorption is
    concentrated on the audience nodes; their decay is curved, not coupled.
- Barron's theory describes average concert halls. Its use for churches,
  studios and small rooms is an approximation, chosen because it depends only
  on V, T and r.
- In `"space"` mode the image sources (direct sound and first reflections)
  still come from the document's room, while the SDN has the space's own
  size. In the halls and the cathedral the SDN's first arrivals come more
  than 100 ms after the impulse.
- In `"room"` mode one SDN level is used for every space. On the reference
  organ, the hall families shrunk into the room measured 4.0 to 4.6 dB below
  the (now internal) FDN reference at step 5.
- Nothing has been tuned by ear.
