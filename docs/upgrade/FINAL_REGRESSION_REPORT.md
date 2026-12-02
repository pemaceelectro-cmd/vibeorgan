# Final regression report

- Linux GCC 14.2 Release core and shared native library built successfully; nine CTest cases passed, assertions explicitly enabled for test targets. Includes existing document, core, layout, tile, resampler, tanh and realtime exchange coverage plus the new upgrade regression.
- Ten selected Python tests passed with the Le Havre Sacré-Cœur organ fixture (offline export, pitch and stereo tests among others). These use the existing default Python path; not a full native migration acceptance test.
- Native smoke via ctypes: finite Principal and Trompette, silent after release, dynamic wind recovery (native-smoke.txt).
- Acoustic tool: synthetic sine sanity check only.
- Benchmark: 128/256/512 pipes, one/two/four workers, 128 frames, three tuning configurations and two wet levels. See raw CSV. A short equal-temperament 256-pipe trial succeeded at four workers; Werckmeister and 512-pipe targets did not.

No Windows build or actual DAW/GUI/audio-driver test, no full catalogue pitch/aliasing or waveform comparison, no complete sanitizer campaign, no external recordings analyzed. The parallel implementation is opt-in soft realtime, not guaranteed hard realtime. The native Python path is opt-in except for configured dynamic wind. Retain the original archive as a fallback. Build new plugin binaries locally rather than use old binaries. See all individual reports for unresolved requirements.
