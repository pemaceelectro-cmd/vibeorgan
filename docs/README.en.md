# How VibeOrgan works

[Français](README.md) · English

For maintenance of the current code, see the [module guide](MAINTAINER_GUIDE.md). The techniques used and their sources are in [REFERENCES.md](../REFERENCES.md).

VibeOrgan synthesizes a pipe organ from physical models. The same instrument can be edited in Studio, played in real time in a native application, or used to render a MIDI score to WAV.

> **US patent.** The late reverberation of VibeOrgan is a scattering delay network (SDN), patented in the United States (US 8,908,875 B2, until about 2032 according to Google Patents). In the United States, using, distributing or building on VibeOrgan may require a licence from the patent holders. Whether VibeOrgan falls under the claims has not been assessed by a patent attorney. Details: [US patent on the SDN](SDN_IMPLEMENTATION.md#us-patent-on-the-sdn); other patents: [PATENTS.md](../PATENTS.md).

## Download

Windows x64 installers: **[VibeOrgan 0.6.6](https://github.com/pemaceelectro-cmd/vibeorgan/releases/tag/v0.6.6)** (plug-ins and standalone 0.6.6, Studio 0.6.6, VPO 0.6.6, with `SHA256SUMS.txt`). The [latest release](https://github.com/pemaceelectro-cmd/vibeorgan/releases/latest) and [all releases](https://github.com/pemaceelectro-cmd/vibeorgan/releases) are on GitHub.

## Applications and start-up

From the repository root, install the Python dependencies with Tkinter available, then start the application you want.

```powershell
python -m pip install -r python/requirements.txt
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release --target vibeorgan_native
python python/vibeorgan_studio.py
python python/vibeorgan_midi_offline.py
```

| Application | Use | Entry point |
|---|---|---|
| **VibeOrgan Studio** | Build voices, assemble them into stops, then arrange the manuals, the registration and the room. | [vibeorgan_studio.py](../python/vibeorgan_studio.py) |
| **MIDI Offline** | Open a MIDI score, assign its tracks and channels to divisions, preview and export to WAV. | [vibeorgan_midi_offline.py](../python/vibeorgan_midi_offline.py) |
| **CLAP, VST3 and standalone** | Load an instrument and play from a MIDI keyboard, an audio host or the built-in console. | [VibeOrgan.cpp](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) |
| **VibeOrgan Studio Native** | C++ version of Studio (Tcl/Tk interface, PortAudio audio). | [sources/windows/VibeOrganStudio/README.md](../sources/windows/VibeOrganStudio/README.md) |
| **VibeOrgan VPO** | Virtual pipe organ console for Windows and Linux: manuals, pedalboard, stops, couplers, combinations, MIDI Learn, WAV recording of the final mix (**Ctrl+R**); rendering shared across several cores; audio drivers MME, DirectSound, WASAPI, WDM-KS and ASIO on Windows, ALSA and JACK on Linux (PulseAudio through its ALSA plug-in). | [sources/windows/VibeOrganVPO/README.md](../sources/windows/VibeOrganVPO/README.md) |

The Windows build instructions and the iPlug2 dependencies are in the [main README](../README.md).

## Working documents

- **`.organ.json` instrument** (schema 6). It contains the registration, the MIDI compasses, the couplers, the pipe parameters and the acoustics. The voice banks are embedded. The same file opens in Studio, MIDI Offline, the plug-ins, the standalone, Studio Native and VPO.
- **Voices and stops.** A voice provides the parameters of a pipe model, note by note. It can also carry a character shared by all its notes: the Vox humana formant, slow wind wander, the response to the tremulant, a pitch that follows the wind and the chiff level. See [Pipe character](PIPE_CHARACTER.md). Wind can come from a physical wind system: one bellows reservoir per division, with trunk and windchest, enabled in the ten example organs since 0.6.5. A large chord makes the wind sag, then the bellows bounces; each reservoir keeps a single pressure, even when another pitch or temperament runs several clocks ([WIND_SUPPLY_MODEL.md](upgrade/WIND_SUPPLY_MODEL.md)). The level of the reeds and the voicing of the flue pipes along the compass, including the mid-length hole of harmonic flutes, are described in [REED_LEVELS.md](REED_LEVELS.md) and [FLUE_COMPASS_VOICING.md](FLUE_COMPASS_VOICING.md). A stop has sections that start at defined notes. Each section gives the active pipes, their gains and their detunings. A mixture can thus change ranks along the keyboard.
- **`.midi.json` project**. It keeps the edited score, a copy of the organ, the track/channel assignments and the render settings.

Studio's **MIDI Offline…** button passes on a copy of the current organ, including changes already applied to the organ but not yet saved to disk. Drafts open in the voice or stop editors must first be applied in Studio.

[Organ model](../python/organ_model.py) · [Stop sections](../python/section_stop.py) · [MIDI projects](../python/midi_score.py) · [Studio transfer](../python/offline_bridge.py)

## Path of a note

```text
MIDI note or console key
  → played division and coupled divisions
  → drawn stops and sections matching the note
  → flue or reed pipe synthesis
  → pipe mix per acoustic zone
  → direct sound and early reflections per zone
  → shared late reverberation, then stereo output
```

Routing takes the division compasses into account. A note can make several pipes speak, each with its own relative pitch and gain. Filters, delays and envelopes keep their state between render blocks. The late reverberation is a scattering delay network (SDN) shared by every zone: nodes placed on the surfaces of the room, joined by delay lines with absorption and all-pass filters, and volumes coupled through their openings ([SDN_IMPLEMENTATION.md](SDN_IMPLEMENTATION.md)).

**US patent.** The SDN is patented in the United States: US 8,908,875 B2 (De Sena, Cvetković, Hacıhabiboğlu). According to Google Patents it is active until about 2032-11-28 and has no family member outside the United States. The claims, the comparison with VibeOrgan's SDN and the consequences for distribution are in [US patent on the SDN](SDN_IMPLEMENTATION.md#us-patent-on-the-sdn). Before any commercial use in the United States, ask a patent attorney for an opinion.

### Python preview and rendering

Studio uses [StopAudio](../python/stop_audio.py) to prepare and preview the pipes. MIDI Offline converts the score's ticks to seconds from the tempo map, then renders blocks whose boundaries follow the events. This path supports MIDI sustain, registration changes and the reverberation tail. The WAV file is produced at 48 kHz.

[MIDI timeline](../python/midi_score.py) · [Rendering and WAV export](../python/midi_render.py) · [Acoustic bus](../python/zone_audio.py)

### Native real-time rendering

When an instrument is opened, `OrganDocument.cpp` reads the JSON and prepares the coefficients in memory, outside the audio thread. The callback adopts the prepared engine at the start of a block. It applies the console commands and splits rendering at the positions of the MIDI events supplied by the host. The engine runs at 48 kHz and converts the output to the supported host rate. The three native applications use this C++ engine without starting Python. The state saved by a host goes through the plug-in's serialization.

[Native loading](../sources/windows/VibeOrganPlugins/src/OrganDocument.cpp) · [Engine](../sources/windows/VibeOrganPlugins/src/OrganEngine.cpp) · [Exchange between threads](../sources/windows/VibeOrganPlugins/src/RealtimeExchange.h) · [Output conversion](../sources/windows/VibeOrganPlugins/src/OutputRateConverter.h)

## Code map

| To follow… | Start in… | Then read… |
|---|---|---|
| An action in Studio | [`StudioApp`](../python/vibeorgan_studio.py), which installs the editors and the audio controller | [`organ_editor.py`](../python/organ_editor.py), [`registration_editor.py`](../python/registration_editor.py), [`stop_editor.py`](../python/stop_editor.py) or [`voice_editor.py`](../python/voice_editor.py), depending on the object changed |
| Previewing a stop or a registration | [`StopAudio.prepare` and `publish_registration`](../python/stop_audio.py), which prepare the pipes to play | [`StopAudio.callback`](../python/stop_audio.py) for the audio blocks and [`ZoneBus`](../python/zone_audio.py) for spatialization |
| Exporting a score | [`MidiScore`](../python/midi_score.py) for the events, the tempo and saving the project | [`midi_render.render`](../python/midi_render.py) for the timeline, then `OfflineEngine` for the notes, the registration and block rendering |
| Opening a native instrument | [`VibeOrgan::LoadBank`](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) | [`organ::compileDocument`](../sources/windows/VibeOrganPlugins/src/OrganDocument.cpp) for reading and preparing the coefficients, then [`Engine::load`](../sources/windows/VibeOrganPlugins/src/OrganEngine.cpp) for initializing the engine |
| A native console command | [`ConsolePanel`](../sources/windows/VibeOrganPlugins/ui/ConsolePanel.cpp) for display and interaction | [`ConsoleControls.h`](../sources/windows/VibeOrganPlugins/src/ConsoleControls.h) for the command state, then [`ProcessBlock`](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) where this state is applied to the engine |

### Following a note in the code

1. In Python, `Organ.sounding_divisions` determines which divisions may speak for the note and manual played. Couplers are direct and each division must cover the note. `Organ.stops_for_key` then keeps the active stops whose level is positive. [Routing and registration](../python/organ_model.py)
2. The stop selects the section matching the note. This section determines which ranks speak. The parameters of the rank and its voice feed the pipe model. [Sections and stops](../python/section_stop.py)
3. Rendering keeps the state of each pipe through attack, sustain and release. The Python models are in [`flue_dsp.py`](../python/flue_dsp.py) for flue pipes and [`organ_reed_numba.py`](../python/organ_reed_numba.py) for reeds. The matching native DSP code is in [`PipeModel.h`](../sources/windows/VibeOrganPlugins/src/dsp/PipeModel.h).
4. Signals are grouped by zone before rendering the direct sound, the early reflections and the late reverberation. To follow this step, read [`NativeZoneBus`](../python/native_monitor.py) for the native Python path (and [`ZoneBus.render`](../python/zone_audio.py) for the reference engine) and [`Engine::renderInternal`](../sources/windows/VibeOrganPlugins/src/OrganEngineRender.cpp) with [`RoomAcoustics.h`](../sources/windows/VibeOrganPlugins/src/dsp/RoomAcoustics.h) in C++.

In the plug-in, `ProcessMidiMsg` queues the MIDI events. `ProcessBlock` applies them at their position in the block, rendering the samples between two events. A console key targets a division directly through the engine. An instrument is prepared before it is published to the audio thread. Any change to the callback must keep this path free of disk reads, allocation, logging and blocking locks. [iPlug2 integration](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) · [Engine interface](../sources/windows/VibeOrganPlugins/src/OrganEngine.h) · [Exchange between threads](../sources/windows/VibeOrganPlugins/src/RealtimeExchange.h)

### Where to make changes and what to check

| Change | Code to check | Targeted regression |
|---|---|---|
| Instrument format | `Organ.encode` and `Organ.decode` in Python, `compileDocument` and [`OrganSchema.h`](../sources/windows/VibeOrganPlugins/src/OrganSchema.h) in native code | [`test_organ_model.py`](../python/test_organ_model.py) and loading an existing file in the native tests |
| Compasses or couplers | `Organ.sounding_divisions` in Python and `OrganEngineControls.cpp` in native code | [`test_couplers.py`](../python/test_couplers.py) and [`console_test.cpp`](../sources/windows/VibeOrganPlugins/tests/console_test.cpp) |
| Pipe character (formant, wind, tremulant, chiff) | `pipeCharacter` in [`OrganDocumentInternal.h`](../sources/windows/VibeOrganPlugins/src/OrganDocumentInternal.h), [`PipeCompiler.cpp`](../sources/windows/VibeOrganPlugins/src/PipeCompiler.cpp), `PipeModel.h`; factory values in [`pipe_character.py`](../python/pipe_character.py) | CTest `voice_character_regression` and [`test_pipe_character.py`](../python/test_pipe_character.py) |
| Pipe models, filters or tuning | Python DSP, `PipeModel.h` and [`CoefficientDesign.cpp`](../sources/windows/VibeOrganPlugins/src/CoefficientDesign.cpp) | [Coefficient comparison](../python/tests/compare_native_coefficients.py) and [native tuning test](../sources/windows/VibeOrganPlugins/tests/tuning_engine_test.cpp) |
| MIDI import, routing or export | `midi_score.py` for the events and assignments, `midi_render.py` for rendering | From `python/`, run `python -m pytest -q tests/test_offline.py` |

The coefficient comparison covers parameter preparation and filter response. To check rendering behavior, also use the audio regressions of the implementation concerned. [Native coefficient preparation](NATIVE_COEFFICIENT_PORT.md)

## Examples and validation

`examples/organs/` contains ten generic example organs (Central German, North German, French Classical, French Romantic, French Symphonic, German Romantic, Italian, Iberian, English Romantic and French Neoclassical; [GENERIC_ORGANS.md](GENERIC_ORGANS.md)) and, in the `compositions` subfolder, 8 composition templates. The former 50-organ catalogue is no longer part of VibeOrgan. Voicing, mixture breaks and rooms may involve simulation choices. The examples' reference tuning is A440 in equal temperament. Pitch and temperament can be set in the applications and are not fields of the instrument document.

Example organs: [research, levels and speech](GENERIC_ORGANS.md) · [stop lists](../examples/README.md) · [generation](../python/generic_organs.py)

From the root, `python python/run_regression.py` runs the Python regressions and `python python/test_generic_organs.py` checks the ten example organs. For C++, the main README describes the core configuration without iPlug2 and the CTest command. A change to the format or the physical models affects both implementations. The maintenance guide details the units, the audio thread constraints and the checks per layer.

[Maintenance guide](MAINTENANCE.md) · [Native test configuration](../README.md#core-regression-without-iplug2)

## Archives

The [Studio V31](README_STUDIO.md), [MIDI Offline V5](README_MIDI.en.md) and [integration audit](AUDIT_INTEGRATION.md) documents describe the earlier versions and their merger.
