# VibeOrgan 0.0.1 — native coefficient preparation

## Implementation
- Canonical document format is unchanged (`.organ.json`, schema 6; embedded stop schema 11 and voice schema 7).
- C++17 JSON parsing via Boost.JSON (compiled from headers inside the core library, no separate Boost runtime). Validates required fields, model names, dimensions, numeric ranges and references. Not a complete replication of Python's strict rejection of all extra or duplicate keys.
- Native preparation resolves stops, compass, zones, couplers, mixtures, detune and per-note gain; reproduces the fractional delay taps, bore loss/end correction, flue filter design, reed parameters, anti-alias decimation, modal radiation and harmonic voicing filters.
- VibeVerb: image-source order and reflection counts, microphone patterns, source/mic geometry, all eight-band filters, room controls and the fixed deterministic initial modulation constants.
- Butterworth filters use analog poles, prewarping, bilinear transform, conjugate pairing and unity-gain normalization. Cascades may use a different section ordering from SciPy; frequency responses are compared rather than claiming identical section coefficients.
- `OrganDocument.cpp` no longer launches Python, writes temporary files, or uses environment variables/source-root paths. The old internal coefficient representation remains in memory for compatibility with the engine and host state. The original Python compiler is kept only in the optional developer tests.
- Application version 0.0.1, VibeOrgan IDs and Windows static runtime unchanged.

## Executed tests (Linux, GCC 14.2, Boost 1.83)
- Release core, document loader and coefficient test tool compiled successfully.
- CTest core regression: 1/1 passed (Le Havre, synthesis, shared notes, tremulant, couplers, release, reset).
- CTest suite: 2/2 passed (core and all-document test). All ten provided instruments loaded at 48 kHz with PATH=/nonexistent, in approximately 0.99 seconds total for this single run (not a controlled benchmark).
- Le Havre loaded at 44.1, 48, 88.2, 96, 176.4 and 192 kHz.
- Linux `ldd` on document loader: only system C/C++ libraries, no Python or Boost shared library.
- Coefficient comparison against Python reference: Le Havre 1,056 pipes and Sezanne 2,714 pipes. Pipe metadata and dimensions match, maximum pipe coefficient difference below 1.3e-13, room path/control difference below 3.7e-12, maximum sampled complex filterbank response difference below 1.4e-12. Radiation and harmonic trim differences are at floating-point roundoff level. Deterministic room constants match exactly.

## Reproduction
Build the independent core as described in README. With Python dependencies installed **only for developer comparison**:

```
python python/tests/compare_native_coefficients.py build-core/organ_compile_test "examples/organs/02 Le Havre - Sacre Coeur.organ.json"
```

On Windows use `build-core/Release/organ_compile_test.exe`.

## Remaining limitations
- Actual iPlug2 wrappers, Windows linker, DAW and GUI have not been built or tested in this environment. Boost headers are an additional build dependency, not an installed runtime dependency. No binaries provided.
- Host sample-rate changes still require reopening the organ; compilation is synchronous off the audio callback. Existing host-state representation contains prepared coefficients.
- Coefficient parity does not prove sample-identical output or real-time performance of the two separate synth implementations. Full Python regression suite was not rerun.
