# Repository Guidelines

## Project Structure

- `python/` contains VibeOrgan Studio, MIDI Offline, editors, and DSP. Regression scripts sit alongside the modules, with additional tests and the reference coefficient compiler in `python/tests/`.
- `sources/windows/VibeOrganPlugins/src/` contains the shared C++17 engine and instrument loader. `sources/windows/VibeOrganPlugins/ui/` contains the native UI, and `sources/windows/VibeOrganPlugins/tests/` contains CTest regressions. `sources/windows/VibeOrganPlugins/VibeOrgan.cpp` integrates the engine with iPlug2. `sources/windows/VibeOrganPlugins/installer/` contains the Inno Setup installers described in `README.md`.
- `sources/windows/VibeOrganStudio/` contains VibeOrgan Studio Native, a C++17 desktop application (Tcl/Tk interface, PortAudio) that links the same `organ_core`. See `sources/windows/VibeOrganStudio/README.md` for its build and tests.
- `sources/linux/` contains the Linux port of VibeOrgan VPO and VibeOrgan Studio (Qt 6 Widgets, ALSA MIDI, PortAudio), with the shared libraries in `sources/linux/core/`. Build it in `build/linux-*` and never change `sources/windows` for it. See `sources/linux/README.md`; engine changes must be made in both trees.
- `examples/` contains editable organs, voices, stops, and acoustic presets. See `docs/` for maintenance notes and validation reports.

## Work in Progress

- Architectural SDN (late reverberation): read `docs/SDN_HANDOFF.md` first. It covers the current state (released since 0.4.0, mirrored in `sources/linux/core`), the history of the SDN steps, the last test results, the build pitfalls and the open points.

## Current Architecture

- Read `docs/MAINTAINER_GUIDE.md` before changing the DSP or editors. Native DSP is the production implementation for C++ plugins and Python applications.
- Keep bank loading, controls and rendering separate. The private engine state must not leak into the public API or the plugin wrapper.
- Maintain a single ctypes ABI declaration in `python/native_abi.py`; import high-level adapters through `native_engine.py`.
- Retain the Python DSP reference paths until replacement validation is complete. Preserve audio output and document schemas for pure refactors.

## Build and Run Locally

- From the repository root, run `python -m pip install -r python/requirements.txt`, build the core library as described in `README.md`, then launch Studio with `python python/vibeorgan_studio.py` or MIDI Offline with `python python/vibeorgan_midi_offline.py`.
- For native Windows builds, set up Visual Studio 2022 with C++, CMake, iPlug2, and nlohmann/json as described in `README.md`. Configure with `cmake -S sources/windows/VibeOrganPlugins -B build/release -G "Visual Studio 17 2022" -A x64 -DIPLUG_DEPLOY_PLUGINS=OFF`. Run `cmake --build build/release --config Release --target VibeOrgan-clap VibeOrgan-vst3 VibeOrgan-app` to build the plugins and standalone app.

## Coding Style

Use four spaces for Python, C++, and CMake. Follow `.editorconfig` for UTF-8, LF line endings, and final newlines. Use the checked-in `.clang-format` configuration for C++ (attached braces and a 100-column limit). Follow neighboring names, such as `organ_model.py` for Python modules and `OrganDocument.cpp` for C++ source files.

## Testing

- Run `python python/run_regression.py` for Python regressions. Add `--gui` on a desktop with Tkinter. Name new Python tests `test_*.py`. For focused pytest checks, run `python -m pytest -q tests/test_offline.py` from `python/`.
- Follow the README’s core-only CMake setup, including `ORGAN_TEST_BANK`, then run `ctest --test-dir build/core -C Release --output-on-failure`. For instrument-loading changes, exercise an existing `.organ.json` example because Python and native applications share this format.

## Commits and Pull Requests

Use short, imperative commit subjects that identify the change. In pull requests, describe the affected behavior, list the checks run, link related issues where available, and include screenshots for visible UI changes.
