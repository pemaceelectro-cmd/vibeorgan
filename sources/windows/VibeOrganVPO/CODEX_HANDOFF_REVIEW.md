# Codex handoff review

Review of the VibeOrgan VPO state left by OpenAI Codex (stages 1–11), performed by Claude
Code on 2026-12-07 (Phase 1). Claims were checked against the code, a fresh build and the
tests. Severity tags refer to `AUDIT_CLAUDE.md`. This review describes the state at takeover;
the outcome of phases 2–5 is in `FINAL_REPORT.md`.

## Information recovered

| Source | Content |
| --- | --- |
| `AGENTS.md`, `ARCHITECTURE.md`, `PROGRESS.md`, `KNOWN_ISSUES.md`, `ROADMAP.md`, `TEST_REPORT.md`, `README.md`, `Configuration/FORMATS.md` | Present in `VibeOrganVPO/`. `HANDOFF.md` is absent; `PROGRESS.md` serves as the handoff. |
| Git | 21 commits, latest `7f172e3`. None contains VPO work: `VibeOrganVPO/` is untracked and the shared-core changes are unstaged (H4). `VibeOrganPlugins/VibeOrgan.cpp`, `VibeOrganStudio/src/Midi.cpp` and `VibeOrganStudio/tests/StudioTest.cpp` differ only by line endings. |
| Shared-core diff | +156/−6 lines: rank metadata and acoustic overrides in `OrganDocument`, `setDirectRegistration`, `setDivisionExpression`, `releasingPipes`, `OBJECT_DEPENDS` for the private state header, `ORGAN_BUILD_VPO` option, `paOutputUnderflow/Overflow` constants. |
| Build trees | 13 `build-vpo*` trees from Codex. `build-vpo-validation` used Ninja, Release, MSVC 14.52 and the local PortAudio import library/DLL. |
| TODO/FIXME | None in VPO sources. |
| Size | ~12 800 lines in `VibeOrganVPO/` (≈ 470 kB of C++), 8 CTest executables. |

## Actual state

A fresh Release tree (`build-claude-p1`, Ninja, MSVC 19.52, PortAudio enabled, no
`ORGAN_TEST_BANK`) built all 77 targets with three warnings (C4456 new in
`OrganDocument.cpp:191`, C4702 existing, D9025 intentional). `ctest -j 4`: **14/14 passed**
in 34 s, including all nine `vibeorgan_vpo_*` tests. The project is a real, working
application, not a mock-up: the console, MIDI, registration, persistence and audio layers
are implemented and exercised by tests against the Le Havre organ.

Not re-verified in Phase 1: GUI appearance and 800×600 layout, live audio, physical MIDI,
Python regressions, Studio Native, plugins, Debug build, sanitizers.

## Features complete (code present and covered by a passing test)

- Console: `.organ.json` loading through the shared compiler; 1–4 divisions from the
  document; virtual manuals and pedalboard; stops with mixture/mutation rank metadata;
  couplers (authored unison plus session octave couplers, cycle reporting); per-division
  tremulants on wind pressure; expression via zone-input attenuation; crescendo; pistons;
  Panic.
- MIDI: multiple ports (WinMM + simulated), routing by device/channel/compass/transpose,
  Note On/Off and velocity-0, CC, Program Change, Pitch Bend, Channel and Poly Pressure,
  Bank Select, RPN/NRPN, configurable SysEx, MIDI Learn with conflict decisions, monitor,
  feedback output with echo suppression, disconnect/reconnect recovery, lost Note Off
  recovery. Physical devices untested.
- Registration: general and divisional combinations, banks, reversible pistons, Set,
  General Cancel, sequencer, programmable crescendo with manual-registration restore,
  import/export.
- Configuration: `.console.json`, `.registration.json`, `.vpo.json` (v1), atomic writes,
  validation, last-session restore, missing-organ recovery.
- Audio: shared `organ_core` engine and VibeVerb (shared late FDN), A4 and four
  temperaments, PortAudio driver/device, rate, buffer, stereo pair routing, master gain,
  wet/dry, organ replacement while playing.
- GUI: six tabs (Console, MIDI Settings, Registrations, Audio Settings, Organ Settings,
  Performance); English labels; gray palette.
- No runtime dependency on Python (Python is only used by an optional smoke test).

## Features incomplete or weaker than required

- MIDI latency: control loop runs at ~15.5 ms, not 1 ms (H1); chords serialized by the
  64-frame update quantum (H2).
- Organ change has no fade (M1); audio reconfiguration blocks MIDI (M2).
- Several editors are raw JSON (mappings, combinations, crescendo, room, zones) (M4).
- Performance view: no recent load, percentiles, memory or MIDI loss counter (M5).
- No measured performance at 64/128/512/1024 buffers or for tutti/multi-zone scenarios;
  the only figures are one 256-frame offline run.
- Output routing is one stereo pair; ASIO is unavailable with the bundled DLL (L6).

## Divergences between documentation and code

| Document claim | Reality |
| --- | --- |
| "polls MIDI every millisecond" (`ARCHITECTURE.md`, `ConsoleController.cpp` comment) | Measured ~15.5 ms per iteration (H1). |
| "The bounded queue preserves transitions, including a complete tap" | True, at the cost of one 64-frame quantum per state: chords are spread (H2). |
| `ROADMAP.md` items 3–4: tabs, persistence and tuning controls still to add | Already implemented. The roadmap is stale. |
| `TEST_REPORT.md`: "All 19 CTest entries passed" | 19 requires `ORGAN_TEST_BANK`; the default configuration has 14 (all pass). |
| "Number of keyboards is dynamic" (scope) | Engine limit is 1–4 divisions, 64 stops (L5); not documented in VPO docs. |
| `KNOWN_ISSUES.md`: advanced settings "use validated JSON editors" | Accurate, but this is a gap against the GUI scope, not only a limitation (M4). |

## Known problems

See `AUDIT_CLAUDE.md` for the full list: 4 High (H1–H4), 6 Medium (M1–M6), 8 Low.
Codex's own limits remain valid: physical MIDI, hot-plug, multitouch, mixed DPI,
Linux/macOS, and asset redistribution rights are unverified.

## Finalisation priorities

1. **Before Phase 2**: user commits the current tree (H4).
2. **Phase 2 (real-time)**: H1 MIDI wake-up and timer resolution; H2 update coalescing;
   H3 enumeration rate; M3 device identity; M2 asynchronous audio reconfiguration;
   M1 organ-change fade; L1 wet restore. Add regression tests for each.
3. **Phase 3 (features)**: native editors for crescendo, mappings/conflicts, room and zone
   levels (M4); MIDI loss counter; document 1–4 division limit.
4. **Phase 4 (performance and GUI)**: offline benchmark harness for buffers 64–1024 and
   the required scenarios (single stop, tutti, couplers, high polyphony, multi-zone),
   percentiles and memory (M5); GUI check at 800×600 and touch.
5. **Phase 5**: Debug + ASan build, full CTest with `ORGAN_TEST_BANK`, Python regressions,
   Studio Native, plugin hosts, final reports.
