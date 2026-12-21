@AGENTS.md

## Claude Code notes

- VibeOrgan VPO work: read `sources/windows/VibeOrganVPO/CLAUDE.md` first, then `sources/windows/VibeOrganVPO/PROGRESS.md`.
- Linux port work: read `sources/linux/README.md`. Python work: read `python/README.md` and `docs/MAINTENANCE_PYTHON.md`.
- Before changing the DSP, the engine or the editors, read `docs/MAINTAINER_GUIDE.md` (file map, signal flow, which tests each change needs).
- Commit, push to `main`, tag or publish a release only when the user asks. Releases follow the checklist in `docs/MAINTAINER_GUIDE.md` and add `docs/releases/<version>.md`.
- Leave untracked personal files (notes, prompts, `.VSCodeCounter/`) and the excluded `état.txt`, `python_standalone/` and `python_standalone.zip` alone: never add, edit or delete them.
