# Persistent audio preferences and Python waveform parity

## Implementation

`AudioPreferences` stores the device selection and requested buffer size in a versioned per-user JSON configuration. The system-default choice is explicit; a selected device is identified by its PortAudio host API name and device name, not a transient numeric ID. Missing, unsupported or ambiguous devices fall back to the system default without overwriting the saved file. Corrupt configuration produces a warning and uses safe defaults. Writes use temporary files and atomic replacement. File operations run on the control thread, not the audio callback. A save failure is reported to the user rather than claiming success.

`Engine::renderWithDry` is an optional monitor path at 48 kHz. It captures the actual pre-acoustic mono (Mid) mix before room propagation and the FDN in the same rendering pass as the stereo output. No second pipe model or alternate voice is synthesized. The original `render` path and musical data are retained. The capture has preallocated rolling and snapshot buffers; the audio thread publishes a bounded, coherent snapshot and the UI consumes it without a mutex. Snapshots from previous acquisition generations are discarded. Pitch estimation and Tcl canvas drawing execute outside the audio callback.

The native scope implements the functional controls from `python/voice_scope.py` and the live waveform portion of `python/voice_editor.py`: dry/left/right/stereo sources, a three-period window, shared fractional-sample rising dry zero-crossing trigger, settling and half-window pitch agreement within five cents, a note/frequency/cents tuner, normalization or absolute scale, common stereo amplitude scale, actual displayed peak, time axes in milliseconds, solid/dashed stereo traces, and compiled delay/offset/oversampling diagnostics. The physical delay is reconstructed from the native compiler's interpolation coefficients, not approximated by a different synthesis model. No sample values are changed by drawing. A separate static waveform and harmonic analysis is preserved.

The C++ pitch estimator is independent of the target frequency and is not an exact line-by-line port of the SciPy implementation. The dry tap is the pre-acoustic Mid sum (which includes existing pan gains), not an isolated unpanned pipe in a full organ. Single-note pitch lock is enabled in Voice Editor; polyphonic views are unlocked, and MIDI audio previews do not contain a separate dry stem. The interface uses a separate monitor window instead of the Python embedded notebook. It updates at a nominal 100 ms interval; pitch analysis and drawing may take longer on low notes or slower CPUs. No exhaustive new performance benchmark or full tuning audit was performed. No physical Windows device, ASIO or macOS hardware was available.

## Validation

- Linux, GCC 14.2, Release, Tcl/Tk 8.6 and PortAudio v19 runtime. All 13 CTest tests passed, including `studio_scope_preferences`. The new test uses explicit checks that remain active in Release. The core's existing assertion-based tests are configured with `-UNDEBUG`.
- Configuration round trip, system-default and automatic buffer modes, device ID remapping, missing/ambiguous device fallback and corrupt JSON rejection tested independently.
- Scope test measured synthetic 20.3, 440, 4123 and 15000 Hz tones with less than one cent error, preserved exact relative stereo sample amplitudes, detected a rising trigger, and rejected mismatched half-window pitch. Acquisition reset invalidates the old estimate.
- Two identically initialized native engines rendered 200 blocks of 256 frames of an example organ. All 102400 interleaved stereo sample values were exactly equal with and without the dry tap; the dry signal was nonzero and distinct from the output.
- 800x600 GUI smoke test exercised real-time Principal audition through a virtual ALSA null device. The final live reading was 440.01192 Hz (+0.05 cents), and the four sources, two amplitude scales, common timing, unchanged samples and stereo trace count were checked.
- A second independent GUI process restored the selected virtual ALSA device and 512-frame buffer. The original extended editor and device GUI smoke also passed, as did the explicit/automatic buffer test on the virtual device.
- JACK was not running in this environment; its discovery warnings did not prevent successful ALSA tests.

## Reproduction

```
cmake -S VibeOrganStudio -B build-studio -DCMAKE_BUILD_TYPE=Release
cmake --build build-studio -j4
ctest --test-dir build-studio --output-on-failure
```

On Linux, use the included `validation/alsa-null.conf` with `ALSA_CONFIG_PATH`, an isolated `VIBEORGAN_STUDIO_AUDIO_PREFS` file, and `VIBEORGAN_EDITOR_SMOKE` pointing to `VibeOrganStudio/tests/ScopeSmoke.tcl`. Launch `vibeorgan_studio examples --smoke` under Xvfb at 800x600; launch again with `VIBEORGAN_SCOPE_RESTART=1` to verify restoration. Do not use the normal user's preferences path for automated tests.
