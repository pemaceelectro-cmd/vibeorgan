# Organ Studio v26 — independent source audit

## Scope and reproducibility

This is a read-only audit of `organ_studio_v26.zip`, not a new software release. All 64 Python files in the delivered ZIP were byte-compared with the inspected source tree; no mismatches. The existing project source and presets were not modified. The complete `xvfb-run -a python -u run_regression.py --gui` run finished with exit code 0 (17 suites). The attached log is from this run, not the previous release report. Two additional independent probes are provided. They deliberately assert the observed defective behavior and should be inverted into regression requirements when fixes are implemented.

## Findings, ordered by severity

| ID | Severity | Finding | Evidence |
|---|---|---|---|
| A01 | High | Fast registration note changes exceed the callback budget; unbounded active pipe count, heavy releases | Measured, see load test |
| A02 | High | Fault recovery is inconsistent across the three editors | Injected faults |
| A03 | High | A closed stream can resume old active notes/reverb state on reopening | Reproduced command sequence |
| A04 | Medium | A gain-only update may retain an obsolete synthesizer definition | Reproduced model API |
| A05 | Medium | Dry preview freezes the room's clock | Reproduced |
| A06 | Medium | Voice/stop/organ document validation is inconsistent | Reproduced |
| A07 | Medium | Registration note selection is changed before input validation | Static inspection |
| A08 | Medium | Different DSP output ownership and stream settings across editors | Static inspection |
| A09 | Low | Footage catalogue omits the 1/3-foot label | Reproduced catalogue lookup |

### A01 — realtime overload (high)

`stop_audio.py:79–124,148–200`; `flue_dsp.py:134–136,224–241`; `organ_reed_numba.py:155–178`; `organ_model.py:12,85`; `section_stop.py:66–72`.

A new engine is allocated, configured and warmed up for every audible pipe on every preview note. The preparation runs synchronously on the GUI thread. Up to 64 earlier release engines are retained, for at most 0.5 s each, in addition to the current registration. Repeated note changes can also truncate older releases abruptly at this cap. Flue and reed kernels are Numba-compiled but the wrappers still allocate oversampling buffers, noise arrays and filter work on each callback. Reed processing also builds a parameter vector. Zone processing scales with the number of sources and previously active zones.

Isolated offline benchmark: Sézanne, all Great stops enabled, 22 pipes on MIDI 60, 48 kHz, 1024 samples, 10 warmup blocks, 60 measured blocks per case. A note change occurs every three blocks in the rapid case (20 changes; MIDI 60–71; simulated timeline of 64 ms between changes). The benchmark excludes preparation from callback timing and measures it separately. The results are wall-clock timings, not guaranteed deadlines or actual PortAudio underruns.

| Metric | Held | Rapid |
|---|---:|---:|
| Deadline | 21.333 ms | 21.333 ms |
| Median | 8.526 ms | 59.114 ms |
| P95 | 10.531 ms | 84.300 ms |
| Maximum | 17.902 ms | 92.225 ms |
| Blocks over deadline | 0/60 | 58/60 |
| Maximum simultaneous release voices | 0 | 64 |
| Peak before clipping | 0.258228 | 0.279018 |
| Clipped blocks | 0 | 0 |
| Preparation P95 | n/a | 152.023 ms |

A preliminary run concurrent with the tail end of the regression suite also failed the rapid case (60/60 over budget). Timing is machine- and scheduling-dependent. The isolated run is the reported comparison.

The declared limits permit 64 stops x 32 pipes per section = 2,048 active pipes, not a practical realtime limit. At 48 kHz one flue delay memory is 2,097,152 bytes and one reed delay memory is 1,048,576 bytes; an extreme all-flue registration could require 4 GiB for these delay arrays alone, before release/reverb/work buffers. This is a calculation from actual array sizes; the maximum case was not allocated or run.

Recommendation: explicit runtime voice/CPU/memory budget before engine construction, worker-side preparation and bounded reusable engine pool, compact ring sizing from validated maximum delay for each voice, bounded/faded voice stealing, release cost/energy policy, reusable per-block work arrays, move coefficient generation to preparation. Measure sustained, repeated-key, note-change and release-heavy paths on the same machine and device; test 256/512/1024/2048 blocks. Do not mask sustained overload by raising latency alone.

### A02 — failure recovery (high)

`voice_editor.py:414–457,459–482`; `stop_audio.py:202–238`; `stop_editor.py:471–489,527–531`; `registration_editor.py:253–271`.

An injected exception from the VoicePreview reverb propagates directly out of `OrganGUI.callback`; unlike `StopAudio.callback`, it has no outer exception boundary. Depending on the real device/driver, a callback exception can stop future audio. In the StopAudio fault probe, the active zone's FDN delay memory is deliberately filled with NaN, then a valid pipe is rendered. The callback catches the error, outputs silence, and records `FloatingPointError: Non-finite stereo output`. Publishing another note using the same contaminated bus fails again. `reset_output()` clears the problem. The Organ workspace explicitly calls it on the next key after an error; the Stops workspace does not. This is fault injection, not proof that stock presets naturally corrupt FDN state.

Recommendation: one shared stream controller with explicit states (closed, starting, running, failed, stopping), consistent diagnostics, full recovery of the bus and voice state after a failure, no stream reuse if inactive. Test fault injection at each stage (oscillator, reverb, device start/stop), and verify that the next valid note is audible in all editors.

### A03 — stale sound after stopping/reopening (high)

`organ_studio.py:78–97`; `stop_audio.py:126–128,148–163`; `zone_audio.py:19–46`.

Tab changes publish a release command and then close the stream. If no callback consumes the release before closing, the engine remains in `active`. The next note resumes the old engine as a release tail. In the probe, the old engine is still present in `tail` after release and republish without an intervening callback. Closing a stream also suspends the progress of the room state. This is a deterministic command-order reproduction, not a physical-driver test.

Recommendation: distinguish musical note-off from transport stop. On transport stop, close the stream then explicitly discard active/release/bus state, or drain safely before closing. On reopening, start with clean DSP state unless preserving room state is an explicit design decision.

### A04 — stale definition on gain-only update (medium)

`stop_io.py:90–93`; `section_stop.py:90–100`; `stop_audio.py:130–142`.

`ResolvedPipe.slot` uses the pipe object, MIDI note and frequency, not the voice definition. `Stop.replace_voice` changes the definition in the same pipe object. A new bank with the same frequency is therefore accepted by `relevel` as an ordinary gain edit. In the probe the old engine retains outputLevel 0.23212391883125702, although the replacement bank requests 0.11606195941562851. The UI usually stops playback during the current checkout workflow; this is a confirmed model/audio API defect, not proof that every normal edit produces it.

Recommendation: include the immutable Voice identity or explicit bank revision in the slot key. Changing any synthesis parameter must invalidate the prepared oscillator; gain-only edits must preserve phase. Add a regression for each.

### A05 — dry preview freezes reverberation (medium)

`zone_audio.py:62–66`.

A one-block impulse advances VibeVerb to sample 256. After 100 dry blocks (25,600 samples), its clock is still 256. On wet reactivation, it advances to 512. The old acoustic state resumes rather than having decayed during dry monitoring. Recommendation: continue advancing the room with silence during bypass, or intentionally reset it when switching modes; crossfade dry/wet if appropriate.

### A06 — serializer inconsistencies (medium)

`bank_io.py:54–71`; `section_stop.py:135–171`; `stop_io.py:17–39`; `pitch.py:14–20`; `organ_model.py:123–135`.

The current organ format requires an integer version; voice and stop decoders compare by value and accept floating-point 7.0/11.0. Voice ratio and stop master also accept numeric strings. The probes loaded these malformed-but-coercible records. More broadly, `np.asarray(..., dtype=float)` accepts coercible numeric strings and booleans. This is not a security exploit, but it undermines a strict schema contract and interoperability. Enforce JSON types at decode boundaries, retain UI string conversions only in the UI layer, document units per parameter (reedOffset in cents, lengthOffset in milliseconds; the global offset_unit field currently says ms). Test malformed nested containers and numeric values. Limit file/bank counts and size if importing untrusted large documents.

### A07 — inconsistent note selection on invalid input (medium, static)

`registration_editor.py:253–271`: `self.midi=m` occurs before `set_master()` and preparation. On validation failure, the old playing command remains while the logical MIDI field has already changed. Validate all draft fields first, then commit note and publish command atomically; test with an invalid master while a note is active. No dedicated reproduction performed for this case.

### A08 — divergent UI/audio policies (medium, static)

`voice_editor.py:459–482`; `stop_editor.py:471–489`; `registration_editor.py:159–198,253–271`; `organ_studio.py:78–120`.

The three tabs still own separate streams and preview engines. Only Organ has device selection and configurable 1024-sample defaults; Voices and Stops open independent 256-sample streams. The three callbacks have differing recovery and diagnostics. The single application window is an improvement, but does not yet imply a unified audio transport. Consolidate output device, sample format, block size, lifecycle, diagnostics and error policy in a single controller. Preserve the dry tuner measurement branch and the shared-zone routing.

### A09 — missing footage label (low)

`pitch.py:5` defines common footages through 1/2', but not 1/3' (ratio 24), despite the extension voice in the library. It can still be entered as a ratio and sounded correctly; this is a discoverability issue. Add the label and derive the catalogue from a common exact-ratio source.

## Architecture and scientific scope

Positive: oscillator kernels, parameter banks, stop composition, organ model, acoustic layout, and export recipes have separate modules. Nested documents are portable, room parameters are owned by the organ, JSON writes are atomic, and calibration and independent validation are available. The classical/romantic profiles deliberately modify radiation and output level, not oscillator parameters. No pitch regression was detected in the rerun tests; this audit did not repeat all 9,622 earlier measurements.

Maintainability: 8,340 Python source lines including tests; largest editor files: voice_editor.py (846), stop_editor.py (543), registration_editor.py (314). `flue_tuning.calibrate_pipe` is 211 lines and `reed_tuning.calibrate_pipe` 103; preserve differing physical algorithms but extract common orchestration and reporting. Separate GUI edit transactions from widgets and replace dense semicolon-chained handlers with explicit methods. Avoid duplicating playback/stream code. Physical limitations (post-oscillator style filters, inferred mixture breaks, no shared wind supply, approximate historical temperament and expression box, monophonic preview) are design constraints, not new software bugs.

## Regression and verification

Fresh run: 17/17 suites, exit code 0. The suite covers geometry, character, project schema, detune, preview transition, refactor/export, zones, organ model, unified UI, organ playback, mutations, documented organs, tonal styles, full registrations, keyboard, break controls, and UI audit. All ten full-division example peak checks passed, highest preclip peak 0.3778954. The UI tests exercised 1160x800, 800x600 and 640x480 under Xvfb. The existing test runner does not gate on realtime timing (the benchmark checks peak, not deadline); the zone benchmark printed P95 9.39 ms vs 5.33 ms without failing. Add deterministic tests for bounded voice count and buffer allocation policy plus opt-in machine-specific performance checks. Device timing thresholds must be calibrated for the target machine rather than hardcoded into every portable CI test.

No listening or real audio device test, no Windows DPI, no full new tuning campaign, no changes to project source or file formats. Fix A01–A03 before polyphony; A04–A08 in the same stabilization cycle if practical. Re-run the regression suite and new probes after implementing fixes. The existing 17 passing suites do not invalidate the reproduced failures above.
