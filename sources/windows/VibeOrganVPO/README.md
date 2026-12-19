# VibeOrgan VPO

VibeOrgan VPO is a standalone virtual pipe organ built on the C++17 VibeOrgan engine. It opens the same self-contained `.organ.json` instruments as VibeOrgan Studio. The Windows application uses Win32 and GDI+ for the interface, WinMM for MIDI, and optional PortAudio v19 for live playback. Both VPO executables run without Python or iPlug2.

> **US patent.** The late reverberation of VibeOrgan is a scattering delay network (SDN), patented in the United States (US 8,908,875 B2, until about 2032 according to Google Patents). In the United States, using, distributing or building on VibeOrgan may require a licence from the patent holders. Whether VibeOrgan falls under the claims has not been assessed by a patent attorney. Details: [US patent on the SDN](../../../docs/SDN_IMPLEMENTATION.md#us-patent-on-the-sdn); other patents: [PATENTS.md](../../../PATENTS.md).

## Download

The Windows x64 installer `VibeOrgan-VPO-Setup-0.6.5-Windows-x64.exe` is in the **[VibeOrgan 0.6.5](https://github.com/pemaceelectro-cmd/vibeorgan/releases/tag/v0.6.5)** release, with `SHA256SUMS.txt`. The [latest release](https://github.com/pemaceelectro-cmd/vibeorgan/releases/latest) and [all releases](https://github.com/pemaceelectro-cmd/vibeorgan/releases) are on GitHub. See the [screenshots](docs/README.md) of the six tabs.

## Build and install

Use CMake 3.22 or later, a C++17 compiler and nlohmann/json. CMake looks for `dependencies/json/include/nlohmann/json.hpp`, then an installed package, then downloads the pinned version. For Windows x64, open an x64 Visual Studio developer shell with the Windows SDK installed.

```powershell
cmake -S sources/windows/VibeOrganPlugins -B build/vpo -G Ninja -DCMAKE_BUILD_TYPE=Release -DORGAN_BUILD_VPO=ON -DORGAN_BUILD_APPS=OFF
cmake --build build/vpo --config Release
ctest --test-dir build/vpo -C Release --output-on-failure
cmake --install build/vpo --config Release --component VibeOrganVPO --prefix build/stage/vpo
```

For live audio on Windows, supply `-DVPO_PORTAUDIO_LIBRARY=C:/path/to/portaudio.lib` and, with a shared library, `-DVPO_PORTAUDIO_RUNTIME=C:/path/to/the/matching.dll` at configure time. The import library and DLL must match the executable architecture. The install step copies the supplied DLL and dependency notices alongside the application. An unbundled PortAudio DLL must be installed where the Windows loader can find it. A build without PortAudio can load instruments and edit settings. Live playback requires PortAudio.

Run `build/stage/vpo/VibeOrganVPOApp.exe` for the desktop console or `build/stage/vpo/VibeOrganVPO.exe --help` for the command line. The staged directory is a portable installation. Keep the audio DLL with the executable and copy any desired example `.organ.json` instruments from `examples/organs`.

To build the Windows installer, stage a build configured with PortAudio as above, then run `ISCC.exe sources\windows\VibeOrganPlugins\installer\vpo\VibeOrganVPO.iss` from the repository root ([Inno Setup 6](https://jrsoftware.org/isinfo.php)). The output is `build\installer\VibeOrgan-VPO-Setup-<version>-Windows-x64.exe`. It installs both executables, the PortAudio DLL and the licenses, plus, as an optional component, all of `examples/organs` (including `compositions`) into an `Organs` folder. The setup records that folder under `Software\VibeOrgan\VPO\OrgansDir`, and the console's **Load organ…** dialog opens in it. Pass `/DBuildDir=<folder>` or `/DOrgansDir=<folder>` to ISCC to use other inputs.

For Linux or macOS, use the same CMake commands with the platform C++ toolchain and a locally installed PortAudio library if playback is needed. The portable target is `VibeOrganVPO`. The current graphical and physical MIDI backends are Windows-specific. The simulated MIDI backend is available to the tests on all platforms. See [TEST_REPORT.md](TEST_REPORT.md) for environments actually exercised.

The optional desktop smoke test uses Python's standard library to drive the installed
Windows window. Python is only a test tool. The test needs an interactive desktop
and a working default PortAudio output.

```powershell
$organ = (Get-ChildItem 'examples/organs/02*French Symphonic*.organ.json')[0].FullName
python sources/windows/VibeOrganVPO/Tests/test_windows_gui.py build/stage/vpo/VibeOrganVPOApp.exe $organ
```

## Load an organ

In **Console** or **Organ Settings**, click **Load organ…** and select a complete `.organ.json` file. Try one of the ten example organs in `examples/organs` ([GENERIC_ORGANS.md](../../../docs/GENERIC_ORGANS.md)); the four-manual French Classical organ shows five divisions. The console displays its manuals, pedalboard, stops and couplers. Enable a stop before playing a manual, and use **Panic** to release stuck notes and clear tails. The **Wet dB** and **Vol. dB** faders on the right of the keyboards set the wet/dry balance and the master volume in dB (travel -60 to +12 dB, 0.5 dB per wheel notch). Wet starts at the organ's authored balance, and both levels are saved in the session. **Audio Settings** accepts the full -80 to +24 dB range. The shared engine accepts instruments with one to five divisions (manuals and pedal) and up to 64 stops.

The application restores the last saved instrument and settings when reopened. Pass `--session path.vpo.json` to the graphical executable to use a separate session file. To inspect an instrument without opening a stream, pass its path to the command-line executable. Use `--list-audio`, `--list-midi`, `--play` and `--resume` for terminal playback and recovery.


## Record to WAV

**Record** in the console header (or **Ctrl+R**, from any page) records the final mix, as heard
(stops, reverberation, expression and master volume), to a 24-bit stereo PCM WAV file at the
stream's sample rate. The file is named after the organ and the start time, for example
`French Symphonic_2026-12-19_17-05-32.wav`, in `Documents/VibeOrgan/Recordings`. The status
line shows the elapsed time and, at the end, the saved path. **On 1st note** (saved in the
session) arms the recording so that it starts with the first sounding pipe instead of at once.
**Stop** lets the reverberation ring out: the recording ends when the output has stayed below
-60 dBFS for half a second (at most 20 s of tail); press **Stop** (or Ctrl+R) again to end at
once. Samples beyond full scale are written clipped and reported in the status line. Changing
the audio output or opening the driver panel ends a recording.

## MIDI and MIDI Learn

1. Open **MIDI Settings**, choose default input and output endpoints, then click **Set ports**. **All inputs** accepts messages on every available input. By default channel 1 drives the first division and subsequent channels drive the remaining divisions in document order.
2. Select a console target under **MIDI Learn**. Choose **Keyboard** for a manual or pedalboard, **Continuous** for a pedal, or an activation, deactivation or toggle mode for a switch or piston.
3. Click **Learn**, then press a key or move the hardware control. Use **Replace conflicts** to replace overlapping routes, **Keep both** to let them coexist, or **Cancel learn** to discard the proposal. The monitor shows received and transmitted messages.
4. **Learned assignments** lists each learned control with its MIDI source and marks assignments that overlap another one with `[conflict]`. Select one and click **Remove** to delete it.
5. On the **Console** tab, right-click a stop, coupler, tremulant, piston, **Set**, **Cancel**, **Prev**, **Next**, keyboard, expression shoe or the crescendo pedal. Choose **MIDI Learn** (stops, couplers and tremulants also offer **(on)** and **(off)** next to **(toggle)**), then press a key or move the hardware control. The first message is assigned at once and replaces conflicting assignments, and the status line reports it. **MIDI Unlearn** removes the control's learned assignments, and **Cancel MIDI Learn** stops a pending learn.
6. For explicit channel ranges, multiple port roles, mappings and feedback frames, click **JSON**, edit the profile and organ mapping and click **Apply mappings**. Click **List** to return to the assignments. The `default` port role follows the endpoint selectors. Use **Import profile** and **Export profile** for portable hardware profiles. Organ-specific assignments and learned mappings live in the session.

See [configuration formats](Configuration/FORMATS.md) for examples and the accepted keys.

## Registrations

In **Console**, choose a bank, draw the desired stops, click **Set**, and press a general or divisional piston to record it. Press the piston again to recall it. **Prev** and **Next** cycle through compatible stored general combinations in the current bank.

In **Registrations**, select a piston and use **Store current** or **Recall**. Choose **Read console** to refresh the editor with the current live registration. **Apply edits** validates changes to the registration, crescendo and piston configuration. Use **Import** and **Export** for `.registration.json` files.

To program the crescendo, draw the stops and couplers for a stage on the console, choose the stage under **Crescendo level** and click **Store registration in level**. Choose **New level** to append a stage. Each stage sounds exactly the registration stored in it when the pedal reaches it. **Remove level** deletes the selected stage.

## Audio and organ settings

In **Audio Settings**, select the driver, then the device. With a driver selected, the **Device** list shows only that driver's outputs; with **System default** it shows every output of every driver as "name (driver, channels)". **Default output** uses the default output of the selected driver, or the system output. Choosing another driver resets a device that belongs to a different one. Enter the sample rate, buffer size, left and right output channels, master level and wet level. Channel numbers shown here start at 1. Buffer 0 uses the driver default. Leaving **Wet** empty uses the instrument's authored setting. Click **Apply audio** to commit the changes. The **VibeVerb room parameters** fields control the instrument's VibeVerb settings through a session override. Lists such as the RT60 bands are comma-separated. **Edit as JSON** shows the same settings as a document; **Edit as fields** returns to the form.

ASIO drivers appear in the driver list when the PortAudio DLL includes ASIO (see `dependencies/local/README.md`). Select an ASIO device and click **ASIO panel** to open the driver's own settings window, where ASIO drivers set their buffer size and active outputs. Sound stops while VibeOrgan VPO opens the window and resumes on the saved output once the driver returns.

Notes played on a MIDI console do not count as user activity, so Windows may go to sleep or turn the display off during a performance. Set **While playing** to **Prevent sleep, keep display on** and click **Apply audio** to stop this while the audio stream runs (command line: `--keep-awake on`). The option is off by default and requires running VibeOrgan VPO as administrator: otherwise the list returns to **Allow sleep** and the status line explains why. The request ends when the stream stops or the application closes; an administrator can see it as "VibeOrgan VPO is playing" in `powercfg /requests`.

**Organ Settings** provides reference pitch, temperament, transposition and the acoustic zone fields. Choose a zone in the list beside **VibeVerb acoustic zones** to edit its position, gain and width; zone IDs are read-only. Click **Apply organ** to commit. Session overrides leave the source instrument file intact. **Performance** shows audio CPU over the last second and since stream start, the last-second p99 and maximum block time, estimated output latency, process memory, active notes and pipes, release voices, incidents, state queue overflows and MIDI input losses (input batches dropped by a full port queue or a driver error since the organ was loaded; each loss releases the keys held on that input).

## Third-party licenses and distribution

- **nlohmann/json** is compiled into both executables under the MIT license. Commercial and open-source redistribution are permitted by that license with the copyright and permission notice retained. The install component includes the project's copy of the notice. Include any additional notices supplied with the exact dependency version used for a release. [nlohmann/json 3.12.0 license](https://github.com/nlohmann/json/blob/v3.12.0/LICENSE.MIT).
- **PortAudio v19** is optional and uses the MIT license. Retain the copyright and permission notices when distributing it. Audit the selected binary and host backends separately. The PortAudio license does not grant rights to separately licensed SDKs or components included by a binary distributor. [PortAudio project license](https://portaudio.com/license.html).
- **Steinberg ASIO SDK 2.3.4** is compiled into `libportaudio64bit.dll` when PortAudio is built with ASIO. The SDK is dual-licensed (Steinberg ASIO license or GPLv3); VPO packages use the GPLv3 option. When the staged DLL exports `PaAsio_ShowControlPanel`, the install component adds `licenses/ASIO_SDK.txt` and `licenses/GPL-3.0.txt`, and the installer read-me files state that the distribution is covered by the GPLv3 and where the corresponding source is. Distributing such a package requires offering the complete corresponding source code (VPO, `organ_core`, PortAudio and the SDK) under the GPLv3.
- **Win32, WinMM and GDI+** are supplied by Windows. The VPO installation uses the system DLLs and the system Segoe UI font. The executable embeds the existing VibeOrgan icon from the repository. [Microsoft GDI+ documentation](https://learn.microsoft.com/en-us/windows/win32/gdiplus/-gdiplus-gdi-start).
- A VPO package contains neither the legacy plugin SDKs nor Python or Tcl/Tk. The VibeOrgan plugin and Studio packages have their own dependency notices under [sources/windows/VibeOrganPlugins/installer](../VibeOrganPlugins/installer). The third-party MIT licenses cover their respective components. The VibeOrgan source, icon and instrument assets in this repository are licensed under the GNU GPL version 3 (`LICENSE` at the repository root).

## Performance

Rendering cost grows with the number of sounding pipes. On a 4-core laptop CPU (i7-7700HQ), large registrations with full chords, such as the tutti of the example organs, exceed real time at every buffer size. A larger buffer absorbs short peaks but does not reduce the load. VPO shares pipe rendering across several threads by default (`render_threads` in the session file). See [the performance report](PERFORMANCE_REPORT.md) for measurements and the `vibeorgan_vpo_benchmark` tool.

## Project documents

[FINAL_REPORT.md](FINAL_REPORT.md) summarizes the state of the project. [TEST_REPORT.md](TEST_REPORT.md) and [PERFORMANCE_REPORT.md](PERFORMANCE_REPORT.md) give the validation and measurements, [KNOWN_ISSUES.md](KNOWN_ISSUES.md) the limitations, [ARCHITECTURE.md](ARCHITECTURE.md) the design and [ROADMAP.md](ROADMAP.md) the next steps.
