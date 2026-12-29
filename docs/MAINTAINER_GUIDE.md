# VibeOrgan maintainer guide

This is the current source map, following the native Python migration and the maintainability refactor. The earlier audits remain historical evidence, not the current architecture specification. Read this guide and `AGENTS.md` before modifying the engine.

## Design principles

- One production physical DSP implementation in C++17; plugins and Python share `organ_core`.
- JSON document models are separate from compiled, runtime DSP state.
- Preparation and validation happen outside the audio callback. Never perform file I/O, allocation, thread creation or instrument compilation inside C++ rendering.
- Keep audio and GUI responsibilities separate. Native handles belong to one serialized caller at a time; the Python GUI communicates using commands/snapshots and queues.
- Preserve the shared late reverberation, source clock and per-pipe state. Do not duplicate the physical simulation to implement UI functionality.
- The Linux port keeps its own copy of the engine in `sources/linux/core/engine/src`. Make every engine change in both trees; only `NativeApi.h` differs on purpose.
- The Python synthesis (`python/`) mirrors every native pipe feature (since 0.6.4), except the coupled late networks, the stereo image sources and the expression pedal. A native DSP change is complete only when its Python port is updated and `test_python_synthesis.py` passes.
- Use English identifiers and comments; describe units and invariants, not obvious syntax. Prefer small named operations and explicit inputs over large anonymous closures or new inheritance layers.

## Native code map

| File | Responsibility |
| --- | --- |
| `sources/windows/VibeOrganPlugins/src/OrganEngine.h` | Public engine API, no private DSP state. |
| `sources/windows/VibeOrganPlugins/src/OrganEngineState.h` | Private PImpl shared by the engine translation units. |
| `sources/windows/VibeOrganPlugins/src/OrganEngine.cpp` | Lifetime, validated compiled-bank reading, allocation and preparation. |
| `sources/windows/VibeOrganPlugins/src/OrganEngineControls.cpp` | Physical key ownership, routing, stops, couplers, tuning, gain, stereo, wind load and reset. |
| `sources/windows/VibeOrganPlugins/src/OrganEngineRender.cpp` | Source clocks, wind stepping, pipe/block mixing, worker reduction, room rendering and output conversion. |
| `sources/windows/VibeOrganPlugins/src/OrganDocument.cpp` | Instrument graph: divisions, compass, stops, zones, registration and serialization order. |
| `sources/windows/VibeOrganPlugins/src/OrganDocumentInternal.h` | Private compiler interfaces, validated voice view and shared writer. |
| `sources/windows/VibeOrganPlugins/src/OrganDocumentValidation.cpp` | Common type, range and identifier validation, name serialization. |
| `sources/windows/VibeOrganPlugins/src/PipeCompiler.cpp` | Offline preparation of physical pipe coefficients. Both standalone voice compilation and organ compilation use this path. |
| `sources/windows/VibeOrganPlugins/src/RoomCompiler.cpp` | Image-source paths and room parameters. |
| `sources/windows/VibeOrganPlugins/src/OrganSchema.h`, `sources/windows/VibeOrganPlugins/src/dsp/NativeParameters.h` | JSON parameter bounds and native coefficient order. |
| `sources/windows/VibeOrganPlugins/src/ResonatorImpedance.h` | Air constants and the characteristic impedance Zc = rho c / S of a flue resonator, prepared by `PipeCompiler.cpp` (`compileResonator`). See `docs/jet_drive/05_RESONATOR_IMPEDANCE.md`. Jet-drive flues use the impedance coupling (mouth radiation impedance in the mouth junction, jet record flag 2); the legacy coupling stays selectable for A/B tests only (`organ::setJetCoupling`, `VIBEORGAN_JET_COUPLING=legacy`). See `docs/jet_drive/06_IMPEDANCE_COUPLING.md`, `docs/jet_drive/07_GEOMETRY.md`, `tests/jet_coupling_ab.cpp` and the study scripts in `python/tests/jet_*.py`. |
| `sources/windows/VibeOrganPlugins/src/dsp/PipeModel.h` | Hot individual Flue/Reed simulation and release; inline for optimization. |
| `sources/windows/VibeOrganPlugins/src/dsp/DspPrimitives.h` | Fractional delays, filters and envelopes. |
| `sources/windows/VibeOrganPlugins/src/dsp/RoomAcoustics.h` | Direct sound and image sources of each zone, from both ends of its windchest to both microphones. |
| `sources/windows/VibeOrganPlugins/src/reverb/` | Shared late reverberation: one 32-line FDN, or two for coupled volumes (`LateReverb.*`, `FeedbackDelayNetwork.*`), with its own input vectors per zone and an early diffuse field (velvet noise filling `earlyFieldShare` = 35 % of the energy the networks have not built yet), band filters, air absorption and the decays of the retired SDN spaces (`LegacySpaces.h`, mirrored in `python/legacy_spaces.py`). See `REVERB_IMPLEMENTATION.md`. |
| `sources/windows/VibeOrganPlugins/src/PitchResampler.h`, `OutputRateConverter.h` | Source clock and host output conversion. |
| `sources/windows/VibeOrganPlugins/src/RenderWorkers.h` | Optional persistent worker pool (at most 8 threads, the audio caller included). `mixSegments` mixes every pitch group, and the room of the previous tile, in one dispatch; it uses the workers from 48 sounding pipes in all, and splits a pitch group only from 48 pipes and 32 frames. VPO and Studio (Threads field and new MIDI projects) use `Engine::defaultWorkerCount()`: half the logical processors, 1 to 8 (VPO: unless the session sets `render_threads`); the plug-ins use 2 threads (1 on a dual-core processor) unless `VIBEORGAN_RT_THREADS` is 1 to 8. Python `NativeEngine` keeps 1 thread unless `VIBEORGAN_RT_THREADS` is set. Wind, pitch conversion and mixdown stay on the audio thread; the room runs as a job of the dispatch, in tile order and without added latency. |
| `sources/windows/VibeOrganPlugins/src/dsp/WindSupply.h`, `dsp/Tremulant.h` | Wind supply: first-order regulator or physical bellows (`Bellows`: weighted plate, curtain valve, trunk, windchest), and the tremulant. See `docs/upgrade/WIND_SUPPLY_MODEL.md`. |
| `sources/windows/VibeOrganPlugins/src/NativeApi.h`, `NativeApi.cpp` | C ABI 4 and opaque engine/pipe handles (ABI 4 adds the jet-drive analysis probe, `vo_pipe_render_probe` and `vo_pipe_jet_coefficients`). |
| `sources/windows/VibeOrganPlugins/VibeOrgan.cpp`, `sources/windows/VibeOrganPlugins/ui/` | iPlug2 host integration and native console, not physical DSP. |
| `sources/windows/VibeOrganStudio/` | Studio Native (Tcl/Tk, PortAudio); see `sources/windows/VibeOrganStudio/README.md`. |
| `sources/windows/VibeOrganVPO/` | VPO console, MIDI and audio host on `organ_core`; see `sources/windows/VibeOrganVPO/CLAUDE.md` and `sources/windows/VibeOrganVPO/ARCHITECTURE.md`. WAV recording of the final mix: `Audio/WavRecorder.*`. |

### Call flow

```text
.organ.json -> compileDocument -> validated graph / PipeCompiler / RoomCompiler
    -> compiled internal bank -> Engine::load -> prepared private state
MIDI -> Engine controls -> held keys -> active physical pipes
    -> renderInternal -> fillWind (reservoirs, output clock) -> fillPitchWind (source clocks)
    -> mixSegments -> mixPipe -> Pipe::render -> pitch conversion
    -> image sources -> shared late reverberation (per-zone inputs, early diffuse field)
    -> gain -> output-rate conversion
```

The private bank format is a positional stream (currently `ORGAN_NATIVE_8`, which adds the late network and the image sources of both ends of each chest; its wind flag is 2 when a reservoir has physical bellows; versions 1 to 7 still load). Any change in its write order must be coordinated with `Pipe::read`, the room reader and `Engine::load`, not merely the JSON schema. The compiler comparison tool detects any byte change in the supplied banks.

### Audio invariants

- Internal synthesis and acoustic clock nominally run at 48 kHz. A source clock can be resampled for pitch/temperament. Physical parameters are not silently retuned.
- Every active pipe has exactly one worker per dispatch. Accumulate in worker-local scratch, then reduce in a fixed order; never add a shared mutable audio accumulator to worker loops.
- Direct-held and MIDI-held counters remain independent. Couplers must not duplicate a physical pipe. Tail state persists until release completes.
- The wind reservoirs tick once per output-clock frame in `fillWind` and write a 1024-sample pressure history (`reservoirHistory`). With another pitch or temperament, each source clock reads that history in `fillPitchWind` instead of running its own reservoirs, so a reservoir has a single pressure whatever the clock that reads it. Wind is never stepped per pipe. The shared late field is rendered after per-zone mixing.
- Do not conflate algorithmic latency with acoustic propagation delay. Retain the existing DAW compensation policy.

## Python code map

| File | Responsibility |
| --- | --- |
| `vibeorgan_studio.py` | Studio window, editor navigation and transfers. |
| `voice_editor.py` | Voice controls, selection, transport orchestration, calibration messages. |
| `voice_library.py` | Mutable voice banks, independent factory/saved snapshots, imports and dirty tracking; no Tk. |
| `voice_scope.py` | Pitch consistency check, waveform trigger and canvas drawing. |
| `stop_editor.py`, `registration_editor.py`, `organ_editor.py` | Stop, registration and acoustics/division UI. |
| `registration_dialogs.py` | Tk forms for direct couplers, preview audio and tuning, and wind supply (with its Bellows column). |
| `wind_supply.py` | Validation of the `wind_supply` document field and bellows geometry (`scaled_bellows`). |
| `offline_parallel.py` | Optional thread pool for offline MIDI rendering (`workers` of `midi_render.render`); never used in an audio callback. |
| `audio_controller.py` | Shared PortAudio stream lifecycle. |
| `stop_audio.py` | Preview command publication, callback dispatch, gain and peak metering. |
| `native_engine.py` | Stable high-level import facade. |
| `native_abi.py` | ctypes signatures, shared-library discovery, error decoding and idempotent native handle ownership. |
| `native_organ.py` | Compiled instrument handle, metadata, native block rendering. |
| `native_pipe.py` | Single-pipe handle and calibrated-rate block rendering. |
| `native_monitor.py` | Native external-source/voice mixer and room monitoring. |
| `native_offline.py` | MIDI note ownership and automation adaptation to the engine. |
| `midi_score.py`, `midi_render.py` | MIDI documents, event scheduling and export. |
| `midi_editor_ui.py`, `piano_roll.py` | Sequencer window and independent note/automation editing widget. |
| `bank_io.py`, `stop_io.py`, `section_stop.py`, `organ_model.py`, `organ_layout.py` | Instrument document models and validation. |
| `native_calibration.py`, `calibration_worker.py`, `pitch_estimator.py` | Calibration and analysis; workers must not retain Tk widgets. |
| `flue_dsp.py`, `organ_reed_numba.py`, `vibeverb_dsp.py` | Python/Numba reference DSP, not production authority. The late reverberation is one modulated FDN. |
| `jet_drive.py`, `pipe_runtime.py`, `division_wind.py` | Python ports of the jet drive, of the pipe wind and release envelope (`PipeModel.h`), and of `Tremulant.h` and `WindSupply.h` (including `bellows_block` and the shared-clock `WindHistory`). Change them with the C++ code: `test_python_synthesis.py` compares both engines with the same seeds. |

Paths in this table are under `python/`. Import native adapters through `native_engine` unless working inside the binding implementation. Do not add a new independent physical synthesis implementation to the Python editor.

### Registration settings and the acoustic map

The registration dialogs initialize their fields from the current organ or preview settings. Apply reads the form, validates audio output, tuning or wind settings where applicable, then calls the controller. Cancel closes the dialog. Keep document writes, dirty tracking and transport changes in `OrganBuilder` in `registration_editor.py`. Coupler routes are ordered as (played division, sounding division), and wind reservoir numbers shown in the form start at one while the document indices start at zero.

In the C++ Studio, `sources/windows/VibeOrganStudio/ui/editors.tcl` draws the acoustic map from the zone fields exposed by the C++ bridge. Keep the table in document order so that a selected row identifies the correct zone when passing a JSON pointer to `fields_apply`. Both rendering and click handling use `zoneMapGeometry`. Zone positions use metres, while the microphone fields are fractions of room width and depth. The bridge applies document mutations and validation.

## Where to make common changes

| Change | Start here | Relevant regression |
| --- | --- | --- |
| Sound of one pipe | `PipeCompiler.cpp`, `dsp/PipeModel.h` | `test_native_migration.py`, tuning audits |
| Pipe character (wind, tremulant, formant, chiff) | `OrganDocumentInternal.h` (`pipeCharacter`), `PipeCompiler.cpp`, `dsp/PipeModel.h`, `python/pipe_character.py` | CTest `voice_character_regression`, `test_pipe_character.py`; see `PIPE_CHARACTER.md` |
| Jet-drive flue model and family voicing | `PipeCompiler.cpp` (`jetDrive`, physical bore loss), `dsp/PipeModel.h` (`Pipe::jetFlue`), `python/pipe_character.py` (`JET_FAMILIES`, `JET_ENABLED`), `python/jet_drive_trims.py` (residual H2–H8 trims; run before regenerating the examples) | CTest `jet_drive_regression`, `voice_character_regression`; `test_jet_drive.py`, `test_jet_drive_voicing.py`, `python jet_drive_voicing.py` (every played key); see `docs/jet_drive/04_VOICING.md`. Performance: `organ_jet_benchmark` (`tests/benchmark_jet_drive.cpp`; modes `engine`, `pipe`, `release`, `memory`) compares both models in one binary; the foot takes long steps only while the wind envelope holds and the pressure is still, and a jet pipe's release window follows its free ring-down to −60 dB, at most 0.6 s past the envelope, then a 150 ms fade. See `docs/jet_drive/BENCHMARK_RESULTS.md` |
| Chiff of the jet (mouth tone) | `PipeCompiler.cpp` (`mouthTone`, `mouthSpread`: length factor, fixed defect of each pipe), `dsp/PipeModel.h` (`Pipe::jetFlue`, `toneWindow`: turbulence, swell and fade), `python/jet_drive.py`. Jet record flags 5 and 6 carry the irregular tone; 3 and 4 are the regular tone of 0.7.5, still read. Levels of the examples: `python/mouth_tone.py` (`--levels` before an engine change, `--match` after it, `--soften` for a softer treble), then `python/pipe_character.py` | CTest `jet_drive_regression`; `test_jet_drive_voicing.py`, `test_python_synthesis.py`, `python mouth_tone.py --check`; see `ATTACK_TRANSIENTS.md` |
| Speed of the flue attack | `python/pipe_character.py` (`JET_SPEECH`: `jet_growth`, and `jet_growth_slope` for the bass, applied in `PipeCompiler.cpp` `jetDrive`), then `python/attack_speed.py apply` (keeps the held H1–H8 and level: trims and `outputLevel` of the sources) and regenerate the examples. Run `attack_speed.py revert` before `compass_spectrum.py revert` or `jet_drive_trims.py fit` | CTest `jet_drive_regression`; `test_jet_drive_voicing.py`, `test_generic_organs.py`; see `FLUE_ATTACK_SPEED.md` |
| Timbre along the compass (flues and reeds) | `python/compass_spectrum.py` (`SCALES`, `REED_CUTOFF`): H2–H8 trims and `outputLevel` of the sources. Run `revert` before any tool that refits the sources (`jet_drive_trims.py fit`, `string_voicing.py`), then `apply`, then regenerate the examples | `test_character.py`, `test_generic_organs.py`; see `COMPASS_SPECTRUM.md` |
| Timbre of the Hautbois | `python/character_profiles.py` (`PROFILES['Hautbois']`, H2–H8 at C4), then `python/oboe_voicing.py` and `export_presets.py`; keep the tuned `reedOffset` of the example organs | `test_character.py`, `test_tonal_styles.py`, `test_generic_organs.py`; see `OBOE_VOICING.md` |
| Classical and Romantic styles | `python/tonal_styles.py` (`PROFILES`, `SPEECH`, `voiced_speech`, `uses_jet`), `python/pipe_character.py` (`offset_trims`). A jet-drive voice keeps `pressure` (its held pressure); the original loop keeps `pressure` × `windSustain`. Style profiles are solved on the compiled H2–H8 response. A styled jet voice keeps the perceived level change its style had on the original loop (`python/style_levels.py`, table `style_levels.json`; `reference` is measured once from commit `f26283b`, `fit` again after any change of the base voices or styles). After a change: `style_levels.py fit`, `export_presets.py`, `export_compositions.py`, `pipe_character.py`, `revoice_flues.py table`, the three again, then `tune_catalogue.py --update` (0 corrections, 0 failures), then `reed_levels.py fit` and `export_presets.py` (reed level and compass slope above the principals, `docs/REED_LEVELS.md`). Run `jet_drive_trims.py fit` first after a change of the jet-drive voices or of the compass tilt (`docs/FLUE_COMPASS_VOICING.md`) | `test_tonal_styles.py` (jet voices rendered natively with their character; the Python reference engine has only the original loop), `test_jet_instability.py`, `test_catalogue.py`; see `docs/jet_drive/JET_DRIVE_REPORT.md` § 6.5 |
| Example organs (dispositions, levels, reed speech) | `python/generic_organs.py`, `python/reed_levels.py`; see `docs/GENERIC_ORGANS.md` | `test_generic_organs.py`, `test_full_registrations.py`, `vibeorgan_vpo_ui` |
| Registration or coupler | `OrganEngineControls.cpp`, `organ_model.py` | CTest `organ_console_regression`, Python offline integration |
| Wind supply and bellows | `dsp/WindSupply.h`, `OrganEngineRender.cpp` (`fillWind`, `fillPitchWind`), `python/division_wind.py`, `python/wind_supply.py`; example capacities in `python/generic_organs.py` (`WIND_CAPACITY`, `generic_organs.py measure-wind`) | CTest `organ_upgrade_regression`, `test_python_synthesis.py` (`test_bellows`, `test_reservoirs`); see `docs/upgrade/WIND_SUPPLY_MODEL.md` |
| VPO WAV recording | `sources/windows/VibeOrganVPO/Audio/WavRecorder.*`, tap in `VpoEngineBridge::render`; same files under `sources/linux/core/vpo` | CTest `vibeorgan_vpo_recording` |
| Performance | `OrganEngineRender.cpp`, `RenderWorkers.h` | `organ_stereo_benchmark`, `organ_upgrade_regression`, `vibeorgan_vpo_benchmark --threads N` |
| Acoustics | `RoomCompiler.cpp`, `dsp/RoomAcoustics.h` | `render_tile_regression`, native monitor comparison |
| Late reverberation (networks, zone inputs, early diffuse field) | `reverb/LateReverb.*`, `reverb/FeedbackDelayNetwork.h`, in both trees; see `REVERB_IMPLEMENTATION.md` | CTest `reverb_regression`; then, on Windows, rebuild `build/core` and run `python python/update_example_rooms.py` to put the example organs back on their C80 target, and `test_generic_organs.py` |
| Python binding | `NativeApi.h/.cpp`, `native_abi.py` | `test_native_migration.py`, `test_maintenance_refactor.py` |
| Voice library | `voice_library.py`, `bank_io.py` | `test_maintenance_refactor.py`, GUI bridge test |
| Piano roll | `piano_roll.py`, `midi_score.py` | `gui_smoke.py`, `test_offline.py` |

## Reproducible validation

From the root (PowerShell or shell, adjust environment variable syntax):

```sh
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
python -m pip install -r python/requirements.txt
```

From `python/`, set `ORGAN_TEST_FILE` to an existing instrument and, if necessary, set `VIBEORGAN_NATIVE_LIBRARY` to the freshly built library. `pytest` is a development dependency.

```sh
python -m pytest -q tests/test_native_migration.py tests/test_offline.py \
    tests/test_preview_start.py tests/test_calibration_worker.py \
    tests/test_pipe_stereo.py tests/test_pitch_resampler.py tests/test_fast_tanh.py \
    tests/test_maintenance_refactor.py
```

From the root, `python python/test_python_synthesis.py` compares the Python synthesis with the native engine (same seeds). It is also part of `run_regression.py`.

`python run_regression.py --gui` also runs `tests/gui_smoke.py` and `tests/test_bridge.py`. Both check that the MIDI Offline and piano roll windows fit the screen; on Linux, run them under Xvfb (`-screen 0 800x600x24`) or on a real display. On Windows, validate the actual audio device and all three iPlug2 targets in addition to the core: `ctest --test-dir build/release -C Release` (core and VPO), `ctest --test-dir build/studio -C Release` (Studio Native), and `build/hosts/clap_test_host.exe` / `vst3_test_host.exe` with a bank compiled by `organ_compile_test.exe`. Studio and VPO use the PortAudio DLL of `dependencies/local` (built with ASIO, see its README).

For behavior-preserving refactors, retain a build of the preceding revision and run from the root:

```sh
python python/tests/compare_native_refactor.py --before /path/to/old-build --after /path/to/new-build
```

This compares all supplied compiled organ banks by SHA-256, then renders reproducible representative pipe, organ and room signals with both libraries. Use the same compiler/toolchain when demanding bit-for-bit identity. The comparison is not a replacement for exhaustive tuning scans when DSP algorithms change.

## Release checklist

A release moves the plug-ins, standalone, Studio Native, VPO and the Linux packages to the same version. The file schema version is independent and does not change.

1. Set the version in:
   - `sources/windows/VibeOrganPlugins/config.h`: `PLUG_VERSION_HEX` and `PLUG_VERSION_STR`;
   - `sources/windows/VibeOrganPlugins/CMakeLists.txt`: `project(... VERSION ...)`;
   - `sources/windows/VibeOrganPlugins/resources/main.rc`: `FILEVERSION`, `PRODUCTVERSION` and their strings. This file is generated locally and ignored by Git; update it by hand on the release machine;
   - the three `.iss` files: `AppVersion`;
   - `sources/linux/CMakeLists.txt`: `project(... VERSION ...)`;
   - `sources/linux/packaging/changelog.in`: a new entry at the top. Its header keeps `@PROJECT_VERSION@`, and the header of the previous entry gets that version written out, for example `@PACKAGE_NAME@ (0.6.0)`;
   - the Python window titles in `midi_editor_ui.py`, `vibeorgan_midi_offline.py` and `vibeorgan_studio.py`;
   - the release links in `README.md`, `docs/README.md`, `docs/README.en.md`, `examples/README.md`, `python/README.md`, `sources/windows/VibeOrganPlugins/README.md`, `sources/windows/VibeOrganStudio/README.md`, `sources/windows/VibeOrganVPO/README.md` and `sources/windows/VibeOrganVPO/docs/README.md`, and the package names in `README.md` and `sources/linux/README.md`.
2. From a Visual Studio x64 developer prompt, delete and configure again `build/release` and `build/vpo` (options in the root `README.md`, section "Build folders"), then build `build/core`, `build/studio` and `build/hosts`.
3. Run the core, release, VPO and Studio CTest suites, `vibeorgan_vpo_ui`, both plug-in test hosts with a bank compiled by `organ_compile_test.exe`, and `python run_regression.py --gui`. Check that the test hosts report the new version.
4. Build and test Linux in WSL Debian 13, from `/mnt/c/.../VibeOrgan` (see `sources/linux/README.md`):
   - `cmake -S sources/linux -B build/linux-release -G Ninja`, `cmake --build build/linux-release`, then `ctest --test-dir build/linux-release --output-on-failure`;
   - run `ctest` while no Windows build is running: `vibeorgan_vpo_ui` fails under load;
   - keep `VIBEORGAN_DEB_MAINTAINER` in the CMake cache, as in the previous release.
5. Build the Debian packages in a folder of the Linux file system, not under `/mnt/c`:
   - `rm -rf ~/vibeorgan-packages`, then `cpack --config build/linux-release/CPackConfig.cmake -B ~/vibeorgan-packages`;
   - `lintian ~/vibeorgan-packages/*.deb`: only the known maintainer-contact errors (`malformed-contact`, `bogus-mail-host-in-debian-changelog`) and the missing manual pages are expected;
   - check that `dpkg -c ~/vibeorgan-packages/vibeorgan-vpo_<version>_amd64.deb` lists every example organ of `examples/organs`;
   - copy `vibeorgan-vpo_<version>_amd64.deb` and `vibeorgan-studio_<version>_amd64.deb` to the release folder (for example `build/release-<version>`).
6. Stage VPO with `cmake --install build/vpo --config Release --component VibeOrganVPO --prefix build/stage/vpo`, then run ISCC on the three `.iss` files. The installers go to `build/installer`; copy them to the release folder.
7. Write `SHA256SUMS.txt` for the three installers and the two packages, in the two-space text format (`<hash>  <file>`), not the `*<file>` binary format that Git Bash's `sha256sum` writes on Windows.
8. Write the bilingual English/French release notes in `docs/releases/<version>.md` (model: the previous file of that folder). Record the release in `sources/windows/VibeOrganVPO/PROGRESS.md` and `sources/windows/VibeOrganVPO/TEST_REPORT.md` (Windows and Linux checks), then commit everything and push.
9. Create the GitHub release from `main` with `gh release create v<version> --target main --notes-file docs/releases/<version>.md`, the three installers, the two Debian packages and `SHA256SUMS.txt`. Download the assets again into an empty folder and check them with `sha256sum -c SHA256SUMS.txt`. If the notes change later, edit `docs/releases/<version>.md`, commit it, and publish it again with `gh release edit v<version> --notes-file docs/releases/<version>.md`, so the file and the GitHub release stay identical. The files leave out the banner of step 10, and `docs/releases/README.md` lists every release with its date.
10. Put one banner at the top of every older release: `> **Superseded by [VibeOrgan <version>](<url>).** · **Remplacée par [VibeOrgan <version>](<url>).**`, replacing the previous banner.

Do not test the installers with a silent install on a machine that has VibeOrgan installed: they first uninstall the existing installation of the same product.

## Remaining technical debt

The large editor controllers and native console remain candidates for smaller explicit view/controller components. The legacy Python reference engine, positional native bank format, optional realtime worker synchronization and UI-side audio allocations still require attention. Avoid deleting reference code or replacing the native ABI merely to reduce line count. Keep the tests as the authority for safe changes. See `upgrade/MAINTAINABILITY_REPORT.md` for this refactor's results and unverified areas.
