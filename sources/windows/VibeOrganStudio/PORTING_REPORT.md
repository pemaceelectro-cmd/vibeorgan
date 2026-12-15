# Native Studio feature-port report

## Scope

Baseline: VibeOrgan_cpp_studio_tuning_audio.zip. All implementation and test changes are limited to `VibeOrganStudio/`; the Python editors, shared C++ synthesis engine, plugins, and example documents are not modified. The application remains C++17 with Tcl/Tk presentation and PortAudio output, and does not require Python or SciPy at runtime.

## Implemented workflows

| Python workflow | Native Studio addition |
| --- | --- |
| Voice catalogue, references, parameter controls | Catalogue filtering and loading; reference-note selection; footage; parameter slider; loaded-value reset; bank termination control |
| Calibration modes | Full, extremes and fast modes; PCHIP interpolation of offset corrections grouped by termination; up to eight adaptive checks; cancellation and separate measured/estimated statuses |
| Stop rank controls | Gain in dB, per-key gain, octave/half-octave gain decay, unison spread, rank ordering, unused library voice deletion, empty break, clear/undo break, sounding-rank table |
| Organ structure | Paired acoustic-zone divisions, removal with validation, couplers, compass and master gain editing |
| Acoustics and wind | Room presets, interactive floor-plan position, structured room/microphone/RT60/stereo and wind-reservoir fields, custom pipe positions |
| MIDI offline | Interactive piano roll (zoom, grid, insert, drag, resize, delete and undo), tempo and timed registration/coupler/tremulant automation, initial registration, group routing, preview and export progress |
| Transport and monitoring | Audition and hold/release, separate workspace wet/dry values, live stop switch and wet update, stereo scope and peak meter with preallocated callback-to-UI queue |
| Document handling | Multi-file imports, discard confirmation, validated draft editing |

## Calibration semantics

Full mode continues to visit all 128 entries, excludes out-of-range frequencies, and accepts corrections only when independently verified within one cent. Fast mode measures reference notes and adaptive checks, and interpolates the corrections for other eligible notes within a group using monotone cubic Hermite interpolation (PCHIP). It does not extrapolate or claim that estimated notes meet the one-cent bound. Failed corrections restore original values. An interpolated adaptive guess that fails is retried using the original offset. Fewer than two stable fast references causes the job to fail without application. The original full-mode estimator is retained. The fast test on the Principal bank reports 20 verified, 92 estimated, and 16 excluded entries. This is a functional test, not a fresh exhaustive accuracy audit of every bank.

## Tests performed

Linux Release build of Studio and the shared engine succeeded. CTest: 12/12 passed, including the new editor operations integration test. Core tests that explicitly enable assertions retain their existing compile settings; the new test uses runtime checks rather than `assert`. The editor operations test covers gains, decay, unison spread, ordering, rejection of referenced-voice deletion, division/coupler edits, room validation, MIDI note/tempo/automation editing and audio rendering, and full/fast mode distinction. The edited MIDI render produced the expected 76,800 samples per channel at 48 kHz. Non-tuning parameters were checked unchanged by fast calibration.

Extended GUI smoke at 800 x 600 passed under Xvfb (structured fields, references, rank gain, zone position, couplers, wind, MIDI note operations, undo, tempo, automation and routes). PortAudio test against ALSA null passed at 128, 1024 and automatic requested block sizes, including scope peak extraction on a known signal. GUI device selection and audio monitoring smoke passed using the same virtual output. JACK-unavailable diagnostics in the logs are expected in this environment; ALSA was selected successfully.

Reproduce using the commands in README.md; for the extended GUI test set `VIBEORGAN_EDITOR_SMOKE` to the absolute path of `tests/EditorSmoke.tcl` and run with `--smoke`. Logs are in `validation/editor-parity-*.log`.

## Remaining differences / not verified

- No claim of identical Python UI or complete behavioral parity. Some complex fields still use structured tables instead of dedicated controls; some Python drag/drop, keyboard, scope and live parameter-morphing behavior is not replicated.
- The live monitor displays stereo output, not the exact dry scope/pitch refresh of the Python voice editor. The existing measure/scope function still supports native individual-pipe analysis.
- The fast calibration uses the existing C++ estimator rather than reproducing every numerical detail of Python. Interpolation does not guarantee independent pitch accuracy; no complete tuning audit was repeated.
- Audio preferences remain session-local; physical sound devices, ASIO/Windows builds, and plugin hosts were not tested. No new real-time performance benchmark was performed. The shared engine's pre-existing multithreading limitations are unchanged.
- The new controls were exercised on representative documents and in automated smoke tests; these do not constitute exhaustive interactive testing of every control or every file.
