# Organ Suite — Studio / MIDI Offline integration

## Scope
Reviewed the Studio organ workspace, document serialization, process launch, MIDI GUI loading/routing, audio transport, render cancellation and compact-screen controls. No DSP or schema changes.

## Changes
- Studio Organ tab: MIDI Offline button; standalone OrganBuilder also exposes it.
- Validated snapshot of the current organ includes pending name/master inputs, registration, couplers, compasses and room. Does not alter the original document or save it. Invalid name/gain or empty registration produces a dialog.
- Release Studio preview and close its audio stream before launching a separate Python process with the current interpreter, absolute script path and correct working directory. Snapshot transferred through an inherited temporary file handle on stdin; no named project file required. Child is reaped independently; Studio may remain open.
- MIDI GUI initializes registration from the received organ and prompts for MIDI. `--organ path.organ.json` alone opens the graphical application. Existing batch CLI remains available.
- Wet defaults to `auto` (use organ room settings). Routes default to the sole active physical division when exactly one exists, otherwise the first manual as previously; user can change assignments.
- Missing inputs for rendering/piano roll produce explicit messages. Narrower routing combobox and button spacing. Closing during rendering requests cancellation and waits for worker completion instead of immediately destroying the GUI.

## Verification
See TEST_RESULTS_INTEGRATION.txt. Tests exercise actual inherited-file transfer to a Python child, GUI initialization from the snapshot, non-mutation, invalid pending gain, registration and acoustic preservation, small-screen Studio button, previous GUI regression tests, WAV and DSP regressions. The child-process test replaces the GUI entry point with a snapshot reader; the MIDI GUI is tested separately. Physical sound output and Windows process/GUI behavior not tested. No exhaustive audit of the entire DSP code. Independent copies are not synchronized after launch; uncommitted drafts in separate Voice/Stop tabs must be applied to the organ first. Separate instances can compete for the audio device if previews are started concurrently after launch.
