# Organ Studio v21 — code audit

## Scope and outcomes

- Replaced three independently launched editors with one application and three workspace classes. Removed subprocess-based editor launch and the stop-side duplicate organ open/save/acoustic editor, and the voice-side independent preset/open-organ commands. The Organ workspace owns acoustic state and notifies the other workspaces when its document changes.
- Added `ScrollablePanel` in `ui_common.py` for shared two-axis scrolling, used by all three workspaces and the acoustic editor. Keyboards remain pinned, and compact stop break controls are expandable. Removed duplicate embedded titles.
- Added explicit editing-copy transfers: organ stop checkout, stop voice checkout, update and add commands. `Organ.replace_stop` validates a full replacement and preserves activation; `Stop.replace_voice` updates every section assignment to the new immutable library definition while preserving gains, curves and detune. Deleted-section undo is cleared when replacing a voice, preventing a stale bank reference. Model objects remain independent until Update.
- Removed obsolete exact-audio baseline scripts for previous tuned banks. Changed public voice suffix to `.voice.organ` (JSON); bumped voice/stop/organ versions to 7/11/4. Generalized suffix normalization for compound extensions. Renamed private catalogue to `factory_presets.json`. Old public schemas are rejected; there is no runtime conversion path.
- Fixed a pre-existing undefined `NAMES` reference in the tuning reference dialog; use the shared `NOTE_NAMES`. Fixed embedded-dialog transient parents. Reference edits now update the active reference map immediately. Voice banks retain saved snapshots for unsaved edit detection. Stop name edits are also checked when discarding.
- Removed duplicate per-note report from the retuning summary. Current detailed note data live in `factory_independent_validation.json`; the prior v17 character comparison is labelled historical.
- Regenerated example library and church templates. Revised Fourniture balance, Flute Celeste gain and initial Chapel/Parish registrations.

## Actual tests

All 11 suites in `run_regression.py --gui` passed on Linux/Xvfb. The new unified workflow test checks isolated orgs without external preset/factory reads, actual numeric rendering, strict rejection of all immediately previous schemas, detached edit/update/save, stale document rejection, and pinned keyboards at 1160×800, 800×600 and 640×480. All eight complete organs are portable; current acoustic settings are embedded, not read from template paths.

Retuning: 2,879 playable notes attempted, 513 offset changes, eight candidate corrections rejected and original offsets retained; all final rows verified within ±2 cents with independent seed 20261130. Max error 1.973108 cents; max adjacent RMS step 0.270901 dB; max adjacent common-harmonic change 3.851435 dB, floor −45 dB. All 26 factory parameter arrays were compared to v20: exactly 513 changed cells, exclusively `lengthOffset` (flue) or `reedOffset` (reed). Twelve DSP/routing-related modules (`flue_dsp`, `organ_reed_numba`, `flue_tuning`, `reed_tuning`, `vibeverb_dsp`, `pipe_geometry`, `harmonic_voicing`, `fractional_delay`, `pitch`, `pitch_estimator`, `stop_audio`, `zone_audio`) are byte-identical to v20. Thus exact audio identity is not a goal of this release; tuning is intentionally changed.

## Remaining issues and explicit design choices

- The user mentioned both `.voice.organ` and `.voice.json`; the explicit new extension `.voice.organ` was chosen, retaining JSON encoding. The factory is private internal data, not a public document.
- No new physical geometry or harmonic character optimization was requested in this step; the factory was rebuilt using new tuning corrections while preserving timbral controls. Existing church parameters are regenerated, not altered. A complete fresh nonlinear parameter search was not performed.
- Each editor has its own preview processing state; only the visible editor can play. Tab changes deliberately stop audio, so cross-tab tails are not continuous. Within the Stop/Organ previews, a zone continues its tail when changing notes. This does not allocate a reverb per stop.
- Drafts are explicit snapshots. An organ save does not silently commit a stop or voice draft; use Update commands first. Removing a library bank or loading a different document invalidates a checkout. A draft division may be reassigned to the first available division when switching to an instrument that lacks the previous one; this is indicated in the status line and the draft is marked dirty.
- Some inherited editor routines still contain compact multi-statement code and could be further decomposed. Refactoring focuses on ownership and removal of duplicated workflows, not exhaustive formatting.
- Screens below the desktop layout require scrolling; tests cover access to the pinned keyboard and scrolling, not every platform/DPI combination. No live sound card, actual MIDI hardware, Windows scaling, listening panel or worst-case polyphonic benchmark was tested. The instrument preview remains monophonic.
