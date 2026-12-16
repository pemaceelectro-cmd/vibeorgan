# VibeOrgan Studio Native

A separate C++17 desktop application for the existing VibeOrgan project. It is not a new DSP implementation: it links the original `organ_core` static library. No Python interpreter, Python packages, NumPy, SciPy, Numba or native Python ABI are required by the new application. The original Python applications, instrument documents and plugin interfaces are preserved. The shared core now exposes an optional 48 kHz pre-acoustic monitor tap.

In **Voices**, choose **Flue** or **Reed** in **Model**, then a factory bank in **Register**. CMake copies the bundled banks
to `factory-voices` beside the executable. As in the Python Studio, the parameters are grouped
by voicing, harmonics, pitch, envelopes and advanced settings, each with a label in its unit, a
slider and a value field; the output level is in dB. Release the slider, use its arrow keys, or
type a value and press Enter. Changes apply to the displayed MIDI note, and a sounding note
restarts with them. The tuner, waveform, VibeVerb and pipe details are beside the parameters.

In **Stops**, choose the current keyboard section, add voices from the library on the left
(double-click or **Add selected voice**), and set the section, pipe and key volumes in dB.
**New break...** adds an empty section on an octave, half-octave or chromatic grid.

In **Organ**, **Church acoustics...** opens the room, source zones, listener and late engine.

In **MIDI Offline**, use **Division** above the shared piano to choose which manual
or pedal division to audition. The keyboard uses the project's instrument and compass,
or the current organ before a project is loaded. Audition is available while MIDI
playback is stopped. The division selector is independent of MIDI track routing.
Use **Registration...** to edit the project's initial stops by division and its unison
couplers. **Audition this division** assigns the shared keyboard to the selected tab.

## Download

The Windows x64 installer `VibeOrgan-Studio-Setup-0.6.2-Windows-x64.exe` is in the **[VibeOrgan Studio 0.6.2](https://github.com/pemaceelectro-cmd/vibeorgan/releases/tag/v0.6.2)** release, with `SHA256SUMS.txt`. The [latest release](https://github.com/pemaceelectro-cmd/vibeorgan/releases/latest) and [all releases](https://github.com/pemaceelectro-cmd/vibeorgan/releases) are on GitHub.

## Build

Requirements: CMake 3.22+, a C++17 compiler, Tcl/Tk 8.6 for the desktop view, and PortAudio v19 for real-time audio. The project already contains the nlohmann JSON header. Tcl/Tk and PortAudio are external runtime dependencies, not embedded Python components. The command-line tool and workflow test build without any GUI/audio libraries.

From the VibeOrgan project root on Linux/macOS:

```sh
cmake -S sources/windows/VibeOrganStudio -B build/studio -DCMAKE_BUILD_TYPE=Release
cmake --build build/studio --config Release -j 4
./build/studio/vibeorgan_studio
```

On Windows x64, from a Visual Studio x64 developer prompt. The Tcl/Tk import libraries come from a Python 3 installation (`<python>` below); PortAudio and the Tcl/Tk runtime files come from `dependencies/local` (see [its README](../../../dependencies/local/README.md)):

```powershell
cmake -S sources/windows/VibeOrganStudio -B build/studio -G Ninja -DCMAKE_BUILD_TYPE=Release "-DSTUDIO_TCL=<python>/tcl/tcl86t.lib" "-DSTUDIO_TK=<python>/tcl/tk86t.lib"
cmake --build build/studio
ctest --test-dir build/studio -C Release --output-on-failure
.\build\studio\vibeorgan_studio.exe
```

On Windows, CMake copies the PortAudio DLL, the Tcl/Tk DLLs and their `lib` folder next to the executable, so `build/studio` runs as is and feeds the installer.

If CMake cannot discover the libraries, specify their actual installation paths with `-DSTUDIO_TCL=...`, `-DSTUDIO_TK=...`, `-DSTUDIO_TCL_HEADERS=...`, and `-DSTUDIO_PORTAUDIO=...`. On Windows use the matching x64 import libraries (`.lib`), not the DLLs, for these CMake values; the corresponding DLLs and Tcl/Tk script-library directories must be available at runtime (for example via PATH, TCL_LIBRARY and TK_LIBRARY). The executable expects `studio.tcl` and `editors.tcl` alongside it; CMake copies both when building the application. Windows x64 builds are tested with Visual Studio 2026 (MSVC 19.52) and Ninja.

For an offline-only build, no Tcl/Tk or PortAudio is needed:

```sh
cmake -S sources/windows/VibeOrganStudio -B build/studio-cli -DSTUDIO_GUI=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/studio-cli --config Release --target studio_cli studio_test
```

Studio starts with new voice, stop and organ documents. Pass a folder as an optional first argument to set the starting locations for file dialogs and the voice catalogue.

## Workspaces

- **Voices:** open/save existing version 7 `.voice.organ` banks, create a bank from an example, edit individual note parameters, edit the voice-wide pipe character (formant, wind wander and sensitivity, wind pitch, chiff), edit reference notes and footage, propagate voicing with bore scaling and dB/octave decay, measure pitch from the native pipe, display waveform and harmonic spectrum, calibrate one selected note or the full 128-row bank, audition using the organ's shared acoustics, and transfer/update a voice in a stop library.
- **Stops:** create/open/save version 11 `.stop.json` files, import or edit library voices, navigate, add, remove and restore section breaks, add/remove/reorder pipes, set volumes in dB and fine tuning in cents, edit section/master/per-note-gain data with rank tools and validated field editors, preview, and transfer/update a stop in an organ.
- **Organ:** create from a composition template, open/save version 6 `.organ.json`, name the organ, import and assign stops, toggle registrations, edit stops, set the organ master in dB, and edit the church acoustics, compass, couplers and optional dynamic wind through dedicated dialogs and validated structured field editors. All synthesis and the common late network (SDN) use the original core.
- **MIDI Offline:** import SMF type 0 or 1 (PPQ), edit notes in a track-colored interactive piano roll, assign track/channel routes, edit score/registration/coupler/tremulant automation and settings, save/open version 2 `.midi.json`, play and stop the complete score from the configured start position, export 48 kHz stereo PCM24 WAV, optionally normalize to -1 dBFS, and cancel a render. MIDI CC64/121/120/123 are handled. Playback streams from a bounded audio buffer while the worker renders. WAV normalization applies to export. The piano roll has independent scrollbars, drag-to-pan on empty space or with the middle button, and wheel zoom around the pointer.

Use the common `Audio settings` button in the header to choose the system default or an explicit PortAudio stereo output device (including its host API), and a buffer request of Automatic, 32, 64, 128, 256, 512, 1024, 2048 or 4096 frames. Devices are checked for stereo float32 output at 48 kHz. ASIO devices appear when the PortAudio DLL includes ASIO; PortAudio then loads every installed ASIO driver while the list is built, which added about 1.8 s (6.6 s on a cold first run) with ASIO4ALL v2. Applying settings safely closes the previous stream; `Prepare audio` or MIDI playback opens the selected device. Settings are shared by all workspaces and saved automatically on Apply. They are restored on the next launch by matching the saved device name and host API, not the volatile PortAudio index. If the device is unavailable or ambiguous, the system default is used and the saved preference is preserved. The default is the system output and 256 frames. The actual hardware buffer and latency may differ from the request. The keyboard is clickable; the computer keyboard can be used when the piano has focus. Changes to documents require re-preparing the audio engine. The design prioritizes a safe first native implementation, not immediate hot reconfiguration of the audio graph. Changing the active workspace releases/stops the previous preview.

The full JSON views retain access to advanced fields and permit exact existing document data to be preserved. Their values are raw (e.g. linear gain for stop documents, not dB). They are not yet dedicated graphical controls for all parameters. Preserve copies of your edited documents until the native UI has been validated on your production system.

## Audio preferences and live waveform

Audio settings are stored outside the project: `%APPDATA%/VibeOrgan/Studio/audio.json` on Windows, `$XDG_CONFIG_HOME/vibeorgan/studio/audio.json` (or `~/.config/vibeorgan/studio/audio.json`) on Linux, and `~/Library/Application Support/VibeOrgan/Studio/audio.json` on macOS. Set `VIBEORGAN_STUDIO_AUDIO_PREFS` to an explicit configuration file for isolated tests. No audio device is opened until playback starts. Applying preferences checks stereo float32 format support at 48 kHz, saves a versioned JSON file using an atomic replacement, and reports a warning if it cannot be saved. If the file is invalid, startup falls back to safe defaults without deleting the original file.

Use **Waveform** in Voices or **Monitor** in the shared transport. The live monitor provides `Dry`, `Wet / Left`, `Wet / Right`, `Wet / Stereo`, common normalization or absolute amplitude, actual displayed peak in dBFS, millisecond axes, a single-note tuner, and the compiled pipe/jet or resonator delays, tuning offset and oversampling factor. The dry pre-acoustic mono (Mid) mix and post-acoustic output are captured together. The waveform spans three periods; when stable pitch is measured, all channels use the same rising zero-crossing trigger from the dry signal, with fractional-sample alignment. A silent or unstable signal remains unlocked. The tuner compares pitch estimates from two halves of the signal and rejects disagreement greater than five cents. The target includes the selected diapason and temperament. The capture is reset on note changes and waits for the physical attack and history to settle. The live measurement is diagnostic, not a substitute for full-bank tuning.

The scope uses a shared vertical scale for stereo traces (solid left, dashed right). Normalization never alters audio samples or channel balance. The displayed wet traces are the stereo output, including the direct component, not a wet-only residual. MIDI playback has no separate dry tap and cannot display a dry waveform. Polyphonic organ and stop previews show an unlocked waveform rather than a misleading single-pitch reading. The previous offline waveform/harmonic analysis remains available through **Measure / scope**.

## Full-bank tuning

In **Voices**, choose a bank and use **Tune bank**. All MIDI rows 0–127 are visited at A440 and nominal wind pressure, with the bank's footage multiplier. Frequencies below 20 Hz or at/above 21.6 kHz (the 48 kHz Nyquist guard) are marked `excluded`, not silently treated as tuned. Every eligible row is measured independently; there is no interpolated tuning in this full mode. The search changes only `lengthOffset` (Flue) or `reedOffset` (Reed). A candidate is accepted only when six sustained measurements (three consecutive windows for each of two independent noise seeds) all meet ±1 cent. Already compliant offsets are preserved; failed or excluded rows retain their original parameters. The independent FFT/autocorrelation estimator can reject unstable, ambiguous or far-off-mode signals; this is deliberately conservative, not a guarantee of tuning every possible physical model.

Calibration runs in a worker on a snapshot, with a progress bar and cancellation. The report lists each MIDI number, target frequency, status and worst verified error (or the original measured error for failed rows, if available). **Apply verified corrections** updates the open voice in memory; **Discard** or cancellation leaves it unchanged. Save the voice explicitly afterward. The original factory files are not changed by this operation unless the user saves over them.

## Code organization

| Module | Responsibility |
| --- | --- |
| `src/Documents.*` | JSON file handling, voice/stop validation, document transformations, native engine preparation |
| `src/EditorOperations.*` | Validated rank, division, structured field and MIDI score edits |
| `src/VoiceAnalysis.*` | Native-pipe probing, FFT, pitch/spectrum estimation, conservative single-note and complete bank calibration, propagation |
| `src/Midi.*` | SMF parsing, Python-compatible project schema, tempo conversion, event scheduling, controller/automation handling, WAV export |
| `src/AudioPreferences.*` | Versioned user preferences, stable device matching, atomic save |
| `src/Scope.*` | Preallocated audio history, snapshot exchange, pitch validation and dry trigger |
| `src/Playback.*` | PortAudio device enumeration/configuration, callback, bounded single-producer/single-consumer event queue, preview playback |
| `src/Main.cpp` | Desktop controller, command dispatch, render/calibration job ownership and Tk startup |
| `src/PortAudioApi.h` | Official PortAudio header or public v19 ABI subset |
| `src/TkBridge.h` | Public Tcl/Tk C API subset for environments that have runtime libraries but not development headers |
| `ui/editors.tcl` | Specialized editing dialogs, interactive piano roll, audio monitor |
| `ui/studio.tcl` | Tk view and event wiring only; no DSP, MIDI parser or file-format implementation |
| `src/Cli.cpp` | Headless validation, full bank tuning, project creation, WAV export |
| `tests/StudioTest.cpp` | Native end-to-end editing and rendering smoke test |

The only engine implementation remains in `../VibeOrganPlugins/src`. The Studio never calls Python. Keep document preparation and file I/O off the audio callback; the callback reads prepared state, consumes queued notes and calls `Engine::renderWithDry` at the native 48 kHz rate. The existing engine's optional workers retain their original timing limitations.

## CLI and tests

```sh
./build/studio/studio_cli validate "examples/voices/01 Principal.voice.organ"
./build/studio/studio_cli project path/to/instrument.organ.json path/to/score.mid project.midi.json
./build/studio/studio_cli render project.midi.json output.wav
./build/studio/studio_cli tune-bank "examples/voices/01 Principal.voice.organ" tuned.voice.organ tuning-report.json
ctest --test-dir build/studio -C Release --output-on-failure -R studio_
```

The `tune-bank` command writes a separate output bank and JSON report; exit code 3 indicates at least one eligible row could not be verified (its offset remains unchanged).

Optional audio-device test (opens an actual or virtual stereo output, returns 77 if no compatible device exists): `./build/studio/studio_audio_test ./examples`.

Desktop smoke test (Linux):

```sh
xvfb-run -a -s '-screen 0 800x600x24' ./build/studio/vibeorgan_studio ./examples --smoke
```

## Extended native editor controls

- **Voices:** factory voice catalogue, footage selector, reference-note grid, parameter slider, reset to loaded values, termination selection, full/fast/extremes calibration. Fast mode measures the reference notes and up to eight additional adaptively chosen notes, then uses shape-preserving cubic (PCHIP) interpolation of offset corrections within each pipe termination group, without extrapolation. Interpolated notes are explicitly unverified; use full mode for an independent measurement of every eligible note.
- **Stops:** rank gain and per-key gain in dB, gain decay over octave/half-octave steps, unison spread, rank ordering, unused voice removal, empty section breaks, undo removal, clear section, and sounding-rank mapping. Multi-file voice import is supported.
- **Organ:** dedicated division, coupler, compass, room preset, zone floor plan, stereo placement, wind reservoir and master gain dialogs. The structured scalar editor makes validated changes to fields without requiring raw JSON editing. Multi-file stop import is supported.
- **MIDI Offline:** interactive scrolling/zooming piano roll, snapped insertion, moving/resizing/deleting notes, undo, tempo and automation at the cursor, registration and coupler editing, track/channel group routing, render progress and cancellation.
- **Shared controls:** audition/play/release, per-workspace wet/dry, live registration switching, output peak and stereo waveform monitor, and unsaved-change prompts.

See `PORTING_REPORT.md` for test results and outstanding differences. The full JSON views remain available for advanced document fields.

## Current limitations

The Voices, Stops and Organ tabs follow the layout of the Python Studio (see `PYTHON_PARITY.md`). Some rarely used settings use structured field editors instead of specialized controls; the live monitor reproduces the Python waveform controls and dry pitch/phase trigger using the native C++ estimator and pre-acoustic mono mix. Editing a physical parameter still requires preparing a new audio graph rather than continuously morphing its state. The piano roll is interactive but does not implement every Python shortcut and selection behavior. The factory catalogue loads example documents rather than keeping a separate unsaved bank for every model. Non-rendered MIDI messages other than the supported controllers, tempo/meter and track metadata are not preserved when importing a new SMF file. MIDI project JSON is retained when loaded directly. Windows packaging, physical hardware, high-polyphony audio timing and complete GUI parity need further validation. No existing example or calibration bank is changed by this addition.
