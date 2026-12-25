# VibeOrgan VPO architecture

VibeOrgan VPO is a C++17 application linked directly to the repository's static `organ_core` target. CMake enables it through `ORGAN_BUILD_VPO` independently of the iPlug2 targets. Its initial entry point compiles an instrument into an in-memory bank with `organ::compileDocument`, loads it with `organ::Engine::load`, and reads metadata from the public engine API.

## Existing interfaces

| Area | Shared implementation and integration |
| --- | --- |
| Documents | `sources/windows/VibeOrganPlugins/src/OrganDocument.cpp` uses nlohmann/json to validate `.organ.json` and compile its embedded stops and voices. Standalone `.stop.json` and `.voice.json` are editor documents. Preserve their schemas and reuse native validation and `compilePipe` when adding import workflows. |
| Pipes | `PipeCompiler.cpp` prepares flue and reed coefficients. `dsp/PipeModel.h` owns the physical simulation and release behavior. |
| Polyphony | `OrganEngineControls.cpp` tracks direct and MIDI key ownership separately and resolves sounding pipes through stops and couplers. `OrganEngineRender.cpp` mixes active pipes and release tails. |
| Acoustics | `RoomCompiler.cpp` prepares VibeVerb 5.1 zones. `dsp/RoomAcoustics.h` handles per-zone early propagation and the common eight-band late feedback delay network (FDN). Zone outputs excite the same late network. |
| Console and registration | Use `OrganEngine.h` for notes, routes, stops, couplers and per-division tremulants. Coupler arguments are played division followed by sounding division. Read `ConsoleControls.h` and `sources/windows/VibeOrganPlugins/ui` for control and layout conventions. |
| Pitch and temperament | Use `Engine::setTuning` for A4 and temperament. The core applies tuning through source-clock resampling and defers changes until physical pipes have released. |
| Platform libraries | Native Studio uses PortAudio, WinMM on Windows, and Tcl/Tk. The plugins use iPlug2 and IGraphics. These are integration references. VPO uses WinMM on Windows and provides an injectable MIDI backend. |

## Module boundaries

| Directory | Responsibility |
| --- | --- |
| `Application` | Entry point, application lifetime and composition. |
| `Engine` | Prepare and hand off engines through the public core API. |
| `Audio` | Device lifecycle, preallocated buffers and render callback. |
| `MIDI` | Device input, event normalization and routing. |
| `Console` | Manuals, pedalboard and physical control actions. |
| `Registration` | Stop and coupler combinations and recall. |
| `Configuration` | Device and console preferences persisted off the audio thread. |
| `UI` | Views and input binding. |
| `Tests` | Executable smoke tests and future integration tests. |
| `Resources` | Application assets. |
| `Examples` | VPO-specific examples. Shared instruments remain in the repository's `examples` directory. |

## Console model

`VpoApplication` is the command-line entry point. `VpoSession` owns the prepared engine and `OrganConsole`. `compileDocument` provides optional stop rank metadata from the same validation pass that produces the bank. The console builds its immutable definitions from that metadata and the public engine metadata. Section boundaries and rank multipliers preserve mixtures and mutations as authored.

`ConsoleState` holds the active keys, base registration, pedal positions and captured piston combinations. Frontends can call `VpoSession::apply` with a typed `ConsoleCommand`. Invalid commands return false without changing the state. Commands are serialized by the caller and operate independently of the prepared engine. During playback, the bridge publishes effective registration and sounding keys to the audio thread.

Division IDs come from the document. Stop IDs combine the division ID, display name and occurrence among same-name stops in that division. Coupler IDs use the ordered played and sounding division IDs, with a semitone suffix for octave routes. Stops and couplers retain their initial enabled flags. The console keeps authored direct unison routes and adds independent upper and lower octave controls, including intra-manual octaves. Each route reads only its origin's physically held keys. `cyclicCouplers()` identifies enabled inter-division routes with a return path. These routes retain their direct musical behavior even in a cycle.

`ConsoleOptions` supplies pedalboard and expression assignments, combination counts, bank count, reversible targets and the initial crescendo sequence. Key state, expression and crescendo position are independent of piston recall. Console and MIDI presses have separate ownership. Resolved destinations retain the original division and note for each source and are clipped to the receiving compass. Multiple sources for a destination drive one pipe gate. The bridge applies resolved keys and stop changes in one native registration update. Stops and couplers can therefore change while notes are held, with attack and release handled by the existing pipe models.

## Combination memory and crescendo

Each bank has independent general and divisional slots. `ArmCombinationSet` arms the next `PressPiston` to capture. A bank selection changes the available slots and clears the recalled selection indicators. It leaves the sounding registration in place. Next and Previous wrap through compatible general combinations in the selected bank, skipping empty slots. Divisional recalls keep the general sequencer position and recall only the division's stops, outgoing couplers and tremulant.

Captures use the manual registration. `StoreCombination` accepts a partial registration by stable control ID. Recall merges applicable values into the current manual registration, ignores unavailable IDs and invalid tremulant values, and rejects a slot with no applicable entries. Each command publishes one complete console state. While notes are held, the bridge applies the resulting registration and resolved keys together on the audio thread.

Configured reversible pistons toggle their manual stop, coupler or tremulant. Enabled tremulant depth comes from the piston configuration and its rate is preserved. General Cancel switches manual stops, couplers and tremulants off, clears the Set and selection indicators, and returns the logical crescendo to zero. Memory, expression and held keys are preserved.

The crescendo layers ordered additions and removals over the current manual registration. Each level inherits earlier changes, and later levels can override them. At zero, the current manual registration sounds again, including manual edits or recalls made while the sequence was active. `ConfigureCrescendo` replaces the levels as one command and rejects unknown controls or contradictory actions in the same level.

## Real-time ownership

`VpoEngineBridge::prepare()` compiles the JSON document and configures the native engine for the requested output rate. It can run on a loader thread while the current organ plays. `install()` builds the matching control model, fades the sounding organ to silence over 30 ms (or proceeds at once when the stream is not rendering) and publishes a complete engine through the shared `RealtimeExchange`. The callback adopts it at a block boundary. The control thread reclaims retired and superseded engines, and the stream is closed before the bridge is destroyed. If preparation fails, the current organ keeps playing.

MIDI input callbacks feed the per-port queues. The serialized control thread polls MIDI and publishes numeric console states, including resolved keys, effective stops, and expression and tremulant settings. States produced during one MIDI poll are merged unless a key or stop would change twice, and the callback applies queued states together in one 64-frame quantum under the same rule. A chord therefore starts on one sample, while the bounded single-producer, single-consumer queue still preserves a complete tap within one control poll. If it fills, a newer authoritative state supersedes earlier queued events. Panic discards queued MIDI, clears routing and momentary sources, and publishes an urgent reset for held notes, pipe state and acoustic tails. Generation ordering lets newer notes start after the reset.

WAV recording (`Audio/WavRecorder.*`) taps the final stereo mix in `VpoEngineBridge::render()`, after gain, reverberation and the organ-change fade. The callback copies frames into a preallocated single-producer, single-consumer ring (about 5 s) and reads two atomics; a writer thread converts them to 24-bit PCM, writes the file and rewrites the header every second. The control thread owns the recorder, which outlives every bridge, and ends a recording before the stream changes rate or output. Waiting for the first note reads the engine's active and releasing pipe counts only while armed. The end of the tail is detected on the audio thread (-60 dBFS for 0.5 s, at most 20 s).

PortAudio only calls `VpoEngineBridge::render()`, which uses fixed-size stack buffers and the native render path. `prepare()` gives the engine `resolvedRenderThreads(render_threads)` workers (default: half the logical processors, 1 to 8; 1 keeps rendering on the audio thread). The audio thread joins the workers it wakes and waits for them, so this part is soft real-time (see `docs/upgrade/REALTIME_THREADING_REPORT.md`). Output layout is immutable for a stream. The callback has no device, file, JSON or UI calls, heap allocation, resource destruction or blocking locks. The source engine retains its calibrated clock, per-pipe tuning, polyphony and shared VibeVerb FDN. Per-division expression scales that division's stereo zone inputs before the native room mixer, using the engine's 25 ms smoothing time and 24 dB of travel. Existing room tails decay naturally. Tremulants continue to modulate wind pressure within the selected division. An optional A4 and temperament override is applied during preparation through the native tuning API. [PortAudio callback and stream lifecycle](https://portaudio.com/docs/v19-doxydocs/portaudio_8h.html)

## MIDI input

Call `VpoSession::makeMidiRouter()` and configure each division with `MidiManual`. A manual can match an endpoint ID and zero-based channel, restrict its source compass, and transpose into the console division. The router combines ownership of the same destination key across all inputs. Keep the session at a stable address, create the backend with `makeSystemMidiBackend()`, and call `MidiDeviceManager::poll()` periodically from the console owner thread. The manager must be destroyed before the router and backend. Keep mapping callbacks nonthrowing and serialize them with other console commands.

A `MidiMapping` matches device, channel, message kind, number, exact value, inclusive range and direction of change. Direction compares successive values for the same source, starting at zero. Note Off uses release velocity for value matching and zero for transitions. Program Change uses the program as both number and value. Bank Select, pitch bend and absolute RPN/NRPN values use 14 bits. Repeating the selected parameter preserves its data bytes. Relative parameter data has value +1 or -1. Raw Control Change remains available alongside the derived messages. SysEx accepts a framed byte pattern up to 4096 bytes, with an optional 7-bit value byte. Mapping registration rejects malformed patterns.

Momentary writes one on activation and zero when its final source releases, with an immediate pulse for discrete events. Toggle and stepped modes read the current target before writing. Explicit On/Off uses either a fixed configured state or a zero/nonzero input. Continuous scales by the message resolution. Value Range scales between the configured bounds. Press Only and Release Only write one on their respective events. Bindings invoke application-provided actions, which can dispatch typed console commands.

Open connections are identified by endpoint ID only, because WinMM addresses are enumeration indices that shift when another device is removed; a port reports its own removal through `MidiPort::service()` or `MidiOutputPort::connected()`. The WinMM backend reuses its device enumeration for 500 ms unless a port closes, resolves the ID against a fresh enumeration before opening, and retries a port that failed to open after one second. Each open port has a preallocated 256-packet queue shared by its backend callbacks and the polling consumer. On stream loss, the queue drops the pending batch and rejects additional packets until the consumer observes the loss. The consumer clears partial SysEx, controller history and active notes for that endpoint. Disconnect and reconnection also release endpoint ownership. All Notes Off and All Sound Off release channel keys in the console model. Reset All Controllers clears channel controller state and momentary controller bindings while preserving physically held notes.

## MIDI learn, feedback and monitor

Create the services through `VpoSession::makeMidiControls(backend)` and call `poll()` on the console owner thread. Keep the session and backend alive until the services have been destroyed. This entry point connects the router, learner, monitor and feedback automatically.

Arm `MidiLearn` for a console target and a learning mode, then inspect `proposal()` for the captured source and conflicting binding IDs. Keyboard and pedalboard learning use a note to identify the port and channel. The request supplies the full source compass and transposition. Separate activation and deactivation requests support independent switches and messages. Continuous requests can target a derived message explicitly or identify the value byte in a SysEx pattern. Resolve with Replace to remove the listed bindings, Keep to install the new binding alongside them, or Cancel to discard the proposal. Existing bindings remain active while learning. MIDI registration navigation steps through captured session pistons in console order and wraps at the ends. Combination indicators can read the selected bank, Set state, cancellation state, last recalled general and divisional pistons, reversible targets and crescendo position. The corresponding control kinds are available to MIDI Learn.

Register a `MidiFeedbackMapping` with an output endpoint ID and a callback that encodes current console state into one MIDI frame. The callback can read `readMidiControl` for base stops and couplers, tremulants, expression, crescendo and piston selection. It can also read effective registration or other application state. Configure wire messages for the target device, including the full frame for SysEx. Separate output mappings can drive lamps, illuminated buttons, motorized drawstops, combination indicators and displays without sharing input bindings.

Feedback sends the most recent encoded states at a configured minimum interval. It remembers the last successfully submitted bytes per mapping. An explicit `synchronize()` and a detected output reconnection invalidate that cache and resend all applicable states. For a bidirectional device, configure the corresponding echo input ID and optionally an alternate expected reply frame. Matching replies expire after a bounded time and are consumed once. The monitor still records filtered echoes. An identical physical event on the same input during that interval can be indistinguishable from an echo.

The monitor holds a bounded chronological history of valid incoming wire messages and submitted outgoing frames. Each record includes direction, endpoint, time, bytes and echo status. Views can inspect the records or use `formatMidiMonitorEntry` for text. Device I/O and allocations stay on the control thread. WinMM retains the SysEx buffer until completion before reusing it. [WinMM SysEx buffer lifetime](https://learn.microsoft.com/windows/win32/api/mmeapi/nf-mmeapi-midioutunprepareheader)

## Configuration and session recovery

`SessionSerializer` validates and atomically writes versioned hardware profiles, registration banks and complete sessions. `SessionBindings` resolves the portable profile against organ controls and backend endpoint IDs. Its control-thread snapshot includes learned MIDI assignments and registration state. See [Configuration formats](Configuration/FORMATS.md) for the schema, examples and recovery commands.

## Graphical console

`VibeOrganVPOApp` is a native Win32 window with a GDI+ canvas and no iPlug2 dependency. It reuses `sources/windows/VibeOrganPlugins/ui/KeyboardLayout.h` for key geometry and the native plugin's gray palette. The bottom navigation opens the Console and five configuration tabs.

| Part | Thread | Responsibility |
| --- | --- | --- |
| `UI/ConsoleController` | Control | Owns the MIDI backend, `VpoEngineBridge`, `VpoAudioHost`, session bindings and autosave. Runs commands in order, polls MIDI every millisecond (with a 1 ms Windows timer resolution held by `ScopedTimerResolution`) and prepares organs on a loader thread, including the replacement compiled for an audio format change. |
| `UI/ConsoleModel` | Control | Builds the immutable `ConsoleLayoutModel` from the console definition and captures `ConsoleSnapshot` copies of the console state. Supplies a default crescendo when none is configured. |
| `UI/ConsoleGeometry` | UI | Computes the responsive layout from the window size and the composition. It has no SDK dependency, so the tests measure every example organ at several window sizes. |
| `UI/ConsoleTab`, `UI/ConsoleWidgets` | UI | Creates the console controls and posts `UiCommand` values. |
| `UI/SettingsView` | UI | Native configuration fields, advanced JSON editors and performance readouts. |
| `UI/Canvas` | UI | Native pointer dispatch, dirty-region rendering and GDI+ drawing. |
| `UI/VpoGuiMain.cpp` | UI | Window lifetime, size constraints, per-monitor DPI and focus handling. |

The view never reads `OrganConsole`. It posts commands through a mutex-protected queue and adopts `std::shared_ptr<const ConsoleSnapshot>` values. The controller publishes a snapshot when the bridge revision or the application status changes, at most every 8 ms during MIDI bursts. The display timer compares an atomic revision before taking the snapshot and marks only changed controls dirty. Controls are rebuilt only when the window size, the organ or a jamb page changes, and never inside their own handlers. The audio thread still receives states only through the bridge's real-time queue.

Each division gets a jamb with its stops, tremulant, the couplers played from it and its divisional pistons. Jambs are paged when a division does not fit. The keyslip holds the combination bank, Set, the general pistons, General Cancel and the sequencer. Manuals share one key scale and the pedalboard is centred below them. One shoe per enclosed division and the crescendo pedal sit beside the keyboards. Stops drawn by the crescendo are outlined without being drawn on the console. Keys show physical keys from the screen and MIDI, with a separate mark for keys sounding through couplers.

Buttons act when released over themselves, so moving away cancels a press. Keyboards accept several touches. Each pointer holds one key. Moving it presses the key under it before releasing the previous one, and leaving the keyboard, lifting, a cancelled touch, window deactivation and rebuilding all release the key. Panic also clears the pointer keys. The layout fits a 720 x 480 logical client area. On a small high-DPI display, the canvas reduces its scale to keep all controls visible. Text and controls grow up to 1.6 times on larger windows.

```powershell
VibeOrganVPOApp [<instrument.organ.json>] [--session FILE]
```

Without an organ argument, the application restores the organ and settings of the last session. On Windows 10 version 1703 or later, the graphical target builds by default with `ORGAN_BUILD_VPO=ON`. Set `VPO_BUILD_GUI=OFF` for a command-line-only build.

## Configuration tabs

- **MIDI Settings** selects the default endpoints and edits the profile and organ mapping together. The `default` profile port follows the endpoint selectors. Use MIDI Learn to bind a manual, pedalboard or control without entering its wire address. Captured conflicts can be replaced, kept together or cancelled. The default view lists learned assignments, marks overlapping sources (`midiInputsOverlap`) and removes the selected one through `RemoveLearnedBinding`; **JSON** shows the raw profile and mapping editor. The monitor includes sent messages and suppressed echoes.
- **Registrations** switches banks, stores or recalls the selected piston, navigates the general sequence and imports or exports registration files. The editor uses the `console` and `registrations` sections of the session format. **Read console** reloads current live values into the editor. `ProgramCrescendoLevel` stores the manual registration as a crescendo stage: `CrescendoSequence::program` computes the additions and removals so that, from an empty registration, the stages up to that one draw exactly the captured stops and couplers.
- **Audio Settings** selects the PortAudio driver and output and edits rate, buffer, routing and levels. Its **While playing** list sets `keep_awake`: the control loop (`ConsoleController::run`) then holds a `SleepInhibitor` (`Application/SleepInhibitor.*`, Windows power requests for the system and the display) while the stream runs; the option is refused unless the process is elevated. The room form (`UI/JsonForm`) shows the authored VibeVerb values until an override is applied: numbers, text and number lists become fields, other members are preserved, and **Edit as JSON** shows the raw document. Level changes use the bridge's live state publication. Changes to the stream format prepare a replacement on the loader thread, while the current stream and MIDI keep running, before attempting to open a new stream. **ASIO panel** posts `ShowAudioControlPanel`: the control thread closes the stream, calls `PaAsio_ShowControlPanel` (looked up at run time so a non-ASIO DLL still loads), recreates the PortAudio host to read changed channel counts, and restarts the stream on the saved output. After a driver window was opened, `wWinMain` ends with `TerminateProcess` once the controller has saved the session, because ASIO4ALL otherwise blocks normal process exit.
- **Organ Settings** loads instruments and changes reference pitch, temperament, transposition and the acoustics of existing zones. The shared document compiler validates acoustic edits, which are saved with the session. Zone IDs and order are retained; the zone form edits one zone at a time and shows IDs read-only.
- **Performance** reports callback CPU as a share of the audio deadline and average and maximum callback time since stream start. The latency estimate uses the PortAudio callback's DAC timestamp. Audio incidents count callbacks that exceeded their deadline or reported an output underflow or overflow. CPU, p95, p99 and maximum over the last second come from a 2048-entry per-block history that the callback writes with relaxed atomics and the control thread copies without allocating. Process memory is read on the control thread. State queue overflows count occasions when the bridge superseded a full queue with a complete state. MIDI input losses count batches dropped by a full port queue or a driver error (`MidiDeviceManager::inputLosses`). The callback publishes timing and activity through atomics and the control thread publishes an immutable view snapshot.

## Build and run

From the repository root in a configured C++17 build environment:

```powershell
cmake -S sources/windows/VibeOrganPlugins -B build/vpo -DORGAN_BUILD_APPS=OFF -DORGAN_BUILD_VPO=ON -DBUILD_TESTING=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build/vpo --config Release
ctest --test-dir build/vpo -C Release -R '^vibeorgan_vpo_' --output-on-failure
```

The executable is under `build/vpo/VibeOrganVPO`, in the `Release` subdirectory for multi-configuration generators. Passing a shared `.organ.json` file by itself displays instrument metadata. Install PortAudio v19 for live playback. CMake can also accept a library path through `VPO_PORTAUDIO_LIBRARY` and an optional Windows DLL to copy beside the executable through `VPO_PORTAUDIO_RUNTIME`.

```powershell
VibeOrganVPO --list-audio
VibeOrganVPO --list-midi
VibeOrganVPO --play "<instrument.organ.json>" --driver 2 --device 8 --rate 48000 --buffer 256 --outputs 1 2
```

Choose device and driver indices from the local listing. Omitting them uses the default audio device. The native division order supplies the initial MIDI bindings, with MIDI channel 1 playing the first division and subsequent channels playing successive divisions. By default all MIDI input ports can use those bindings and velocity only distinguishes note-on from velocity-zero note-off. Use `--midi` to select one endpoint, and `--gain-db` and `--wet-db` to override the master level and wet/dry balance. Press P for Panic and Q to stop. Terminals in canonical input mode require Enter after the key.

## Render threads

`VpoAudioFormat::renderThreads` (`render_threads` in the session) is passed to
`Engine::prepareWorkers` when an organ is prepared. Zero resolves to half the logical
processors, at most eight (`resolvedRenderThreads`, `Engine::defaultWorkerCount`). The engine's cooperative pool splits large
pipe groups into contiguous ranges and reduces them in a fixed order; the audio thread takes
part and waits for the other jobs. The Audio Settings tab keeps the session value, and a change
rebuilds the stream like a format change. Offline measurements are in `PERFORMANCE_REPORT.md`.
