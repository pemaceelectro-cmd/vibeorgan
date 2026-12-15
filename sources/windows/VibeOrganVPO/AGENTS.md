# VibeOrgan VPO contributor instructions

- Reuse the shared `organ_core` engine. Never duplicate the audio engine.
- Preserve the behavior and build workflows of existing applications.
- Use the existing instrument formats and avoid unnecessary schema changes.
- Keep engine ownership explicit and ensure all cross-thread communication is thread-safe.
- Never allocate dynamically, access disk, or acquire blocking locks in the audio callback.
- Write code that a human developer can readily read and maintain.
- Limit every change to the requested scope. Use English for names, comments, technical documentation and UI text.
- Update `PROGRESS.md` after each stage.
- Report a test as passed only after running it and observing a pass.
- Read `CLAUDE.md` (build, sanitizer and benchmark commands) and `FINAL_REPORT.md` before changing VPO.
- Do not change synthesis parameters or the sound of existing organs; verify parallel rendering stays equivalent (`testRenderThreads`).
- Velocity distinguishes Note On from Note Off only; it must never change pipe level.
- Never claim compatibility with a commercial console or MIDI device that was not tested.
