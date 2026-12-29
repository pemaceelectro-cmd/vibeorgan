# VibeOrgan VPO — Claude Code instructions

VibeOrgan VPO is a standalone C++17 virtual pipe organ in this directory, built as a
subdirectory of `sources/windows/VibeOrganPlugins/CMakeLists.txt` (`ORGAN_BUILD_VPO=ON`) and linked to the shared
`organ_core` engine. Phases 1–11 were written with OpenAI Codex; Claude Code took over on
2026-12-07. Also follow `AGENTS.md` here and at the repository root.

## Resume checklist (fresh context)

1. Read `FINAL_REPORT.md` (state at the end of the takeover), then `PROGRESS.md` (last
   section = latest work and next action).
2. Read `AUDIT_CLAUDE.md` (open issues by severity) and `CODEX_HANDOFF_REVIEW.md`.
3. Only then open source files, targeting the ones those documents name.

The takeover is organised in five phases. Do only the phase the user asks for, then
record changes, tests run, results, remaining issues, files to examine and the next action
in `PROGRESS.md`.

1. Codex handoff recovery and initial audit — done 2026-12-07.
2. Critical and real-time safety fixes — done 2026-12-07.
3. Missing features — done 2026-12-07.
4. Performance and GUI — done 2026-12-07 (`PERFORMANCE_REPORT.md`).
5. Final tests and documentation — done 2026-12-07 (`FINAL_REPORT.md`, `TEST_REPORT.md`).

## Hard rules

- Never duplicate the audio engine. Reuse `organ_core`, VibeVerb and the existing
  `.organ.json` / `.stop.json` / `.voice.json` schemas. Do not change the synthesis
  parameters or the sound of existing organs.
- Audio callback (`VpoAudioHost::Impl::render` → `VpoEngineBridge::render` → `organ::Engine`):
  no allocation, free, disk, JSON, blocking lock, device I/O, UI call or logging.
- Velocity must not change pipe level (it only distinguishes on/off).
- Do not delete uncommitted work, and commit only when the user asks. Shared-engine edits in
  `sources/windows/VibeOrganPlugins/src` must also be made in `sources/linux/core/engine/src`.
- English only for code, comments, docs and UI. Four-space indent, `.clang-format`, LF.
- Never report a test as passed without running it. Never claim hardware compatibility
  with a commercial console that was not tested.
- Save tokens: target files, run focused tests before the full suite, no cosmetic refactors.

## Build and test (Windows, Git Bash or PowerShell)

The machine has Visual Studio 18 (2026) Community, MSVC 19.52, CMake on PATH, Ninja
bundled with VS. Neither `cl` nor `ninja` is on PATH: wrap commands in a `.cmd` that first
calls `"C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"`.
A working script is described in `PROGRESS.md` (Phase 1). From the repository root:

```bat
cmake -S sources/windows/VibeOrganPlugins -B build/vpo -G Ninja -DCMAKE_BUILD_TYPE=Release -DORGAN_BUILD_VPO=ON ^
  -DORGAN_BUILD_APPS=OFF -DBUILD_TESTING=ON
cmake --build build/vpo --parallel 6
ctest --test-dir build/vpo -C Release --output-on-failure -j 4
ctest --test-dir build/vpo -C Release -R "^vibeorgan_vpo_" --output-on-failure
```

PortAudio (`portaudio.lib`, `libportaudio64bit.dll`) is found in `dependencies/local`. Every
build tree goes under `build/` (layout in the root `README.md`, section "Build folders"); put
temporary trees in `build/<name>` and delete them when done. Older reports name the former
`build-claude-*` and `build-vpo-*` trees, which no longer exist.

Add `-DORGAN_TEST_BANK=<path to a .organ.json>` to enable the extra fixture-based tests
(`vibeorgan_vpo_load`, legacy core tests). Default fixture for these and the VPO tests:
`examples/organs/02 French Symphonic - 1880 - Three manuals`. The catalogue organs in
`bonus/organs` are not part of VibeOrgan; no test reads them.
MSVC/Ninja incremental trees have missed header dependencies before: use a fresh build tree
when validating shared engine changes.

Debug + AddressSanitizer (about 14x slower; `vibeorgan_vpo_ui` takes ~20 min): configure with
`-DCMAKE_BUILD_TYPE=Debug "-DCMAKE_CXX_FLAGS_DEBUG=/MDd /Zi /Od /Ob0 /fsanitize=address"` (same
for `CMAKE_C_FLAGS_DEBUG`; `/RTC1` is incompatible) and run CTest from the vcvars environment so
that `clang_rt.asan_dynamic-x86_64.dll` is on PATH. `VPO_TEST_TIMEOUT_SCALE=20` stretches the UI
test waits; `VPO_TEST_TRACE=1` prints its phases. Benchmark: `vibeorgan_vpo_benchmark
[--threads N] [--buffer F] [--seconds S] <organ>...` (see `PERFORMANCE_REPORT.md`).

## Map

| Path | Role |
| --- | --- |
| `Engine/VpoEngineBridge.*` | Control→audio state queue, organ hand-off, render entry, render thread count (`resolvedRenderThreads`: session `stream.render_threads`, else half the logical processors, 1 to 8). Real-time critical. |
| `Audio/VpoAudioHost.*` | PortAudio stream and callback telemetry. Real-time critical. |
| `Audio/WavRecorder.*` | WAV recording of the final mix: lock-free ring filled by the callback, writer thread. |
| `Console/OrganConsole.*` | Console model: keys, stops, couplers, pistons, crescendo. |
| `MIDI/` | WinMM backend, per-port queues, router, learn, feedback, monitor. |
| `Configuration/` | JSON formats (`FORMATS.md`), atomic save, session bindings. |
| `UI/` | Win32/GDI+ app; `ConsoleController` owns the control thread. |
| `Application/` | CLI entry (`Main.cpp`) and `VpoSession`. |
| `Tests/` | CTest executables; `test_windows_gui.py` is a test-only desktop smoke. |
| `../VibeOrganPlugins/src` | Shared engine. VPO added `setDirectRegistration`, `setDivisionExpression`, `releasingPipes`, rank metadata and acoustic overrides. |
