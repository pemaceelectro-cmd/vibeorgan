# Shared native engine

The iPlug2 targets and `vibeorgan_native` link the same `organ_core` C++ library. `NativeApi.h/.cpp` exposes a C ABI (version 1) with opaque handles, error reporting, UTF-8 paths, organ and individual pipe construction, rendering, notes, stops, couplers, trem, tuning, gain, wet, width, bypass and reservoir pressure. `native_engine.py` uses ctypes/CDLL, which releases the GIL during calls. It passes arrays by block, not individual samples. It currently copies interleaved results and serializes organ snapshots to a temporary JSON file for loading. Callers must serialize handle operations and create/destroy/prepare outside audio processing.

Build from repository root (CMake and C++17 compiler required):

```
cmake -S VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release --target vibeorgan_native
```

Windows PowerShell (adjust path to actual DLL):

```
$env:VIBEORGAN_NATIVE = '1'
$env:VIBEORGAN_NATIVE_LIBRARY = (Resolve-Path .\build\core\Release\vibeorgan_native.dll).Path
python .\python\vibeorgan_studio.py
```

Linux: `export VIBEORGAN_NATIVE=1`, `export VIBEORGAN_NATIVE_LIBRARY="$PWD/build/core/libvibeorgan_native.so"`, then launch Studio or MIDI Offline. Install the existing Python requirements. See existing build instructions for iPlug2 applications. A configured wind-enabled organ requires the native full-organ path. Otherwise the native path is opt-in and the existing Python path remains available.

Voice Editor: native pipe preview with prepared parameter state; Stop Editor: native pipe preview; Organ Editor/Studio: full native organ preview; MIDI Offline: native adapter with the existing MIDI event/routing layer. Python coefficient calibration and isolated preview acoustics still use Python routines. This is an incremental migration, not the deletion of all duplicated DSP. Native preview paths need GUI/PortAudio and live parameter editing tests. The native MIDI adapter's diagnostic started/missing counts are estimates, not authoritative pipe lifecycle counters. Existing Python WAV exporter is retained. The Windows DLL must be built and tested locally; no prebuilt DLL or DAW binaries are shipped.

Linux native smoke test: Principal and Trompette, finite signal, silent after tail; full organ wind response and recovery. No complete bitwise Python-vs-C++ parity or exhaustive native MIDI/GUI test.

## Superseding migration (ABI 2)

The native backend is now the default. Native preview acoustics, batch stop mixing, and calibration have been implemented. See [PYTHON_MIGRATION_REPORT.md](PYTHON_MIGRATION_REPORT.md) for the updated architecture and limitations; the opt-in commands above describe the previous revision.
