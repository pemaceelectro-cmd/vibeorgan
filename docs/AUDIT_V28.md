# Organ Studio v28 — Preview wet/dry monitor controls

## Scope and design

Two independent preview controls, shared by a `PreviewWetControl` Tk component, are pinned above the Voices and Stops keyboards. The new control selects a local 0–100% wet/dry mix. `None` represents the exact room default. The widget and runtime state deliberately do not enter any serialized model or dirty flag. Explicit overrides survive layout changes and stream restarts; Reset (Room default) follows the current room's stored value. The Organ editor always uses its own room parameters. The old Voices diagnostic bypass remains available and takes precedence.

`ZoneBus.set_preview_wet()` prepares a fresh mapping of per-zone target arrays on the control thread, replacing only the existing VibeVerb wet knob. The callback captures a single mapping reference per block; no arrays being read by the DSP are mutated by the control thread. Geometry, filters, gain, source placement and FDN memory are unchanged. VibeVerb interpolates the wet/dry target with its existing 35 ms time constant, avoiding an abrupt switch. At 0% the direct component still has its simulated distance, direction and flight delay; the pure diagnostic bypass is different. At 100% the early and late field are heard without direct sound after the smoothing transient.

`StopAudio` reapplies the override on bus reconstruction. `OrganGUI` reapplies it when changing preview layout or resetting transport. The common UI component avoids duplicated slider logic. Standalone Stops now uses the compact keyboard to reclaim the extra row of height. The first historical test run found the pipe lists became too short at 800×760; the compact keyboard fixed it, verified by re-running the existing break controls test. Unified editor controls have been checked at 800×600 and 640×480 with real Tk widgets. Two screenshots were captured at 800×600.

All 250 JSON/voice files were compared byte-for-byte against v27. The physical synthesis kernels, VibeVerb DSP, factory data, examples, tuning reports and schema versions are unchanged. No migration or external dependencies were added. There is no new full tuning campaign, hardware audio test or subjective listening test. The scope is a preview-only control, not a further hard-real-time refactor. Previous audit findings and limitations are retained in `AUDIT_V27.md`.

## Validation

`test_preview_wet.py` checks exact output against the original VibeVerb engine at the default, 0%, 100%, 23%, and restored default, including rendering ongoing tails with no new inputs. It verifies engine identity, sample position, rejected invalid values, diagnostic bypass, bus reconstruction and local GUI state. Real Tk tests check both pinned controls and piano visibility at 800×600 and 640×480, independent overrides, unchanged encoded organ/stop and unchanged voice bank, room change and reset. The test is registered in `run_regression.py`.

See `TEST_RESULTS.txt` for the actual test run.

Final full regression: **19/19 suites passed** (including real Tk checks); exit code 0.
