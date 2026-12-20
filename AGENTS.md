# Repository Guidelines

## Project Structure

- `python/` contains VibeOrgan Studio, MIDI Offline, editors, and DSP. Regression scripts sit alongside the modules, with additional tests and the reference coefficient compiler in `python/tests/`.
- `sources/windows/VibeOrganPlugins/src/` contains the shared C++17 engine and instrument loader. `sources/windows/VibeOrganPlugins/ui/` contains the native UI, and `sources/windows/VibeOrganPlugins/tests/` contains CTest regressions. `sources/windows/VibeOrganPlugins/VibeOrgan.cpp` integrates the engine with iPlug2. `sources/windows/VibeOrganPlugins/installer/` contains the Inno Setup installers described in `README.md`.
- `sources/windows/VibeOrganStudio/` contains VibeOrgan Studio Native, a C++17 desktop application (Tcl/Tk interface, PortAudio) that links the same `organ_core`. See `sources/windows/VibeOrganStudio/README.md` for its build and tests.
- `sources/linux/` contains the Linux port of VibeOrgan VPO and VibeOrgan Studio (Qt 6 Widgets, ALSA MIDI, PortAudio), with the shared libraries in `sources/linux/core/`. Build it in `build/linux-*` and never change `sources/windows` for it. See `sources/linux/README.md`; engine changes must be made in both trees.
- `examples/` contains editable organs, voices, stops, and acoustic presets. See `docs/` for maintenance notes and validation reports.

- `sources/windows/VibeOrganVPO/` contains the Windows console and portable CLI. Read its `AGENTS.md` and `PROGRESS.md` before editing. Configure VPO from `sources/windows/VibeOrganPlugins` with `-DORGAN_BUILD_VPO=ON -DORGAN_BUILD_APPS=OFF` in `build/vpo`.

## Topic Guides

- For room acoustics, read `docs/REVERB_IMPLEMENTATION.md` (stereo image sources, coupled FDNs), then `docs/REVERB_RESEARCH.md` for the presets. The `docs/SDN_*.md` files describe the engine of versions 0.4 to 0.6 and are historical.
- For jet-drive flues, start with `docs/jet_drive/JET_DRIVE_REPORT.md`. For factory instruments, use `examples/README.md`, `docs/GENERIC_ORGANS.md` and `docs/GENERIC_TUNING.json`. The older catalogue reports are historical. Do not rerun the one-time `character_revision.py` migration.
- See `REFERENCES.md` for technical sources and `PATENTS.md` for patent notes. Follow the release checklist in `docs/MAINTAINER_GUIDE.md` when packaging a release.

## Current Architecture

- Read `docs/MAINTAINER_GUIDE.md` before changing the DSP or editors. Native DSP is the production implementation for C++ plugins and Python applications.
- Keep bank loading, controls and rendering separate. The private engine state must not leak into the public API or the plugin wrapper.
- Assign each active pipe to one worker per dispatch. Mix into worker-local buffers and reduce in a fixed order. Keep direct and MIDI hold counts independent and preserve release tails.
- Maintain a single ctypes ABI declaration in `python/native_abi.py`; import high-level adapters through `native_engine.py`.
- Retain the Python DSP reference paths until replacement validation is complete. Preserve audio output and document schemas for pure refactors.

## Build and Run Locally

- Run commands from the repository root. For Python, run `python -m pip install -r python/requirements.txt` and build the core below, including `vibeorgan_native`. Launch Studio with `python python/vibeorgan_studio.py` or MIDI Offline with `python python/vibeorgan_midi_offline.py`. Set `VIBEORGAN_NATIVE_LIBRARY` to an absolute path for a custom library. The Python reference path requires explicit opt-in with `VIBEORGAN_NATIVE=0`.
- For Windows Studio, configure `build/studio` with `STUDIO_TCL` and `STUDIO_TK` as described in its README. See `dependencies/local/README.md` for runtime dependencies.
- On Linux, run `cmake -S sources/linux -B build/linux-release -G Ninja`, then `cmake --build build/linux-release` and `ctest --test-dir build/linux-release --output-on-failure`.
- For native Windows builds, set up Visual Studio 2022 with C++, CMake, iPlug2, and nlohmann/json as described in `README.md`. Configure with `cmake -S sources/windows/VibeOrganPlugins -B build/release -G "Visual Studio 17 2022" -A x64 -DIPLUG_DEPLOY_PLUGINS=OFF`. Run `cmake --build build/release --config Release --target VibeOrgan-clap VibeOrgan-vst3 VibeOrgan-app` to build the plugins and standalone app.

## Coding Style

Use four spaces for Python, C++, and CMake. Follow `.editorconfig` for UTF-8, LF line endings, and final newlines. Use the checked-in `.clang-format` configuration for C++ (attached braces and a 100-column limit). Follow neighboring names, such as `organ_model.py` for Python modules and `OrganDocument.cpp` for C++ source files.

## Testing

- Run `python python/run_regression.py` for Python regressions. Add `--gui` on a desktop with Tkinter. Name new Python tests `test_*.py`. For focused pytest checks, run `python -m pytest -q tests/test_offline.py` from `python/`.
- For instrument-loading changes, exercise a real example in both Python and native code. Run the core suite without iPlug2 from PowerShell with the following commands.

```powershell
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release "-DORGAN_TEST_BANK=$PWD/examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json"
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

- For Windows application changes, run CTest against the corresponding build directory (`build/release`, `build/vpo` or `build/studio`). For plug-in changes, also run the CLAP and VST3 hosts under `build/hosts` with a bank compiled by `organ_compile_test.exe`.

## Commits and Pull Requests

Use short, imperative commit subjects that identify the change. In pull requests, describe the affected behavior, list the checks run, link related issues where available, and include screenshots for visible UI changes.
