# VibeOrgan for Linux (Qt 6)

The Linux port of **VibeOrgan VPO** (the virtual pipe organ console) and **VibeOrgan Studio**
(the voice, stop, organ and MIDI editor), with Qt 6 Widgets interfaces. The synthesis engine,
the documents and the application logic are the ones of the Windows applications in
`sources/windows`, which this port leaves untouched.

> **US patent.** The late reverberation of VibeOrgan is a scattering delay network (SDN), patented in the United States (US 8,908,875 B2, until about 2032 according to Google Patents). In the United States, using, distributing or building on VibeOrgan may require a licence from the patent holders. Whether VibeOrgan falls under the claims has not been assessed by a patent attorney. Details: [US patent on the SDN](../../docs/SDN_IMPLEMENTATION.md#us-patent-on-the-sdn); other patents: [PATENTS.md](../../PATENTS.md).

| Folder | Contents |
| --- | --- |
| `core/` | Libraries shared by both applications: the engine (`organ_core`, `vibeorgan_native`), the VPO model and console logic, the Studio documents, MIDI, analysis and playback |
| `VibeOrganVPO/` | `VibeOrganVPO` (command line) and `VibeOrganVPOApp` (Qt console). See [its README](VibeOrganVPO/README.md) |
| `VibeOrganStudio/` | `studio_cli` (command line) and `vibeorgan_studio` (Qt editor). See [its README](VibeOrganStudio/README.md) |

## What the port changes

- **Interfaces.** The VPO Win32 console and the Studio Tcl/Tk interface are replaced by Qt 6
  Widgets. The VPO console keeps its drawing code (`ConsoleWidgets`, `ConsoleTab`) on a Qt
  canvas; the settings pages are Qt widgets. Studio sends the same text commands as the
  Windows Tcl/Tk interface to the same command handler (`VibeOrganStudio/src/StudioSession.cpp`).
- **MIDI.** The ALSA sequencer replaces WinMM: one sequencer client per open port, port
  arrival and removal through the system announce port, SysEx through `snd_midi_event`.
- **Audio.** PortAudio, as on Windows, with the Linux host APIs (ALSA, JACK, PulseAudio
  through its ALSA plug-in). There is no ASIO and no ASIO control panel.
- **System.** Prevent sleep uses a systemd-logind `sleep:idle` inhibitor and the desktop
  screen saver inhibitor (D-Bus). Memory figures come from `/proc/self/status`. The Windows
  timer resolution request has no Linux equivalent and is a no-op.
- **Settings.** User files live in `$XDG_CONFIG_HOME/vibeorgan` (default `~/.config/vibeorgan`):
  `vpo/last.vpo.json` for the VPO session and `studio/audio.json` for the Studio output.

`core/` holds copies of the shared sources (`sources/windows/VibeOrganPlugins/src`, the VPO
model and the Studio libraries) with only their Windows branches replaced. A change to the
engine or to the documents must be made in both trees.

## Dependencies

Debian 13 or Ubuntu 24.04 and later:

```sh
sudo apt update
sudo apt install build-essential cmake ninja-build pkg-config \
    qt6-base-dev libasound2-dev portaudio19-dev libdbus-1-dev nlohmann-json3-dev
```

nlohmann/json is taken from `dependencies/json` when present, then from the system package,
then downloaded by CMake. For the tests without a display, Qt's `offscreen` platform is used.

## Build and test

From the repository root:

```sh
cmake -S sources/linux -B build/linux-release -G Ninja
cmake --build build/linux-release
ctest --test-dir build/linux-release --output-on-failure
```

Options: `-DVIBEORGAN_BUILD_VPO=OFF`, `-DVIBEORGAN_BUILD_STUDIO=OFF`, and
`-DVIBEORGAN_BUILD_GUI=OFF` to build only the command-line tools (no Qt needed). Build trees go
in `build/linux-*`, never in the Windows build folders.

CTest runs 33 tests: the 14 engine regressions of the Windows core suite (the acoustic
integration takes several minutes), the VPO tests (command line, MIDI, audio model,
registrations, sessions, console model, benchmark smoke, Qt window), and the Studio tests
(workflows, calibration, editor operations, scope and preferences, commands, and two Qt window
tests that run the workflows of the Windows GUI smoke tests). None of them opens an audio
device. `studio_audio_test` checks a real output and is run by hand.

## Run from the build tree

```sh
build/linux-release/VibeOrganVPO/VibeOrganVPOApp [instrument.organ.json]
build/linux-release/VibeOrganStudio/vibeorgan_studio [examples-folder]
```

## Debian packages

`packaging/Packaging.cmake` builds two packages with CPack, `vibeorgan-vpo` and
`vibeorgan-studio`:

```sh
cpack --config build/linux-release/CPackConfig.cmake -B ~/vibeorgan-packages
sudo apt install ~/vibeorgan-packages/vibeorgan-vpo_0.6.4_amd64.deb     ~/vibeorgan-packages/vibeorgan-studio_0.6.4_amd64.deb
```

| Package | Contents (under `/usr`) |
| --- | --- |
| `vibeorgan-vpo` | `bin/VibeOrganVPOApp`, `bin/VibeOrganVPO`, the example organs in `share/vibeorgan-vpo/organs` |
| `vibeorgan-studio` | `bin/vibeorgan_studio`, `bin/studio_cli`, the examples in `share/vibeorgan-studio/examples`, the pipe presets in `share/vibeorgan-studio/factory-voices` |

Each package also installs a desktop entry (`share/applications`), its icon
(`share/icons/hicolor/512x512/apps`), a changelog and a copyright file (GPL 3, and the MIT
notice of nlohmann/json, which is compiled in). The packages are independent and can be
installed together. `dpkg-shlibdeps` computes the library dependencies (Qt 6, PortAudio,
ALSA, D-Bus for VPO); `qt6-qpa-plugins` is added, since Qt needs it to open a window, and
`libasound2-plugins` (PulseAudio and PipeWire output through ALSA) is recommended. Building
the packages needs `file` and `dpkg-dev`; `lintian` checks them.

Give `-B` a folder on a Linux file system: CPack stages the files there, and a Windows drive
under WSL would give every file mode 0777. Set `-DVIBEORGAN_DEB_MAINTAINER="Name <address>"`
when configuring: the default names the project page, which `lintian` reports as a malformed
contact. The packages are built for the architecture and the distribution of the build
machine (Debian 13 or Ubuntu 24.04 and later for the dependency names above).

`cmake --install build/linux-release --prefix ~/.local` installs the same files without a
package.

## WSL

Under WSL 2 with WSLg the Qt windows open on the Windows desktop. WSL exposes no ALSA
sequencer (`/dev/snd/seq`), so the applications list no MIDI ports there. Audio output goes
through the WSLg PulseAudio server when the ALSA PulseAudio plug-in
(`libasound2-plugins`) is installed; latency is higher than on a native Linux system.

## Status

Built and tested on WSL 2, Debian 13 (g++ 14.2, Qt 6.8.2, CMake 3.31), where all 33 tests
pass. The windows were checked with the offscreen platform. Real-time audio and MIDI
hardware have not been tested on a native Linux system yet.
