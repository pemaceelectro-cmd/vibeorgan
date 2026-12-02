# Organ Studio v23 — Audio and organ specification audit

## Findings and changes

| Finding in v22 | v23 change |
|---|---|
| Organ piano played enabled stops in all divisions, unlike an uncoupled manual; this inflated the callback workload. | Explicit Play division control; only that division sounds, and its stored compass limits the piano. `division=None` in the diagnostic API intentionally tests all available divisions. |
| 256-sample blocks gave a 5.33 ms deadline; a v22 27-pipe cathedral tutti benchmark had a 6.38 ms p95 on this machine. | Organ default 1024 samples (21.33 ms), high PortAudio latency; user-selectable 256–4096 samples and stereo device in Audio settings. A bigger buffer is not a cure for sustained overload. |
| Output underflows were not visible in the Organ workspace. | Count PortAudio output underflows and surface status, peak and clipping. Validate the selected output device for 48 kHz stereo. |
| Non-finite reed recovery called `reset_state`, which is only defined on the flue engine. | Invoke the actual reset API; silence invalid voice blocks and discard non-finite releases. |
| An uncaught callback exception could stop the hardware stream; non-finite stereo output could escape clipping. | Silence the failed revision, report the exception, check finite stereo samples; reset the bus on a new audition or explicit device restart. |
| A third successive key discarded all earlier releases. | Keep bounded overlapping releases (maximum 64, oldest discarded if exceeded). Reverb tails still run on their shared zone bus. |
| All organ examples used a universal 128-note preview and some mixed the reference string and celeste under a single drawstop. | Persist division compasses, separate beating ranks, realistic foundation/chorus/reed families and more plausible division dispositions. |
| Distant cathedral examples used very low master gain. | Offline headroom adjustment of example master gains; no automatic compressor or limiter added. |

## Verification

See TEST_RESULTS.txt. The 12 existing numerical/Tkinter suites and the new playback suite passed. The new suite adds 50 per-division previews (both sides), underflow/error injection and release recovery, organ schema v5, mocked audio-device and compass controls, and a full Great benchmark. Additional full-division renders for all eight examples used MIDI 60, 61, 69 (clamped to the division compass) with 24 blocks of 1024 samples per note (0.512 s); the maximum observed preclip peak was approximately 0.551. All 13 suites were rerun successfully after the final audio-settings and restart changes. The final full Great benchmark had a 7.55 ms median and 10.33 ms p95 against a 21.33 ms block budget. The separate offline four-note WAV peaked at 0.744 before clipping. Audio timing is illustrative and hardware-dependent.

The pipe DSP, tuning algorithms, factory banks and 26 voice/32 standalone stop examples are unchanged. Only the complete organ and church-template documents move to version 5. Older organ documents are rejected, with no migration branch. The current voice/stop formats remain unchanged because their structure did not need to change. No exhaustive new tuning campaign or RT60 measurement has been performed.

## Limits

No physical audio device is available in this environment. Device selection and stream start were tested with mocks; actual Windows/ASIO/WASAPI support, latency, driver dropout behavior, high DPI and polyphonic performance remain unverified. Long reverb tails and many successive releases increase CPU load. One key and one selected division are audible during normal preview; couplers, polyphony and MIDI routing are not implemented. The example instruments are informed by published stop lists, not replicas; see ORGAN_RESEARCH.md. A full-range clipping guarantee is not claimed. The previous historical audit is preserved as AUDIT_V22.md.
