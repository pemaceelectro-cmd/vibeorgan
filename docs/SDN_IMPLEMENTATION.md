# Scattering delay network (SDN) with all-pass lines

> **Historical.** This document describes the scattering delay network of versions 0.4.0 to 0.6.6. Coupled
> feedback delay networks replaced it: see [REVERB_IMPLEMENTATION.md](REVERB_IMPLEMENTATION.md).

Status (December 2026), step 6 of the SDN work: coupled volumes, and the SDN as the only
late engine offered (see [Step 6](#step-6-coupled-volumes-sdn-only)). See
[SDN_FINAL_REPORT.md](SDN_FINAL_REPORT.md) for the audit, matched late-field comparison,
benchmark data and validation. Step 4 calibrated 24 presets (8 families × Clear / Neutral /
Warm) with the offline tool. See [SDN_ACOUSTIC_RESEARCH.md](SDN_ACOUSTIC_RESEARCH.md)
for sources, conventions and results. The SDN is patented in the United States until
about 2032: see [US patent on the SDN](#us-patent-on-the-sdn).
- Step 3: the SDN is integrated into VibeOrgan.
- Step 2, the DSP engine:
  - eight-band surface absorption per node;
  - ISO 9613-1 air absorption;
  - a decay fit to eight RT60 bands, refined by simulation;
  - eight-band output gains;
  - cascaded output all-pass diffusers;
  - power-of-two buffers and structure-of-arrays filters.
- Step 3, the integration:
  - `.organ.json` options and the version 6 bank;
  - two spatial buses per zone feeding one shared SDN;
  - microphone directivity;
  - direct / early / late balance;
  - live engine switching without a cut;
  - the C ABI, and the selectors in the plugin, Studio Native, VPO and the Python editor.

Since step 6 the SDN ("Architectural SDN") is the late engine of every document and
application. The shared FDN ("Classic FDN") is no longer offered in any user interface or
document; its code remains inside the engine as an internal reference for tests, the
audit and the Python reference path. The presets are calibrated by measurement (steps 4
and 6); they have not been tuned by ear.

## What existed before (do not re-analyse)

- `src/dsp/RoomAcoustics.h`, `struct Room`: each zone (up to `maxZones = 10`, two per division) owns its
  direct and early image-source paths (`earlyTick`). `earlyTick` returns the zone's late
  excitation: the predelayed signal times zone gain, output gain and late gain.
- `OrganEngineRender.cpp`: the excitations of all zones are **summed into one mono
  signal** per sample, then fed to one shared late network (`Engine::Impl::lateTick`):
  - the FDN `rooms.front().lateTick` by default;
  - the SDN when it has been selected.

  `renderMonitor` follows the same pattern. `render` sets FTZ/DAZ (`ScopedDenormals`).
- Room parameters live in `Room::parameters` (`RoomParam` indices in
  `dsp/NativeParameters.h`): RT60 bands at `RT60Start + 0..7` (63 Hz to 8 kHz) and
  linear band gains at `BandGainStart + 0..7`. Wet gain, stereo width and microphone
  gains are applied after the late network.
- Pipe and reed synthesis (`dsp/PipeModel.h`) is not involved and was not changed.

## Files

All in `sources/windows/VibeOrganPlugins/src/sdn/`, namespace `organ::sdn`, built into `organ_core`.

| File | Layer | Content |
| --- | --- | --- |
| `SdnPresetId.h` | API | `LateReverbModel` and `SdnPreset`. Included by `OrganEngine.h`. |
| `SdnTopology.h/.cpp` | Topology | Undirected graph, validation, two directional lines per connection, port tables. |
| `SdnGeometry.h/.cpp` | Geometry | `Vec3`, volumes, openings, node placement and **absorption**, sources, listener; visibility; `planPropagation`. |
| `SdnBands.h` | Shared | Eight octave centres (62.5 Hz × 2^b), crossovers (centre × √2). |
| `SdnMaterials.h` | Data | Absorption coefficients: stone, plaster, stone floor, brick, glass, wood panelling, empty and occupied pews. |
| `SdnAtmosphere.h/.cpp` | Physics | ISO 9613-1 air attenuation, configurable T, RH, pressure. |
| `SdnFilters.h/.cpp` | DSP design | RBJ low shelf, eight-band cascade design (Levenberg–Marquardt), full-range peak, stability. |
| `SdnDecayAnalysis.h/.cpp` | Analysis | Octave-band T20 (used by the fit refinement in `prepare`). |
| `SdnScattering.h` | DSP math | Householder scattering and injection weight. |
| `SdnNetwork.h/.cpp` | DSP | Preallocated real-time network (`prepare`, `process`, `processBlock`, `reset`). |
| `SdnPresets.h/.cpp` | Data | Five layouts, node materials, provisional RT60, output diffuser stages. |

Tests: `tests/sdn_test.cpp` (`sdn_test`, CTest `sdn_regression`). Benchmark:
`tests/benchmark_late_reverb.cpp` (`organ_late_reverb_benchmark`).

## Architecture

One SDN is shared by all zones and all pipes; no recursive network per pipe or per zone.

1. **Topology** (`SdnTopology`) knows nodes and connections only. It rejects:
   - node counts outside 2..64;
   - endpoints out of range;
   - self connections;
   - duplicates;
   - degrees outside 2..8;
   - disconnected graphs.

   Edge `e` owns line `2e` (first → second) and `2e + 1` (reverse); `reverseLine(l) == l ^ 1`.
2. **Geometry** (`SdnGeometry`) holds metres. Volumes are axis-aligned boxes. Openings are
   rectangles in a face shared by two volumes.
   - Same volume: always visible.
   - Different volumes: the connection must cross an opening between them.
   - Non-adjacent volumes: invalid.

   Each `SdnNodePlacement` has `absorption`: eight energy coefficients
   (0..0.99) of the surface it stands for. `planPropagation` gives line lengths, and
   relative whole-sample injection/output delays with unit-energy `1/d` gains.
3. **DSP** (`SdnNetwork`). Per sample:
   - **Injection.** The sources feed per-node taps.
   - **Lines.** Each line runs: delay (integer, or linear interpolation only where
     needed) → Schroeder all-pass → broadband gain → shelving sections.
   - **Nodes.** Each node does Householder scattering: `S = (2/k)·11ᵀ − I`, O(k).
   - **Outside the loop, per ear.** Node taps → eight-band output gains → cascaded
     all-pass diffusers.

## Absorption (8 bands)

- Bands: 63, 125, 250, 500 Hz, 1, 2, 4, 8 kHz (exact centres 62.5 × 2^b).
- **Energy to amplitude:** a reflection on a surface with energy coefficient α scales
  the wave amplitude by `√(1 − α)`. This is exact at the band centres (test
  `testAbsorptionConversion`). The absorption of a line is that of its *target* node, so
  both directions of a connection can differ, while the delays stay reciprocal.
- **Air:** the line target is multiplied by `10^(−α_air(f)·d/20)`, where `d` is the line
  length and `α_air` comes from **ISO 9613-1**.
  - Defaults: 20 °C, 50 %, 1013.25 hPa, set in `SdnSettings::atmosphere`; the absorption
    can be disabled.
  - The implementation matches ISO 9613-2 table 2 (20 °C / 70 % and 10 °C / 70 %) within
    3 %.
  - Evaluated in `prepare` only.
- **Filter:** a broadband gain followed by seven RBJ low shelves (slope 1) at the
  crossovers. The shelf gains are solved by **Levenberg–Marquardt** on the eight centre
  errors in dB, with gains limited to ±30 dB. The damping keeps the gains bounded:
  undamped Newton diverged on an isolated band.
  - Accuracy: smooth targets (surfaces, air, output gains) are met within 0.05 dB.
  - An isolated band (one band 3.5 dB below its neighbours) is met within 1 dB. That is
    the selectivity limit of octave-spaced second-order shelves.
  - Shelves of 0 dB are dropped.
- **Complete response:** tests check the magnitude every 1/16 octave between centres (it
  stays within the neighbours' range ±1 dB), below 63 Hz, and from 8 kHz to Nyquist.
- **Stability and passivity:** every shelf passes the stability triangle
  (`|a2| < 1`, `|a1| < 1 + a2`). The full-range peak of every line filter is evaluated at DC,
  Nyquist and 512 log-spaced frequencies. If it exceeds 0.99999, the broadband gain is
  scaled down: a loss is never compensated with gain. The worst case (α = 0, no air) is
  tested: stored energy decreases over 6 s, with and without fractional delays.
- **Interpolation losses:** `fractionalLineDelays` (off by default) keeps line delays
  fractional with linear interpolation, applied only when the fraction is between 0.01 and
  0.99. Its magnitude `|1 − f + f e^{−jω}| ≤ 1` is included in the decay fit as a fixed
  loss and is never compensated. With the default rounding, a path moves by at most half
  a sample (3.6 mm at 48 kHz). Injection and output taps are always whole-sample, which
  keeps the unit-energy normalisation exact.

## Decay fit (`SdnDecayFit`)

When enabled (the default for presets and for the engine), the material character is kept
and the overall absorption is scaled per band:
`α' = 1 − (1 − α)^k_b`, with `k_b ≥ 0` (never a gain).

1. **Energy model.** Line energy, after one traversal, is scattered with the squared
   Householder entries `(2/k − δ)²`. A field decaying at rate σ is stationary when the
   Perron root of `A_ji = |S_ji|² e_i e^{σ T_i}` is 1. `k_b` is found by bisection; the
   Perron root comes from power iteration on `A + I`.
   - This model accounts for energy gathering on the least absorbing paths, which a mean
     of line gains does not.
   - If air and interpolation alone decay faster than the target, `k_b = 0` and
     `bandFitLimited(b)` is set.
2. **Refinement by simulation** (`refinementIterations`, default 2, control thread only).
   The incoherent model misses coherent low-frequency modes that avoid strongly
   absorbing nodes (glass in the bass). It underestimated the T20 by 22–28 % at 125 Hz in
   Large Church and Cathedral, and by 48 % without the line all-passes.
   - `prepare` renders the impulse response (0.75 × longest RT60 + 0.2 s) with the output
     band gains and diffusers bypassed.
   - It measures the octave T20 (`SdnDecayAnalysis`) and corrects the fit target by
     target/measured (ratio clamped to 0.5..2).
   - Measured T20 after refinement: within 1.5 % of the target in every band for Chapel,
     Large Church and Cathedral (tested at 10 %).
   - Guards (added with the 24 presets, step 4):
     - the corrected target stays within 0.5..2 times the analytic fit;
     - after refinement, if the energy model predicts more than 1.5 × the target in any
       band, the analytic fit is restored.

     The fault they fix: with a microphone near the source, a fast-decaying 8 kHz
     octave was mismeasured and its absorption multiplied by 32. The steep contrast
     leaked through the eight-band line filters into 2 kHz, which then decayed in 13.8 s
     instead of 3.4 s (Church Clear, first pair).
   - Before the refinement, the analytic fit is corrected (up to 4 passes) until the
     energy model of the designed filters meets the target within 0.2 %. This removes
     the 2–4 % filter-design error of the halls.
   - `refinedFitTargets()` exposes the corrected targets. `predictedRt60()` evaluates the
     energy model on the designed filters.

Engine mapping (`Engine::selectLateReverb`): `decayFit.rt60` = the room's eight RT60
bands; `outputBandGains` = the room's eight band gains (clamped to 0..4).

## Output stage (outside the recursive loop)

- **Band gains:** an eight-band cascade designed like the line filters. Gains may exceed 1
  because the stage is not recursive. It is bypassed when all gains are 1. It does not
  change the decay (test).
- **Diffusers:** cascaded Schroeder all-passes per ear with different delays.
  - Reference delays: left 5.3 / 7.9 / 11.7 / 17.1 / 3.7 / 13.9 ms, right 6.1 / 8.7 / 10.9 /
    15.7 / 4.3 / 12.7 ms, scaled per preset.
  - Stages / gain / delay scale per family (Neutral; Clear −0.05 and Warm +0.05 on the
    gain): Studio 1 / 0.5 / 0.4, Small Room 2 / 0.5 / 0.5, Chamber 2 / 0.55 / 0.6,
    Concert Hall 3 / 0.55 / 0.9, Large Hall 3 / 0.6 / 1, Chapel 3 / 0.55 / 0.8,
    Church 4 / 0.6 / 1, Cathedral 4 / 0.6 / 1.3.
  - `outputDiffusion.enabled = false` removes them completely.
  - Energy over the full response is unchanged within 0.5 % (test).

## Real-time and optimisation

- Each delay line, line all-pass, diffuser and history has **its own power-of-two buffer**.
  All are addressed `(position − delay) & mask` from one 64-bit sample counter, so there
  are no per-buffer cursors.
- Coefficients (filters, gains, taps, port weights) are computed in `prepare`. The
  per-sample code has no transcendental function, allocation or lock.
- **Line filters as structure of arrays:** section `s` of all lines is updated in one
  pass. The 7 serial biquads per line were latency-bound; this made the network 30–38 %
  faster. Lines with fewer sections hold identity sections.
- **Denormals:** `processBlock` sets FTZ/DAZ in its scope (`ScopedDenormals`). `process`
  relies on the caller; the engine's `render` already sets them.
- Block size does not change the output: random block sizes, one large block and
  per-sample calls are bit-identical (test). No explicit SIMD.

## Engine integration

### Document options (`acoustics.room`, all optional)

| Key | Values | Default | Effect |
| --- | --- | --- | --- |
| `late_engine` | `"sdn"`, `"fdn"` | — | Obsolete since step 6: no longer written. Still read: both values select the SDN; see `sdn_decay` for the migration. |
| `sdn_space` | 24 keys `<family>_<character>`: families `studio`, `small_room`, `chamber`, `concert_hall`, `large_hall`, `chapel`, `church`, `cathedral`; characters `clear`, `neutral`, `warm`. The first five keys (`chamber`, `chapel`, `small_church`, `large_church`, `cathedral`) still load as `chamber_neutral`, `chapel_neutral`, `church_clear`, `church_neutral`, `cathedral_neutral` | Neutral of the family by volume: < 400 Small Room, < 2500 Chapel, < 25000 Church, else Cathedral | SDN space (see `SDN_ACOUSTIC_RESEARCH.md`). |
| `sdn_decay` | `"space"`, `"room"` | `"space"` if the document has `"late_engine": "sdn"` and an `sdn_space`, else `"room"` | `space`: the space's calibrated decay at its own size, zones and microphones mapped into its main volume. `room`: the room's RT60 bands, space scaled to the room box; with coupled volumes they are the targets of the listener's volume. A document made for the retired FDN therefore keeps its RT60 bands. |
| `direct_gain` | 0..4 (linear) | 1 | Direct sound, both engines (with `early_gain`, `late_gain`). |
| `sdn_line_allpass` | -1, 0..0.9 | -1 | Gain of the all-pass inside every line; 0 disables them. |
| `sdn_output_allpass_stages` | -1, 0..6 (integer) | -1 | Output diffusers per ear; 0 disables them. |
| `sdn_output_allpass_gain` | -1, 0..0.9 | -1 | Output diffuser gain. |
| `sdn_output_allpass_scale` | -1, 0.25..3 | -1 | Output diffuser delay scale (reference about 4–17 ms). |
| `air_temperature` | -10..40 °C | 20 | ISO 9613-1 air absorption and speed of sound. |
| `air_humidity` | 10..100 % | 50 | ISO 9613-1 air absorption. |

- For the four diffusion fields, -1 means "default of the selected space":
  - line gain 0.5 (Clear 0.45, Warm 0.55);
  - output diffusers: see "Output stage" above.
- Bounds and defaults are in `OrganSchema.h` (`roomOptional`, `defaultSdnSpace`), mirrored
  in `python/vibeverb_dsp.py` (`ROOM_OPTIONAL`, `default_sdn_space`).
- Documents without these keys load unchanged. Python fills the defaults on decode and
  writes every key on save. All 71 example documents now carry the keys with neutral
  values (FDN, direct 1, space by volume); only those lines changed.
- The eight bands of the room drive both engines:
  - `rt60_bands`: the SDN decay fit when `sdn_decay` is `room`; with `space`, the
    space's own targets times its calibrated `rt60Scale`;
  - `band_gain_db`: the SDN output gains (both modes; in `space` mode multiplied by the
    calibrated level of the character relative to its family's Neutral).

  Air absorption is applied per band and per line. The SDN layout is scaled axis by
  axis to the room box (`scaleGeometry`). Axis-aligned scaling keeps volumes, openings
  and visibility. Connections may then be as short as 5 cm (`sdnRoomMinimumConnection`).

### Bank format, version 6

`compileDocument` writes `ORGAN_NATIVE_6`: version 5 plus a trailer before `END`. It is
read by `Engine::load` (`Impl::acoustic`):

```
ACOUSTICS <engine 0/1> <space 0..23> <decay 0 space / 1 room> <extra predelay, samples>
<the 7 roomOptional values>
<width> <depth> <height>
<left mic x y z azimuth omni dipole>
<right mic x y z azimuth omni dipole>
<zone count>
<x y z> per zone
```

- Versions 1 to 5 still load. They have no layout, so the SDN uses the preset geometry
  with one summed source, as in step 2.
- `tests/compare_native_coefficients.py` and the plugin test hosts read version 6.

### Sources: two spatial buses per zone

- `Room::earlyTick` writes two buses per zone for the SDN:
  - left = mid + side and right = mid − side, each × 1/√2;
  - delayed only by the authored predelay (`sdnPredelay`);
  - scaled by zone gain, output gain and late gain.
- The buses are placed left and right of the zone position along the microphone pair
  axis, ±min(1 m, 10 % of the smaller horizontal dimension).
- The pipes' individual stereo positions therefore excite different nodes. The cost
  depends on the zone count (16 sources at most, `maximumSdnSources`), not on polyphony.
  No extra recursive network is created.
- At prepare time each bus has these fixed values (`planPropagation`):
  - its distance to every node;
  - absolute delay (`SdnGeometry::absoluteDelays`) and 1/d unit-energy gain;
  - optional first-order directivity (`sourceDirectivity`; the organ uses omni);
  - the Householder injection weight 1/√k.

### Microphones

- The SDN listeners are the room's stereo pair (`mx`, `my`, `mz`, `spacing`,
  `pair_angle`), at the same positions the image sources use (`RoomCompiler.cpp`
  `microphones`).
- Each ear has its pattern (`mic_l`, `mic_r`: omni to figure 8, as `omni + dipole·cos θ`)
  and its horizontal axis (`angle_l`, `angle_r`).
- The node taps are weighted by the pattern toward each node, then normalised to unit
  energy again. The diffuse-field sensitivity stays in the existing microphone gains, so
  it is not counted twice.

### Direct, early and late without double counting

- **Direct** (path 0) and **first-order reflections** (6 images): image sources, both
  engines.
- **Second-order images** (11 more): FDN only. With the SDN they fade out (`secondOrder`,
  smoothed) and are skipped, saving their cost.
- **The SDN** leaves out its own first-order paths (source → node → microphone,
  `SdnSettings::excludeFirstOrder`). Its node output is (2/k) Σ arriving waves, so the
  listener hears only waves that crossed at least one line. Higher orders and the late
  field come from the network.
- **Balance**: the document gains (`direct_gain`, `early_gain`, `late_gain`) are
  multiplied by live trims, `Engine::setAcousticBalanceDb(direct, early, late)`
  (-80 dB = off, at most +12 dB, smoothed per sample, real-time safe).
- **Wet**: dry = cos(wet·π/2). The dB control maps to the wet fraction with `wetFromDb`:
  - unchanged up to +12 dB;
  - then it reaches 1 progressively at +24 dB, which is fully wet with exactly no direct
    sound.

  The master gain (`setGainDb`) stays independent.
- **Level**: the SDN late output is multiplied by `sdnLevel` (+3 dB). On Le Havre the
  late energy of an impulse is then within −2.2 / +0.9 dB of the FDN in every space
  (`acoustic_integration_test` prints the table).

### Live changes and structural rebuilds

- `Engine::prepareLateReverb()` builds the SDN on the control thread, while the audio
  thread may be rendering, and publishes it once through an atomic pointer.
  - `Engine::load` calls it when the document selects the SDN.
  - The plugin calls it in `Install` for every bank, so its selector works immediately.
- `Engine::setLateReverbModel()` is real-time safe and takes effect at the next block.
  Their shares of the excitation move smoothly to their new targets, using the engine's
  25 ms smoothing time constant. The previous network keeps its tail. The integration
  test measures continuity during a held chord.
- Structural changes (space, diffusion, air, room, zones) go through the existing path:
  - recompile the document;
  - `Engine::load` and SDN prepare, off the audio thread (0.15–0.5 s);
  - publish (plugin `RealtimeExchange`, VPO bridge, Studio playback restart).
- `selectLateReverb(model, preset)` remains for the benchmark: it rebuilds the SDN with
  another space before publication.

### Applications (one shared engine, no DSP duplicated)

| Application | Selection and settings |
| --- | --- |
| Plugin (CLAP, VST3, standalone) | **Acoustics** tab: an "Architectural SDN" banner (step 6: no engine buttons; the `LateEngine` parameter keeps its index for saved states and both values select the SDN), then Direct, Early and Late sliders (−80..+12 dB, the value can be typed). Parameters `LateEngine`, `DirectLevel`, `EarlyLevel`, `LateLevel`; the late engine defaults to the document's. State marker `0x564f3033`: older states (`0x564f3032` and the legacy marker) still load, and the new parameters take their defaults. |
| Studio Native (Tcl) | *Organ and acoustics → Late reverberation (Architectural SDN)*: space and decay lists, slider plus synchronised entry for direct level, all-pass and air, "use the space defaults" switch. Commands `room_options` / `room_options_set`. The generic room fields dialog also lists the keys, except `late_engine` and the FDN-only `size`, `diffusion`, `modulation`, `spin` and `wander`; applying the dialog removes `late_engine`. |
| VPO | Audio Settings room form: `sdn_space`, `sdn_decay`, `mic_l` and `mic_r` are drop-down lists; `late_engine` and the FDN-only keys are hidden (kept in the document) (`FormEntry::Kind::Choice`); the other keys are numeric fields. Saved in the session acoustic overrides. |
| Python (Studio, MIDI Offline) | Room editor tab **Late engine**: space and decay, same controls as Studio Native, slider plus entry; the FDN-only fields are no longer shown. Decoding drops `late_engine` and applies the `sdn_decay` migration. ABI 3: `vo_late_model`, `vo_late_default`, `vo_balance`, wrapped as `NativeEngine.set_late_model` and `set_balance`. The Python reference DSP ignores the options. |

## Step 4: 24 presets and their calibration

- **Presets.**
  - `SdnPresetId.h`: the 24 keys and names (`<family>_<character>`) and the five
    legacy keys.
  - `SdnPresets.cpp`: the eight family layouts and the character treatments. The
    targets come from Eyring and ISO 9613-1 (`sdnPresetTargetRt60`).
  - `SdnPresetCalibration.inc`: generated per preset; holds the output gain, the
    first-order weight and the per-band `rt60Scale`.
  - `SdnRoomMetrics.*`: offline analysis — ISO 3382 parameters, NED, correlation,
    two-slope fit, Barron's energies.
- **Tool.** `tools/sdn_calibration/sdn_calibrate.cpp`, target `sdn_calibrate`; see
  `SDN_ACOUSTIC_RESEARCH.md` for the method.
  - The full run takes about 17 minutes on this machine (Cathedral Warm 150 s).
  - Rerun it after any change to a preset, a material or the network:
    `sdn_calibrate --report docs/sdn_calibration_report.json --table
    sources/windows/VibeOrganPlugins/src/sdn/SdnPresetCalibration.inc`, then rebuild.
  - With `--only`, the other entries are copied from the table compiled into the tool.
    Rebuild the tool between two partial runs.
- **Network.** `SdnSettings::firstOrderGain` is the weight of the first-order paths;
  the calibration fits it, and the engine excludes the first order. It comes with the
  analytic fit correction and the refinement guards (see "Decay fit").
- **Engine and document.**
  - `acoustics.room.sdn_decay`: `space` (default) or `room`.
  - Bank trailer field `decay`.
  - Space mode: `sdnPresetSize` and `sdnPresetMainVolumePoint` give the space's own
    size and the mapping of zones and microphones; the late trim is relative to the
    family's Neutral.
- **Applications.**
  - The Python editor (`SDN_SPACES`, `SDN_DECAY`, `sdn_space_diffusion`), Studio
    Native (`sdn_spaces` command: list from the C++ library) and VPO (`choicesFor`
    from `sdnPresetKeys`) list the 24 spaces and the decay choice.
  - The legacy keys load everywhere.
- **Examples.** At step 4 the 71 documents still selected Classic FDN. The [example organ catalogue](../examples/README.md#sdn-in-the-example-organs) now selects SDN in Room mode.
  - Each now names a space chosen by style: Baroque and Classical Clear, Romantic
    Warm, others Neutral.
  - The family follows the room volume; chamber organs use Chamber.
  - Each carries `sdn_decay: "space"`.
  - The generator applies the same rule (`style_sdn_space` in
    `python/export_organs.py`).
- **Checks (Release):**

  | Suite | Result |
  | --- | --- |
  | `build/core` ctest | **13/13 passed** |
  | `build/studio` ctest | **17/17 passed** |
  | `build/vpo` ctest | **24/24 passed** |
  | CLAP and VST3 hosts (release plug-ins, Chester bank with `church_warm`) | **0 failures** each |
  | `python python/run_regression.py` | **23 suites passed** |
  | `compare_native_coefficients.py` on Chester | room and filter differences ≤ 1.4e-12 |

  - The core suite adds `sdn_calibration_studio`, which runs the tool on the Studio
    family with `--strict`.
  - `acoustic_integration` now covers:
    - the 24 spaces, both decay modes;
    - the five legacy keys;
    - an unknown decay source.
  - Its bound against the FDN in `room` mode is now 5 dB. Concert Hall and Large Hall
    measure −4.0 to −4.6 dB there, with one SDN level for every space. The other
    families are within 3 dB.
  - `sdn_test` checks the network against the uncalibrated targets (the network's own
    property).

## Checks run (Windows, MSVC 14.52, Release)

Step 3 (integration):
- `build/core` (VS generator): no new warnings. `ctest`: **12/12 passed**, including:
  - the existing regressions and `organ_documents_48k` (every example document compiles
    to a version 6 bank and renders);
  - `sdn_regression`, with new checks for:
    - directivity, shared and absolute delays, the 16-source limit;
    - every space prepared in rooms from 2×2×2 m to 80×80×35 m with 16 sources;
    - no first-order output;
  - the new `acoustic_integration` (Le Havre):
    - document options rejected (unknown engine or space, fractional stage count,
      out-of-range values);
    - SDN in each space, with output all-passes 0..4 stages and line all-passes on and off;
    - FDN ↔ SDN switching four times during a chord without a step larger than the signal's
      own;
    - direct / early / late trims, each alone and together;
    - -6 dB trim;
    - authored `direct_gain`;
    - +24 dB wet with exactly no direct sound;
    - late-level table.
- `build/studio` (Ninja): Studio Native builds; `ctest` **16/16 passed**.
- `build/vpo` (Ninja): VPO builds; `ctest -R ^vibeorgan_vpo_` **11/11 passed**. This
  includes `vibeorgan_vpo_ui`, with the new drop-down choice checks of `JsonForm`.
- `build/release` (Ninja): `VibeOrgan-app`, `VibeOrgan-vst3`, `VibeOrgan-clap` and
  `console_layout_test` build. The layout test passes with six tabs and the Acoustics page.
- `build/hosts` CLAP and VST3 test hosts, Chester organ: **0 failures** each. A first run
  with the old five-parameter state fixture loaded and played correctly; only the
  byte-exact round trip differed, because the state is saved again with the new marker.
  The fixture now writes the nine-parameter state.
- `python python/run_regression.py`: **23 suites passed**. The Python room editor
  round-trips the new tab (FDN → SDN, Cathedral, humidity, direct level). Through ABI 3,
  `set_late_model` and `set_balance` render finite output.
- `organ_late_reverb_benchmark`, Le Havre, full engine, 4 s, run while the Python
  regression was using the machine:
  - FDN: 1.78 s;
  - SDN with 16 zone buses: 1.68 to 1.93 s.

  Held-chord RMS is 0.13–0.19 with the SDN against 0.107 with the FDN. Impulse energies
  match (table above), but sustained organ tones land on the sparser SDN modes. The
  level on music therefore still needs checking by ear.

Step 2 (DSP engine):
- Build: no new warnings.
- `ctest --test-dir build/core -C Release`: **11/11 passed**. This included the existing
  regressions and `sdn_regression` (about 14 s).
- `sdn_test` covers:
  - topology and geometry rejection (now also absorption out of range);
  - settings rejection (humidity, temperature, stage count, diffuser gain, band gain,
    RT60, sample rate below 22.05 kHz);
  - Householder energy, reciprocity, delays and power-of-two buffers;
  - ISO 9613 tables;
  - band filter response at the centres, between them and at the extremes (44.1, 48 and
    96 kHz);
  - shelf stability;
  - α → amplitude conversion and air per line;
  - exact energy conservation in lossless mode;
  - measured octave T20 against targets;
  - worst-case recursive stability;
  - block continuity;
  - five sample rates (44.1 to 192 kHz);
  - output stage (stage counts, L/R delays, all-pass energy, band gains);
  - fractional delays.
- Network cost alone, 48 kHz, 10 s of noise, this machine (`processBlock`):

  | Preset | Lines | ms per s of audio | Memory |
  | --- | --- | --- | --- |
  | Chamber | 20 | 18.4 | 0.2 MiB |
  | Chapel | 28 | 27.0 | 0.6 MiB |
  | Small Church | 40 | 39.1 | 1.1 MiB |
  | Large Church | 40 | 47.3 | 2.1 MiB |
  | Cathedral | 56 | 79.3 | 4.5 MiB |

- `organ_late_reverb_benchmark` on `02 French Romantic - Le Havre - Sacre Coeur`. Full
  engine, 4 s (2 s held, 2 s release):
  - FDN: 1.54 s;
  - SDN: 1.43 (Chamber), 1.50, 1.57, 1.56 and 1.69 s (Cathedral).

  Levels are uncalibrated. Listening files: `build/listening/sdn/*.f32` (interleaved stereo
  float32, 48 kHz, not committed).

## Step 5: DSP audit and benchmarks

- The effective line all-pass coefficient is limited to ±0.95 after the per-edge
  variation. Both directions use the same coefficient. The nominal propagation delay
  counts the all-pass delay, while the first impulse term can arrive sooner.
- Network preparation rejects path delays above two seconds or propagation histories
  above 256 MiB. A failed preparation leaves processing and energy inspection inert.
- The engine uses 64-bit SDN tail counters and smooths changes to the excitation split.
  External monitoring drops nonfinite samples before they can enter the state.
- Source histories stop contributing once they have drained completely. The recursive
  line filters, scattering and output stage continue the late tail.
- `sdn_audit` covers the host-rate and block-size grid, isolated SDNs with 6–16 nodes,
  a matched late-field acoustic comparison, and sampled offline phase timings when
  built with `ORGAN_SDN_PROFILE=ON`. The normal build contains no phase timing code.
- See the [final report](SDN_FINAL_REPORT.md) for the step 5 test results. Step 6
  below replaced the FDN as default.

## Next steps

0. Step 4 open points (details in `SDN_ACOUSTIC_RESEARCH.md`, Limits):
   - ~~aperture control for coupled volumes (CV-SDN)~~: done in step 6;
   - finer treble bands for the long spaces (+10 % at 8 kHz in Church Clear and
     Neutral);
   - early reflections of the space itself in `space` mode;
   - per-family levels in `room` mode.

1. **Listening and calibration**: compare the spaces by ear on several organs, set
   materials per preset, check C80 against the FDN templates (`REVERB_RESEARCH.md`), and
   confirm `sdnLevel` on music (held chords are currently 2–5 dB above the FDN, see above).
2. **Studio Native dialog**: built but not opened by an automated test. Check it on an
   800 × 600 screen.
3. If needed:
   - source directivity per zone (the mechanism exists; the document has no field for it);
   - more selective absorption (fourth-order shelves or peaking sections);
   - moving the 0.15–0.6 s SDN preparation into a worker so that an interactive space
     change does not block the editing thread.

## Step 6: coupled volumes, SDN only

### Aperture weights (`src/sdn/SdnCoupling.*`)

After the coupled-volume SDN of Atalay et al. (IEEE/ACM TASLP 2022), every node scatters
with `S = 2 v vᵀ / |v|² − I`, a Householder reflection and therefore lossless for any
weights. `v` is 1 on the ports inside a volume. The ports of a volume that cross an
opening O share one weight `x ≤ 1`, so that a wave arriving at a node of that volume from
inside leaves through O, averaged over the volume's nodes, with the probability a ray of
statistical acoustics has of hitting the opening: `area(O) / surface of the volume`. In the
incoherent energy model that probability is `4 x / |v|²` per crossing port; the weights
of all openings are solved together (Gauss-Seidel, bisection on a log scale, floor
1e-3). The connection graph is the widest coupling: `x` never exceeds 1.

- Nodes with a weight different from 1 take a weighted path in `processSample` (one more
  multiplication per port); the others keep the Householder path. Injection enters along
  `v / |v|` (unit energy); the node pressure is `(2 / |v|²) v·in`, as before when `v = 1`.
- `SdnSettings::apertureWeights` (default on) disables the weights for comparisons.
- Cathedral weights (side of each volume): arcades 0.32 nave / 0.04 aisle, Lady chapel
  arch 0.06 choir / 0.76 chapel, eastern crossing 0.13 / 0.12. The Chapel's arch: 0.19
  nave / 0.02 sanctuary.

### Targets and decay fit per volume

- `SdnPresetDefinition::volumeRt60`: Eyring per volume, with the volume's own nodes and
  air, its openings closed (the decoupled rooms of coupled-volume theory). `rt60` is now
  the target of volume 0 (the nave), where the engine and the calibration place the
  listener. Single-volume presets are unchanged.
- `SdnDecayFit::volumeRatio` (one entry per volume; `sdnVolumeRatios`): each volume is
  fitted on its own network, openings closed (crossing ports at weight 0, inside lines
  only), to `rt60 × its ratio / the listener's ratio`. The listener's volume therefore
  decays with `rt60`, which in `room` mode is the document's RT60 bands.
- The correction passes use each volume's own energy model (`predictedGroupRt60`). The
  refinement measures the response in the listener's volume and moves every volume's fit
  alike. The guard compares the slowest mode of the coupled network (`predictedRt60`)
  with 1.5 × the longest volume target.
- Without `volumeRatio` (custom geometries, tests) one target is fitted on the whole
  coupled network, as before.

### Cost (measured, 48 kHz, blocks of 256, Cathedral, 20 nodes)

- Isolated network: 1.96–2.09 µs per sample with uniform scattering, the same within the
  machine's spread (−9 % to +14 % between runs) with the weights on every node.
- Whole engine (Le Havre, every stop, 4 s): 1.84 / 1.71 s uniform, 1.78 / 1.68 s weighted.
- Preparation: about 0.4 s longer (per-volume fits), off the audio thread.

### Decay (impulse, measurement source 0, pair 0; before the step 6 calibration)

| Preset | 1 kHz EDT | T20 | T30 | double slope (early / late) |
| --- | --- | --- | --- | --- |
| Chapel Neutral | 2.78 | 2.86 | 2.89 | yes, 2.92 / 3.68 s |
| Church Neutral | 4.04 | 4.54 | 4.67 | no at 1 kHz; yes at 125 Hz and 4 kHz |
| Cathedral Neutral | 5.70 | 6.66 | 7.06 | yes, 7.06 / 8.40 s; every band |

The calibration (`sdn_calibrate`, all 24 presets) detects a double slope at 18/18 Cathedral
positions and bands, 16–18/18 for Chapel and 3–11/18 for Church; 0 invalid bands, 0
ordering failures; mid-band T equal to the volume-0 targets.

### The SDN as the only late engine

- `RoomCompiler.cpp` always writes engine 1 in the `ACOUSTICS` trailer. `Engine::load`
  builds the SDN for every bank, including banks without the version 6 trailer (saved
  0.3.7 plugin sessions: the preset's own geometry with the room's RT60 bands), and
  treats the engine field of older banks as 1. A failure to prepare is a load error.
- `defaultLateReverbModel()` is always the SDN. `selectLateReverb` /
  `setLateReverbModel` / `vo_late_model(0)` still reach the FDN: tests, `sdn_audit` and
  `organ_late_reverb_benchmark` use it as their reference.
- Documents: the 40 room presets and the 58 example organs no longer carry
  `late_engine`. The 13 historical presets keep their spaces and switch to
  `"sdn_decay": "room"`, so their RT60 bands still set the decay
  (`python/church_presets.py` writes the same).


## US patent on the SDN

The scattering delay network is patented in the United States. This note records what
public sources say (checked on 2026-12-16). It is not legal advice, and no lawyer has
compared VibeOrgan with the claims.

**The patent**

- US 8,908,875 B2, *Electronic device with digital reverberator and method*; application
  US 13/364,998, published as US 2013/0202125 A1.
- Inventors: Enzo De Sena, Zoran Cvetković and Hüseyin Hacıhabiboğlu, the authors of the
  SDN papers listed in [SDN_ACOUSTIC_RESEARCH.md](SDN_ACOUSTIC_RESEARCH.md). The 2015
  TASLP paper states that its method is protected by this patent.
- Filed on 2012-02-02 by King's College London; granted on 2014-12-09. In 2018 King's
  College London assigned it to the three inventors.
- Status according to Google Patents: active. The 4th-, 8th- and 12th-year maintenance
  fees are paid (the last one on 2026-06-03), so no fee is left to pay. The adjusted
  expiration is 2032-11-28. Google marks this status as an assumption, not a legal finding.
- Territory: Google Patents lists no family member outside the United States (no EP, GB or
  WO application). A US patent applies to making, using, selling, offering or importing
  in the United States only.

**What the claims cover** (independent claims 1, 16 and 17: device, stored program, method)

- a virtual room with several surfaces, and junctions (nodes) on these surfaces;
- each junction connected to every other junction by a bidirectional delay line;
- a source node feeding the junctions through unidirectional delay lines;
- a receiver node reading the junctions through unidirectional delay lines;
- surface absorption filters on the delay lines, applied once per reflection.

The dependent claims add, among others, one junction per surface, junctions at the
first-order reflection points, IIR or FIR absorption filters and a direct line-of-sight
path with a 1/r gain. No claim names a scattering matrix or all-pass filters.

**VibeOrgan's SDN compared with the claims**

- Close to the claims: nodes on the surfaces of the room, injection taps from the sources,
  output taps to the listener with 1/d gains, and absorption filters (broadband gain and
  shelving sections) on every line.
- Different: the presets do not connect every node to every other node. Each node has 2 to
  8 connections (for example, 6 nodes with 10 connections instead of 15). The lines also
  carry Schroeder all-pass sections, the volumes are coupled through openings, and the
  direct and early paths are computed outside the network.
- These differences do not settle the question: the claims of a patent are read by a court,
  which may also apply the doctrine of equivalents. Only a patent attorney can give an
  opinion on infringement.

**Consequences for the project**

- VibeOrgan is distributed under the GPL v3. Section 12 of the GPL forbids distributing a
  program under conditions that contradict the licence. A patent licence that does not
  cover every recipient would be such a condition.
- Before any commercial use or distribution in the United States, the options are a
  freedom-to-operate opinion, a licence from the patent holders, or a late engine that is
  not an SDN. The shared FDN is still in the engine (see
  [Step 6](#step-6-coupled-volumes-sdn-only)), but it is no longer offered to users.

Sources: [Google Patents, US 8,908,875 B2](https://patents.google.com/patent/US8908875B2/en);
[US 2013/0202125 A1](https://patents.google.com/patent/US20130202125A1/en); De Sena et al.,
*Efficient synthesis of room acoustics via scattering delay networks*, IEEE/ACM TASLP 23 (9),
2015, <https://arxiv.org/abs/1502.05751>.
