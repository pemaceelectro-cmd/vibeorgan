# Python migration — native DSP by default (ABI 2)

## Production paths

- Voice Editor: C++ Flue/Reed pipe, native external-source acoustic monitor (same `Room` early paths and FDN), raw pre-acoustic samples for tuner/scope. Parameter preparation remains outside the audio callback. The native calibration search changes only lengthOffset or reedOffset, tests the C++ signal using an independent pitch estimator, and validates with two seeds and three sustained windows per seed. The tolerance for accepted native tuning is one cent. Python retains parameter schemas, geometry display, search/interpolation and signal analysis.
- Stop Editor: prepared C++ pipes, one native batch mix command for every block (gain interpolation, release, per-pipe Mid/Side positioning), followed by the shared C++ acoustic network. Python retains the command/event preparation, gain and peak meter control, and output safety clamp. Changes to gain-only fields do not recompile the voices. Room histories are retained during note changes.
- Organ Editor: a complete native organ engine, including registration, couplers, tuning, wind supply, placement and FDN. The explicit all-division diagnostic also uses native engine notes. The native preview uses the exact linear wet control rather than quantizing its endpoints through dB. A change to the instrument snapshot may rebuild the engine.
- MIDI Offline: native organ engine and native per-block synthesis for the default renderer; Python retains MIDI scheduling, tempo, routing, sustain, registration automation, project I/O, progress, and WAV 48 kHz/24-bit export. Multiple ownership of a note uses the existing native held-key counters.

No numerical changes were made to the pipe models, their coefficients, or the instrument voice banks in this migration. No plugin IDs or document schemas changed. The new native ABI is version 2; old libraries must be rebuilt. A missing native library reports an error, rather than silently switching engines. The explicit `VIBEORGAN_NATIVE=0` developer mode retains the reference Python/Numba implementation; the reference regression runner selects it explicitly. The lower-level diagnostic StopAudio isolated-pipe path with a manually enabled pitch bus still uses the Python pitch converter. The normal Stop Editor does not expose that setting, and organ/MIDI tuning runs in C++.

## Build and launch

```
cmake -S VibeOrganPlugins -B build-core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build-core --config Release --target vibeorgan_native
python python/vibeorgan_studio.py
python python/vibeorgan_midi_offline.py
```

Windows Visual Studio generator: the DLL is normally `build-core/Release/vibeorgan_native.dll`. Linux: `build-core/libvibeorgan_native.so`. A custom absolute path can be supplied using `VIBEORGAN_NATIVE_LIBRARY`. `VIBEORGAN_RT_THREADS` controls native preview workers, default one. Build fresh binaries for the target system; this is a source distribution.

## Test evidence and remaining limits

- `migration-cpp-tests.txt`: nine native regression tests.
- `migration-native-tests.txt`: four native integration tests (Flue/Reed and tuning, acoustic monitor, stop preview/gain edit, organ/MIDI/overlapping note ownership).
- `migration-python-tests.txt`: seven offline export and calibration-worker tests.
- `migration-reference-tests.txt`: six separate reference-mode tests.
- `migration-gui.txt`: construction of all three native Studio workspaces under Xvfb.
- `migration-bridge-test.txt`: Studio to MIDI snapshot, routing, and UI test under 800x600 Xvfb. The first run with the default larger virtual screen failed the test's explicit 800x600 geometry assertion; the prescribed screen-size rerun passed.

Actual hardware audio, Windows DLL compilation, iPlug2 host tests, and prolonged live GUI parameter editing remain unverified. Python callbacks still prepare small command arrays and may allocate or release objects; they are not hard-real-time allocation-free. The C++ plugin render path remains separate from Python. The legacy developer path remains for validation; this is not removal of all Python mathematical utilities or of historical offline factory scripts. Native MIDI diagnostic counts still estimate started and peak pipe counts from active-pipe snapshots, including releases. The new native acoustic monitor has no separate latency declaration because it is not a DAW plugin.
