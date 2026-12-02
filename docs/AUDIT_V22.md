# Organ Studio v22 — Code and interface audit

## Scope
Reviewed the v21 archive's application controller, voice/stop/registration editors, common widgets, model validation and playback boundaries. This maintenance release leaves the current document schemas, physical synthesis, tuning, and acoustic rendering untouched. It preserves all 78 data files (`*.json` and `*.voice.organ`) byte for byte, including the factory catalog, acoustic templates, reports and nested instrument examples. The previous tuning campaign is historical evidence, not a new exhaustive tuning run.

## Findings and corrections

| Priority | Finding | Correction |
|---|---|---|
| High | An imported voice with the same model and register name could satisfy a stale checkout. | Track successful voice imports with an independent revision; reject an update if its checkout has been invalidated. |
| High | Editing an organ stop and then changing its division in the registration could allow the old draft to overwrite the new assignment. | Include the original division in the checkout guard. |
| High | Typed gains could disappear when a different pipe, key or section was selected. | Commit pending values to their original object and MIDI key before selection changes. All four gain fields are validated before any mutation. An invalid edit blocks navigation, and the previous selection is restored. |
| Medium | Multiple paths for applying gains had different validation and refresh behavior. | Use the same transaction for Set, keyboard navigation, section navigation, save, fine tuning and quick gain controls. |
| Medium | Formatting and reparsing unchanged master gain changed its floating-point value. | Skip conversion when displayed dB text is unchanged. |
| Medium | A different organ layout could silently rewrite a stop draft's division. | Preserve the stored assignment; audition is disabled until a valid division is explicitly chosen. Stops can still be opened and exported independently. |
| Medium | A stream close error could leave a stale handle. | Clear the controller's stream handle before stopping and closing. |
| Medium | Fixed virtual canvas dimensions could clip child widgets permanently, especially when tools expanded. | Derive the scroll extent from actual requested widget geometry; debounce updates and remove event bindings at destruction. |
| Medium | Mouse wheel scrolling worked only over the canvas background in outer panels. | Handle descendant wheel events, respect native lists, scales, comboboxes and nested canvases; Shift-wheel scrolls horizontally. |
| Usability | Voice geometry text occupied the top of the compact window. | Move it into Pipe details in the embedded monitor. |
| Usability | Import/transfer/remove/fine-tuning commands were below the pipe tables. | Put primary commands above both lists in the unified interface. Shorten labels and hide the voice file extension in the tables. |
| Usability | A full-height piano consumed much of a compact viewport; release commands in two workspaces could scroll out of sight. | Shorter preview keyboards and a pinned stop/release command in every workspace. |

## Remaining limitations
- The code review is targeted, not a formal proof or an exhaustive test of every event ordering. The large inherited editors still contain compressed one-line methods and could be split further into view and controller modules.
- Physical audio-device behavior, Windows high-DPI scaling, screen readers and non-Linux window managers were not tested. At 640 × 480, horizontal and vertical scrolling are still necessary for the full control set.
- The preview is monophonic. Switching tabs closes the stream rather than carrying a continuous registration across workspaces. Rapid successive releases can drop older release tails in StopAudio; callback allocation and worst-case latency remain future work.
- The standalone factory bank and all three document formats are deliberately unchanged. No further exhaustive tuning or new RT60 measurement is needed for this UI-only maintenance release, but neither was repeated.

See TEST_RESULTS.txt for the actual regression run and test_ui_audit.py for the added cases.
