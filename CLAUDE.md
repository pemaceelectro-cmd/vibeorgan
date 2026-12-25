@AGENTS.md

## Claude Code notes

- VibeOrgan VPO work: read `sources/windows/VibeOrganVPO/CLAUDE.md` first, then `sources/windows/VibeOrganVPO/PROGRESS.md`.
- Linux port work: read `sources/linux/README.md`. Python work: read `python/README.md` and `docs/MAINTENANCE_PYTHON.md`.
- Before changing the DSP, the engine or the editors, read `docs/MAINTAINER_GUIDE.md` (file map, signal flow, which tests each change needs).
- Chiff or attack of the flue pipes: read `docs/ATTACK_TRANSIENTS.md` and `docs/FLUE_ATTACK_SPEED.md` first. Change the Windows engine, the Linux engine and `python/jet_drive.py` together.
- After a change in a C++ header on Windows, rebuild with `cmake --build <tree> --clean-first`: incremental Ninja trees have missed header changes. Run the CTest suites one after another, with nothing else running.
- Commit, push to `main`, tag or publish a release only when the user asks. Releases follow the checklist in `docs/MAINTAINER_GUIDE.md` and add `docs/releases/<version>.md`.
- Leave untracked personal files (notes, prompts, `.VSCodeCounter/`) and the excluded `état.txt`, `python_standalone/` and `python_standalone.zip` alone: never add, edit or delete them. When the user asks to update `python_standalone/` or `mixtures/`, back them up in `build/` first.
