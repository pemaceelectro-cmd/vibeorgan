# VibeOrgan VPO roadmap

Status on 2026-12-07 after the Claude Code takeover, Phase 4. The six tabs, persistence,
tuning controls, MIDI Learn and the native room, zone, crescendo and assignment editors are in
place. Remaining work, in order:

1. Phase 5: Debug and AddressSanitizer builds, full regressions (Python, Studio Native, plugin
   hosts), final reports.
2. Validate live playback across audio interfaces and sample rates, and physical or virtual
   Windows MIDI devices, hot-plug and device-specific feedback protocols. Not possible on the
   current test machine (no MIDI input).
3. Native editors for stored combinations, piston configuration and MIDI feedback frames
   (currently JSON in the Registrations and MIDI tabs).
4. Packaging, representative examples and hardware validation.
5. Engine throughput (shared `organ_core`, outside VPO): the per-pipe cost keeps the tutti
   beyond real time on a 4-core laptop. Any optimisation must keep the output identical.
