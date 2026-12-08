# VibeOrgan VPO — independent audit (Claude Code)

Phase 1 audit, 2026-12-07. Method: targeted reading of the real-time path, the control
thread, the MIDI backend and the console model; a fresh Release build; CTest; one
measurement probe. Each item says whether it was **confirmed** (read in code or measured)
or is **suspected** (needs a test). File references are relative to `VibeOrganVPO/`
unless they start with `VibeOrganPlugins/`.

**Final status (Phase 5, 2026-12-07):** H1–H4, M1–M3, M5, L1, L4 and U1 fixed; M4 mostly
fixed; M6, L2, L5, L6, L7 documented in `KNOWN_ISSUES.md`; L3 measured as negligible; L8
corrected in `TEST_REPORT.md`. Open: M4 remainder (JSON editors listed below), P1, P2. See the "Resolution" lines
and `PROGRESS.md`.

No Critical code defect (crash, memory corruption, allocation or lock in the audio
callback) was found in the parts read. The parts not read in depth are listed at the end.

## High

### H1 — MIDI is polled every ~15.5 ms, not every 1 ms (confirmed, measured)

- Files: `UI/ConsoleController.cpp` (`run()`: `wake_.wait_for(lock, 1ms, ...)`),
  `Application/Main.cpp` (`std::this_thread::sleep_for(1ms)`).
- Cause: no `timeBeginPeriod`/high-resolution timer anywhere. A probe built with the same
  MSVC measured `condition_variable::wait_for(1ms)` at mean 15.53 ms, p50 15.49, p95 16.05,
  max 25.83 ms (300 waits, no audio stream open). WinMM callbacks only fill the port queue;
  nothing wakes the control thread.
- Effect: up to ~16 ms of added MIDI→sound latency and the same amount of jitter. The
  documentation states 1 ms.
- Fix: wake the control thread from the MIDI input callback (signal an event/condition
  after `MidiCommandQueue::push`), and use a high-resolution waitable timer
  (`CREATE_WAITABLE_TIMER_HIGH_RESOLUTION`) or `timeBeginPeriod(1)` for the periodic work.
  Re-measure with an audio stream open.
- **Resolution (Phase 2):** `Application/TimerResolution.*` holds `timeBeginPeriod(1)` for the
  controller thread and the CLI play loop. Measured in `vibeorgan_vpo_midi`: mean 1.87 ms per
  1 ms wait. An event-driven wake from the MIDI callback remains a possible refinement.

### H2 — Chords are serialized and a MIDI burst builds latency (confirmed by reading)

- Files: `Engine/VpoEngineBridge.cpp` (`OrganConsole` observer → `publishState()` per
  command; `render()` applies one queued update per 64-frame quantum).
- Cause: every console command (each Note On) publishes one complete state. The audio
  thread applies at most one state per 64 frames. A 10-note chord received in one poll is
  spread over 10 × 1.33 ms = 13 ms at 48 kHz, and a dense stream can queue up to 128 states
  (≈ 171 ms) before the overflow path collapses them.
- Fix: keep the "complete tap" guarantee but coalesce. Either publish once per control
  batch unless a key toggles twice in the batch, or in `render()` merge consecutive queued
  states while no key/stop would change twice. Add a test: chord onset spread ≤ one quantum.
- **Resolution (Phase 2):** both layers merge states unless a key or stop changes twice
  (`Transitions` in `Engine/VpoEngineBridge.cpp`). `testChordOnset` fails on the old code and
  passes now; the existing short-tap test still passes.

### H3 — Full WinMM enumeration and open retries on every poll (confirmed by reading)

- Files: `MIDI/MidiDeviceManager.cpp` (`poll()` calls `backend_.endpoints()`),
  `MIDI/SystemMidiBackend.cpp` (`endpoints()`: `midiInGetNumDevs`, `midiInGetDevCapsW`,
  two `DRV_QUERYDEVICEINTERFACE*` driver queries, string/map allocations per device).
- Cause: topology is rediscovered on every control-loop iteration, and `backend_.open()`
  is retried on every iteration for any present endpoint that failed to open (port in use
  by another application or still held by the previous bridge during an audio change).
- Effect: avoidable CPU and driver calls on the thread that delivers notes; repeated
  `midiInOpen` attempts against busy drivers.
- Fix: rescan at a low rate (e.g. 2 Hz) or on `WM_DEVICECHANGE`; back off failed opens per
  endpoint. Keep the existing loss/recovery semantics.
- **Resolution (Phase 2):** `SystemMidiBackend` caches both enumerations for 500 ms,
  invalidated when a port closes; open re-resolves the ID against a fresh enumeration and
  failed opens are retried after 1 s.

### H4 — The whole VPO is uncommitted (confirmed)

- `VibeOrganVPO/` is untracked and the shared-core changes (`VibeOrganPlugins/src/OrganDocument.*`,
  `OrganEngine.h`, `OrganEngineControls.cpp`, `OrganEngineRender.cpp`,
  `OrganEngineState.h`, `VibeOrganPlugins/CMakeLists.txt`, `VibeOrganStudio/src/PortAudioApi.h`,
  `README.md`) are unstaged. About 470 kB of source could be lost.
- Fix: the user should commit (or branch) before Phase 2 edits. Not done by Claude.
- **Resolution:** committed by request on branch `vpo-claude-takeover` (`6833cf3`).

## Medium

### M1 — Organ change cuts the old organ abruptly (confirmed by reading)

- File: `Engine/VpoEngineBridge.cpp` (`render()`: the new `Instrument` replaces the old one
  at the next block; the old engine is never rendered again).
- Effect: a click and an instant loss of the reverb tail if notes or tails are sounding.
- Fix: keep the retired instrument for a short fade (≈ 20–50 ms) inside `render()` using
  stack buffers, then retire it; or fade out before the swap.
- **Resolution (Phase 2):** 30 ms linear fade of the outgoing instrument in `render()`;
  `install()` waits for silence (or for a stalled stream). `testOrganChangeFade` fails on the
  old code and passes now.

### M2 — Audio reconfiguration blocks the control thread for the whole organ compile (confirmed)

- File: `UI/ConsoleController.cpp` (`configureAudio()` calls `replacement->prepare()`
  synchronously).
- Effect: for the compile time (seconds on large organs) MIDI is not polled; releases made
  during that time are not heard until the swap (old bridge keeps its frozen state).
- Fix: prepare on the loader thread as `beginLoad()` does, then swap on completion.
- **Resolution (Phase 2):** `configureAudio` starts the compile on a loader thread;
  `finishAudioChange` installs, restarts the stream and swaps the bridges. Loads requested
  meanwhile are queued.

### M3 — Device identity tied to the WinMM index (confirmed by reading)

- File: `MIDI/MidiDeviceManager.cpp` (`poll()` keeps a connection only if
  `endpoint.address == connection.address`).
- Effect: unplugging one device shifts WinMM indices; other open devices are closed and
  reopened and their held notes are released.
- Fix: keep an open connection while its stable `id` is still present; only use the
  address to open.
- **Resolution (Phase 2):** input and feedback connections match by ID only; liveness comes
  from `MidiPort::service()` / `MidiOutputPort::connected()`. `testRenumberedEndpoint` covers it.

### M4 — Several editors are raw JSON (confirmed)

- Files: `UI/SettingsView.cpp`, `UI/ConsoleController.cpp` (`refreshDocument()`).
- MIDI mappings and feedback frames, stored combinations, crescendo steps, piston
  configuration, VibeVerb room and zones are edited as JSON text. The required scope asks
  for a professional GUI; these need native controls (at least crescendo, mappings list
  with conflict display, room/zone levels).
- **Resolution (Phase 3):** native room and zone forms (`UI/JsonForm`, JSON still available
  through **Edit as JSON**), crescendo stage programming from the console registration
  (`ProgramCrescendoLevel`), learned-assignment list with overlap marks and removal. Still JSON:
  profile port roles, explicit keyboard ranges, feedback frames, stored combinations, piston
  configuration.

### M5 — Performance view is incomplete for the required metrics (confirmed)

- Files: `Audio/VpoAudioHost.cpp`, `UI/SettingsView.cpp`.
- CPU is the mean since stream start; there is no recent-window load, no percentiles, no
  memory usage, no MIDI port-queue loss counter. Required by the performance scope.
- **Resolution (Phase 4):** last-second CPU, p95/p99 and maximum from a lock-free per-block
  history, process memory, MIDI input losses (Phase 3). Offline benchmark in
  `PERFORMANCE_REPORT.md`.

### M6 — MIDI port-queue overflow drops every held note of that device (confirmed, by design)

- File: `MIDI/MidiDeviceManager.cpp`, `MIDI/MidiInput.h` (`MidiCommandQueue`, 256 packets).
- On loss, all keys owned by the endpoint are released. Safe against stuck notes, but a
  held chord stops. With H1 fixed, overflow should be very rare; add a counter (M5).
- **Resolution (Phase 3):** behaviour kept (it prevents stuck notes); losses are counted by
  `MidiDeviceManager::inputLosses()` and shown in the Performance tab.

## Low

- **L1** Wet override cleared back to "authored" is never re-applied:
  `Instrument::apply` only calls `setWetDb` when `state.wet` has a value
  (`Engine/VpoEngineBridge.cpp`). **Fixed in Phase 2:** clearing it restores
  `Engine::defaultWetDb()`.
- **L2** Panic calls `Engine::reset()` on the audio thread: allocation-free (checked), but
  it cuts sound and tails instantly (click) and clears large delay lines in one block.
  Acceptable for an emergency control; document it.
- **L3** Autosave encodes and compares the full session JSON every second on the control
  thread (`SessionAutosave::saveIfChanged`). Adds jitter to MIDI polling; use a dirty flag.
  **Measured in Phase 4:** median 0.07–0.11 ms, maximum 0.20 ms per check. Left unchanged.
- **L4** New warning C4456 (`entry` shadows a local) in `VibeOrganPlugins/src/OrganDocument.cpp:191`.
  **Fixed in Phase 5** (renamed; no behaviour change).
- **L5** (documented in Phase 3) Engine limits are 1–4 divisions, 64 stops, 64 pipes per note
  (`VibeOrganPlugins/src/OrganEngine.cpp`, `OrganEngine.h`). "Dynamic number of keyboards" means 1–4;
  the VPO docs do not say so.
- **L6** The bundled PortAudio DLL is a non-ASIO build. Driver selection covers the host
  APIs present in that DLL (MME, DirectSound, WASAPI, WDM-KS) only.
  **Fixed 2026-12-08:** `dependencies/local` now holds a PortAudio build with ASIO; tested
  with ASIO4ALL v2 only.
- **L7** Couplers are non-cascading (a coupled key never drives another route) and cycles
  are only reported. This matches mechanical practice and avoids feedback, but it should
  be stated in the user documentation.
- **L8** `ctest` runs 14 tests without `ORGAN_TEST_BANK`; reports cite 19.

## Performance (Phase 4)

- **P1** (measured) The shared engine costs roughly 35–45 µs per sounding pipe per 256 frames
  on one i7-7700HQ thread. The tutti of Le Havre and Paris, and other registrations above
  about 150–200 pipes on Paris, exceed real time at every buffer size, even with 4 render
  threads. Not fixable in VPO without changing the synthesis; see `PERFORMANCE_REPORT.md`.
- **P2** (measured, intermittent) With the render pool, occasional 33–48 ms blocks occur;
  workers run at normal priority. `render_threads = 1` avoids it at the cost of 2.5–3× more
  load on the audio thread.

## Found in Phase 5

- **U1** (confirmed by the Debug AddressSanitizer build) `UI/ConsoleGeometry.cpp`: the pedalboard
  placement called `std::clamp` with an upper bound that float rounding could put just below
  the lower bound. Undefined behaviour; in Release the result differed by a fraction of a pixel.
  Fixed by ordering the bounds.

## Verified as correct (Phase 1 reading)

- `VpoEngineBridge::render` → `StateQueue::next`, `RealtimeExchange::consume`,
  `Instrument::apply`, `Engine::render`: no allocation, free, lock, I/O or logging. The
  exchange retires old objects to the control thread; `active` is reserved at load;
  denormals are flushed by `ScopedDenormals` in the engine render.
- `StateQueue` is single-producer (control thread) / single-consumer (audio). Each update
  is a complete state, and the overflow path publishes a newer authoritative snapshot, so
  a lost intermediate state cannot leave a key stuck.
- The audio host is destroyed before the bridge (`Runtime` member order) and the loader
  thread is joined before the bridge is destroyed; `configureAudio` refuses to run while a
  load is pending, so the loader's bridge reference cannot dangle.
- Velocity is ignored: only key masks reach the engine.
- `setDirectRegistration` applies resolved keys and stops together, so redundant sources
  (octave + unison couplers) drive one pipe gate without retriggering.

## Not yet audited in depth

`MIDI/MidiRouter.cpp` (RPN/NRPN, SysEx decoding details), `MIDI/MidiLearn.cpp`,
`MIDI/MidiFeedback.cpp` (echo window), `Configuration/*` (schema validation edge cases),
`UI/Canvas.cpp`, `UI/ConsoleWidgets.cpp`, `UI/VpoGuiMain.cpp` (touch, DPI), the tuning and
temperament path of the core under VPO, tremulant/division index alignment in
`ControlInstrument::capture`. No sanitizer or Debug build has been run yet.
