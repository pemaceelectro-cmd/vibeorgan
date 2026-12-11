# VibeOrgan maintainer guide

This is the current source map, following the native Python migration and the maintainability refactor. The earlier audits remain historical evidence, not the current architecture specification. Read this guide and `AGENTS.md` before modifying the engine.

## Design principles

- One production physical DSP implementation in C++17; plugins and Python share `organ_core`.
- JSON document models are separate from compiled, runtime DSP state.
- Preparation and validation happen outside the audio callback. Never perform file I/O, allocation, thread creation or instrument compilation inside C++ rendering.
- Keep audio and GUI responsibilities separate. Native handles belong to one serialized caller at a time; the Python GUI communicates using commands/snapshots and queues.
- Preserve the shared late FDN, source clock and per-pipe state. Do not duplicate the physical simulation to implement UI functionality.
- Use English identifiers and comments; describe units and invariants, not obvious syntax. Prefer small named operations and explicit inputs over large anonymous closures or new inheritance layers.

## Native code map

| File | Responsibility |
| --- | --- |
| `VibeOrganPlugins/src/OrganEngine.h` | Public engine API, no private DSP state. |
| `VibeOrganPlugins/src/OrganEngineState.h` | Private PImpl shared by the engine translation units. |
| `VibeOrganPlugins/src/OrganEngine.cpp` | Lifetime, validated compiled-bank reading, allocation and preparation. |
| `VibeOrganPlugins/src/OrganEngineControls.cpp` | Physical key ownership, routing, stops, couplers, tuning, gain, stereo, wind load and reset. |
| `VibeOrganPlugins/src/OrganEngineRender.cpp` | Source clocks, wind stepping, pipe/block mixing, worker reduction, room rendering and output conversion. |
| `VibeOrganPlugins/src/OrganDocument.cpp` | Instrument graph: divisions, compass, stops, zones, registration and serialization order. |
| `VibeOrganPlugins/src/OrganDocumentInternal.h` | Private compiler interfaces, validated voice view and shared writer. |
| `VibeOrganPlugins/src/OrganDocumentValidation.cpp` | Common type, range and identifier validation, name serialization. |
| `VibeOrganPlugins/src/PipeCompiler.cpp` | Offline preparation of physical pipe coefficients. Both standalone voice compilation and organ compilation use this path. |
| `VibeOrganPlugins/src/RoomCompiler.cpp` | Image-source paths and room parameters. |
| `VibeOrganPlugins/src/OrganSchema.h`, `VibeOrganPlugins/src/dsp/NativeParameters.h` | JSON parameter bounds and native coefficient order. |
| `VibeOrganPlugins/src/dsp/PipeModel.h` | Hot individual Flue/Reed simulation and release; inline for optimization. |
| `VibeOrganPlugins/src/dsp/DspPrimitives.h` | Fractional delays, filters and envelopes. |
| `VibeOrganPlugins/src/dsp/RoomAcoustics.h` | Early paths, input all-pass diffusers and shared eight-band late field (see `SHARED_FDN.md`). |
| `VibeOrganPlugins/src/PitchResampler.h`, `OutputRateConverter.h` | Source clock and host output conversion. |
| `VibeOrganPlugins/src/RenderWorkers.h` | Optional persistent worker pool; caller participates. |
| `VibeOrganPlugins/src/NativeApi.h`, `NativeApi.cpp` | Stable C ABI 2 and opaque engine/pipe handles. |
| `VibeOrganPlugins/VibeOrgan.cpp`, `VibeOrganPlugins/ui/` | iPlug2 host integration and native console, not physical DSP. |
| `VibeOrganStudio/` | Studio Native (Tcl/Tk, PortAudio); see `VibeOrganStudio/README.md`. |
| `VibeOrganVPO/` | VPO console, MIDI and audio host on `organ_core`; see `VibeOrganVPO/CLAUDE.md` and `VibeOrganVPO/ARCHITECTURE.md`. |

### Call flow

```text
.organ.json -> compileDocument -> validated graph / PipeCompiler / RoomCompiler
    -> compiled internal bank -> Engine::load -> prepared private state
MIDI -> Engine controls -> held keys -> active physical pipes
    -> renderInternal -> fillWind -> mixGroup -> mixPipe -> pitch conversion
    -> early paths -> shared late FDN -> gain -> output-rate conversion
```

The private bank format is a positional stream (currently `ORGAN_NATIVE_5`, which adds per-pipe character; versions 1 to 4 still load). Any change in its write order must be coordinated with `Pipe::read`, the room reader and `Engine::load`, not merely the JSON schema. The compiler comparison tool detects any byte change in the supplied banks.

### Audio invariants

- Internal synthesis and acoustic clock nominally run at 48 kHz. A source clock can be resampled for pitch/temperament. Physical parameters are not silently retuned.
- Every active pipe has exactly one worker per dispatch. Accumulate in worker-local scratch, then reduce in a fixed order; never add a shared mutable audio accumulator to worker loops.
- Direct-held and MIDI-held counters remain independent. Couplers must not duplicate a physical pipe. Tail state persists until release completes.
- Wind pressure is stepped once per relevant clock frame, not once per pipe. The shared late FDN is rendered after per-zone mixing.
- Do not conflate algorithmic latency with acoustic propagation delay. Retain the existing DAW compensation policy.

## Python code map

| File | Responsibility |
| --- | --- |
| `vibeorgan_studio.py` | Studio window, editor navigation and transfers. |
| `voice_editor.py` | Voice controls, selection, transport orchestration, calibration messages. |
| `voice_library.py` | Mutable voice banks, independent factory/saved snapshots, imports and dirty tracking; no Tk. |
| `voice_scope.py` | Pitch consistency check, waveform trigger and canvas drawing. |
| `stop_editor.py`, `registration_editor.py`, `organ_editor.py` | Stop, registration and acoustics/division UI. |
| `registration_dialogs.py` | Tk forms for direct couplers, preview audio and tuning, and wind supply. |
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
| `flue_dsp.py`, `organ_reed_numba.py`, `vibeverb_dsp.py` | Historical Python/Numba reference DSP, not production authority. |

Paths in this table are under `python/`. Import native adapters through `native_engine` unless working inside the binding implementation. Do not add a new independent physical synthesis implementation to the Python editor.

### Registration settings and the acoustic map

The registration dialogs initialize their fields from the current organ or preview settings. Apply reads the form, validates audio output, tuning or wind settings where applicable, then calls the controller. Cancel closes the dialog. Keep document writes, dirty tracking and transport changes in `OrganBuilder` in `registration_editor.py`. Coupler routes are ordered as (played division, sounding division), and wind reservoir numbers shown in the form start at one while the document indices start at zero.

In the C++ Studio, `VibeOrganStudio/ui/editors.tcl` draws the acoustic map from the zone fields exposed by the C++ bridge. Keep the table in document order so that a selected row identifies the correct zone when passing a JSON pointer to `fields_apply`. Both rendering and click handling use `zoneMapGeometry`. Zone positions use metres, while the microphone fields are fractions of room width and depth. The bridge applies document mutations and validation.

## Where to make common changes

| Change | Start here | Relevant regression |
| --- | --- | --- |
| Sound of one pipe | `PipeCompiler.cpp`, `dsp/PipeModel.h` | `test_native_migration.py`, tuning audits |
| Pipe character (wind, tremulant, formant, chiff) | `OrganDocumentInternal.h` (`pipeCharacter`), `PipeCompiler.cpp`, `dsp/PipeModel.h`, `python/pipe_character.py` | CTest `voice_character_regression`, `test_pipe_character.py`; see `PIPE_CHARACTER.md` |
| Registration or coupler | `OrganEngineControls.cpp`, `organ_model.py` | CTest `organ_console_regression`, Python offline integration |
| Performance | `OrganEngineRender.cpp`, `RenderWorkers.h` | `organ_stereo_benchmark`, `organ_upgrade_regression` |
| Acoustics | `RoomCompiler.cpp`, `dsp/RoomAcoustics.h` | `render_tile_regression`, native monitor comparison |
| Python binding | `NativeApi.h/.cpp`, `native_abi.py` | `test_native_migration.py`, `test_maintenance_refactor.py` |
| Voice library | `voice_library.py`, `bank_io.py` | `test_maintenance_refactor.py`, GUI bridge test |
| Piano roll | `piano_roll.py`, `midi_score.py` | `gui_smoke.py`, `test_offline.py` |

## Reproducible validation

From the root (PowerShell or shell, adjust environment variable syntax):

```sh
cmake -S VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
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

`python run_regression.py --gui` also runs `tests/gui_smoke.py` and `tests/test_bridge.py`. Both check that the MIDI Offline and piano roll windows fit the screen; on Linux, run them under Xvfb (`-screen 0 800x600x24`) or on a real display. On Windows, validate the actual audio device and all three iPlug2 targets in addition to the core: `ctest --test-dir build/release -C Release` (core and VPO), `ctest --test-dir build/studio -C Release` (Studio Native), and `build/hosts/clap_test_host.exe` / `vst3_test_host.exe` with a bank compiled by `organ_compile_test.exe`. Studio and VPO use the PortAudio DLL of `dependencies/local` (built with ASIO, see its README).

For behavior-preserving refactors, retain a build of the preceding revision and run from the root:

```sh
python python/tests/compare_native_refactor.py --before /path/to/old-build --after /path/to/new-build
```

This compares all supplied compiled organ banks by SHA-256, then renders reproducible representative pipe, organ and room signals with both libraries. Use the same compiler/toolchain when demanding bit-for-bit identity. The comparison is not a replacement for exhaustive tuning scans when DSP algorithms change.

## Release checklist

A release moves the plug-ins, standalone, Studio Native and VPO to the same version. The file schema version is independent and does not change.

1. Set the version in:
   - `VibeOrganPlugins/config.h`: `PLUG_VERSION_HEX` and `PLUG_VERSION_STR`;
   - `VibeOrganPlugins/CMakeLists.txt`: `project(... VERSION ...)`;
   - `VibeOrganPlugins/resources/main.rc`: `FILEVERSION`, `PRODUCTVERSION` and their strings. This file is generated locally and ignored by Git; update it by hand on the release machine;
   - the three `.iss` files: `AppVersion`;
   - the Python window titles in `midi_editor_ui.py`, `vibeorgan_midi_offline.py` and `vibeorgan_studio.py`;
   - the release links in `README.md`, `docs/README.md`, `docs/README.en.md`, `examples/README.md`, `python/README.md`, `VibeOrganPlugins/README.md`, `VibeOrganStudio/README.md`, `VibeOrganVPO/README.md` and `VibeOrganVPO/docs/README.md`.
2. From a Visual Studio x64 developer prompt, delete and configure again `build/release` and `build/vpo` (options in the root `README.md`, section "Build folders"), then build `build/core`, `build/studio` and `build/hosts`.
3. Run the core, release, VPO and Studio CTest suites, `vibeorgan_vpo_ui`, both plug-in test hosts with a bank compiled by `organ_compile_test.exe`, and `python run_regression.py --gui`. Check that the test hosts report the new version.
4. Stage VPO with `cmake --install build/vpo --config Release --component VibeOrganVPO --prefix build/stage/vpo`, then run ISCC on the three `.iss` files. The installers go to `build/installer`.
5. Write `SHA256SUMS.txt` in the two-space text format (`<hash>  <file>`), not the `*<file>` binary format that Git Bash's `sha256sum` writes on Windows.
6. Record the release in `VibeOrganVPO/PROGRESS.md` and `VibeOrganVPO/TEST_REPORT.md`, commit and push.
7. Create the GitHub release from `main` with `gh release create v<version> --target main`, the three installers and `SHA256SUMS.txt`, and bilingual English/French notes. Download the assets again and check them with `sha256sum -c SHA256SUMS.txt`.
8. Put one banner at the top of every older release: `> **Superseded by [VibeOrgan <version>](<url>).** · **Remplacée par [VibeOrgan <version>](<url>).**`, replacing the previous banner.

Do not test the installers with a silent install on a machine that has VibeOrgan installed: they first uninstall the existing installation of the same product.

## Remaining technical debt

The large editor controllers and native console remain candidates for smaller explicit view/controller components. The legacy Python reference engine, positional native bank format, optional realtime worker synchronization and UI-side audio allocations still require attention. Avoid deleting reference code or replacing the native ABI merely to reduce line count. Keep the tests as the authority for safe changes. See `upgrade/MAINTAINABILITY_REPORT.md` for this refactor's results and unverified areas.
