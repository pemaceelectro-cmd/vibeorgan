# Python and native Studio comparison

Python Studio contains the Voices, Stops and Organ editors. MIDI Offline opens in a separate window. Native Studio uses the same document formats and places the four workspaces in one notebook, with a shared piano, transport, peak meter and audio controls.

| Workspace | Python | Native Studio |
| --- | --- | --- |
| Voices | Inline parameter controls, factory bank selectors, waveform and tuner embedded beside the parameters | Parameter table and dedicated slider dialog, filtered catalogue, note diagnostics, embedded live dry trace and pitch, with a separate full monitor |
| Stops | Rank and section lists, inline gain controls, quick gain buttons, sounding pitch in the rank list | Library, break and rank tables, quick rank gain buttons, detailed gain and tuning tools in dialogs, sounding-rank view for the selected key |
| Organ | Registration and transfers, dedicated acoustic controls, compass-aware keyboard, couplers and wind | Registration and transfers, editable zone map, room and wind dialogs, compass and couplers, shared keyboard spanning MIDI 36–96 |
| MIDI Offline | Separate window with track/channel routing, piano roll, automation, preview and WAV export | Fourth tab with routing, piano roll, tempo markers, undo, registration and automation, streaming playback and WAV export |
| Audio | Shared preview device and workspace-local room override | Saved audio output and buffer size, shared Wet/Dry slider with independent audition values for the three editing tabs and a project Wet/Dry value for MIDI Offline |

## Changes in this pass

- On Windows, choose **MIDI input** in the header, select a device and channel filter, and click **Apply**. Notes play the selected **audio division** in Voices, Stops or Organ. The choice lasts for the session. Choose **Disabled** to close the device. Note releases, velocity-zero note-on, sustain, reset controllers and all-notes-off are handled. The MIDI Offline tab continues to render the score and its track-to-division routes.
- **Wet/Dry** is visible under the four tabs. It ranges from −80 dB to +24 dB. Voices, Stops and Organ update the live preview. In MIDI Offline it updates playback in progress and saves the value in the project for later playback and export. **Room default** restores the room level or the MIDI project's **Auto** setting.
- The piano roll now numbers tracks and channels from 1, shows beat numbers and labels tempo changes. The C++ MIDI renderer pairs each score note with its own release, including after a channel stop.
- Organ audition now displays the selected division?s compass. Stops has inline ?3 dB, +3 dB, mute and reset controls. Voices displays a live dry waveform and tuning readout in the main panel.
- Studio saves JSON through a temporary file beside the destination, then replaces the destination after the write succeeds.

## Remaining interface differences

Python presents a full parameter panel and waveform source controls side by side. Native Studio uses one parameter slider at a time and puts waveform source and normalization controls in the full monitor. Python's live voice-change crossfade remains a behavioral difference. Live device input in this pass is implemented for Windows through WinMM.
