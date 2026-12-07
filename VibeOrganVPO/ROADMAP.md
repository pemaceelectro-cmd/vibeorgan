# VibeOrgan VPO roadmap

Status on 2026-12-07 after the Claude Code takeover, Phase 3. The six tabs, persistence,
tuning controls, MIDI Learn and the native room, zone, crescendo and assignment editors are in
place. Remaining work, in order:

1. Phase 4: offline benchmark at 64–1024 frame buffers for single stop, tutti, couplers, high
   polyphony and multi-zone acoustics; recent-window CPU and percentiles in the Performance tab;
   GUI audit at 800 x 600 and with touch.
2. Phase 5: Debug and AddressSanitizer builds, full regressions (Python, Studio Native, plugin
   hosts), final reports.
3. Validate live playback across audio interfaces and sample rates, and physical or virtual
   Windows MIDI devices, hot-plug and device-specific feedback protocols. Not possible on the
   current test machine (no MIDI input).
4. Native editors for stored combinations, piston configuration and MIDI feedback frames
   (currently JSON in the Registrations and MIDI tabs).
5. Packaging, representative examples and hardware validation.
