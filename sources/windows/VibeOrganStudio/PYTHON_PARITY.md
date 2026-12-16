# Python and native Studio comparison

Python Studio contains the Voices, Stops and Organ editors. MIDI Offline opens in a separate window. Native Studio uses the same document formats and places the four workspaces in one notebook, with a shared piano, transport, peak meter and audio controls.

| Workspace | Python | Native Studio |
| --- | --- | --- |
| Voices | Inline parameter controls, factory bank selectors, waveform and tuner embedded beside the parameters | The same layout: pipe preset, footage / multiplier and playable range; labelled sliders with value fields in the Python units (output level in dB), pipe termination, and the tuner with the Waveform, VibeVerb and Pipe details tabs beside them; Play / Stop, reset, tune and propagate below |
| Stops | Rank and section lists, inline gain controls, quick gain buttons, sounding pitch in the rank list | The same layout: current section with Previous / Next, break tools and overview, Undo and Clear; voice library with double-click add; pipes with footage, cents, pipe and key dB and the sounding pitch; section, pipe and key volumes in dB; stop master, division and decay; fine tuning and unison spread dialog |
| Organ | Registration and transfers, dedicated acoustic controls, compass-aware keyboard, couplers and wind | The same layout: organ name and room summary, registration with each stop's level, assignment by division, organ master in dB, Audio, Compass and Wind; the Church acoustics dialog has the Python tabs (source zones and listener on a floor plan, decay and room, advanced, late engine) |
| MIDI Offline | Separate window with track/channel routing, piano roll, automation, preview and WAV export | Fourth tab with routing, piano roll, tempo markers, undo, registration and automation, streaming playback and WAV export |
| Audio | Shared preview device and workspace-local room override | Saved audio output and buffer size, shared Wet/Dry slider with independent audition values for the three editing tabs and a project Wet/Dry value for MIDI Offline |

## Changes in this pass

- The Voices, Stops and Organ tabs of the Windows (Tcl/Tk) and Linux (Qt) Studio follow the Python Studio's layout and units. The labels, groups and dB conversions are shared by both interfaces (`src/EditorLabels.cpp`, copied in `sources/linux/core/studio`), and the commands `voice_layout`, `stop_rank_rows`, `stop_levels` and `stop_set_levels`, `organ_summary` and `organ_master` return them ready to display. Typed volumes apply on **Set** or Enter, and before another section, pipe or key is selected. The native extras (MIDI Offline, JSON editors, the monitor window, the raw settings and rank tools) remain.

- On Windows, choose **MIDI input** in the header, select a device and channel filter, and click **Apply**. Notes play the selected **audio division** in Voices, Stops or Organ. The choice lasts for the session. Choose **Disabled** to close the device. Note releases, velocity-zero note-on, sustain, reset controllers and all-notes-off are handled. The MIDI Offline tab continues to render the score and its track-to-division routes.
- **Wet/Dry** is visible under the four tabs. It ranges from −80 dB to +24 dB. Voices, Stops and Organ update the live preview. In MIDI Offline it updates playback in progress and saves the value in the project for later playback and export. **Room default** restores the room level or the MIDI project's **Auto** setting.
- The piano roll now numbers tracks and channels from 1, shows beat numbers and labels tempo changes. The C++ MIDI renderer pairs each score note with its own release, including after a channel stop.
- Organ audition now displays the selected division?s compass. Stops has inline ?3 dB, +3 dB, mute and reset controls. Voices displays a live dry waveform and tuning readout in the main panel.
- Studio saves JSON through a temporary file beside the destination, then replaces the destination after the write succeeds.

## Remaining interface differences

Python's live voice-change crossfade remains a behavioral difference: native Studio restarts a sounding note with the new values. Live device input is implemented for Windows through WinMM and for Linux through ALSA.
