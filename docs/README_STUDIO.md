# Organ Studio v31 — Unified instrument workshop

A reduced-order physical-model pipe organ workshop. One English-language application contains voice editing, stop composition and whole-instrument registration, with shared church acoustics.

## Run

Python 3 with Tkinter. Install requirements:

```sh
python -m pip install -r requirements.txt
python organ_studio.py
```

No separate editors or subprocess launchers are required. The initial tab is Organ. All three workspaces have a pinned, horizontally scrollable 128-key preview piano. Dense editor content and the room editor scroll independently on small displays. For best editing visibility use at least 800 × 600; the main window can be reduced to 640 × 480. The preview remains monophonic. In Organ, select **Play division** before clicking a key. The selected division has its own compass; use **Compass…** to edit it. Use **Audio…** in Organ to select the shared 48 kHz stereo output device and a 256–4096 sample buffer (1024 default for all workspaces). Larger buffers increase latency and may reduce scheduling dropouts; sustained overload still requires a smaller registration. The output meter reports clipping and the cumulative underrun count.

## v31 — Unison couplers

In the Organ workspace, open **Couplers…** and select the sounding division(s)
for each played keyboard. For example, `great → pedal` is the Great-to-Pedal
coupler (French tirasse GO), and `swell → great` is Swell-to-Great.
The played division and each directly coupled division sound only their enabled
stops, within both keyboard compasses. Sounding pipes retain their own pitch,
stop gain and C/C-sharp acoustic bus. Couplers do not cascade; reciprocal
couplers cannot duplicate a stop or create recursion. `division=None` remains
the explicit tutti diagnostic, independent of couplers.

Couplers are stored in organ document schema 6 as `[played, sounding]` pairs.
All ten example organs and eight room templates were migrated with couplers off
by default. Version 5 organ documents are not accepted; voice and stop schemas
are unchanged. Octave couplers and polyphonic preview are not implemented.

Run `python test_couplers.py` or `python test_couplers.py --gui` to verify
routing, persistence, audio and the dialog. Couplers are included in the
regression runner.

## v30 — Vox humana voicing

The neutral, Classical and Romantic Vox humana 8' banks use a shorter cylindrical-equivalent resonator, a sublinearly travelling spectral formant, stronger beating-reed excitation of upper partials, and individually calibrated `reedOffset`. The permitted minimum reed length ratio is now 0.01 (formerly 0.1); the integration kernel is unchanged. The high MIDI extension transitions to previously validated geometry over keys 88–110. The neutral rank and both style banks are fully revalidated (336 measurements). The two documented examples containing this stop, Sézanne and the Lyon Ahrend, are rebuilt without changing their dispositions or room data. No tremulant is automatically applied. The model still only has individual H2–H8 trims, so very low notes with a formant above H8 are less convincing; exact historical timbres remain unverified. See [VOX_HUMANA_RESEARCH.md](VOX_HUMANA_RESEARCH.md).

Reproduce the targeted build (the frozen neutral reference is an offline calibration input, never a playback dependency):

```sh
python revoice_vox_humana.py
python export_presets.py
python test_vox_humana.py --report
python run_regression.py --gui
```

A general fresh factory rebuild does not replace the dedicated short-reed calibration; rerun the targeted recipe above afterward. No public format changes or migration paths are introduced.

## v29 — Source placement and physical depth

The main-case rear wall is Y=0, with increasing Y toward the default listener. The standard six-zone layout places pedal towers beside and slightly behind Great; Swell is behind Great. The new **Classical (8 zones)** template adds a forward dorsal Positive. Source coordinates are estimated metres, not fixed fractions of church size. Ten documented examples and eight acoustic templates are regenerated, including the remote Choir at Chester and approximate co-located borrowed pedal controls at Le Havre, Lyon Sacré-Cœur and Caen. All room parameters, stop definitions, tuning, and DSP remain unchanged. See [LAYOUT_RESEARCH.md](LAYOUT_RESEARCH.md) for references, actual vs inferred positions and remaining limitations.

## v28 — Independent preview wet/dry monitoring

- **Voices**, **Stops**, and **Organ** each have a pinned **Preview wet (dB)** slider above the piano. It sets the wet-to-dry amplitude ratio from −80 dB (dry) to +24 dB. The values are independent and remain in effect during the session, including after switching tabs or restarting playback. **Room default** returns the editor to the wet value of the current organ and follows subsequent room changes. Opening a new organ keeps any explicit monitor override until reset.
- The control replaces only VibeVerb's equal-power mix target; 0% is the spatial direct signal (including flight time, microphone directivity and distance gain), 100% is early reflections plus the late field. The Voices **Dry diagnostic** checkbox still bypasses propagation entirely and takes precedence over this slider.
- The change is smoothed by VibeVerb's existing 35 ms coefficient interpolation; no new oscillator, zone or FDN is constructed, and no note or room tail is reset by moving the slider. Control-thread target snapshots keep the original room targets unchanged.
- These are session-only listening controls, not voice or stop parameters. They do not affect dirty flags or saved documents. The Organ workspace continues using the wet mix stored in `.organ.json`. All 250 JSON/voice files and DSP kernels remain byte-identical to v27; no new file schema or migration is needed.
- Targeted checks: `python test_preview_wet.py --gui` (requires a display). The standalone Stop editor uses the same compact piano height as the unified workspace to retain space for both pipe lists.

## v27 — Audio stabilization

- One `AudioController` owns the stream, device and block size for all workspaces. A tab change stops the transport, discards oscillator state and prevents a stale room tail from resuming. Musical release inside the same tab still lets the room ring.
- `StopAudio` limits one preview registration to 64 audible pipes before constructing engines; a separate bounded pool reuses retired engines. Preview rings are sized for the actual bore/jet/resonator delay at the selected pitch and oversampling factor, preserving the original capacity clamp. The mutable Voice editor and tuners retain full-capacity rings. Internal noise and oversampling scratch arrays are reused; reed vectors and flue filter coefficients are cached.
- A replacement note has an 8 ms physical continuation; an ordinary note-off has up to 150 ms of physical release, with a final 8 ms fade. At very short block sizes the oldest release engines can still be discarded at the 64-engine cap. VibeVerb tails are not truncated by note changes. These are preview playback policies, not new physical pipe parameters.
- Faulted room buses are replaced before the next valid note. Voice callback errors become silence and an explicit diagnostic; a subsequent Play restarts its state. Strict numeric JSON decoding, bounded library sizes, immutable voice identity in playback slots, and the 1/3-foot selector address further audit findings.
- Test: `python run_regression.py --gui`. Optional machine-specific offline deadline probe: `python benchmark_preview.py --blocksizes 256 512 1024 2048`; add `--gate` to fail on a measured over-budget block. It is not a hardware underrun test.

The v26 example files, room parameters, factory banks and calibration reports are unchanged. `offset_unit` denotes **delay offsets** (`lengthOffset`, `jetOffset`, in ms); `reedOffset` is a mechanical pitch correction in cents. Document versions are unchanged; no legacy migration was introduced. Preparation remains synchronous, some DSP wrappers allocate temporary arrays, and the preview is not a hard-realtime or polyphonic engine. See `AUDIT.md` for measured results and remaining work.

## v26 — Classical and Romantic voicing

Ten named, documented dispositions (215 controls across 31 divisions), including Ahrend's French-classical choir organ in Lyon and Cavaillé-Coll's 1877 instrument at Caen Abbaye aux Dames, as subsequently altered. The 31 neutral voices and 44 neutral stops are regenerated after tuning. Each tonal library additionally contains 31 voices and 44 stops, importable from `examples/tonal/classical/` and `examples/tonal/romantic/`. Instruments embed the correct editorial voice profile; neutral is retained for the mixed Sézanne example. The oscillator and VibeVerb algorithms are unchanged. See [TONAL_RESEARCH.md](TONAL_RESEARCH.md) and [ORGAN_RESEARCH.md](ORGAN_RESEARCH.md).

## v24 mixture and mutation library (retained)

See [MIXTURE_RESEARCH.md](MIXTURE_RESEARCH.md) for the sourced design rationale. Five native-footage example ranks and seven compound stop recipes have been added. The generic stop recipes are retained and regenerated after v26 retuning. Import the additional voices and stops from `examples/`.

## v23 audio and instrument update (retained)

The physical pipe engines are unchanged. All instrument examples use the strict v5 organ schema. The compact piano and its Stop sound / Release control are pinned. In Voices, select Pipe details to view the bore description and wall losses. Stops puts import, transfer, remove and fine tuning above the tables. Scroll the editor body to reach detailed gain, decay and tuning controls. Mouse wheel scrolls the workspace over ordinary controls; Shift-wheel scrolls horizontally. Native trees and the parameter panel retain their own scrolling.

Gain entries are committed transactionally before changing the selected pipe, key or break. Invalid values block the change. A missing division is displayed rather than silently replaced; select an available division before auditioning. Opening another voice with the same register name invalidates the original editing checkout. See [AUDIT.md](AUDIT.md).

## Workflow — no intermediate files required

1. Open a complete `.organ.json` from the Organ tab, for example `examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json`. Its stops and all required voice banks are embedded.
2. Select a stop and choose **Edit selected stop**. A detached working copy opens in Stops. The voice library is on the left; the pipes sounding in the current section are on the right. Import or transfer voices, add/remove breaks at octave or half-octave boundaries, adjust section/pipe/key gain and fine detuning. **New break…** expands the creation tools; new sections start empty.
3. Select a library voice and choose **Edit library voice**. Edit any playable row in Voices, adjust geometry or harmonic radiation and tune the pipe or bank. **Update edited voice** replaces the library definition throughout that stop, preserving pipe assignments and gains.
4. **Update edited stop** replaces the original stop in the current instrument, preserving its activation flag. **Add stop to organ** instead creates an independent new registration entry. **Add to stop library** copies a voice without automatically making it sound.
5. Save the complete instrument from Organ. The workflow never needs standalone voice or stop files; those are optional import/export documents.

Editing is explicit, not live write-through: a copy remains independent until the relevant Update command is used. Opening a different organ, stop or voice may invalidate a checkout; stale targets are rejected. Saving an organ does not automatically commit detached drafts. Unsaved voice, stop and organ changes are checked on application close. Switching tabs closes the shared stream and explicitly discards its preview state; reverb tails continue across notes and registration changes within one preview, not across editor switches.

## Portable document formats

There are exactly three public instrument document types, all JSON encoded. Earlier schemas are deliberately rejected.

| Document | Version | Contents |
|---|---:|---|
| `.voice.organ` | 7 | One complete bank of 128 pipe parameter rows, model kind, register, native frequency multiplier and tuning references. No room parameters. |
| `.stop.json` | 11 | Complete embedded voice library, section boundaries, pipe assignments, linear gains, per-key trims, fine detune and division ID. No room parameters. |
| `.organ.json` | 5 | Complete embedded stop documents, enable flags, master gain, per-division MIDI compasses, room parameters, stereo listener and source zones. |

A stop's `voices` entries embed full voice documents; section pipes refer only to IDs within that embedded library. An organ's `stops` entries embed full stop documents. Optional voice source names are informational, never read as paths. `Organ.load()` reconstructs the complete instrument without accessing external voice files, stop files, factory banks or church templates. Each organ is independently portable. Copying/editing a stop creates independent mutable gain curves while its internal voice banks remain immutable. Ordinary gains are linear on disk and displayed in dB. Radiation trims are explicitly dB; fine detuning is cents.

## Shared VibeVerb acoustics

The Organ tab is the only editor that changes or saves room parameters. Choose **VibeVerb layout…** to edit the shared church, listener, absorption, eight-band RT60 and gains, early and late levels, wet mix, FDN controls and individual source positions. Source coordinates are stored only under `acoustics.zones`; room parameters are in `acoustics.room`. The preset name is descriptive, not an external dependency. The voice workspace can choose dry diagnostic playback or monitor the current organ's acoustics; the stop workspace automatically uses the same room and its selected division. No local reverb is serialized in voice or stop documents.

The standard arrangement is six sources: Great C/C-sharp, Swell C/C-sharp and Pedal C/C-sharp. Even MIDI keys select C, odd keys select C-sharp, independent of sounding pitch and mixture breaks. All pipes belonging to the same zone are summed before VibeVerb. The examples use two, six or eight zones, depending on their published divisions; other layouts remain available for custom instruments. The two sides are individually positionable. If a detached stop's previous division does not exist in a newly opened instrument, the draft retains its original division and audition is disabled until a valid assignment is selected. Actual instrument entries are never silently reassigned.

Thirteen church templates in `presets/reverb/` are empty-registration `.organ.json` v6 documents. Each has eight octave-band T30 targets (63 Hz to 8 kHz) and a 500 Hz / 1 kHz C80 target derived from published church measurements; see [REVERB_RESEARCH.md](REVERB_RESEARCH.md). They are research-based estimates rather than measured IR reproductions.

## Factory retuning (v21 historical validation)

The v21 build recalibrated every playable note of every factory bank while preserving the previous tonal controls, geometry, radiation profiles and output levels. The factory file was replaced only after independent verification. Flue calibration adjusts `lengthOffset` (ms); reed calibration adjusts `reedOffset` (cents). The resonator `lengthOffset` remains in ms for reeds. The new trial corrections were rejected for eight notes, whose previous settings independently passed the ±2-cent criterion. 513 offsets changed. All 2,879 playable notes passed the final independent seed 20261130. The maximum absolute pitch error was 1.973108 cents, the maximum adjacent RMS difference 0.270901 dB, and the maximum adjacent common-harmonic difference 3.851435 dB (analysis floor −45 dB). These are historical v21 results. v26 repeats the full factory campaign and validates both complete tonal libraries (see AUDIT.md).

The v17 radiation harmonization (H2–H8) is retained. The controls are relative filter gains, not absolute harmonic amplitudes. See [CHARACTER_RESEARCH.md](CHARACTER_RESEARCH.md). The historical comparison is `character_comparison_v17.json`, not a new v21 spectrum comparison.

## Acoustic engines

- Flue: nonlinear jet excitation, fractional-delay bore and jet, acoustic loss filters, stopped/open reflection, mode-selective feedback for open pipes, attack and release, geometry-dependent radiation. Oversampling is adaptive.
- Reed: normalized nonlinear mechanical oscillator, reed gap, contact, curvature, aerodynamic excitation, coupled fractional-delay resonator and geometry-dependent radiation. Internal rate is 4x the output rate.
- Geometry: equivalent circular inlet diameter, outlet/inlet taper, approximate end correction and viscothermal wall loss. The bore model is reduced-order and not a full Webster, FEM or CFD solver. Real wind pressure, full mouth dimensions, complex chimney bores and multi-section reed resonators are not explicitly solved.
- Character voicing: seven bounded peaking biquads centred at the actual sounding frequency multiples, with a smooth fade before Nyquist. This is an empirical radiation equalizer, not measured physical radiation impedance. The nonlinear engines remain the only sound sources.

## Factory and examples

26 voice banks (18 flue, 8 reed), 128 rows each, 2,879 playable rows. Catalogue priority is practical, not a universal historical ranking. The original 26 example voices have native footage and exactly the corresponding factory parameter arrays. Additional voices use octave-shifted equal-frequency rows and three separately calibrated low extension rows. The directory `examples/voices/` now contains 31 standalone voices (26 factory and five derived ranks); `examples/stops/` contains 31 simple and 13 compound stops.

| Priority | Name | Footage | Character |
|---:|---|---|---|
| 1 | Principal | 8' | Firm, prominent H2, balanced overtones |
| 2 | Bourdon | 8' | Round, predominantly odd partials |
| 3 | Octave | 4' | Clear principal chorus reinforcement |
| 4 | Open Flute | 8' | Gentle and fundamental-dominated |
| 5 | Subbass | 16' | Dark stopped foundation |
| 6 | Super Octave | 2' | Bright principal chorus |
| 7 | Trompette | 8' | Strong low and upper partials |
| 8 | Principal Bass | 16' | Firm, broad open foundation |
| 9 | Gedackt | 8' | Stronger odd overtones than Bourdon |
| 10 | Flute 4 | 4' | Light, clear flute |
| 11 | Bombarde | 16' | Full bass reed |
| 12 | Nazard | 2 2/3' | Flute mutation with developed low partials |
| 13 | Salicional | 8' | Soft string |
| 14 | Gambe | 8' | Keen, rich low-order overtones |
| 15 | Hautbois | 8' | Nasal solo reed |
| 16 | Clairon | 4' | Bright chorus reed |
| 17 | Tierce | 1 3/5' | Soft fifth-harmonic mutation |
| 18 | Twelfth | 2 2/3' | Principal mutation |
| 19 | Cromorne | 8' | Buzzy, odd-partial solo reed |
| 20 | Basson | 16' | Restrained dark reed |
| 21 | Piccolo | 2' | Clear upper flute |
| 22 | Larigot | 1 1/3' | Light flute mutation |
| 23 | Principal 1 1/3 | 1 1/3' | Principal mixture component |
| 24 | Principal 1 | 1' | Principal mixture component |
| 25 | Vox humana | 8' | Vowel-like reed colour |
| 26 | Clarinette | 8' | Hollow, strong odd partials |

Compound stops: Fourniture III/IV, Cornet V (treble), Sesquialtera II, Salicional Celeste II, Cymbale II/III, Flute Celeste II, Mixture IV, Swell Mixture IV, Scharf IV, Rauschquinte II and Tertian II. The mixtures have independent compositions and additional high-end breaks to respect the extended MIDI pitch limits. Recipes are illustrative rather than reproductions of historical specifications. See `examples/README.md`.

## Architecture and regeneration

`organ_studio.py` is the only application entry point and coordinates explicit checkouts and transfers. `voice_editor.py`, `stop_editor.py` and `registration_editor.py` own their respective UI responsibilities; `organ_editor.py` edits the room. `ui_common.py` provides styling, scroll panels and the piano. `bank_io.py` owns bank validation; `section_stop.py` owns the stop and sections; `stop_io.py` owns immutable voice definitions, pipe assignments and gains; `organ_model.py` owns complete instrument registration and replace/import operations; `organ_layout.py` owns the room and zones. `stop_audio.py` and `zone_audio.py` handle playback and shared zone processing. DSP modules and tuning algorithms are unchanged from v20. The private internal catalogue `factory_presets.json` is not a public voice document.

```sh
python retune_factory.py --workers 4 --seed 20261129
python retune_extensions.py
python church_presets.py
python reassign_rooms.py
python export_compositions.py
python update_example_rooms.py
python test_zones.py --measure
python export_presets.py
```

`church_presets.py` writes the 40 reverb presets and calibrates their late gain on the C80 target with the native engine. `update_example_rooms.py` copies the rooms into the ten example organs and the eight compositions and calibrates their late gain on the native engine (run it on Windows after rebuilding `build/core`, and again after any change to the late reverberation), and `test_zones.py --measure` checks the presets against their targets.

`retune_factory.py` attempts calibration and independently verifies each playable row; a failed validation prevents replacement of the factory. `retuning_report.json` records per-register results, and `factory_independent_validation.json` holds per-note measurements. `python build_factory.py --workers 4` remains available for a more radical revoicing/physical calibration search, but was not run for this release. `export_presets.py` deterministically rebuilds 31 neutral voices, 44 neutral stops, both tonal libraries and ten documented organs. Run `python validate_tonal.py --workers 4` after regeneration to check all 6,740 playable style-bank rows. See [ORGAN_RESEARCH.md](ORGAN_RESEARCH.md) and `examples/README.md` for sources, actual compositions and approximations. `render_comparison.py` can render current dry character/bypass examples.

## Offline audio diagnostic

```sh
python render_organ_preview.py "examples/organs/07 Sezanne - Saint Denis.organ.json" diagnostic.wav --division great --all-stops --notes 60 64 67 72
```

This produces the exact stereo rendering path without a hardware output stream. It keeps the original gain, reports the preclip peak, and includes a two-second tail. A clean WAV alongside interrupted realtime playback points toward a scheduling/device issue rather than the stored voice banks (but is not a definitive diagnosis).

## Regression tests

```sh
python run_regression.py --gui
python test_full_registrations.py
python test_continuity.py --workers 4 --seed 15485867
```

The first command runs the 17 current regression suites with Tkinter tests (Linux headless: prefix with `xvfb-run -a`). The second repeats the full-division clipping test included in the runner; the third is an optional additional independent full-range validation and writes a new per-note report. The delivered 2,879-note report was produced by `retune_factory.py`, not by that additional command. See `TEST_RESULTS.txt` and `AUDIT.md` for the actual results. Exact audio identity against v20 is not expected because tuning offsets were deliberately changed; the pipe DSP and VibeVerb code are byte-identical; the single-row tuning routine was extracted without changing its algorithm.

Limitations: no actual organ recording comparison, no human listening panel, no live sound card, no Windows DPI verification, no worst-case realtime CPU guarantee. Preview is monophonic; polyphonic MIDI, simultaneous independent manuals, physical pedalboard input, couplers and swell-box transmission remain future work. The rectangular VibeVerb model does not resolve actual nave/aisle coupling. One FDN per zone approximates a common acoustic space but does not couple energy between zones. The voice preview and stop/organ previews retain separate audio processing states; only the active tab uses an output stream. Compact layouts rely on scrolling; not every control can be visible simultaneously. No backward compatibility is provided.
