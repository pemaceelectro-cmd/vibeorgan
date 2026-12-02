# Organ Studio v20 — Refactoring audit

## Scope

Reviewed the v19 organ/zone data model, document codecs, registration operations, audio command and rendering path, acoustic preview and organ example export. Pipe synthesis, tuning, harmonic voicing and VibeVerb algorithms are deliberately unchanged. This is a focused architectural refactoring, not a complete stylistic rewrite of the legacy Tkinter code.

## Findings and changes

| Finding | Resolution |
|---|---|
| Organ configuration and layout lived in the same module, and stops imported the acoustic implementation simply for a division identifier | `organ_model.py` owns instruments and registration, `organ_layout.py` owns room and zones, `division_routing.py` owns independent ID and MIDI-side routing. No import from the stop model into the acoustic model. |
| Stop list and enable flags were separate mutable lists | `RegistrationEntry` binds each stop to its enable flag. Import, removal, division assignment and enabled-stop iteration are model methods. Multiple-stop import validates the entire batch before modifying the organ. |
| The room stored a redundant source position even though each zone replaces it | Organ v3 stores only shared acoustic parameters in `acoustics.room`. Source coordinates and zone gains are exclusively in `acoustics.zones`. |
| Room templates had a separate disk format and voice preview exposed a separate wet control | Eight empty-registration `.organ.json` templates. The voice monitor loads a template or organ document; only a transient dry diagnostic switch is local. |
| Extra room/reverb fields in dry bank or stop documents could be silently ignored | Strict field-set checks at the voice and stop roots, and at embedded stop library/section/pipe entries. |
| Stop Builder could silently lose unsaved changes to organ acoustics | Separate organ dirty state and confirmation on close or open of another organ. A new stop selects a valid default division. |
| Registration preview used anonymous playback tuples and a monolithic callback | Named immutable `PlaybackCommand`; explicit engine preparation, command publication, callback synchronization, held-note mixing and release mixing. |
| Audio work, zone mix and stereo scratch buffers were repeatedly allocated | Retain and clear buffers per block size and zone. Rebuild only as needed. This is not a fully allocation-free realtime path. |
| Reapplying an equal acoustic layout could discard all reverb state | Equal layout releases the note without replacing the bus; different layouts construct and validate a replacement before publishing it. |
| Organ Builder had a long GUI constructor and double-click could use an unrelated selection | Dedicated header, footer and registration construction; double-click identifies the actual row. Pending master text counts as unsaved. |
| Organ examples were embedded as positional tuples in export code | Typed declarative division and instrument recipes in `export_organs.py`, eight complete organ examples. |

## Formats and compatibility

`.voice.json` v6 and `.stop.json` v10 are unchanged on disk for existing valid dry data. The previous organ v2 and standalone VibeVerb preset v5 documents are deliberately not imported. Organ v3 is the only supported persistent acoustic document schema. The original source-engine `Params` still has source fields; these are runtime inputs supplied by each zone, never persisted redundantly in the shared room.

## Validation and remaining work

See `TEST_RESULTS.txt`. All ten invoked numerical/GUI suites succeeded and a deterministic offline comparison of the first three instruments against v19 yielded exactly identical stereo samples. All 58 dry example documents and the factory/DSP/tuning files listed in the report are byte-identical. The eight shared church parameter sets match v19. No physical retuning or architectural reverberation measurement was needed for this change.

Remaining limitations: the registration preview is monophonic across divisions, no separate MIDI manuals or pedal couplers, and the previous release policy retains only the last released note group. Each zone still uses its own late FDN, not a physically coupled church. The callback still allocates some small arrays and Python containers. No actual sound card, Windows DPI, or worst-case polyphonic CPU test was performed. Some legacy long UI methods remain and may be split further in future work. Example organs are illustrative stoplists, not surveyed or historical replicas.
