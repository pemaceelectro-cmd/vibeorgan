# VibeOrgan VPO progress

- Reviewed the shared DSP, instrument format, console interfaces and native build dependencies.
- Added the opt-in CMake target, module directories and the English command-line entry point.
- Built the Release x64 target with Visual Studio 2026 MSVC and Ninja.
- Ran `vibeorgan_vpo_help` and `vibeorgan_vpo_load` through CTest. Both passed. The load test uses the repository's Le Havre instrument fixture.
- Verified that an absent organ document reports a load error and exits with status 1.

## Console model

- Added the VPO session and console definitions, runtime state and typed command dispatch.
- Exposed validated stop section and rank metadata through the shared document compiler. The console builds from the prepared instrument and uses the existing JSON schema.
- Added in-memory pistons, cumulative crescendo behavior and configurable pedal assignments.
- Rebuilt the Release x64 executable and console-model tests with MSVC and Ninja. All five selected CTest checks passed: VPO help, instrument loading, console model, core console regression and shared organ document validation.

## MIDI input

- Added WinMM multi-port input and an injectable simulated backend. Endpoint IDs prefer Windows interface paths and fall back to device capabilities and occurrence.
- Added MIDI 1.0 normalization, configurable mapping actions and per-manual or pedalboard routing into the VPO session. Track key ownership per device and channel with shared ownership of overlapping destination keys.
- Added bounded per-port queues and recovery for disconnections, stream errors and overflow. Clear the affected source state and leave other devices' keys active.
- Built the Release x64 targets with MSVC and Ninja. The VPO MIDI CTest passed with the Le Havre fixture, covering concurrent queue producers, routing, mapping modes, fragmented SysEx, reconnection and lost Note Off recovery.
- Ran the full CTest suite in the same build. All 13 tests passed.

### MIDI verification

- Preserved the current RPN/NRPN data when an input repeats the active selector and added regression coverage for repeated selection.
- Validated configured SysEx framing and length against the decoder's limit.
- Enabled WinMM input status notifications and queued short messages delivered with MIM_MOREDATA.
- Rebuilt Release x64 with MSVC and Ninja. All four targeted VPO tests passed with the Le Havre fixture configured, and the full CTest suite passed all 13 tests.

## MIDI learn, feedback and monitor

- Added `MidiLearn` for full keyboards and pedalboards, console switches, pistons, continuous pedals and registration navigation. Proposals report conflicting sources and support replacement, coexistence and cancellation. Editing keyboards reconciles keys held during the change.
- Added independent output mappings, configurable MIDI and SysEx frames, complete and differential synchronization, rate limiting, and paired-input echo filtering. Added WinMM output and a simulated output backend.
- Added bounded input and output monitoring and connected the services through `VpoSession::makeMidiControls` for control-thread use by a future frontend.
- Built Release x64 with MSVC and Ninja in a fresh build directory. The four targeted VPO tests and all 13 CTest checks passed. Simulated tests cover learned controls, conflict decisions, registration navigation, output pacing, resynchronization, configured SysEx replies and bounded monitor history. Physical device and manufacturer protocol validation remain pending.

## Standalone audio and engine bridge

- Connected the VPO console and MIDI router to the shared native engine. The bridge preserves the authored pipe data and uses the existing tuning, output-rate conversion, polyphony and VibeVerb processing. MIDI velocity only determines whether a note starts or releases.
- Added separate preparation and installation APIs. A loader thread can prepare a replacement while control and audio continue, and the control thread reclaims retired instruments after the real-time exchange.
- Added bounded console state publication with overflow recovery and a Panic reset for queued MIDI, momentary sources, held notes, pipe state and acoustic tails.
- Added live PortAudio playback with device and host API selection, stream rate and buffer size, stereo output routing, master gain and wet/dry control. Verified a muted Windows WASAPI stream could start and close at 48 kHz on the available Realtek output.
- Added an automated Le Havre audio test driven by simulated MIDI. It checks real output, short notes, velocity independence, release, disconnect, overflow, Panic, and engine replacement during rendering. The C++ allocation guard observed no ordinary allocations or frees in the tested renders.
- Measured 400 blocks of 256 frames at 44.1 kHz with 12 keys, native tuning at A4 415 Hz, Werckmeister III and wet/dry at -4 dB. Two runs measured 2.27 and 2.50 ms mean, 3.05 and 3.51 ms at p95, and 4.35 and 12.25 ms maximum. The callback period was 5.80 ms. These timings measure rendering without hardware and include scheduling variability.
- Built Release x64 with MSVC, Ninja and PortAudio. All five targeted VPO tests and all 14 CTest checks passed.

## Musical console behavior

- Preserved the authored direct unison routes and added session controls for upper and lower octave couplers. The console reports active inter-division cycles. Coupled keys do not feed additional routes, and valid intra-manual octaves remain available.
- Tracked console and MIDI ownership independently and resolved each sounding key from its original division and pitch sources. The bridge publishes one native update for resolved keys and stops so redundant paths do not retrigger a pipe. Pipe ranks, compass and attack or release remain under the shared engine.
- Connected division expression to the existing VibeVerb zone inputs using smoothed attenuation. Continued to use the native division wind-pressure tremulants.
- Built Release x64 with MSVC, Ninja and PortAudio. All five targeted VPO tests and all 14 CTest checks passed. The Le Havre regressions cover concurrent manuals and octave sources, cycle detection, held-chord stop changes, coupled MIDI disconnect, waveform continuity under redundant sources, expression smoothing and division-local tremulants.

## Registration and combination memory

- Added configurable session banks with general and divisional combinations, one-shot Set, General Cancel, a wrapping general sequencer, and configurable reversible pistons. Divisional recall follows the played division for couplers.
- Added partial registration import through typed console commands. Recall matches stable IDs, ignores unavailable controls and invalid tremulant settings, and skips incompatible slots in the sequencer. Each successful recall publishes one coherent manual registration.
- Added programmable crescendo levels with stop and coupler additions and removals. The sequence overlays the manual registration and restores its current values when the pedal returns to zero.
- Connected these controls to MIDI Learn and feedback. The simulated tests verify bank, Set, General Cancel, divisional and reversible indicators and repeated controller-value handling.
- Built Release x64 with MSVC, Ninja and PortAudio. All six targeted VPO tests and all 15 CTest checks passed. The Le Havre audio regression checks recalls and crescendo changes on a held chord, including native pipe attacks and release tails.

## Persistent configuration

- Added version 1 hardware profiles, registration banks and complete VPO sessions using the project's JSON library. Kept the shared voice, stop and organ formats.
- Separated portable hardware roles and feedback frames from organ-specific bindings. MIDI Learn replacements, bank selections and the manual registration are included in the live session snapshot. Missing MIDI endpoints remain bound by ID and reconnect when available.
- Added validated atomic saves, startup restore, a missing-organ recovery message, and standalone import/export for hardware profiles and registrations. Saved audio endpoints resolve by device and driver name with a system stereo fallback.
- Added seven generic MIDI profiles, a Le Havre registration file and a complete session example. Documented format fields, limits and recovery behavior in Configuration/FORMATS.md.
- Built Release x64 with MSVC, Ninja and PortAudio. All eight targeted VPO tests and all 17 CTest checks passed. Tests cover invalid and incomplete documents, atomic replacement failure, unavailable endpoints, MIDI Learn round-trips and startup with an unavailable organ.
- Verified a muted Windows WASAPI session through initial autosave, startup with no arguments, and console and registration exports. The test restored the driver, level, keyboard assignment and two combination banks.

## Graphical Console tab

- Built `VibeOrganVPOApp` as a resizable native Win32 application with GDI+ drawing. Kept the shared keyboard geometry and gray palette. The Windows target builds with `ORGAN_BUILD_APPS=OFF` and an invalid `IPLUG2_DIR`; it requires no iPlug2 checkout.
- The Console tab loads shared `.organ.json` instruments and builds the jambs, stops, couplers, tremulants, manuals, pedalboard, expression shoes, crescendo, combination banks and pistons from the loaded console. It provides registration navigation and Panic.
- The controller owns console state, audio, MIDI and autosave on its control thread. The UI posts commands and renders immutable snapshots. The canvas invalidates changed controls and double-buffers the dirty region. Mouse and touch capture release notes on exit, cancellation, focus loss and layout changes.
- Built Release x64 with MSVC, Ninja and PortAudio. All 18 CTest checks and all 22 Python regression suites passed. The UI regression covers 58 example instruments at 11 sizes and checks controller updates with simulated MIDI.
- Opened Le Havre in the native window and inspected captures at 800 x 600 and 1280 x 800. Verified mouse stop toggling, key press and release when dragging outside the keyboard, bank switching and storing a general piston. The saved session confirmed the bank and piston slot. Physical multitouch and moving between monitors with different DPI settings remain unverified.

## MIDI Settings

- Added input and output selection, a validated profile and organ mapping editor for keyboards, controls and feedback frames, profile import and export, and a live MIDI monitor.
- Connected MIDI Learn to the selected console target and mode. Conflicting bindings can be replaced, kept together or cancelled. The control thread applies all changes and publishes immutable settings snapshots.
- Built the Windows Release application. The MIDI, session and UI CTest checks passed.

## Registrations

- Added bank switching, store and recall on selected pistons, sequencer navigation, and registration import and export.
- Added an editor for manual registrations, stored slots, crescendo steps, bank count and piston configuration using the existing session fields.
- Built the Windows Release application. The registration, session and UI CTest checks passed.

## Audio Settings

- Added driver and output selection, sample rate, buffer size, stereo routing, master level, wet/dry and validated VibeVerb room settings.
- Prepare the replacement engine before restarting PortAudio. If the requested stream fails to start, attempt to restore the previous stream before reporting the error.
- Built the Windows Release application. The audio, session, UI and shared instrument compiler CTest checks passed.

## Organ Settings

- Added instrument loading and metadata, reference pitch, temperament, transposition and the acoustic zone editor.
- Acoustic edits use the shared document compiler and preserve zone identities. Session overrides leave the authored organ document intact.
- Built the Windows Release application. Six targeted CTest checks passed, covering console, audio, instrument loading, session persistence, UI and shared instrument compilation.

## Performance

- Added stream CPU load, mean and maximum callback time, estimated output latency, active notes and pipes, release voices, state queue overflows and audio incidents.
- The callback publishes lock-free atomic counters. The control thread samples telemetry and the UI receives it through immutable snapshots.
- Built the Windows Release application. The audio, UI and real-time exchange CTest checks passed.

## Configuration verification

- Inspected all six tabs with Le Havre in an 800 x 600 window. Changed the PortAudio buffer, master level, VibeVerb room absorption, acoustic zone gain, reference pitch and transposition through the visible settings fields and verified the resulting session file.
- Added controller coverage for port selection, MIDI Learn conflicts, settings snapshots, audio reconfiguration and transposed keys. The audio test now checks activity, release and overflow counters.
- All 18 CTest checks passed in the full Windows Release build. All 22 Python regression suites passed with the rebuilt native library. MIDI feedback and conflict detection use simulated devices in the automated tests. Physical MIDI hardware and multitouch remain unverified.

## First Release validation

- Built and staged both VPO executables on Windows x64, with and without the legacy plugin targets. Tested CLI help and loading without PortAudio, and verified the installed CLI and GUI with a Windows-only PATH.
- Added the Win32 desktop smoke test and regression coverage for missing CLI instruments, acoustic preference persistence and transposition. The CLI now applies saved acoustic overrides and clears them for a different instrument. The Release build passed 19 CTest checks.
- Verified all six VPO tabs at 800 x 600, the shared icon, room and zone changes, and session restoration. Studio Native passed 13 CTest checks and its desktop smoke. Both plugin hosts reported zero failures after clean rebuilds, and the legacy standalone opened and closed normally.
- The Python runner passed 22 suites against the rebuilt native DLL. The targeted pytest run passed 13 tests and 4 subtests, and the Studio and MIDI Offline Tk checks also passed.
- Recorded the tested commands, environmental limits and distribution findings in [TEST_REPORT.md](TEST_REPORT.md) and [README.md](README.md).

## Claude Code takeover — Phase 1: handoff recovery and initial audit (2026-12-07)

- Changes: added `CLAUDE.md` (here and a root pointer `../CLAUDE.md`), `CODEX_HANDOFF_REVIEW.md`
  and `AUDIT_CLAUDE.md`. No source code was modified. Uncommitted Codex work was left intact.
- Tests run: fresh Release build `build-claude-p1` (Ninja, MSVC 19.52, PortAudio, no
  `ORGAN_TEST_BANK`): 77/77 targets built; `ctest -j 4` passed 14/14 (34 s), including the nine
  `vibeorgan_vpo_*` tests. A standalone probe measured `condition_variable::wait_for(1ms)` at
  mean 15.53 ms, p95 16.05 ms, max 25.83 ms on this machine.
- Not run: Debug, sanitizers, GUI smoke, Python regressions, Studio Native, plugin hosts, live audio.
- Results: no Critical defect found in the code read; 4 High, 6 Medium, 8 Low issues
  (see `AUDIT_CLAUDE.md`). Main risks: MIDI polled at ~15.5 ms (H1), chord serialization by
  the 64-frame update quantum (H2), WinMM enumeration every poll (H3), everything uncommitted (H4).
- Files to examine next: `UI/ConsoleController.cpp` (`run`, `configureAudio`),
  `Application/Main.cpp` (play loop), `Engine/VpoEngineBridge.cpp` (`render`, `publishState`),
  `MIDI/MidiDeviceManager.cpp` (`poll`), `MIDI/SystemMidiBackend.cpp` (`receive`, `endpoints`).
- Next action: ask the user to commit the current tree, then Phase 2 — fix H1, H2, H3, M3, M2,
  M1, L1 in that order with a regression test for each, rebuild fresh, rerun the VPO tests.

Build script used (save as a `.cmd`, run from anywhere):

```bat
@echo off
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d C:\Users\pemac\Documents\Code\VibeOrgan
cmake -S cpp -B build-claude-p1 -G Ninja -DCMAKE_BUILD_TYPE=Release -DORGAN_BUILD_VPO=ON -DORGAN_BUILD_APPS=OFF -DBUILD_TESTING=ON "-DVPO_PORTAUDIO_LIBRARY=%CD%/build-studio/local-deps/portaudio.lib" "-DVPO_PORTAUDIO_RUNTIME=%CD%/build-studio/libportaudio64bit.dll" || exit /b 1
cmake --build build-claude-p1 --parallel 6 || exit /b 2
ctest --test-dir build-claude-p1 -C Release --output-on-failure -j 4
```

## Claude Code takeover — Phase 2: critical and real-time fixes (2026-12-07)

- Baseline committed on branch `vpo-claude-takeover` (`6833cf3`) at the user's request.
  Phase 2 changes are not committed yet.
- H1: `Application/TimerResolution.{h,cpp}` (`timeBeginPeriod(1)` RAII) held by
  `ConsoleController::run()` and the CLI play loop in `Application/Main.cpp`.
- H2: `Engine/VpoEngineBridge.cpp` merges the states of one MIDI poll (`batching_`,
  `ControlInstrument::pending`, `flushPending()`) and applies queued states together in
  `render()` (`Transitions`, `Instrument::deferred`), in both cases unless a key or stop
  changes twice. Panic still publishes an urgent state.
- H3: `MIDI/SystemMidiBackend.cpp` caches input/output enumeration for 500 ms, invalidated by
  `MIM_CLOSE`/`MOM_CLOSE`; `open()` re-resolves the endpoint ID; failed opens back off 1 s.
- M3: `MIDI/MidiDeviceManager.cpp` and `MIDI/MidiFeedback.cpp` match connections by ID; new
  `MidiOutputPort::connected()`; the simulated ports report removal through `service()` /
  `connected()`.
- M1: 30 ms fade of the outgoing organ in `render()`; `install()` waits for silence, at most
  250 ms, and stops waiting after 25 ms without rendered callbacks.
- M2: `UI/ConsoleController.cpp` `configureAudio()` now compiles on a loader thread;
  `finishAudioChange()`/`applyAudioChange()` complete it from the control loop.
- L1: clearing the wet override restores `Engine::defaultWetDb()`.
- Tests added: `testChordOnset`, `testOrganChangeFade` (`Tests/AudioTest.cpp`),
  `testRenumberedEndpoint`, `testControlLoopTimer` (`Tests/MidiTest.cpp`). With the old
  bridge restored temporarily, `testChordOnset` failed ("A chord received in one MIDI poll
  must start together") and `testOrganChangeFade` failed ("The outgoing organ was cut without
  a fade"); both pass with the fix.
- Tests run (incremental Release build in `build-claude-p1`, no new compiler warnings): all
  14 CTest entries passed. `vibeorgan_vpo_midi` measured mean 1.87 ms per 1 ms wait (15.5 ms
  before). The 256-frame offline timing printed by `vibeorgan_vpo_audio` was mean 1.98–2.04 ms,
  p95 2.77–2.93 ms, max 2.94–4.04 ms against a 5.80 ms deadline (two runs).
- Not run: fresh build tree, Debug, sanitizers, GUI desktop smoke, live audio or physical
  MIDI, Python/Studio/plugin regressions. The WinMM changes (cache, close notifications,
  backoff) compile and are exercised only through the simulated backend: no WinMM input
  device exists on this machine.
- Remaining issues: M4 (JSON editors), M5 (performance metrics), M6 (overflow releases a
  device's keys, needs a counter), L2–L8. See `AUDIT_CLAUDE.md`.
- Files to examine next: `UI/SettingsView.cpp`, `UI/ConsoleController.cpp`
  (`refreshDocument`), `Audio/VpoAudioHost.cpp` (telemetry), `MIDI/MidiInput.h` (queue loss
  counter), `KNOWN_ISSUES.md` and `ROADMAP.md` (stale).
- Next action: Phase 3 — native editors for crescendo, MIDI mappings with conflicts, and room
  and zone levels; MIDI loss counter; document the 1–4 division limit; refresh `ROADMAP.md`.

## Claude Code takeover — Phase 3: missing features (2026-12-07)

- Phase 2 committed (`0721468`). Phase 3 changes are not committed yet.
- Native room and zone editors: `UI/JsonForm.{h,cpp}` (SDK-independent, in `vibeorgan_vpo_ui`)
  turns numbers, text and number lists into form entries and applies edits while preserving
  other members; zone IDs are read-only. `UI/SettingsView.cpp` lays the fields out in a grid
  (rows shrink to 21 px before a column is added), keeps a zone selector on Organ Settings and
  an **Edit as JSON** / **Edit as fields** toggle, rebuilt from `Tick` and never inside a handler.
- Crescendo programming: `CrescendoSequence::program`/`applyLevels`
  (`Registration/Registration.*`), console command `ProgramCrescendoLevel`
  (`Console/OrganConsole.*`), Registrations tab row "Crescendo level / Store registration in
  level / Remove level". The controller refreshes the registration document after a change so
  that a later **Apply edits** cannot restore a stale crescendo.
- MIDI assignments: `describeMidiInput` and `midiInputsOverlap` (`MIDI/MidiLearn.*`); the MIDI tab
  lists learned assignments with `[conflict]` marks and removes the selected one
  (`RemoveLearnedBinding`). The raw profile/mapping editor stays behind **JSON**.
- MIDI input loss counter: `MidiDeviceManager::inputLosses()`, `MidiControls::inputLosses()`,
  shown as "MIDI input losses" in Performance.
- Documentation: engine limit of 1–4 divisions and 64 stops (README, KNOWN_ISSUES); ROADMAP
  rewritten; README, ARCHITECTURE and AUDIT updated.
- Bug found by the new tests and fixed before release: the form's number parser rejected every
  valid number (skipping trailing blanks after end of input set the stream's fail bit).
- Tests added: crescendo programming (`RegistrationTest`), loss counter and overlap/description
  (`MidiTest`), `testJsonForm` and learned-list listing/removal through the controller
  (`UiTest`). The desktop smoke test now edits the native room and zone fields, checks the JSON
  toggle and waits for the previous tab's fields to be replaced (its "at least N fields" check
  had accepted the previous page's fields).
- Tests run: incremental Release build `build-claude-p1`, all 14 CTest entries passed;
  `test_windows_gui.py` on `build-claude-p1/VibeOrganVPO/VibeOrganVPOApp.exe` with Le Havre
  passed three times. Screenshots at 800 x 600 of MIDI Settings, Registrations, Audio Settings
  and Organ Settings were inspected; truncated labels and a truncated button were fixed. The
  1 ms wait measured 2.67 ms mean in the last full run (1.87 ms in Phase 2; the machine was
  busier).
- Not run: fresh tree, Debug, sanitizers, Python/Studio/plugin regressions, live MIDI hardware.
- Remaining issues: JSON-only editors listed above (M4 remainder), M5 performance metrics,
  L2–L4, L6, L7. The Performance tab and touch interaction were not inspected in this phase.
- Files to examine next: `Audio/VpoAudioHost.cpp` (telemetry), `UI/SettingsView.cpp`
  (`performancePage`), `Tests/AudioTest.cpp` (timing harness), `UI/Canvas.cpp`,
  `UI/VpoGuiMain.cpp` (touch, DPI).
- Next action: Phase 4 — offline benchmark harness for 64–1024 frame buffers and the required
  scenarios with percentiles and memory, recent-window CPU in Performance, then the GUI audit.

## Claude Code takeover — Phase 4: performance and GUI (2026-12-07)

- Phase 3 committed (`897a0e0`). Phase 4 changes are not committed yet.
- Offline benchmark `Tests/PerformanceBenchmark.cpp` (`vibeorgan_vpo_benchmark`, CTest smoke
  `vibeorgan_vpo_benchmark_smoke`): eight scenarios (single stop to high polyphony, wet and
  dry, multi-zone) at 64–1024 frames, mean/p50/p95/p99/max, overruns, pipes, queue overflows,
  memory, and the control-thread autosave check. Results and method in `PERFORMANCE_REPORT.md`.
- Render threads: the bridge used to call `prepareWorkers(1)`. It now uses the engine's
  existing cooperative pool, `render_threads` in the session (0 = automatic, half the logical
  processors up to 4; 1 = previous behaviour). The Audio Settings apply keeps the session
  value. `testRenderThreads` (AudioTest) checks 4-thread vs 1-thread tutti output within 1e-5.
  Speed-up 2.5–3.2× on heavy registrations. Files: `Engine/VpoEngineBridge.*`,
  `Configuration/SessionSerializer.cpp`, `UI/ConsoleController.cpp`, `Configuration/FORMATS.md`.
- Performance tab: last-second CPU, p99 (status line: p95, maximum, budget), process memory.
  `Audio/VpoAudioHost.*` (per-block history, no allocation in the callback or in
  `performance()`), `Application/ProcessMemory.*` (psapi), `UI/SettingsView.cpp`. Also
  `VpoEngineBridge::resetWetDb()` for the benchmark.
- Key measurement: the tutti of Le Havre and Paris exceeds real time on this i7-7700HQ at all
  buffers even with 4 threads (Le Havre 140 %, Paris 386 % of the deadline at 256 frames).
  The cost is the shared engine's per-pipe synthesis (about 35–45 µs per pipe per 256 frames
  on one thread), already visible in `docs/PIPE_STEREO.md`; not changed (sound must not change).
- GUI audit at 800 x 600: Console and Performance screenshots inspected (MIDI, Registrations,
  Audio, Organ in Phase 3). Touch: the window handles `WM_POINTER*` per pointer ID, with
  capture loss and cancel; DPI: per-monitor v2 awareness, `WM_DPICHANGED`. Neither could be
  exercised physically here (no touch screen, single monitor).
- Audit: M5 resolved; L3 measured at 0.07–0.11 ms median and left unchanged; new P1 (tutti
  beyond real time) and P2 (intermittent 33–48 ms pool blocks, workers at normal priority).
- Tests run: full Release build, CTest 15/15 passed (new benchmark smoke); desktop smoke
  passed; full benchmark both passes (about 70 min); three repeated 256-frame auto-thread runs
  on Le Havre to check P2.
- Not run: live audio under load, ASIO, other CPUs or rates, Debug, sanitizers, Python/Studio/
  plugin regressions, physical MIDI or touch.
- Remaining issues: P1, P2, M4 remainder, L2, L4, L6, L7.
- Files to examine next (Phase 5): `cpp/src/OrganDocument.cpp:191` (C4456), Debug/ASan build of
  `build-claude-p1` configuration, `python/run_regression.py`, `cpp_studio/README.md`.
- Next action: Phase 5 — Debug and AddressSanitizer builds, full CTest with `ORGAN_TEST_BANK`,
  Python, Studio Native and plugin regressions, then `TEST_REPORT.md`, `FINAL_REPORT.md` and
  the other final documents.

## Claude Code takeover — Phase 5: final tests and documentation (2026-12-07)

- Phase 4 committed (`fad4d1b`). Phase 5 changes are not committed yet.
- Fixes: U1, inverted `std::clamp` bounds in the pedalboard placement (`UI/ConsoleGeometry.cpp`),
  found by the Debug + AddressSanitizer build. L4, the C4456 shadowing warning in
  `cpp/src/OrganDocument.cpp`, fixed by a rename with no behaviour change.
- Test helpers in `Tests/UiTest.cpp`: `VPO_TEST_TIMEOUT_SCALE` and `VPO_TEST_TRACE`. The test
  now reports `std::terminate` and Debug CRT assertions on stderr. Before this change it exited
  with code 3 and printed nothing, which hid U1 for two runs.
- Tests run (all on 2026-12-07, details in `TEST_REPORT.md`):
  - Fresh Release `build-claude-p5` with `ORGAN_TEST_BANK`: 20/20, again 20/20 after the fixes.
  - Debug + ASan `build-claude-asan`: 19/20 at first (U1), then the UI test passed alone under ASan.
  - Desktop smoke test: passed.
  - Python `run_regression.py`: 22/22.
  - Fresh Studio CLI: 13/13.
  - Fresh iPlug2 tree: five targets built.
  - CLAP and VST3 hosts with Chester: 24 passed checks each.
- Documents: `FINAL_REPORT.md` is new. `TEST_REPORT.md` has a new final section, and the Codex
  results are kept below it as historical. `AUDIT_CLAUDE.md` gives the final status.
  `KNOWN_ISSUES.md` adds Panic, ASIO and couplers (L2, L6, L7). `ROADMAP.md` puts engine
  throughput first. `CLAUDE.md` adds the ASan and benchmark commands. `AGENTS.md`, `README.md`
  and `CODEX_HANDOFF_REVIEW.md` were also updated.
- Not run: `VibeOrganVPOApp` under ASan, the Studio Tcl/Tk desktop, the installer, physical MIDI,
  touch, ASIO, other machines.
- Remaining issues: P1 (tutti beyond real time, shared engine), P2 (pool tail latency), and the
  M4 remainder (JSON editors).
- Next action: none in the takeover scope. Follow `ROADMAP.md`. The highest-value item is engine
  throughput in `cpp/src` (`OrganEngineRender.cpp`, `mixPipe`), and it must keep the output
  identical.

## Windows installer (2026-12-07)

- New Inno Setup script `cpp/installer/vpo/VibeOrganVPO.iss` (own AppId, French/English,
  all users or current user, shared `UninstallPrevious.iss`) with `Lisez-moi.txt` and
  `ReadMe.txt`. It installs the `stage-vpo` staging folder (both executables, PortAudio DLL,
  README, FORMATS, licenses) and, as the optional `organs` component, `examples/organs`
  recursively (50 organs + 8 compositions) into `{app}\Organs`.
- `UI/ConsoleTab.cpp`: `installedOrgansFolder()` reads `Software\VibeOrgan\VPO\OrgansDir`
  first, then the plug-in installer's `Software\VibeOrgan\OrgansDir`, so uninstalling one
  product does not remove the other's value. `/stage-vpo/` added to `.gitignore`.
- Tests run: `build-claude-p5` rebuilt (VPO targets), staged, ISCC compiled
  `build/installer/VibeOrgan-VPO-Setup-0.1.0-Windows-x64.exe` (7.0 MB). Silent per-user
  install into the scratchpad: 58 `.organ.json` files identical to `examples/organs`
  (`diff -rq`), registry value written, the installed `VibeOrganVPO.exe` loaded Le Havre.
  Silent uninstall removed the folder and the registry value.
- Not run: the wizard UI, an all-users (administrator) install, launching the installed GUI,
  upgrade over a previous version. After the change, CTest `^vibeorgan_vpo_` passed 11/11.
- Next action: test an
  interactive install.

## Build folder layout (2026-12-07)

- Every build tree now lives under `build/`: `core`, `release` (plug-ins, standalone, VPO),
  `studio`, `vpo`, `hosts`, `stage/vpo`, `installer`, `archive`. The table is in the root
  `README.md` ("Build folders"). The 19 former `build-*` trees and `stage-vpo` were removed;
  release packages and hand-made scripts from them are in `build/archive`.
- PortAudio and the Studio runtime files moved from `build-studio` to `dependencies/local`
  (ignored except its `README.md`). `VibeOrganVPO/CMakeLists.txt` and `cpp_studio/CMakeLists.txt`
  find them there; Studio copies its DLLs and Tcl/Tk `lib` beside the executable.
- The three `.iss` scripts, `python/native_abi.py` (`build/core` first) and the current docs
  use the new paths. Historical reports keep the old tree names.
- CMake files rewritten without changing their output: `cpp/CMakeLists.txt` in sections with an
  `organ_tool()` helper and the iPlug2 block moved to `cpp/cmake/VibeOrganPlugin.cmake`;
  `VibeOrganVPO/CMakeLists.txt` with `vpo_executable()` (PortAudio DLL copy) and
  `VibeOrganVPO/Tests/CMakeLists.txt` with `vpo_test()`; `cpp_studio/CMakeLists.txt` with
  `studio_test()`, one global MSVC CRT setting and no duplicate copy steps. New cache path
  `VIBEORGAN_LOCAL_DEPS` (default `dependencies/local`). Checked: same CTest names, commands
  and properties (`ctest --show-only=json-v1`), same output files, same VPO staging; core 9/9,
  VPO 20/20, Studio 13/13, release 20/20.

## Console right-click MIDI Learn and Unlearn (2026-12-07)

- Right-click on a console control opens a menu: **MIDI Learn** (stops, couplers and
  tremulants: toggle, on, off; keyboards: keyboard; shoes and crescendo: continuous; pistons,
  Set, Cancel, Prev, Next: activation), **MIDI Unlearn** (greyed when the control has no
  learned assignment) and **Cancel MIDI Learn** while a learn is armed.
- `UI/Canvas.*`: `Control::SetContextMenu` and `Canvas::ContextMenu`, which copies the handler
  before running it because the menu's modal loop lets the display timer rebuild the controls.
  `UI/VpoGuiMain.cpp` routes `WM_CONTEXTMENU` from the main window (not from child windows or
  the keyboard). `UI/ConsoleTab.cpp`: `learnable()` and `showLearnMenu()`.
- `UI/ConsoleController.*`: new commands `ConsoleMidiLearn` and `ConsoleMidiUnlearn`. A console
  learn is resolved on the control thread with `MidiLearnDecision::Replace` as soon as a
  proposal arrives (`finishConsoleLearn`), saved, and reported in the console status. The MIDI
  page learn keeps its manual Replace / Keep / Cancel decision. `ConsoleSnapshot` gains
  `learnedTargets` and `learnTarget`; `MidiLearn::request()` exposes the armed request.
- No audio-thread change.
- Tests: `vibeorgan_vpo_ui` covers console learn by CC, toggling through the learned CC,
  unlearn and cancel. `ctest -R "^vibeorgan_vpo_"` in `build/vpo`: 11/11 passed.
- Not run: manual right-click in the GUI, physical MIDI hardware, touch (press-and-hold does not
  open the menu because pointer messages are handled directly).
- Next action: try the menu by hand in `VibeOrganVPOApp.exe`.

## Console wet/dry and volume faders (2026-12-07)

- Two faders after the crescendo pedal on the Console tab: **Wet dB** (wet/dry balance) and
  **Vol. dB** (master volume). Travel -60 to +12 dB, 0.1 dB resolution, 0.5 dB per wheel notch;
  the readout shows the level in dB.
- `UI/ConsoleGeometry.*`: `outputFaders = 2` slider slots after the crescendo.
  `UI/ConsoleWidgets.*`: `ShoeControl::SetReadout` (custom readout and wheel step).
  `UI/ConsoleTab.*`: the faders, `faderDb()` / `faderPosition()`.
- `UI/ConsoleController.*`: new command `SetLevel` updates `VpoEngineBridge::setGainDb` /
  `setWetDb` and the session settings; the periodic save stores them. `ConsoleSnapshot` gains
  `gainDb` and `wetDb` (the saved wet level, or the organ's authored balance from the new
  `VpoEngineBridge::defaultWetDb()`). No audio-thread change: levels use the existing state queue.
- Tests: `vibeorgan_vpo_ui` sets both levels and checks the snapshot. Fresh rebuild of all VPO
  objects in `build/vpo` (an incremental build left a stale `SettingsView.cpp.obj`): 11/11.
  Screenshots at 800 x 600 and 1280 x 800 with Le Havre checked by eye.
- Not run: listening test, the Audio Settings page after moving a fader.
- Next action: optional MIDI Learn for the two faders.


## ASIO support (2026-12-08)

- Built PortAudio master (`4587471`) with `PA_USE_ASIO=ON` (CMake downloads the Steinberg ASIO
  SDK 2.3.4), static MSVC runtime, in `build/portaudio-asio`. Installed it as
  `dependencies/local/libportaudio64bit.dll` with a regenerated `portaudio.lib`
  (`/name:libportaudio64bit.dll`, now exports `PaAsio_*`). The previous non-ASIO files are in
  `dependencies/local/portaudio-no-asio/`. Rebuild steps in `dependencies/local/README.md`.
- No VPO source change: `VpoAudioHost` already lists every PortAudio host API and opens
  `max(left, right) + 1` channels. Saved sessions resolve the driver by name, so the shifted
  host API indices (ASIO is driver 2, WASAPI moved to 3) do not break existing sessions.
- Tests: `--list-audio` shows `ASIO4ALL v2 [driver 2 ASIO]`. `--play` Le Havre on ASIO4ALL,
  48 kHz, 256 frames, -60 dB, with a scratch session file: the stream started and stayed active
  (the loop checks `active()` every 100 ms); the session saved `"driver": "ASIO"`. Rebuilt
  `build/vpo`: `ctest -R "^vibeorgan_vpo_"` 11/11 passed.
- Not run: listening test, the GUI Audio Settings page with ASIO, other ASIO drivers,
  multichannel routing (`--outputs 3 4`), Studio Native (it copies the same DLL), installers.
- Licensing: an installer rebuilt now ships ASIO SDK code. Redistribution requires GPLv3
  compliance or a signed Steinberg agreement; the user has not decided.
- Next action: optional "ASIO control panel" button in Audio Settings (`PaAsio_ShowControlPanel`),
  listening test, licensing decision before rebuilding the installers.

## ASIO panel button (2026-12-08)

- **Audio Settings → ASIO panel**, active when the selected device is ASIO and the PortAudio DLL
  exports `PaAsio_ShowControlPanel` (looked up with `GetProcAddress`, so the non-ASIO DLL still
  loads). `VpoAudioDevice::controlPanel` and `VpoAudioHost::showControlPanel` (stream must be
  closed). New UI command `ShowAudioControlPanel`: the control thread closes the stream, opens
  the window, recreates the `VpoAudioHost` (Pa_Terminate/Pa_Initialize, to pick up channels
  enabled in the driver), re-resolves the saved output by name and restarts the stream.
- Found with a probe (`VpoAudioHost` on ASIO4ALL v2): the call returns after ~0.44 s and leaves
  the ASIO4ALL window open on a driver thread. Host recreation and a new ASIO stream then work,
  but normal process exit hangs for good (one thread sleeping in a DLL exit handler; the process
  cannot be killed). `TerminateProcess` after the work exits cleanly. `wWinMain` now runs the
  window in `run()` (controller destroyed → session saved, stream closed) and calls
  `TerminateProcess` when `VpoAudioHost::controlPanelOpened()`.
- Tests: `vibeorgan_vpo_ui` checks that the command is refused without live audio and keeps the
  stream format. Clean rebuild of `build/vpo`, `ctest -R "^vibeorgan_vpo_"` 11/11 passed.
- Checked by the user (2026-12-08) in `VibeOrganVPOApp.exe` with ASIO4ALL v2: the panel opens,
  sound resumes and the application exits normally.
- Not run: other ASIO drivers (a modal panel
  blocks the control thread until it closes; the stream is closed meanwhile).
- Side effect of the probes: two `probe*.exe` processes from the scratchpad remain stuck until
  the next Windows restart.

## Installer 0.2.0 with ASIO under GPLv3 (2026-12-08)

- User decision: ship the ASIO PortAudio DLL and use the ASIO SDK's GPLv3 option.
- Added `cpp/installer/licenses/GPL-3.0.txt` (gnu.org, SHA-256 3972dc97…6986) and
  `ASIO_SDK.txt` (the SDK's LICENSE.txt). `VibeOrganVPO/CMakeLists.txt` stages both when the
  runtime DLL contains `PaAsio_ShowControlPanel`. `VibeOrganVPO.iss` version 0.2.0;
  `ReadMe.txt` / `Lisez-moi.txt` describe ASIO and the GPLv3 notice with the source URL.
- Built `build/installer/VibeOrgan-VPO-Setup-0.2.0-Windows-x64.exe` (7.0 MB) from a fresh
  `build/stage/vpo`. Checked: staged DLL and GUI identical to `dependencies/local` and `build/vpo`,
  staged CLI lists ASIO4ALL with a Windows-only PATH. Not installed (would uninstall the user's
  real VPO install, see the installer memory note).
- Open: the source URL must be publicly reachable for GPLv3 compliance; the repository has no
  LICENSE file; the Studio installer ships the same DLL and was not updated.

## Repository license (2026-12-08)

- Added `LICENSE` at the repository root: the GNU GPL version 3 text (same file as
  `cpp/installer/licenses/GPL-3.0.txt`), at the user's request. Root `README.md` gains a
  License section; the VPO `README.md` and `KNOWN_ISSUES.md` no longer say the repository has
  no license file.

## Studio installer 0.2.0 (2026-12-08)

- Rebuilt `build/studio`: it now holds the ASIO DLL (copied from `dependencies/local`). Studio
  CTest 13/13 passed. A probe on `studio::Playback` (scratchpad) listed ASIO4ALL v2 as supported
  at 48 kHz and played silence through it (monitor received frames).
- Measured: `Playback::devices()` takes 1.8 s with the ASIO DLL (6.6 s on the first cold run)
  versus 0.1 s with the old DLL; PortAudio loads every ASIO driver. Documented in
  `cpp_studio/README.md`, the Studio read-me files and `KNOWN_ISSUES.md`.
- `VibeOrganStudio.iss` version 0.2.0, installs `../licenses/ASIO_SDK.txt` and `GPL-3.0.txt`;
  `ReadMe.txt` / `Lisez-moi.txt` describe ASIO and the GPLv3 notice. Built
  `build/installer/VibeOrgan-Studio-Setup-0.2.0-Windows-x64.exe` (10.2 MB). Not installed.
- Not run: Studio GUI with ASIO by hand, the plug-in installer (it ships no PortAudio).

## Audio Settings device list shows every driver (2026-12-08)

- User report on the installed 0.2.0: "only the ASIO drivers are shown". Reproduced with the
  installed GUI on a copy of the session (driver "ASIO", no device): the Driver list held all
  five host APIs, but the Device list was filtered by the selected driver, so it showed only
  ASIO4ALL v2. The installed CLI also listed all drivers.
- `UI/SettingsView.*`: the Device list now shows every device of every driver;
  `syncAudioChoices` selects the driver of a chosen device and resets the device to
  "Default output" when another driver is chosen. Apply logic unchanged.
- Tests: `ctest -R "^vibeorgan_vpo_"` 11/11. A ctypes script (scratchpad) on the rebuilt GUI read
  both lists (all 8 outputs listed, accents correct), chose the WASAPI output (driver followed to
  Windows WASAPI) and then MME (device reset to Default output).
- Installer bumped to 0.2.1 and rebuilt.

## Device list filtered by the selected driver (2026-12-08)

- User request: with a driver selected (for example ASIO), the Device list must show only that
  driver's outputs. `SettingsView::updateAudio` filters again by the selected driver, and
  "System default" lists every output (this is the 0.2.0 behaviour; the earlier report came from
  the session keeping ASIO selected). Changing the driver rebuilds the list; a device of another
  driver falls back to "Default output". `syncAudioChoices` removed.
- Tests: `ctest -R "^vibeorgan_vpo_"` 11/11. The ctypes GUI script chose System default (8
  outputs), ASIO (ASIO4ALL only), Windows WASAPI (Realtek WASAPI only) and MME (2 MME outputs).
- Installer bumped to 0.2.2 and rebuilt.

## Release 0.2.0 (2026-12-08)

- Version 0.2.0 for the plug-ins, standalone and project (`cpp/config.h` PLUG_VERSION_HEX
  0x00000200 / STR "0.2.0", `cpp/CMakeLists.txt`, `VibeOrgan.iss`, README titles, Python window
  titles). The plug-in installer adds `GPL-3.0.txt` (not `ASIO_SDK.txt`) and a GPLv3 notice.
- Rebuilt `build/release`: CTest 20/20; VibeOrgan.exe, .clap and .vst3 report file version 0.2.0.
  `clap_test_host` and `vst3_test_host` (build/hosts) with the Chester bank: 24 passed checks
  each, 0 failures. Built `VibeOrgan-Setup-0.2.0-Windows-x64.exe`; not test-installed.
- GitHub release `v0.2.0`: plug-ins 0.2.0, Studio 0.2.0 and VPO 0.2.2 installers with SHA256SUMS.

## Pipe character, tremulant and Vox humana formant (2026-12-08)

- User request: work on the character of the pipes and the Vox humana, from web research, with
  all four proposed changes, and update the example organs. This was an explicit exception to the
  "do not change the sound of existing organs" rule. Research, measurements, factory values and
  limitations are in `docs/PIPE_CHARACTER.md`.
- Format: optional voice-wide `character` object (voice stays version 7). Fields, bounds and
  defaults are in `cpp/src/OrganSchema.h` (`schema::character`) and mirrored in
  `python/bank_io.py` (`CHARACTER_BOUNDS`). Every default is an exact bypass. The compiled bank is
  now `ORGAN_NATIVE_5` (wind flag after the version word, four per-pipe values); versions 1–4
  still load.
- Engine (`cpp/src`):
  - `PipeCompiler.cpp`: fixed-frequency formant section after H2–H8, faded near Nyquist and
    below 3 f.
  - `dsp/PipeModel.h`: per-pipe wind wander, wind sensitivity, and wind-dependent flue pitch
    through the jet delay.
  - `dsp/DspPrimitives.h`: `Delay::setDelay` / `restore`.
  - `dsp/Tremulant.h`: ±12 % cycle-to-cycle swing on every organ.
  - New additive ABI 2 function `vo_pipe_open_character`.
- Data: `python/pipe_character.py` (family table, idempotent application, re-solves the Vox humana
  H2–H8 trims so their compiled response is unchanged) was run on `factory_presets.json` and
  every example. The 18 organs and 4 tonal files with styled Vox humana banks were then replaced
  by the generators' output. `tune_catalogue.py --update` remeasured 225 changed configurations:
  all within 2 cents, 0 corrections, `docs/CATALOGUE_TUNING.json` updated.
- Editors:
  - Studio (Python): section "6. Pipe character (whole voice)" in the voice editor
    (`python/character_panel.py`), heard in the preview; the stop preview also uses the
    character.
  - Studio Native: "Pipe character (whole voice)" section (`cpp_studio/ui/editors.tcl`; bridge
    commands `voice_character`, `voice_character_set`, `voice_character_reset`; validation in
    `Documents.cpp`).
  - The Python reference DSP models the formant only.
- Tests run:
  - CTest `build/core` 10/10, with the new `voice_character_regression`: exact bypass,
    determinism, formant, wander, tremulant vibrato, validation.
  - Fresh VPO tree `build/charcheck`: 20/20 excluding `vibeorgan_vpo_ui`; the tree was deleted
    afterwards.
  - `build/studio` CTest 14/14, and Studio Native `--smoke` with `EditorSmoke.tcl` (new
    character block) passed.
  - Python: `test_pipe_character.py`, `test_character_panel.py`, `test_vox_humana.py`,
    `test_tonal_styles.py`, `test_zones.py` and `test_refactor.py` passed individually, then the
    full `run_regression.py --gui` passed: 29 suites, including the GUI suites.
  - Measured: flue vibrato 11–19 cents peak to peak for a 13-cent target; Vox humana formant
    +12 to +16 dB above H8 in the bass, with H2–H8 unchanged within 0.1 dB.
- Remaining issues:
  - Installers were not rebuilt.
  - No listening comparison with real organs was made.
  - Nothing is committed.
  - Comparison WAVs: `voix_humaine_*`, `montre_tremolo_*` and `gambe_celeste_*` in the
    session scratchpad.
- Files to examine: `docs/PIPE_CHARACTER.md`, `python/pipe_character.py`,
  `cpp/src/dsp/PipeModel.h`, `cpp/src/PipeCompiler.cpp`, `cpp/tests/character_test.cpp`.
- Follow-up: `build/vpo` rebuilt from clean (the earlier `organ_upgrade_regression` segfault came
  from the stale incremental tree). CTest 20/20 without the UI test, then `vibeorgan_vpo_ui`
  passed (29 s).
- Release 0.3.0 (user request: rebuild the installers with the new organs, commit and release).
  - Version 0.3.0 for the plug-ins, standalone, Studio and VPO (VPO moves from 0.2.2 so that all
    products share the release number): `cpp/config.h`, `cpp/CMakeLists.txt`,
    `cpp/resources/main.rc`, the three `.iss`, Python window titles and the READMEs.
  - `python/tests/compare_native_coefficients.py` skips the four character values and ignores the
    jet headroom in the delay capacity; `tests/reference_compile_organ.py` adds the formant.
  - `cpp/tools/plugin_hosts/host_common.cpp` reads the `ORGAN_NATIVE_5` wind flag.
  - Tests: see `TEST_REPORT.md` (release tree 21/21, hosts 24 checks each, Le Havre and Sézanne
    coefficients identical).
  - Installers built from the current `examples` (50 organs with the character): not
    test-installed.
  - Committed as `4bc0aa5` and pushed to `main`. GitHub release `v0.3.0` on that commit, with the
    three installers and `SHA256SUMS.txt` (downloaded again and verified) and English and French
    notes.
  - Follow-ups pushed: `7b95ad9` links the 0.3.0 release from `docs/README.md`; `10f342c`
    captions the screenshots as VPO 0.3.0 (the window shows no version number and its layout
    is unchanged from 0.2.2).
  - GitHub releases updated (user request). The `v0.3.0` tag was moved, with a forced push, from
    `4bc0aa5` to `c328de8`; only `VibeOrganVPO/docs/README.md` and `PROGRESS.md` differ, so the
    installers built from `4bc0aa5` match the tagged source. A bilingual "Source" section in the
    0.3.0 notes says so. The notes of v0.2.0, v0.1.0 and v0.0.1 start with a bilingual
    "Superseded by VibeOrgan 0.3.0" banner; their other text is unchanged. v0.3.0 is Latest.
  - This entry is committed after `c328de8`, so the tag no longer points at the head of `main`.
    The difference is again documentation only.
- Next action: listening comparison of the factory character values with recordings.

## Audible chiff on the example flues (2026-12-08)

- User request: raise the chiff of the examples so that it is slightly audible. This changes the
  sound of the example organs again (explicit user request).
- Measure (scratchpad `chiff/measure.py`): energy outside +-f/5 of every harmonic in the first
  max(60 ms, 6 periods), relative to the steady tone, native engine. Family medians over MIDI
  36-96 were about -30 dB (principals), -31 to -36 dB (mutations), -32 to -33 dB (open flutes),
  -34 to -36 dB (stopped flutes, Subbass) and -23 to -26 dB (strings). The noise follows
  `noiseAttack` linearly; a longer `chiffDecay` adds under 1 dB in that window.
- New flue-only character field `chiff_db` (-12 to +12 dB, default 0, exact bypass):
  - `cpp/src/OrganSchema.h` (`schema::character`) and `OrganDocumentInternal.h`.
  - `PipeCompiler.cpp` multiplies the compiled `noiseAttack` by 10^(dB/20), up to 2, and divides
    `noiseSustain`, so the steady breath is unchanged. The bank format does not change.
  - `vo_pipe_open_character` accepts 8 or 9 values.
  - Python: `bank_io` (`CHARACTER_BOUNDS`, `chiff_noise`), `native_pipe`, `character_panel` and
    `tests/reference_compile_organ.py`.
  - Studio Native: label in `editors.tcl`; the field list comes from the schema.
- Factory values (`python/pipe_character.py`): principals, mixtures and open flutes +6 dB,
  stopped flutes +5, Subbass +4, strings +2. The aim is a median near -24 dB.
  - The script added 1,787 `chiff_db` lines to `factory_presets.json` and 235 example files;
    no other line changed. All 1,769 example flue voices carry it.
  - The generators reproduce the delivered files: `sync_generated.py` found 0 differences.
  - The parameter rows do not change, so `docs/CATALOGUE_TUNING.json` stays valid.
- Measured: Principal +4 to +6 dB of attack noise (MIDI 48/60/72: -29.7/-31.8/-29.2 ->
  -23.7/-27.7/-24.0 dB); the steady breath is unchanged. Over all factory flues (MIDI 36-96
  every octave) the steady pitch moves at most 0.013 cent and the steady level under 0.1 dB.
- Tests run:
  - CTest `build/core` 10/10, with `voice_character_regression` extended for the chiff.
  - `test_pipe_character.py` and `test_character_panel.py` passed.
  - `compare_native_coefficients.py` on Le Havre: identical (pipe 1.3e-15).
  - `build/studio` CTest 14/14 and Studio Native `--smoke` with `EditorSmoke.tcl` passed.
  - The full `run_regression.py --gui` passed: 29 suites, including the GUI suites.
- Listening files: `principal_`, `bourdon_`, `flute_` and `octave_chiff_avant.wav` /
  `_apres.wav` in the scratchpad folder `ecoute_chiff`.
- Not done: no listening test set the target. `build/vpo` and `build/release` were not rebuilt
  with this change. The installers were not rebuilt. Nothing is committed.
- Files to examine: `cpp/src/PipeCompiler.cpp` (flue parameter loop), `python/pipe_character.py`
  (family table), `docs/PIPE_CHARACTER.md` (Chiff).
- Release 0.3.1 (user request: rebuild the installers, commit and release).
  - Version 0.3.1 in `cpp/config.h`, `cpp/CMakeLists.txt`, `cpp/resources/main.rc`, the three
    `.iss`, Python window titles and the READMEs.
  - `build/release` and `build/vpo` rebuilt from clean: release CTest 21/21, hosts 24 checks
    each (0.3.1), VPO 20/20 and `vibeorgan_vpo_ui`, Studio 14/14 (see `TEST_REPORT.md`).
  - Installers built from the current `examples`; not test-installed.
  - Committed as `3c2700d` and pushed to `main`. GitHub release `v0.3.1` on that commit, marked
    Latest, with the three installers and `SHA256SUMS.txt` (downloaded again and verified) and
    English and French notes.
  - GitHub release banners (user request): the notes of v0.3.0, v0.2.0, v0.1.0 and v0.0.1 start
    with a bilingual "Superseded by VibeOrgan 0.3.1" banner. It replaces the earlier 0.3.0
    banner, so each release has one banner; the other text is unchanged.
- Next action: listen to the WAV files and adjust the family chiff values if needed.

## Stronger chiff on stopped flutes (2026-12-08)

- User report after listening: the Bourdon chiff is not audible enough. Stopped flutes
  (`_STOPPED` in `python/pipe_character.py`) move from `chiff_db` +5 to +12 dB, the field maximum.
- Measured: with +5 dB the Bourdon's attack noise stayed at -30 to -37 dB from MIDI 60
  upwards. With +12 dB it reaches -25 to -31 dB, close to the principals at -24 to -28 dB.
  The Gedackt reaches the `noiseAttack` bound of 2 from about +10 dB.
- Steady state unchanged: pitch at most 0.034 cent, level 0.002 dB, on every factory stopped
  flute.
- Data: `pipe_character.py` changed 161 voices in `factory_presets.json` and 68 example files
  (only `chiff_db` 5 -> 12). `sync_generated.py` found 0 differences.
- Tests: `test_pipe_character.py`, `test_character_panel.py`, `test_zones.py`,
  `test_tonal_styles.py` and `test_refactor.py` passed. The full Python regression was not
  re-run. No compiled code changed.
- Listening files: `bourdon_chiff_{0,5,12}dB.wav` and `gedackt_chiff_{0,5,12}dB.wav` in the
  scratchpad folder `ecoute_chiff`.
- Release 0.3.2 (user request: prepare the installers, then commit and release). Version 0.3.2 in
  `cpp/config.h`, `cpp/CMakeLists.txt`, the local `cpp/resources/main.rc`, the three `.iss`,
  Python window titles and the READMEs. `build/release` and `build/vpo` rebuilt from clean:
  release CTest 21/21, hosts 24 checks each (0.3.2), VPO 20/20 and `vibeorgan_vpo_ui`, Studio
  14/14; full Python regression 29 suites (see `TEST_REPORT.md`). Installers not
  test-installed.
  - Committed as `fc36049` and pushed to `main`. GitHub release `v0.3.2` on that commit, marked
    Latest, with the three installers and `SHA256SUMS.txt` (downloaded again and verified). The
    English and French notes describe the stopped-flute change and keep the 0.3.1 notes below.
  - The notes of v0.3.1, v0.3.0, v0.2.0, v0.1.0 and v0.0.1 start with a bilingual "Superseded by
    VibeOrgan 0.3.2" banner, one banner each.
- Next action: confirm by ear; if +12 dB is still too weak, widen the `chiff_db` bound or lengthen
  the chiff.

## Folders renamed: VibeOrganPlugins and VibeOrganStudio (2026-12-08)

- User request: rename `cpp` to `VibeOrganPlugins` and `cpp_studio` to `VibeOrganStudio`, and
  update everything that refers to them. Both folders were moved with `git mv` (history kept).
  Earlier entries of this log and of `TEST_REPORT.md` keep the old names on purpose; read
  `cpp/...` there as `VibeOrganPlugins/...` and `cpp_studio/...` as `VibeOrganStudio/...`.
- Code and configuration:
  - `.gitignore`: the iPlug2 resource rule now names `/VibeOrganPlugins/resources/*`, so the
    local `main.rc` and `resource.h` stay ignored.
  - `VibeOrganStudio/CMakeLists.txt`: `add_subdirectory(../VibeOrganPlugins core)`.
  - `VibeOrganVPO/CMakeLists.txt`: Studio sources, plug-in UI, icon and license paths.
  - `VibeOrganPlugins/installer/vpo/VibeOrganVPO.iss`: `SetupIconFile`.
  - Path comments in the other `.iss`, CMake files and two Python modules.
  - The installers keep their relative paths, because the folder depth is unchanged.
- Documentation: paths updated in `AGENTS.md`, `VibeOrganVPO/CLAUDE.md`, the READMEs, the guides
  and the dated reports (42 files with the code). Only folder references changed.
- Build trees: `build/core`, `release`, `vpo`, `studio` and `hosts` cached the old source paths.
  They were deleted and configured again with the same options. Studio now needs
  `-DSTUDIO_TCL=<python>/tcl/tcl86t.lib -DSTUDIO_TK=<python>/tcl/tk86t.lib` on a fresh configure,
  as `dependencies/local/README.md` describes. The ignored root folder `build-studio-release`
  was not a build tree: it held only `package-update-wffnmwh2`, a temporary
  folder from 2026-12-02 that the user account could not list. The user deleted it from an
  elevated prompt; no `build-*` folder remains at the root.
- Tests:
  - CTest: core 10/10, release 21/21, VPO 20/20 and `vibeorgan_vpo_ui`, Studio 14/14.
  - CLAP and VST3 hosts: 24 checks each, 0 failures.
  - Studio Native `--smoke` with `EditorSmoke.tcl` passed.
  - `run_regression.py --gui` passed 29 suites, without `VIBEORGAN_NATIVE_LIBRARY`, so the
    default library lookup was also exercised.
  - The three `.iss` compiled into a temporary folder, which was then deleted; the published
    0.3.2 installers were not touched.
- Next action: none for the rename. The chiff of the stopped flutes still needs confirmation by
  ear.

## Example chiff lowered by 3 dB (2026-12-08)

- User request: the chiff of the examples must be 3 dB lower.
- `python/pipe_character.py`: every family value is 3 dB lower. Principals, mixtures and open
  flutes go from +6 to +3 dB, stopped flutes from +12 to +9 dB, the Subbass from +4 to +1 dB and
  strings from +2 to -1 dB (slightly below their original chiff). Reeds have no chiff.
- Data: `python pipe_character.py` updated 1,787 voices in 235 example files and
  `factory_presets.json`. Only the `chiff_db` lines changed (1,787 lines). The generator check
  (`sync_generated.py`) still reproduces the delivered files.
- Tests updated: `test_pipe_character.py` (Principal 3 dB; strings below principals) and
  `test_character_panel.py` (3 dB).
- Docs: the family table and a note in `docs/PIPE_CHARACTER.md`, the revision paragraph in
  `docs/CHIFF_VOICING.md`, and the chiff sentence in `README.md`.
- Tests: `test_pipe_character.py` and `test_character_panel.py` passed;
  `run_regression.py --gui` passed 29 suites.
- Listening files (before/after, same gain) for Principal, Bourdon and Open Flute were written to
  the session scratchpad, not to the repository.
- Not done: the published 0.3.2 installers still carry the previous chiff; a 0.3.3 release is
  needed to ship this change.
- Next action: confirm the new level by ear, then build and release 0.3.3 if the user asks.
- Release 0.3.3 (user request: rebuild the installers, commit and release). Version 0.3.3 in
  `VibeOrganPlugins/config.h`, `VibeOrganPlugins/CMakeLists.txt`, the local
  `VibeOrganPlugins/resources/main.rc`, the three `.iss`, Python window titles and the READMEs;
  the chiff notes in `README.md`, `docs/PIPE_CHARACTER.md` and `docs/CHIFF_VOICING.md` name 0.3.3.
  `build/release` and `build/vpo` rebuilt from clean: core 10/10, release 21/21, hosts 24 checks
  each (the plug-in reports 0.3.3), VPO 20/20 and `vibeorgan_vpo_ui`, Studio 14/14; full Python
  regression 29 suites (see `TEST_REPORT.md`). Installers not test-installed. Published as the
  GitHub release `v0.3.3`; older release banners point to 0.3.3.
- Documentation after 0.3.3 (user request: update the documentation; commit `de9dc5e`).
  `docs/PIPE_CHARACTER.md` gives the attack noise measured with the current factory values for
  twelve voices (MIDI 36 to 96 in steps of 4; medians: Principal -27.2 dB, Octave -27.1 dB,
  Open Flute -30.0 dB, Bourdon -29.3 dB, Gedackt -25.6 dB, Subbass -33.7 dB, Gambe -24.2 dB,
  Salicional -26.8 dB), the onset of the Principal at MIDI 60 (39.5 ms without chiff, 37.8 ms
  with +3 dB), and a limit stating that the levels were adjusted by ear.
  `docs/CHIFF_VOICING.md`: fixed a broken French sentence introduced by the 0.3.3 edit (the
  `v0.3.3` tag keeps it), presented +6/+4/+2 dB as the first values and added the new Principal
  level. No code or data changed.
- Next action: confirm the 0.3.3 chiff level by ear.
- Reverb presets and room assignments (user request: work on the reverb presets, add five more,
  assign them to the example organs, with web research on church acoustics; commit `92d96df`).
  Five new templates (09 Lutheran Gallery Church, 10 Timber-Roofed Village Church, 11 Southern
  Single-Nave Church, 12 Baroque Abbey Church, 13 Gothic Collegiate Church); 06 Gothic Cathedral
  Empty lowered to an 8.2 s mid RT60. `python/room_assignments.py` sets each catalogue organ's
  template; `python/reassign_rooms.py` rewrites only the acoustics of the 29 reassigned organs
  and organ 06; the eight composition demos follow organ 07. Sources, design and measured decays
  in `docs/REVERB_RESEARCH.md`. This changes the sound of 30 organs and the demos, at the user's
  request. Full Python regression: 23 suites.
- Release 0.3.4 (user request: run the CTest suites, build the installers that carry the
  examples and release). Version 0.3.4 in `VibeOrganPlugins/config.h`,
  `VibeOrganPlugins/CMakeLists.txt`, the local `VibeOrganPlugins/resources/main.rc`, the three
  `.iss`, Python window titles and the READMEs. `build/release` and `build/vpo` rebuilt from clean:
  core 10/10, release 21/21, hosts 24 checks each (the plug-in reports 0.3.4), VPO 20/20 and
  `vibeorgan_vpo_ui`, Studio 14/14; `run_regression.py --gui` 29 suites (see `TEST_REPORT.md`). Installers
  not test-installed. Published as the GitHub release `v0.3.4`; older release banners point to 0.3.4.
- Input all-pass diffusers (commit `40bd3e5`). Four series Schroeder all-pass filters (113, 79,
  197 and 149 samples at 44.1 kHz) diffuse the summed late excitation before the band split, in
  `RoomAcoustics.h` and `vibeverb_dsp.py`; native and Python late fields agree to 3e-15. The 13
  templates, 50 example organs and 8 compositions were recalibrated to the same C80 targets
  (`late_gain` 1 to 5 dB lower). Described in `docs/SHARED_FDN.md` and `docs/REVERB_RESEARCH.md`.
- Release 0.3.5 (user request: update the documentation, commit, push and release). The
  diffusers are described in `docs/MAINTENANCE.md`, `docs/MAINTAINER_GUIDE.md`, `docs/README.md`
  and `docs/README.en.md`. Version 0.3.5 in `VibeOrganPlugins/config.h`,
  `VibeOrganPlugins/CMakeLists.txt`, the local `VibeOrganPlugins/resources/main.rc`, the three
  `.iss`, Python window titles and the READMEs. `build/release` and `build/vpo` rebuilt from clean:
  core 10/10, release 21/21, hosts 24 checks each (the plug-in reports 0.3.5), VPO 20/20 and
  `vibeorgan_vpo_ui`, Studio 14/14; `run_regression.py --gui` 29 suites (see `TEST_REPORT.md`).
  Installers not test-installed. Published as the GitHub release `v0.3.5`; older release banners
  point to 0.3.5.
- Next action: listen to the reassigned organs and the diffused reverb, and adjust the room
  choices or templates by ear.
- Reverb decay and clarity revision (user request: research church acoustics on the web, set
  the presets' C80 and T60, update the example organs). Sources and tables in
  `docs/REVERB_RESEARCH.md` ("Decay and clarity revision"). Each template now has eight T30
  targets (surface shape stone/occupied/timber combined with ISO 9613-1 air absorption; St Paul's
  from the 1984/2022 measurements) and a mid-frequency C80 target from C80 = 3.38 - 6.20 ln T30,
  fitted to published church values. 05 goes from 6.85 to 5.6 s mid, 06 from 8.2 to 7.3 s.
  New `python/room_metrics.py` (octave T30, EDT, C80; `fit_decay` searches the nominal FDN
  decays, since band-filter overlap lengthens the 2-8 kHz T30); `shared_fdn_calibration.py`
  calibrates `late_gain` on the 500 Hz / 1 kHz C80 instead of the broadband value, which was
  2 to 6 dB above the mid C80. Templates regenerated (`church_presets.py`), then the 50 organs
  (`reassign_rooms.py`), the 8 compositions and `recalibrate_examples.py`: only `rt60_bands`
  and `late_gain` change. `test_zones.py --measure` checks the targets: T30 within 0.3 % up to
  1 kHz, within 13 % at 2-8 kHz; C80 on target. CTest core 10/10, release 21/21, Studio 14/14.
- Release 0.3.6 (user request: commit, push and release). Reverb revision committed as
  `5f3188c`. Version 0.3.6 in `VibeOrganPlugins/config.h`, `VibeOrganPlugins/CMakeLists.txt`,
  the local `VibeOrganPlugins/resources/main.rc`, the three `.iss`, Python window titles and the
  READMEs. `build/release` and `build/vpo` rebuilt from clean; results in `TEST_REPORT.md`.
  Installers not test-installed. Published as the GitHub release `v0.3.6`; older release
  banners point to 0.3.6.
- Next action: listen to the revised rooms; the targets were not checked by ear.

## Example chiff lowered by another 3 dB (2026-12-11)

- User request: lower the chiff of the example organs by 3 dB. The family table in
  `python/pipe_character.py` drops by 3 dB: principals, mixtures and open flutes from +3 to
  0 dB (no added chiff), stopped flutes from +9 to +6 dB, Subbass from +1 to -2 dB, strings
  from -1 to -4 dB. Reeds have no chiff. Running the module rewrote 1,787 flue voices in 235
  example files (organs, compositions, stops, voices, tonal libraries) and
  `factory_presets.json`; only the `chiff_db` lines changed, so the stops and the library stay
  consistent with the organs and a regeneration reproduces them.
- Tests updated (`test_pipe_character.py`, `test_character_panel.py`: Principal 0 dB). Docs:
  `docs/PIPE_CHARACTER.md` (table and note), `docs/CHIFF_VOICING.md`, `README.md`,
  `examples/README.md`. The attack noise was not measured again; it follows `noiseAttack`
  linearly, so about 3 dB below the 0.3.3 measurements.
- Follow-up user requests: raise the chiff by 1 dB, then at least +1 dB for every pipe, then
  strings at +0.5 dB. Final values: principals, mixtures, open flutes and Subbass +1 dB,
  strings +0.5 dB, stopped flutes +7 dB. Same module run; only `chiff_db` lines change; tests and docs updated.
- Chiff study (user request: web study, the chiff must be slightly audible and natural;
  the user then chose all three proposed changes). No source gives a chiff level in dB;
  Castellengo 1999 (mouth sounds 25-40 ms, very variable), Keeler via Castellengo (transients
  25-50 periods) and Pykett (nicking, Silbermann chuff, pipe-to-pipe variation) support
  the changes. New flue-only character fields `chiff_periods` and `chiff_spread_db`
  (`OrganSchema.h`, `PipeCompiler.cpp` `chiffShape`, `bank_io.chiff_shape`, both voice
  editors, `native_pipe`, reference compiler, ABI accepts 8, 9 or 11 values). Factory: 20
  periods (stopped flutes 45), 30 ms floor, peak +15 log10 of the shortening, spread 2 dB
  (0 to 2 dB per pipe from register and note), Classical style +1 dB. Measured median
  attack noise within 1 dB of the previous values (table in `docs/PIPE_CHARACTER.md`;
  scratchpad script `chiff/measure.py`). Native and reference coefficients identical on
  Le Havre (pipe 1.3e-15). `pipe_character.py` rewrote 1,787 voices, chiff keys only.
- Release 0.3.7 (user request). Version 0.3.7 in `VibeOrganPlugins/config.h`,
  `VibeOrganPlugins/CMakeLists.txt`, the local `VibeOrganPlugins/resources/main.rc`, the three
  `.iss`, Python window titles and the READMEs; the chiff notes name 0.3.7. `build/release` and
  `build/vpo` rebuilt from clean; results in `TEST_REPORT.md`. Installers not test-installed.
  Published as the GitHub release `v0.3.7`; older release banners point to 0.3.7.
- Next action: listen to the examples and confirm the chiff level by ear.

## Architectural SDN integration (2026-12-12)

- User request (`prompt3.txt`): integrate the shared scattering delay network into every
  VibeOrgan application, with an engine selector, without duplicating the DSP. Details in
  `docs/SDN_IMPLEMENTATION.md`, "Engine integration".
- Shared engine changes:
  - optional `acoustics.room` keys (`late_engine`, `sdn_space`, `direct_gain`, SDN
    all-passes, air);
  - bank `ORGAN_NATIVE_6` with an acoustic trailer;
  - two SDN buses per zone; first-order exclusion; microphone directivity;
  - `setLateReverbModel` (live, tail kept), `prepareLateReverb`, `setAcousticBalanceDb`;
  - `wetFromDb` reaches fully wet at +24 dB.
- VPO: the Audio Settings room form shows `late_engine`, `sdn_space`, `mic_l` and `mic_r`
  as drop-down lists (`FormEntry::Kind::Choice` in `UI/JsonForm.*`, `UI/SettingsView.cpp`).
  The keys are saved in the session acoustic overrides as before.
- Tests: `build/vpo` rebuilt; `ctest -R ^vibeorgan_vpo_` 11/11 passed (UI test extended
  for the choices). Core, Studio, plugin and host results are in `docs/SDN_IMPLEMENTATION.md`.
- Next action: listen to the SDN spaces and check the Audio Settings form at 800 × 600.

## Architectural SDN: 24 calibrated presets (2026-12-12)

- User request (`prompt4.txt`): research with verified sources, 24 SDN presets (eight
  families × Clear / Neutral / Warm), an offline calibration tool, and examples updated
  where relevant. Details:
  - `docs/SDN_ACOUSTIC_RESEARCH.md` (sources, conventions, results);
  - `docs/SDN_IMPLEMENTATION.md`, "Step 4";
  - report `docs/sdn_calibration_report.json`.
- VPO: the room form lists the 24 SDN spaces from `organ::sdn::sdnPresetKeys`
  (`UI/JsonForm.cpp`, `choicesFor`).
  - `sdn_decay` (space / room) is a new choice.
  - A legacy key (`chapel`, …) is shown as its current key.
  - UI test extended.
- Tests:
  - `build/vpo` ctest **24/24 passed**; core 13/13 and Studio 17/17;
  - CLAP and VST3 hosts: 0 failures;
  - Python: 23 suites.
- Handoff for another agent: `docs/SDN_HANDOFF.md`.
- Next action: listen to the 24 spaces in `space` mode. In VPO, check that the
  24-item list stays usable at 800 × 600.

## Architectural SDN only, coupled volumes (2026-12-12)

- User request: integrate the coupled-volume SDN (one weight per opening), update the
  presets and the example organs, and stop offering the late FDN. Details:
  `docs/SDN_IMPLEMENTATION.md`, "Step 6".
- VPO: the room form hides `late_engine` and the FDN-only keys (`size`, `diffusion`,
  `modulation`, `spin`, `wander`) of a room; they stay in the document
  (`UI/JsonForm.cpp`, `formEntries`). UI test updated.
- Tests: `build/vpo` ctest **24/24 passed**; core 13/13, Studio 17/17; CLAP and VST3
  hosts 0 failures (Chester).
- Next action: check the room form at 800 × 600; listen to the Cathedral spaces.

## Jet-drive flue pipes, style fix and release 0.4.0 (2026-12-13)

- Jet-drive flue model (`docs/jet_drive/`, five steps), tremulant level swing restored (jet
  level ~ wind^0.7), and the Classical/Romantic styles fixed: `voiced_speech` no longer
  changes the held pressure of jet voices, and the style profiles are solved on the compiled
  H2-H8 response (`pipe_character.offset_trims`). Examples, loudness table and level curves
  regenerated. Details: `docs/jet_drive/JET_DRIVE_REPORT.md` § 6.4 and § 6.5.
- Release 0.4.0 (user request). Version 0.4.0 in `VibeOrganPlugins/config.h`,
  `VibeOrganPlugins/CMakeLists.txt`, the local `VibeOrganPlugins/resources/main.rc`, the three
  `.iss`, Python window titles and the READMEs. `build/release` and `build/vpo` rebuilt from
  clean; results in `TEST_REPORT.md`. Python regressions not run for this release (user
  request). Installers not test-installed. Published as the GitHub release `v0.4.0`; older
  release banners point to 0.4.0.
- Next action: listen to the jet-drive examples and both styles.

## Release 0.4.1 (2026-12-14)

- Python regression after 0.4.0: `docs/CATALOGUE_TUNING.json` refreshed for the styled voices
  (`tune_catalogue.py --update`: 0 corrections) and `test_tonal_styles.py` aligned with the jet
  held pressure (jet voices measured natively); 33 suites passed (commit `e164ccc`).
- Documentation: style rules and regeneration order in `docs/MAINTAINER_GUIDE.md`;
  `docs/jet_drive/JET_DRIVE_REPORT.md` § 6.5, `TEST_RESULTS.md` § 6.1, `PROGRESS.md`.
- Release 0.4.1 (user request), same sound as 0.4.0. Version 0.4.1 in the same files as 0.4.0.
  `build/release` and `build/vpo` rebuilt from clean; results in `TEST_REPORT.md`. Python
  regressions not run for this release (user request). Installers not test-installed.
  Published as the GitHub release `v0.4.1`; older release banners point to 0.4.1.

## String level and release 0.4.2 (2026-12-14)

- Styled jet voices keep the perceived level change their style had on the original loop
  (`python/style_levels.py`, `style_levels.json`; `docs/jet_drive/JET_DRIVE_REPORT.md` § 6.6).
  Strings in the styled example organs had lost 0.4 to 1.6 dB per pipe; now within 0.13 dB per
  voice and 0.8 dB in the full engine. Examples, loudness table and tuning report regenerated;
  Python regression 33 suites passed (commit `0175fcb`).
- Release 0.4.2 (user request). Version 0.4.2 in the same files as 0.4.0. `build/release` and
  `build/vpo` rebuilt from clean; results in `TEST_REPORT.md`. Python regression not rerun: it
  passed on the released code. Installers not test-installed. Published as the GitHub release
  `v0.4.2`; older release banners point to 0.4.2.
- Next action: Quintaton 16 (derived Quintadena voice) is 6 dB too soft in organ 47.

## Reed levels, flue compass voicing and temperaments (2026-12-15)

- Reed levels (user request, web research): reed stops of the example organs raised relative
  to their principal 8 and given a compass slope (`python/reed_levels.py`,
  `reed_levels.json`, applied by `export_organs.build_organ`); reed tail H9-H16 in
  `PipeCompiler.cpp` and `harmonic_voicing.py`, not for formant voices. Details:
  `docs/REED_LEVELS.md`.
- Items of "a corriger.txt": treble balance (`flue_level_curve.py`, knee C4, -3 dB per
  octave), bass/treble timbre (compass tilt on open pipes in `jet_drive_trims.py`), faster
  principals (`jet_growth` 0.5), shorter attack and release glide (`dsp/PipeModel.h`), harmonic
  flutes with a half-length hole (character field `node_hole`, schema count 25), Cromorne and
  Vox humana reviewed. Details: `docs/FLUE_COMPASS_VOICING.md`.
- Vox humana: two attempts to strengthen the formant failed (cancelled by the trim
  compensation, or level jumps up to 4 dB and pitch failures); the voice stays as before. A
  stronger formant needs a revoicing with level calibration.
- Organ 06 master 7 -> 3.5 dB (full registration peaked at 1.33 after the reed raise).
- `tune_catalogue.py`: harmonic-ratio estimator locks are measured on the spectrum (9 Vox and
  Regal notes were reported out of tune, correct to 0.04 cent).
- Temperaments: 11 temperaments shared by the plugin, Studio and VPO (`PitchResampler.h`,
  `pitch_resampler.py`, settings and session files).
- Examples, factory voices, tonal styles, compositions, loudness, style and reed tables and
  `docs/CATALOGUE_TUNING.json` regenerated (`tune_catalogue --update`: 0 corrections, 0
  failures).
- Tests: VibeOrgan `build/vpo` rebuilt, CTest 24/24 passed (plus `vibeorgan_vpo_ui`);
  vibeorgan-multiplatform `build/core` 14/14 and `build/vpo` 24/24 passed; Python regression
  27 suites passed, GUI suites and `--gui` variants passed.
- vibeorgan-multiplatform: same sources and regenerated data; Qt changes (node_hole in
  `VoiceTab.cpp`, temperaments in `StudioWindow.cpp` and `QtUI/SettingsView`) not compiled:
  Qt 6 is not installed on this machine.
- Remaining: 22 reed stops reach the +12 dB cap; 19 of them are within 1.6 dB of their target,
  three are further below (organ 27 Bombarde 16 by 5 dB, organ 26 Clairon 4 by 3.4 dB, organ 08
  Clarionet 8 by 2.1 dB). Vox humana formant; listening.

## Release 0.4.3 (2026-12-15)

- Release 0.4.3 (user request) with the reed levels, flue compass voicing, harmonic flute hole
  (Studio and the Python voice editor show **Mid-length hole** in the Air jet section) and the
  temperaments. Version 0.4.3 in the same files as 0.4.2. Results in `TEST_REPORT.md`.
  Installers not test-installed. Published as the GitHub release `v0.4.3`; the 0.4.2 release
  points to 0.4.3.

## Sleep prevention during playback (2026-12-15)

- User request: VPO keeps the computer awake while it plays. `Application/SleepInhibitor.*`
  holds a Windows power request (`PowerRequestSystemRequired`, reason "VibeOrgan VPO is
  playing") from a successful `Pa_StartStream` until `VpoAudioHost::stop` (stream stop, audio
  reconfiguration, ASIO panel, exit). Control thread only; the audio callback is unchanged.
  Covers the GUI and `--play`. Also `PowerRequestDisplayRequired` (user request): the screen
  stays on while playing; if only that request fails, the computer is still kept awake.
- Made optional (user request), off by default: session `keep_awake`, Audio Settings
  **While playing** list, CLI `--keep-awake on|off`. The inhibitor moved out of
  `VpoAudioHost`: the control loop (`ConsoleController::run`) holds it while `keepAwake` and
  `audioRunning`; `Main.cpp` holds it during `--play`.
- Administrator rights (user decision, after being told power requests work without them):
  the option is honoured only in an elevated process (`SleepInhibitor::permitted`, token
  elevation). Otherwise Apply audio stores `false`, the list returns to **Allow sleep** and the
  status shows `SleepInhibitor::deniedMessage`; a saved `true` is reset at startup (GUI notice,
  CLI warning). VPO never requests elevation itself.
- Tests: `build/vpo` rebuilt; all 11 `vibeorgan_vpo_*` tests passed, including
  `vibeorgan_vpo_ui` (applies `keep_awake`; run non-elevated, so it checks the refusal,
  the `false` setting and the message) and `vibeorgan_vpo_session` (round-trip and
  default off). CLI rejects `--keep-awake maybe`. The **While playing** list, the elevated path and
  the CLI startup warning were not exercised live; the live power request was not checked with `powercfg /requests` (elevated).

## Generic example organs, catalogue moved to bonus/ (2026-12-15)

- User request: the example organs move to `bonus/` (ignored by git); `examples/organs` gets
  the first three organs of the user's `orgues.txt`, built per `consignes.txt` (generic
  instruments of the style, coherent church, reeds louder than foundations, speech and
  transients by style, web research). Details and sources: `docs/GENERIC_ORGANS.md`.
- `python/generic_organs.py`: 01 Central German Baroque 1740 (3 manuals + pedal, 38 stops),
  02 French Symphonic 1880 (3 + pedal, 50 stops), 03 French Classical 1750 (4 + pedal, 40
  stops). Reed levels by `reed_levels.py` (now per division for duplicated names, Écho -6 dB),
  flue levels fitted to BYU Organ Stop Library targets (`generic_levels.json`, cap +9 dB),
  reed speech fixes on embedded voices only (Hautbois, Basson, Vox humana, Bombarde, Posaune,
  Clarinette), pitch pass `generic_organs.py tune` -> `docs/GENERIC_TUNING.json` (2,993 cases,
  73 corrections, 0 failures). `tune_catalogue.tune()` reusable; its JSON reads are now UTF-8
  (they decoded cp1252 on Windows and corrupted accented stop names on write-back).
- Engine limit raised to five divisions / ten zones (user choice) for the four-manual organ:
  `OrganEngine.h` `maxDivisions = 5`, state arrays sized by it, `PitchResampler::zones = 10`,
  `maximumSdnSources = 20`, document reader, Studio and Python editors.
- Catalogue: the 50 organs moved to `bonus/organs` (git index: deleted, files kept, not
  committed); `export_organs.export` writes there; re-export into a scratch folder is
  identical to the moved files. Catalogue scripts and tests read `bonus/organs`;
  `run_regression.py` skips 13 catalogue suites when it is missing. Fixture tests that only
  needed an organ use `examples/organs/02 French Symphonic` (couplers, pipe stereo, pitch
  resampler, offline parallel, bridge, GUI smoke, native migration, UI audit). The core CTest
  fixture `ORGAN_TEST_BANK` defaults to the Le Havre organ in `bonus/` (its room calibrates
  `acoustic_integration`; none of the three new rooms fits those bounds), unset without it.
  VPO: fixtures use the Symphonic organ, `Examples/french-symphonic.vpo.json` (renamed),
  `vibeorgan_vpo_ui` takes the catalogue folder as an optional second argument;
  `testController` uses the Symphonic and Classical organs.
- Test changes for room delay: the Symphonic cathedral delays the direct sound by 88 ms;
  `character_test` measures chiff energy from the onset, `test_native_migration` renders
  16384 frames.
- VPO console with five divisions: at 720x480 the divisional pistons of the narrow jambs fell
  below the 28 px touch width (`vibeorgan_vpo_ui`). `ConsoleGeometry::layoutColumn` now wraps
  pistons onto further rows only when one row cannot keep 28 px; existing layouts unchanged.
  `vibeorgan_vpo_console` checks catalogue organs (01, 02 Le Havre, 35): registered only when
  `bonus/organs` exists. `AudioTest` short-note check renders 24 blocks (cathedral delay).
- Tests (2026-12-15): `build/core` 14/14 (fixture Le Havre from `bonus/`; document test on the
  3 examples, the compositions and the 50 catalogue organs). `build/vpo` clean build 25/25,
  including `vibeorgan_vpo_ui` (3 examples + 8 compositions + 50 catalogue organs, 11 window
  sizes). `build/studio` 18/18 (cache fixture moved to `bonus/`). `build/release` plugins
  (CLAP, VST3, app) built; not run in a host. `test_generic_organs.py` passed; switched
  fixture suites passed (couplers, pytest native migration, pipe stereo, pitch resampler,
  offline parallel, catalogue additions/extra).
- Existing build trees keep `ORGAN_TEST_BANK` in their CMake cache: reconfigure with
  `-DORGAN_TEST_BANK=<repo>/bonus/organs/02 French Romantic - Le Havre - Sacre Coeur.organ.json`.
- User decision: the bonus organs (`bonus/organs`) no longer count in VibeOrgan. The product
  examples are the three generic organs and the compositions; tests that read `bonus/` are
  optional extras.
- User request: remove the tests that depend on `bonus/`. Supersedes the skip logic, the
  `bonus` fixtures and the optional catalogue argument above.
  - Deleted: `test_catalogue.py`, `test_documented_organs.py`,
    `tests/test_catalogue_additions.py`, `tests/test_catalogue_extra.py`,
    `VibeOrganVPO/Tests/ConsoleTest.cpp` (`vibeorgan_vpo_console`).
  - Catalogue-only checks removed: the documented layouts of `test_instrument_placement`,
    style names in `test_tonal_styles`, the catalogue reproduction in `test_zones`, the
    embedded Vox humana count, the absent keys in `test_mutations`, the Sézanne comparison in
    `test_compositions`, and the "within 5 dB of the FDN" bound of `acoustic_integration`
    (calibrated on Le Havre's room; the values are still printed).
  - Loops over the catalogue now run over the three example organs (`test_organ_model`,
    `test_organ_playback`, `test_unified`, `test_mutations`). Fixture-only uses moved to
    `examples/organs/02 French Symphonic` (the default `ORGAN_TEST_BANK`, and
    `tests/test_offline.py::test_coupled_reed`, no longer skipped). Le Havre counts were
    generalized (engines per zone, four harmonic flutes); the shared pedal label in the
    layout editor GUI test is built in the test.
  - `run_regression.py` has no catalogue skip any more.
- Tests after the removal (2026-12-15):
  - `build/core` 14/14, `build/vpo` 24/24 (including `vibeorgan_vpo_ui`), `build/studio`
    18/18, all with the Symphonic fixture.
  - `python/run_regression.py`: 26 suites passed. `pytest tests/`: 26 passed, 1 skipped.
  - GUI variants passed: audit fixes, organ playback, instrument placement, unified, couplers,
    UI audit, GUI smoke, bridge.
- Still reading `bonus/` (tools, not tests): `export_compositions.py` (the compositions'
  source is Sézanne), `reed_levels.py fit` default, `tune_catalogue.py`, `reassign_rooms.py`,
  `tests/compare_native_refactor.py` (now on examples).
- Next action: user review and listening to the three organs; commit when asked.

## Source folders moved to sources/windows (2026-12-15)

- User request: `VibeOrganPlugins`, `VibeOrganStudio` and `VibeOrganVPO` now live in
  `sources/windows/` (`git mv`, history and uncommitted changes kept).
- Root-relative paths gained two levels:
  - CMake: examples, dependencies, iPlug2, plugin_hosts.
  - Installers: build, examples, output folder.
  - VPO example session and FORMATS sample: organ path.
  - Folder README links.
  Links between the three folders are unchanged.
- `.gitignore` plugin resources path updated.
- Current docs and code comments now name `sources/windows/...` (README, AGENTS, CLAUDE,
  docs guides, python comments). Dated reports and logs are unchanged.
- Build commands now use `cmake -S sources/windows/VibeOrganPlugins` (or
  `.../VibeOrganStudio`). Existing build trees must be reconfigured: CMake refuses a cache
  made from another source folder. `build/core`, `vpo`, `studio` and `release` were
  reconfigured (cache deleted, same options).
- Tests after the move (2026-12-15), clean builds from `sources/windows`:
  - `build/core` 14/14, `build/vpo` 24/24 (including `vibeorgan_vpo_ui`), `build/studio` 18/18.
  - `build/release` plugins (CLAP, VST3, app) built.
  - The three installers compiled with the new paths into `build/installer/dev` (version
    still 0.4.3, not released, not test-installed).

## Documentation update (2026-12-15)

- User request: documentation brought up to date with this session's changes.
  - `README.md`: build folders table (`sources/windows`), examples paragraph, new section
    "Changes since 0.4.3 (not released)" (example organs, five divisions, VPO sleep option,
    source folders).
  - `examples/README.md` rewritten: the three organs with their stop lists, generated from the
    delivered files, instead of the historical catalogue notes; SDN section.
  - Overview READMEs (`docs/README.md`, `docs/README.en.md`) and MIDI READMEs (test fixture):
    no catalogue.
  - `docs/MAINTAINER_GUIDE.md`: "where to change" row for the example organs.
  - `docs/SDN_IMPLEMENTATION.md`: `maxZones = 10`.
  - VPO `README.md` and `ARCHITECTURE.md`: five divisions, `SleepInhibitor`.
- Research and dated measurement documents still describe the catalogue organs they measured;
  unchanged.

## Release 0.5.0 (2026-12-15)

- User request: commit, push and release. Work committed as `6cbbe86`; every product moved
  to 0.5.0 (minor version: the example catalogue is replaced, the format accepts five
  divisions and the sources moved).
- Plugin host README uses the French Symphonic bank (the Chester organ is no longer in
  `examples`).
- Checks in `TEST_REPORT.md`. Installers built in `build/installer`, not test-installed.

## Release 0.6.0 (2026-12-15)

- User request: study the jet-drive geometry with the impedance coupling (prompt3), regenerate
  the three example organs with it, build and test on Windows and Linux, then commit, push and
  release with the Windows installers and the Linux Debian packages.
- The impedance mouth coupling becomes the jet-drive default; the legacy coupling stays
  selectable for A/B tests (`VIBEORGAN_JET_COUPLING=legacy`). Report:
  `docs/jet_drive/07_GEOMETRY.md`.
- Fixed a dangling pointer in `compilePipe` and `compileResonator`, and the click criterion of
  `acoustic_integration` (compared with the same span rendered without switching).
- Every product moved to 0.6.0 (minor version: the flue model and the example organs change,
  and banks with jet record 2 cannot be read by 0.5.0). Checks in `TEST_REPORT.md`.

## Seven new generic example organs (2026-12-16, released in 0.6.1)

- User request: create every organ of `orgues.txt` following `consignes.txt` (web research on
  styles, relative stop levels with reeds above the foundations, attack and release by style,
  timbres, richer bass). Organs 01-03 existed; 04-10 are new. Nothing is committed.
- New organs (`python/generic_organs.py`): 04 North German Baroque 1690 (42 stops), 05 French
  Romantic 1850 (25), 06 German Romantic 1890 (45), 07 Italian Renaissance 1600 (12), 08 Iberian
  Baroque 1750 (28), 09 English Romantic 1900 (45), 10 French Neoclassical 1960 (40). Organs 01-03
  are byte-identical to before.
- Engine and C++ unchanged. Python changes:
  - `generic_organs.py`: the seven specs, their level targets, Iberian split ranks (bajos to c1,
    tiples from c-sharp1), a drawn pull-down coupler for the Italian pedal, organ selection by
    number for export and `fit-levels`, a C1/G1 fallback for short pedals.
  - `reed_levels.py`: Iberian and German romantic schools, division offsets per organ type,
    name offsets (Tuba +7, reeds en chamade +3, Cornopean -1.5), `Principale`/`Flautado` as
    reference principals.
  - `shared_fdn_calibration.py`: C80 target from the T30 fit for presets outside 01-13.
  - Tests: ten organs in `test_generic_organs`, `test_zones`, `test_full_registrations`;
    `test_organ_model` plays the top note within the compass (Italian manual ends at a2).
- Decisions taken without the user: the romantic Gambe16 bass is up to 2.1 cents flat at
  C1-E1 (jet drive, not correctable by `tune`), so the 16' pedal string became a Zartbass 16
  (06) and an Echo Bourdon 16 (09); organ 05 master -5 dB (full Great peaked 1.25 in its room);
  06 Schwellwerk -4 dB so its Trompete reaches its target.
- Docs: `GENERIC_ORGANS.md` (dispositions, rooms, levels, speech, limits, sources),
  `REED_LEVELS.md`, `examples/README.md` (stop lists), README ("Changes since 0.6.0"), docs
  READMEs, VPO README, `SDN_HANDOFF.md`.
- Listening demos and speech report: `build/listening/generic_organs/`.
- Next action: user listening and review; commit when asked.

## Release 0.6.1 (2026-12-16)

- User request: release 0.6.1 with the new example organs.
- Every product moved to 0.6.1 (patch version: only the example organs and the installer
  read-me files change; the engine and the bank format are those of 0.6.0).
- The installer read-me files give ten example organs instead of 50.
- A WSL failure (service stuck in StopPending) interrupted the release; the Linux checks and
  packages were done after a Windows restart. Checks in `TEST_REPORT.md`.
- Same day, after the release: the US patent notice on the SDN (US 8,908,875 B2) was added to the
  READMEs, the release notes, the installer read-me files and the Debian packages. The installers
  and packages of 0.6.1 were rebuilt from the same binaries and replaced on the GitHub release.
- `PATENTS.md` (patent study) added and linked from the READMEs, the release notes, the installer
  read-me files and the Debian copyright; the 0.6.1 installers and packages were rebuilt and
  replaced a second time.

## Release 0.6.3 (2026-12-18)

- User request: "Fais une release" after the string and celeste voicing (`f69d149`).
- Every product moved to 0.6.3, including Studio (0.6.2 was a Studio-only release). Patch
  version: the example organs, stops and compositions change; the engine, the bank format and
  the document schema are those of 0.6.0.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.6.3.md`.

## Release 0.6.4 (2026-12-19)

- User request: "committe, pousse et fais une release si nécessaire" after the Vox humana
  revision (`22f75de`) and the pipe synthesis of the Python engine (`9887885`).
- Every product moved to 0.6.4. Patch version: the example organs, voices and stops change; the
  C++ engine, the bank format and the document schema are those of 0.6.0.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.6.4.md`.

## WAV recording (2026-12-19)

- User request: record the final mix to WAV from VPO, 24-bit at the stream rate, Record button
  with a timer and a keyboard shortcut (Ctrl+R, no MIDI Learn), timestamped file names, an
  optional start on the first note, Windows and Linux.
- `Audio/WavRecorder.*` (both trees), tapped in `VpoEngineBridge::render`; commands
  `ToggleRecording` and `SetRecordOnFirstNote`; session `recording` object; header buttons
  **Record** and **On 1st note** (`ConsoleGeometry`, brand hidden when the window is too narrow).
- Tests: new `vibeorgan_vpo_recording` (format, tail end, first note, empty recording, clipping,
  session, bridge render without allocation, samples equal to the output). Linux: all 37 CTest
  entries pass. Windows (MSVC, Release): no warning in the changed files, the 11
  vibeorgan_vpo_ tests pass. Not yet tried by ear in the application.

## Release 0.6.5 (2026-12-19)

- User request: "committe, pousse, fais une release" after the WAV recording (`30f07c8`).
- Every product moved to 0.6.5. Patch version: only VPO changes (Windows and Linux); the C++
  engine, the bank format and the document schema are those of 0.6.0, and the example organs
  those of 0.6.4.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.6.5.md`.

## Release 0.6.6 (2026-12-19)

- User request: "committe pousse et fais une release" after the wind supply work (`f8d02b8`).
- Every product moved to 0.6.6. The ten example organs have an enabled bellows reservoir per
  division; the reservoirs run once for all source clocks (Windows, Linux and Python engines).
- The 0.6.5 notes said the engine was unchanged, but 0.6.5 already contained the bellows model,
  unused by the example organs. The 0.6.6 notes correct this.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.6.6.md`.

## Coupled reverberation (2026-12-20)

- User request: replace the SDN with coupled FDNs, with a single FDN as an option; stereo image
  sources per zone; new presets and example organs set on generic churches; documentation.
- Engine (both trees): `src/reverb/` replaces `src/sdn/`, bank `ORGAN_NATIVE_8`, C ABI 5. See
  `docs/REVERB_IMPLEMENTATION.md`.
- VPO: the room form offers **Late reverberation** (single or coupled volumes) with the decay and
  level of the second volume; the zone form offers **Chest width**. Rooms of earlier documents
  are upgraded when the form is opened or the organ is loaded (`JsonForm.*`, `UiTest.cpp`).
- Released in 0.7.0.

## Release 0.7.0 (2026-12-20)

- User request: update the documentation, commit, push and make a release, after the coupled
  reverberation (`29107cb`).
- Every product moved to 0.7.0. Minor version: new late reverberation, bank `ORGAN_NATIVE_8`,
  C ABI 5, new example rooms.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.0.md`.

## Engine optimisation, version 0.7.1 (2026-12-20)

- User request: optimise the engine without changing the sound (one dispatch for the twelve
  pitch groups, block rendering of the pipes, room of the previous tile beside the pipes),
  then commit and push. Pushed to a working branch only: not released, not merged into `main`.
- `std::stable_sort` in `mixSegments` allocated on the audio thread with libstdc++
  (`vibeorgan_vpo_audio` failed on Linux); replaced by an in-place insertion sort.
- Every product moved to 0.7.1. Checks in `TEST_REPORT.md`.

## Release 0.7.1 (2026-12-21)

- User request: commit and push the engine optimisation and the reverberation change to `main`,
  then make a release.
- Scattered early reflections (`97becca`, both trees): part of each image source is spread by
  all-passes into a dense cluster; see `docs/REVERB_IMPLEMENTATION.md`, Scattering.
- `test_generic_organs.py` failed after the scattering: the export calibrates `late_gain` on the
  C80 target, and the scattered clusters lowered C80 by 0.3 to 0.45 dB. On the user's choice,
  `python/update_example_rooms.py` recalibrated the ten example organs (late gain 5 to 9 % lower)
  and the composition demos (12 % lower); only `late_gain` changed.
- The root `README.md` and the Debian changelog had kept 0.7.0 text; updated.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.1.md`.

## Release 0.7.2 (2026-12-21)

- User request: give each zone its own inputs to the late networks, fill the start of the late
  field with an early diffuse field, recalibrate the rooms, then push to `main` and release.
- Per-zone late inputs (`e8a3204`, both trees): uncorrelated zone tails.
- Early diffuse field (`461537b`, `012582c`, both trees): velvet noise fills 35 % of the energy
  the network has not built yet (`LateReverb::earlyFieldShare`). A full fill kept C80 1.5 to
  2.8 dB above the target whatever `late_gain`: `update_example_rooms.py` drove most rooms to
  the 4.0 ceiling. On the user's choice the share was lowered to 35 %.
- `update_example_rooms.py` then recalibrated the example organs (`b248d1c`): `late_gain` 12 to
  50 % higher than in 0.7.1, 29 % for the composition demos; C80 on target in every room, no room
  at the ceiling. Only `late_gain` changed.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.2.md`.

## Release 0.7.3 (2026-12-22)

- User request: merge the reverb presets fitted to measured churches into `main` and release.
- Octave decay shapes of `church_presets.py` derived from churches measured per octave (`893f7c3`,
  see `docs/REVERB_RESEARCH.md`): longer treble, shorter bass in the smaller stone churches. The 40
  presets, the ten example organs and the eight composition demos were regenerated. Mid T30, room
  sizes, coupling and C80 targets are unchanged. No C++ change.
- `late_gain` moved by -5 to +2 % in the example organs and demos, and by up to +52 % in the
  presets, which had not been recalibrated for the early diffuse field of 0.7.2.
- Run `test_zones.py` and `test_couplers.py` with `VIBEORGAN_NATIVE=0`, as `run_regression.py`
  does: without it they fail, on 0.7.2 as well.
- Do not run `voice_character_regression` from two build trees at once: they share a temporary
  folder.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.3.md`.

## Release 0.7.4 (2026-12-22)

- User request: timbres that change along the keyboard for flues and reeds, checked against
  published values, then a release after the tests.
- `python/compass_spectrum.py` changes the H2-H8 trims and `outputLevel` of the sources (see
  `docs/COMPASS_SPECTRUM.md`). Voices, stops, tonal styles, the ten example organs and the eight
  composition demos were regenerated; rooms unchanged. No C++ change.
- `flue_level_curve.voice_key` rounds the values to 12 significant digits. The examples came from
  another machine, and differences of about 1e-17 in `outputLevel` hid the styled voices from
  `flue_loudness.json` when regenerating here. The table has new keys and the same 90 level sets.
- Run the four Windows CTest suites one after another, not side by side.
- `test_character_panel.py` waits for "Yes" in the dialog "Discard unexported voice edits?".
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.4.md`.

## Release 0.7.5 (2026-12-23)

- User request: a light chiff made by the jet, very light on the symphonic and romantic organs, with
  a length that follows the pitch; then a release.
- Engine change in both trees (`PipeCompiler.cpp`, `dsp/PipeModel.h`, three `mouth_tone_*` voice
  fields) with its Python port; see `docs/ATTACK_TRANSIENTS.md`. The example voices are fitted by
  `python/mouth_tone.py`. The release also has the new Hautbois of `docs/OBOE_VOICING.md`.
- 0.7.4 and earlier refuse files that contain the new fields, including the new example organs.
- MSVC reports one new warning, C4458 at `PipeModel.h:598` (local `x` hides a member); no effect.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.5.md`.

## Slower flue attack and natural chiff (2026-12-25, released in 0.7.6)

- User requests: a slower flue attack, a softer treble chiff, then a chiff that sounds less electronic
  and blends into the note. Work on branch `claude/attaque-ralentie`, still labelled 0.7.5.
- Attack: voice settings only (`docs/FLUE_ATTACK_SPEED.md`). Chiff: engine change in both trees with
  its Python port, bank jet flags 5 and 6, no new voice field (`docs/ATTACK_TRANSIENTS.md`).
- Open: the plug-in hosts fail "chord pitch classes" on organ 02 (all Great stops, C major at MIDI 48)
  since the slower attack. The G3 fundamentals of the stops partly cancel for a few seconds. Other
  chords do not fail; the check was not changed.
- Checks in `TEST_REPORT.md`. Next action: listening verdict, then a release if the user asks.

## Release 0.7.6 (2026-12-25)

- User request: commit, push and merge the branch, then release. `main` was fast-forwarded to
  9c5ae16; the version commit is edc03eb.
- Every product moved to 0.7.6: slower flue attack, natural chiff blended into the note. The file
  format does not change; 0.7.5 opens the new files but plays its own regular chiff.
- Known failure, stated in the release notes: "chord pitch classes" of the plug-in hosts (see the
  previous section). Next action: a correction if the user hears the weak G3.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.6.md`.

## More render threads by default (2026-12-25)

- User request: more threads by default. Work branch only, no version change.
- `Engine::defaultWorkerCount()` in both trees: half the logical processors, 1 to 8. VPO (automatic
  mode, previously at most 4) and Studio (Threads field and new MIDI projects, previously 1) use it;
  the plug-ins use 2 threads (1 on a dual-core processor), and `VIBEORGAN_RT_THREADS` accepts 1 to 8.
  Existing sessions and projects keep their saved value. Python stays on 1 thread.
- Measurements in `PERFORMANCE_REPORT.md`, checks in `TEST_REPORT.md`. Automatic values above 4 were
  not tested: the development computer has 8 logical processors.

## Faster flue attack in the bass (2026-12-29, released in 0.7.7)

- User request: the attacks are too long, above all in the bass; compare with real recordings. The
  user chose try B ("close to real pipes"). Work on branch `claude/attaque-graves`.
- Engine change in both trees with its Python port: voice field `jet_growth_slope` (count 29), see
  `docs/FLUE_ATTACK_SPEED.md`. Versions up to 0.7.6 refuse files that contain it, including the
  regenerated example organs.
- The slopes of the principals are smaller than in the try: with larger ones the lowest Romantic
  pipes lost their fundamental on some attacks when the wind fell by 10 %.
- Checked on Linux: `ctest` 36/36, Python 27/27 (without `--gui`). The Windows
  checks followed the merge, see the next section. The weak G3 of organ 02 with all Great stops is
  hardly better (-10 dB), but "chord pitch classes" of the plug-in hosts passes again.

## Release 0.7.7 (2026-12-29)

- User request: merge the branch, update the PC, then release the installers and the Debian packages.
  `main` also received the larger default thread count (a57ef84) with the user's agreement; the
  version commit is fd02ee1.
- Every product moved to 0.7.7. 0.7.6 and earlier refuse files with `jet_growth_slope`, including
  the new example organs.
- Next action: a correction of the weak G3 of organ 02 only if the user hears it.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.7.md`.

## Stronger chiff in the bass (2026-12-30, released in 0.7.8)

- User request: the chiff of the low notes is too weak. The user chose try C ("close to the
  recordings"). Work on branch `claude/chiff-graves`.
- Engine change in both trees with its Python port: voice fields `mouth_tone_bass` and `chiff_bass`
  (count 31), see `docs/ATTACK_TRANSIENTS.md`. Versions up to 0.7.7 refuse files that contain them,
  including the regenerated example organs.
- The low Romantic principals and the string stops stay softer than the recordings: with a stronger
  tone they lose their fundamental on some attacks when the wind falls by 10 %.
- Checked on c845025: Linux `ctest` 36/36, Windows 87/87, plug-in hosts 24/24, Python 27/27
  (without `--gui`).

## Release 0.7.8 (2026-12-30)

- User request: build under Linux and make a release, without running the Python tests again. The
  version commit is 9ab8920.
- Every product moved to 0.7.8. 0.7.7 and earlier refuse files with `mouth_tone_bass` or
  `chiff_bass`, including the new example organs.
- Next action: a correction of the weak G of organ 02 only if the user hears it.
- Checks in `TEST_REPORT.md`; release notes in `docs/releases/0.7.8.md`.
