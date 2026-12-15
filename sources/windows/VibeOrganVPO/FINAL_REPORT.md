# VibeOrgan VPO — final report of the Claude Code takeover

Date: 2026-12-07. Branch `vpo-claude-takeover`. VibeOrgan VPO was written with OpenAI Codex
(stages 1–11). Claude Code took it over in five phases: handoff recovery and audit, real-time
safety, missing features, performance and GUI, final tests and documentation. Every result
below was observed in this session. Nothing was extrapolated, and no commercial console
compatibility is claimed.

## What VPO is now

A standalone C++17 virtual pipe organ for Windows that reuses the shared `organ_core` engine
and VibeVerb, with an unchanged `.organ.json` format and unchanged sound. It provides:

- A Console tab with manuals, pedalboard, stops, couplers, tremulants, expression, crescendo,
  pistons and Panic, plus five settings tabs (MIDI, Registrations, Audio, Organ, Performance).
- MIDI from several ports, with routing, MIDI Learn, a learned-assignment list with conflict
  marks, a monitor and feedback output.
- Combinations, banks, a sequencer and programmable crescendo stages.
- Sessions that are saved atomically and restored at startup.
- Native forms for the VibeVerb room and its zones. JSON stays available.
- Rendering shared across up to four threads, and live load, percentile and memory metrics.

## Phase outcomes

| Phase | Commit | Main results |
| --- | --- | --- |
| 1. Audit | `6833cf3` | Codex work committed. Independent audit: 4 High, 6 Medium and 8 Low findings (`AUDIT_CLAUDE.md`). Handoff review (`CODEX_HANDOFF_REVIEW.md`). |
| 2. Real-time | `0721468` | MIDI polling went from about 15.5 ms to about 1.5–2.7 ms per 1 ms wait (`timeBeginPeriod`). Chords now start in one block instead of being spread over 64-frame quanta. Organ changes fade over 30 ms. Audio reconfiguration no longer blocks MIDI. WinMM enumeration is cached and failed opens back off. Devices are identified by stable ID. The wet setting restore is fixed. |
| 3. Features | `897a0e0` | Native room and zone forms, crescendo programming, a learned MIDI assignment list with removal, a MIDI loss counter, and documented engine limits (1–4 divisions, 64 stops). |
| 4. Performance | `fad4d1b` | Offline benchmark (`PERFORMANCE_REPORT.md`). Parallel rendering is 2.5–3.2× faster on heavy registrations with identical output. Recent-window CPU, p95/p99 and memory in the Performance tab. |
| 5. Validation | not committed yet | Fresh Release and Debug + AddressSanitizer builds. Python, Studio Native and plugin-host regressions. One undefined-behaviour bug fixed (U1). L4 warning fixed. Final documents. |

Each behavioural change has a regression test. These include chord onset, organ change fade,
renumbered endpoint, control-loop timer, render-thread equivalence, JSON forms, crescendo
programming and learned assignments. The chord onset and organ fade tests were shown to fail
on the old code. The JSON form test caught a parsing bug before release.

## Final test status

See `TEST_REPORT.md`. On the final code:

- Release CTest (fresh tree with `ORGAN_TEST_BANK`): 20/20.
- Debug + AddressSanitizer: 20/20 after the U1 fix. There was no AddressSanitizer report at any
  point.
- Desktop smoke test: passed.
- Python regressions: 22/22 suites.
- Studio Native CLI build: 13/13.
- CLAP and VST3 test hosts: 24/24 checks each.
- All plugin and standalone targets built from a fresh tree.

## Limits that remain

1. **Throughput (P1).** On an Intel Core i7-7700HQ, the tutti of the example organs exceeds
   real time at every buffer size, even with four render threads: 140 % (Le Havre) and 386 %
   (Paris) of the deadline at 256 frames. The cost is the shared engine's per-pipe synthesis.
   Reducing it means changing or optimising the engine, which this takeover was not allowed to
   do. Medium registrations play in real time.
2. **Pool tail latency (P2).** Normal-priority worker threads cause occasional 30–50 ms blocks.
   `render_threads = 1` avoids it at a higher mean load.
3. **Editors still in JSON (M4 remainder).** Profile port roles, explicit keyboard ranges,
   feedback frames, stored combinations and piston configuration.
4. **Not tested** on this machine: physical MIDI devices, ASIO, other audio interfaces, touch,
   mixed DPI, Linux and macOS, the installer and DAW hosting. (Update 2026-12-08: ASIO was added
   and tested with ASIO4ALL v2, and the installer was installed by hand for all users; see
   `TEST_REPORT.md`.)

Other documented limitations are in `KNOWN_ISSUES.md`: Panic click, ASIO limits, non-cascading
couplers, derived stop IDs and the default crescendo.

## Where to start next

`ROADMAP.md` lists the next steps in order: engine throughput, hardware validation, the
remaining native editors, then packaging. To resume work, read `CLAUDE.md` (commands and hard
rules), then `PROGRESS.md` (detailed per-phase log), then `AUDIT_CLAUDE.md`.

## Documents

| File | Content |
| --- | --- |
| `README.md` | User guide. |
| `ARCHITECTURE.md` | Threads, data flow, real-time rules, render threads, telemetry. |
| `Configuration/FORMATS.md` | Session, profile and registration formats. |
| `CLAUDE.md`, `AGENTS.md` | Instructions for coding agents and contributors. |
| `PROGRESS.md` | Codex stages and the five takeover phases. |
| `AUDIT_CLAUDE.md` | Findings and their resolution. |
| `CODEX_HANDOFF_REVIEW.md` | State at takeover. |
| `KNOWN_ISSUES.md`, `ROADMAP.md` | Limitations and next steps. |
| `TEST_REPORT.md`, `PERFORMANCE_REPORT.md` | Validation and measurements. |
