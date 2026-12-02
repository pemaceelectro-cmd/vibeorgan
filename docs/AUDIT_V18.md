# Organ Studio v18 audit

| Finding | Resolution |
|---|---|
| Reverb was local to every stop and voice, preventing global acoustic consistency. | Removed Freeverb and local room parameters from voice and stop schemas; store the shared room and zone list in `.organ.json`. |
| Spatial source placement needed validation and stable references. | Immutable Layout and Zone records, bounds and unique IDs, cross-check all referenced stop IDs, reject deletion of used zones on Apply. |
| A separate engine per stop would waste processing and lose common source grouping. | Group resolved pipe signals by zone before VibeVerb. One engine per configured zone; skip idle engines and preserve their tails. |
| DSP preparation and layout validation could enter the callback. | Construct zone targets and warm up engines before publishing an immutable command; callback owns DSP state. |
| Changing registration could reset room state. | Preallocate configured zones; keep the same bus for all registrations in the same layout. |
| New UI controls crowded the previous small Stop Builder geometry. | Put Organ acoustics in a menu and zone selector on the existing footer row; reserve layout Apply/Cancel footer before resizable plan. |
| Switching source selection could discard pending edits. | Validate and commit the previous source before selecting another; prevent invalid source coordinates. |
| Example generation needed to follow new JSON schemas. | Regenerate all 26 voices, 32 stops, and 3 organs; 8 church presets are independently reproducible. |

## Remaining limitations

- Monophonic single-key registration preview, not polyphonic performance or MIDI manual/pedal assignment. The new organ format stores acoustic layout, stops, registration and master, not couplers or expression-pedal automation.
- Up to eight independently stateful VibeVerb engines. CPU scales with active/tailing zones and sounding pipes; the representative four-zone benchmark is not a worst-case guarantee. Callback still allocates working arrays, and no actual audio interface or Windows DPI was tested.
- Layout changes reset the room state; the physical model is rectangular with independent late FDNs and no real coupled church geometry or swell-box transmission.
- New church presets are designed and numerically measured, not fitted to real IRs. No human listening panel or church impulse-response comparisons were performed.
- The factory voice bank and pipe synthesis source modules are byte-identical to v17. The complete independent dry-pipe tuning campaign was not repeated; selected raw timbre, geometry and tuning checks were rerun. `AUDIT_V17.md` and the existing factory validation JSON describe the previous acoustic campaign.
