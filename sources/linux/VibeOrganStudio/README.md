# VibeOrgan Studio for Linux

The voice, stop, organ and MIDI Offline editor on Linux: `vibeorgan_studio`, the Qt 6
application, and `studio_cli`, the command line. The workspaces and editors are those of the
Windows Studio Native, so its [README](../../windows/VibeOrganStudio/README.md#workspaces)
describes them. This page lists what differs on Linux. Build instructions are in the
[Linux README](../README.md).

## Run

```sh
vibeorgan_studio [examples-folder]
studio_cli validate document | project organ midi output.midi.json |
           render project.midi.json output.wav |
           tune-bank input.voice.organ output.voice.organ report.json
```

Studio starts with new voice, stop and organ documents. The file dialogs and the voice
catalogue start in the folder given as argument, else in `VIBEORGAN_EXAMPLES_DIR`, the
installed examples (`/usr/share/vibeorgan-studio/examples` with the package) or the repository's `examples`. The **Model** and
**Register** lists read the factory voices copied beside the executable in the build tree, or
installed in `/usr/share/vibeorgan-studio/factory-voices`.

The window keeps the layout of the Tcl/Tk version: the four workspace tabs, then the shared
audio row (**Prepare audio**, division, threads, A4, temperament), the graphite transport band
(play, audition, dry, monitor, volume, wet/dry) and the keyboard. While the keyboard has the
focus, the computer keys A W S E D F T G Y H U J K play C4 to C5. Character fields show their
explanation when the pointer rests on them.

## Audio and MIDI

**Audio settings** lists the PortAudio outputs that accept stereo at 48 kHz. The choice and
the buffer size are saved in `$XDG_CONFIG_HOME/vibeorgan/studio/audio.json` (default
`~/.config/vibeorgan/studio`); `VIBEORGAN_STUDIO_AUDIO_PREFS` names another file.

**MIDI input** lists the ALSA sequencer ports that can be read. The selected port plays the
keyboard on the chosen channel, with the sustain pedal; if the port disappears, the held notes
are released.

## How it is built

The Windows interface is a Tcl/Tk script that calls one C++ command, `studio`, for every
document operation. On Linux, `src/StudioSession.cpp` is that command handler, generated
unchanged from `sources/windows/VibeOrganStudio/src/Main.cpp`, and its replies keep the Tcl
list notation (`src/CommandList.cpp`). The Qt interface in `gui/` sends the same commands, so
the document behaviour of both versions stays the same:

| File | Contents |
| --- | --- |
| `gui/StudioWindow.cpp` | Window, commands, transport, keyboard, MIDI input, background job polling |
| `gui/Workspaces.cpp` | The four workspaces, the voice parameter editor and the fine tuning dialog |
| `gui/Acoustics.cpp` | The Church acoustics dialog: zones and listener, decay and room, advanced, late engine |
| `gui/Dialogs.cpp` | JSON, fields, references, voice and rank tools, couplers, acoustics, zones, wind, late reverberation, routes, MIDI registration |
| `gui/Monitor.cpp` | Waveform monitor and tuner, bank calibration, audio output |
| `gui/PianoRoll.cpp` | Piano roll and automation |

## Tests

`ctest --test-dir build/linux-release -R studio` runs the Studio tests of the Windows suite
(`studio_workflows`, `studio_calibration`, `studio_editor_operations`,
`studio_scope_preferences`), `studio_session` (the commands and the list notation), and two
Qt window tests with the offscreen platform. `studio_qt_blank` checks a fresh start;
`studio_qt_fixtures` runs the workflows of the Windows GUI smoke tests (`--smoke` and
`tests/EditorSmoke.tcl`) through the Qt widgets: voice presets, sliders, dB levels and character fields, breaks and fine tuning, organ name
and master, church acoustics,
structured fields, rank tools, organ registration, zones, late reverberation, couplers,
wind, keyboard and MIDI input with sustain, the MIDI transport, the piano roll, automation,
routes and the MIDI registration. Set `STUDIO_QT_SCREENSHOTS=<folder>` to save the windows.
`studio_audio_test` opens a real output and is run by hand.
