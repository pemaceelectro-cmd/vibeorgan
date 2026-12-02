# Maintainability refactor

## Scope and design decisions

The production C++ DSP implementation is preserved. This change separates responsibilities, reduces duplicated implementation paths and documents the boundaries between runtime, compilation, native binding and GUI. No intentional change to sound, tuning, file formats, examples or public engine API / native ABI 2 was made. No dependency was added.

## Changes

- Split the engine translation unit into lifetime/loading, musical control and block rendering. Share private state in `OrganEngineState.h`. Extract common pipe mixing, wind stepping and zone-activity operations without changing arithmetic order.
- Split the document compiler into instrument graph orchestration, validation, pipe coefficient compilation and room compilation. Use a single coefficient writer for the standalone pipe and full-instrument paths. Keep the serialized bank layout intact.
- Split the Python native interface into ABI, ownership, organ, pipe, monitor and offline adapters. Keep `native_engine` as the public import facade. Centralize native resource lifecycle and monitor rendering.
- Extract the piano roll widget, voice library state and voice scope analysis/rendering from GUI controllers. Factor common audio preview gain/peak handling.
- Update CMake and maintenance documentation; add regression tests for lifecycle, voice state and pitch checks, and a reproducible native before/after comparison tool.

See `../MAINTAINER_GUIDE.md` for the source map, invariants and test commands.

## Verification

Reference: `VibeOrgan_native_migration.zip`. Both native libraries were compiled on Linux using GCC 14.2.0 in Release with assertions enabled for the tests. The original CTest suite passed 9/9; the final refactored suite also passed 9/9. Selected Python regression tests passed 26/26. GUI smoke and Studio/MIDI bridge checks passed under Xvfb at 800 x 600.

All 283 files under `examples/` have identical SHA-256 digests before and after refactoring. All 48 compiled instrument banks were byte-identical. Fourteen comparisons of audio generated through the current Python bindings against the old and new native libraries produced 442,368 exactly equal floating-point values: Principal, Bourdon and Trompette at MIDI 36/69/96, four complete-organ scenarios covering 44.1/48 kHz, A415/A440, equal and unequal temperament, wind enabled/disabled, one/four threads, and a room monitor scenario. See `refactor-native-comparison.txt`. This is a sampled native DSP regression test, not an exhaustive equivalence proof of all parameters or an old/new GUI comparison.

## Remaining limitations

No fresh exhaustive tuning scan or real-time performance benchmark was performed: previous tuning results remain historical, and unchanged compiled banks and sampled output support but do not prove complete equivalence. Windows builds, DAW integration and physical audio devices were not tested. Existing large GUI controllers and inline DSP kernels remain candidates for smaller, separately tested improvements. The Python reference DSP remains available for diagnosis and comparison; it is not the normal production path. The earlier real-time threading limitations have not been addressed by this structural refactor.
