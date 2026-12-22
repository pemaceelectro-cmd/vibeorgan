# VibeOrgan Python applications

This folder contains **VibeOrgan Studio** (`vibeorgan_studio.py`) and **MIDI Offline**
(`vibeorgan_midi_offline.py`), their editors, the Python reference DSP and the regression
scripts. Both applications use the shared C++ engine through the native library
(`native_engine.py`, ABI declared in `native_abi.py`).

## Download

The Python applications have no installer: run them from the sources as described below. The
Windows x64 installers of the
**[VibeOrgan 0.7.3](https://github.com/pemaceelectro-cmd/vibeorgan/releases/tag/v0.7.3)**
release contain the C++ applications: the CLAP and VST3 plug-ins with the standalone,
VibeOrgan Studio Native and VibeOrgan VPO. The
[latest release](https://github.com/pemaceelectro-cmd/vibeorgan/releases/latest) and
[all releases](https://github.com/pemaceelectro-cmd/vibeorgan/releases) are on GitHub.

## Run from the sources

From the repository root, with Python, Tkinter, CMake and a C++17 compiler:

```powershell
python -m pip install -r python/requirements.txt
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release --target vibeorgan_native
python python/vibeorgan_studio.py
python python/vibeorgan_midi_offline.py
```

See [Python applications](../README.md#python-applications) in the main README for the native
library lookup and the developer switches, and [How VibeOrgan works](../docs/README.en.md)
([French](../docs/README.md)) for the applications and the instrument documents.

## Tests

From the repository root, `python python/run_regression.py` runs the Python regressions; add
`--gui` on a desktop with Tkinter. Focused checks run with pytest from this folder, for example
`python -m pytest -q tests/test_offline.py`. The
[maintainer guide](../docs/MAINTAINER_GUIDE.md) lists the module map and the full validation.
