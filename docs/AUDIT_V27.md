# Organ Studio v27 — audio stabilization and audit remediation

## Scope

This release implements the independent v26 audit (`AUDIT_INDEPENDENT_V26.md`). It preserves the oscillator equations, factory banks, tonal profiles, documented stop lists and VibeVerb parameters. The 250 JSON/voice files (including calibration reports) are byte-identical to v26. No document migration or compatibility layer was added. Voice v7, stop v11 and organ v5 remain the current formats; stricter input checks reject malformed documents previously accepted. VibeVerb remains owned by `.organ.json`.

## Findings and disposition

| Finding | Implemented | Residual limitation |
|---|---|---|
| A01, overload and memory | 64-active-pipe preview limit before allocation; bounded pool; pitch-sized delay rings; 8 ms transition continuation; 150 ms note-off; reused noise and oversampling arrays; cached flue coefficients and reed parameter vectors | GUI-side preparation is still synchronous; pool grows on demand, not fully preallocated; capped releases and callback allocations remain; smaller blocks can overrun |
| A02, failure recovery | Voice callback exception boundary; faulted StopAudio bus is quarantined and replaced before next note; shared stream start/close and inactive stream recovery | No actual sound device or driver tested; engine-specific diagnostics remain |
| A03, stale state | Transport close clears active/release commands and resets room on next use; Voice reset clears waveform/tuner queues | Switching tabs deliberately discards all sound, including room tails |
| A04, stale bank | Resolved slot includes immutable voice identity; gain-only edits retain phase; replacement bank invalidates preparation | No generalized voice revision system is needed for current immutable banks |
| A05, frozen room | Dry monitoring advances existing room tail with silence | No dry/wet crossfade added |
| A06, coercive JSON | Strict number and version checks, nested arrays, maximum 256 voice entries per stop, 128 MiB document read limit; delay/pitch units documented | Existing schema retained; not a formal JSON Schema or exhaustive malformed-input fuzz campaign |
| A07, invalid master | Validate master before committing MIDI selection; keep old playing command on invalid input | Other legacy UI handlers could still be decomposed |
| A08, divergent stream management | Shared `AudioController` and `AudioWorkspace`; common device, blocksize, latency and stream ownership across all tabs | Renderers remain workspace-specific; diagnostics not entirely consolidated |
| A09, missing footage | Added 1/3-foot ratio 24 | None identified |

## Architecture

`audio_controller.py` owns output lifecycle on the GUI thread. `StopAudio` publishes prepared voices to the callback, uses `VoicePool` to recycle retired fixed-pitch engines and mixes them into the existing zone buses. The callback never acquires an engine from the pool. `DSPWorkspace` retains scratch and noise arrays, preserving the seeded random sequence. Full rings remain for mutable voice editing and tuning. The compact ring formula includes oversampling, geometry correction and five interpolation taps, and preserves the previous upper clamp. Held DSP and compact/full equivalence were checked separately.

Replacement notes render a short physical continuation instead of allowing overlapping half-second releases to accumulate. Ordinary note-off allows a longer 150 ms release. This is a deliberate audible-envelope tradeoff, not a change to the pipe's physical parameter bank. Zone room decay continues independently. On transport shutdown, both pipe and room state are discarded rather than frozen. The active limit rejects a registration requiring more than 64 pipes instead of silently omitting ranks.

## Performance — offline, not hardware underruns

Sézanne, full Great, 22 initial voices; 48 kHz, 10 warmup blocks, 60 measured blocks per case. Rapid changes at approximately 64 ms of simulated audio (rounded to the selected block size). v26 audit and v27 measurements are separate isolated runs on the test environment; no guarantee of exact timings on another machine. At 1024 samples the sequences and count match the independent audit.

| Metric | v26 held | v27 held | v26 rapid | v27 rapid |
|---|---:|---:|---:|---:|
| Budget (ms) | 21.333 | 21.333 | 21.333 | 21.333 |
| Median (ms) | 8.526 | 8.702 | 59.114 | 10.996 |
| P95 (ms) | 10.531 | 12.294 | 84.300 | 15.635 |
| Maximum (ms) | 17.902 | 18.139 | 92.225 | 16.593 |
| Over budget | 0/60 | 0/60 | 58/60 | 0/60 |
| Remaining release engines after callback (maximum) | 0 | 0 | 64 | 0 |
| Preparation P95 (ms) | — | — | 152.023 | 13.406 |

The held-case timing is not improved in this run; the major gain is the transition workload. The zero remaining tails at 1024 means the short release has completed within the callback, not that no release audio was rendered.

Additional block-size probe:

| Frames | Budget (ms) | Held P95 (ms) | Rapid P95 (ms) | Held over-budget | Rapid over-budget |
|---|---:|---:|---:|---:|---:|
| 256 | 5.333 | 4.136 | 7.098 | 1/60 | 11/60 |
| 512 | 10.667 | 6.558 | 11.083 | 0/60 | 4/60 |
| 1024 | 21.333 | 12.294 | 15.635 | 0/60 | 0/60 |
| 2048 | 42.667 | 16.781 | 25.792 | 0/60 | 0/60 |

The 1024-sample default remains justified for this example. Larger registrations, slower CPUs and concurrent GUI work can still exceed the budget. The opt-in `benchmark_preview.py --gate` intentionally fails if a measured block exceeds its machine-specific budget. It is not part of portable regression gating.

## Correctness and regressions

- 18 regression suites completed with exit code 0; separate GUI audit completed with exit code 0. The optional GUI checks are now integrated into `test_audit_fixes.py --gui` and the regression runner.
- 78 exact compact/full ring comparisons, including reused engines: sum of ring capacities for sampled cases 421,120 bytes versus 138,412,032 bytes (99.696% reduction for these cases, not total process RSS).
- 319,488 held mono samples, seeded and rendered independently using v26/v27: identical SHA-256 `211b94cb0de9d639adcf96c94654e387258bfe0f26c02911d952adfde415779e`.
- Targeted regressions: stale bank invalidation, gain-only phase, clean transport, poisoned bus recovery, dry clock progression, Voice callback fault boundary, strict nested numeric types, 1/3-foot selector, bounded rapid-change release workload, shared transport ownership, inactive device recovery, preallocation bound, invalid master preserves note, tab stop and Voice/Stop GUI fault recovery.
- All ten documented organs rendered with full divisions enabled, finite signals and no clipping in sampled renders; the ten autonomous instrument files and all library data are unchanged. Existing geometry, tuning, spectral, mixtures, nested-file and compact-UI tests passed.
- No new exhaustive 9,622-note tuning campaign was performed. The prior calibration data are retained and the held-signal equivalence test supports preservation of the tested sound. No listening test, actual device underrun measurement or Windows DPI check was performed.

## Remaining priorities

Move preparation to a cancellable worker with immutable request snapshots, fully preallocate or further bound runtime DSP work, consolidate all diagnostics, and decouple large UI controllers. Profile high-frequency oversampling, many simultaneous zone tails and actual driver scheduling before adding polyphony. This release is a substantial stabilization, not a hard-realtime guarantee or complete architectural rewrite. Musical releases during rapid note changes are intentionally shorter; evaluate their perceptual quality before changing the policy further.
