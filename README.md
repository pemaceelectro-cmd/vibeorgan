# VibeOrgan 0.7.8

VibeOrgan Studio and MIDI Offline (Python), VibeOrgan CLAP, VST3 and standalone (C++17/iPlug2), VibeOrgan Studio Native (C++17/Tcl-Tk) and the VibeOrgan VPO virtual pipe organ console (C++17/Win32), with Linux ports of VPO and Studio Native (C++17/Qt 6). All use the same self-contained `.organ.json` instrument documents (schema version 6). Project release 0.7.8 is independent of the file schema version. Existing schema identifiers are retained to preserve compatibility with the instrument examples.

Project architecture and operation: [English](docs/README.en.md), [French](docs/README.md) · [Current maintainer guide](docs/MAINTAINER_GUIDE.md) · [References](REFERENCES.md) · [Patents](PATENTS.md)

## Download

Windows x64 installers: **[VibeOrgan 0.7.8](https://github.com/pemaceelectro-cmd/vibeorgan/releases/tag/v0.7.8)** (plug-ins and standalone 0.7.8, Studio 0.7.8, VPO 0.7.8, with `SHA256SUMS.txt`). The same release has the Linux x64 Debian packages `vibeorgan-vpo_0.7.8_amd64.deb` and `vibeorgan-studio_0.7.8_amd64.deb` (Debian 13, Ubuntu 24.04 and later; install with `sudo apt install ./<package>.deb`, see [sources/linux/README.md](sources/linux/README.md#debian-packages)). The [latest release](https://github.com/pemaceelectro-cmd/vibeorgan/releases/latest) and [all releases](https://github.com/pemaceelectro-cmd/vibeorgan/releases) are on GitHub.

## Layout
- `python/`: editors, DSP, tests and dependencies. The former Python coefficient compiler is retained only as a developer reference in `python/tests/`.
- `sources/windows/VibeOrganPlugins/`: shared native engine and iPlug2 adapter for all three formats. `sources/windows/VibeOrganPlugins/installer/` contains the Windows installers.
- `sources/windows/VibeOrganVPO/`: standalone virtual pipe organ with its own Windows console and portable command-line target. See the [VPO build and user guide](sources/windows/VibeOrganVPO/README.md).
- `sources/windows/VibeOrganStudio/`: VibeOrgan Studio Native, a C++17/Tcl-Tk desktop application linked to the same `organ_core`. See [sources/windows/VibeOrganStudio/README.md](sources/windows/VibeOrganStudio/README.md).
- `sources/linux/`: Linux port of VibeOrgan VPO and VibeOrgan Studio with Qt 6 interfaces, ALSA MIDI and PortAudio; `sources/linux/core/` holds the libraries both share. See [sources/linux/README.md](sources/linux/README.md).
- `examples/`: editable organs, voices, stops and acoustic presets.
- `docs/`: documentation and historical audits (old names in historical reports are intentional).
- `dependencies/`: install iPlug2 here, or specify its location to CMake. `dependencies/local/` holds the local PortAudio and Tcl/Tk binaries (not versioned).
- `build/`: all build trees and outputs (not versioned), see [Build folders](#build-folders).

## Build folders
Every build tree lives under `build/` (ignored by Git), one folder per product:

| Folder | Source and options | Used by |
| --- | --- | --- |
| `build/core` | `sources/windows/VibeOrganPlugins`, `-DORGAN_BUILD_APPS=OFF` (+ `ORGAN_TEST_BANK` for the regression) | Python native library, core CTest |
| `build/release` | `sources/windows/VibeOrganPlugins`, plug-ins, standalone and VPO (`-DORGAN_BUILD_VPO=ON`) | `sources/windows/VibeOrganPlugins/installer/VibeOrgan.iss` (`build/release/out`) |
| `build/studio` | `sources/windows/VibeOrganStudio`, Release, with `-DSTUDIO_TCL` and `-DSTUDIO_TK` on Windows (see [its README](sources/windows/VibeOrganStudio/README.md#build)) | `sources/windows/VibeOrganPlugins/installer/studio/VibeOrganStudio.iss` |
| `build/vpo` | `sources/windows/VibeOrganPlugins`, `-DORGAN_BUILD_VPO=ON -DORGAN_BUILD_APPS=OFF` | VPO tests, staged with `cmake --install` to `build/stage/vpo` |
| `build/stage/vpo` | VPO staging folder | `sources/windows/VibeOrganPlugins/installer/vpo/VibeOrganVPO.iss` |
| `build/linux-release` | `sources/linux` on Linux (see [its README](sources/linux/README.md)) | Linux VPO and Studio, Linux CTest; `cpack` makes the `vibeorgan-vpo` and `vibeorgan-studio` Debian packages |
| `build/hosts` | `sources/windows/VibeOrganPlugins/tools/plugin_hosts` | CLAP/VST3 test hosts |
| `build/installer` | ISCC output | `*-Setup-<version>-Windows-x64.exe` |
| `build/archive` | previous release packages | kept by hand |

A build tree remembers the absolute path of its source folder. After moving or renaming a source folder, delete the affected trees and configure them again.

Use another subfolder of `build/` (for example `build/asan`) for a temporary tree, and delete it when done. The VPO and Studio CMake files find PortAudio and their runtime DLLs in `dependencies/local` automatically (`-DVIBEORGAN_LOCAL_DEPS=<folder>` selects another folder). The iPlug2 targets are defined in `sources/windows/VibeOrganPlugins/cmake/VibeOrganPlugin.cmake`.

## Python applications
From the project root, build the shared native library (ABI 2) before launching Studio or MIDI Offline. The Python applications use C++ synthesis and acoustics by default; Python remains responsible for the editing interface, event scheduling and analysis. Install CMake and a C++17 compiler (Visual Studio Build Tools on Windows).

```powershell
python -m pip install -r python/requirements.txt
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release --target vibeorgan_native
python python/vibeorgan_studio.py
python python/vibeorgan_midi_offline.py
```

The loader finds `build/core/Release/vibeorgan_native.dll` on Windows or `build/core/libvibeorgan_native.so` on Linux automatically. Set `VIBEORGAN_NATIVE_LIBRARY` to an absolute path for a custom build. The explicit `VIBEORGAN_NATIVE=0` developer switch restores the legacy Python/Numba reference paths; it is not an automatic fallback. See [migration report](docs/upgrade/PYTHON_MIGRATION_REPORT.md) and [tuning report](docs/upgrade/NATIVE_TUNING_REPORT.md).

Save the instrument normally in Studio and open the same `.organ.json` in the MIDI editor or any native application. The obsolete separate native export has been removed. The MIDI editor retains `.midi.json` for complete musical projects.

## Native build (Windows)
Install Visual Studio 2022 or later Desktop development with C++, CMake, Git, and iPlug2 and its required CLAP/VST3/APP dependencies following the upstream installation instructions. JSON parsing uses nlohmann/json (header-only). CMake first checks `dependencies/json/include/nlohmann/json.hpp`, then an installed nlohmann_json package, then downloads version 3.12.0 automatically. For offline builds, download the official single header from https://github.com/nlohmann/json/releases/download/v3.12.0/json.hpp and place it at that path. No Boost or Python runtime is needed. The core and native library also build on Linux with the bundled JSON header. The commands below use the Visual Studio generator:

```powershell
git clone --recursive https://github.com/iPlug2/iPlug2.git dependencies/iPlug2
cmake -S sources/windows/VibeOrganPlugins -B build/release -G "Visual Studio 17 2022" -A x64 -DIPLUG_DEPLOY_PLUGINS=OFF
cmake --build build/release --config Release --target VibeOrgan-clap VibeOrgan-vst3 VibeOrgan-app
```

Releases are built on Windows x64 with Visual Studio 2026 (MSVC 19.52) and Ninja, from a Visual Studio x64 developer prompt. This tree also builds VPO and the tests used before the installers:

```powershell
cmake -S sources/windows/VibeOrganPlugins -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release -DORGAN_BUILD_APPS=ON -DORGAN_BUILD_VPO=ON -DIPLUG_DEPLOY_PLUGINS=OFF -DBUILD_TESTING=ON
cmake --build build/release
ctest --test-dir build/release -C Release --output-on-failure
```

Use a new build directory rather than the old OrganNative solution. The static MSVC CRT remains configured as /MT or /MTd. No SDK or compiled plugin is bundled.

### Opening an instrument in the native applications
Open the existing `.organ.json` directly. `OrganDocument.cpp` resolves the registration, compass, voice banks, pipe detuning and per-key gains; `CoefficientDesign.cpp` designs Butterworth filters and resonances; `PipeCompiler.cpp` prepares fractional delays, geometry, radiation and harmonic trims, while `RoomCompiler.cpp` prepares microphone image paths and acoustic coefficients in C++17. Coefficients are assembled in memory and loaded by the shared DSP engine. There is no child process, Python installation, generated coefficient file or source-root dependency. The JSON file is not modified. The preparation takes place outside the audio callback, synchronously when opening a file. The supported rates are 44100, 48000, 88200, 96000, 176400 and 192000 Hz. The physical DSP runs at 48000 Hz and the final stereo FIR converter adapts to supported host rates. A host reset clears the current voices. Host sessions still store compiled coefficients and registration internally (not an editable instrument file). No changes to the existing VibeOrgan plugin IDs, application version or instrument schema were made.

## Windows installers
Three Inno Setup 6 scripts produce the Windows x64 installers. All ask at start-up whether to install for all users (administrator rights, `C:\Program Files`) or for the current user only (`%LOCALAPPDATA%\Programs`). They silently uninstall a previous installation of the same product first (`sources/windows/VibeOrganPlugins/installer/UninstallPrevious.iss`) and stop if one of its files is in use. Each product has a fixed `AppGuid`: never change it. The version is `AppVersion` in each script: keep the plug-in and Studio versions equal to `PLUG_VERSION_STR` in `sources/windows/VibeOrganPlugins/config.h`; VPO has its own version (`sources/windows/VibeOrganPlugins/installer/vpo/VibeOrganVPO.iss`). Publish the installers with `SHA256SUMS.txt` as a GitHub release tagged `v<version>`.

| Installer | Prerequisite build | Contents |
| --- | --- | --- |
| `sources/windows/VibeOrganPlugins/installer/VibeOrgan.iss` | Plug-ins and standalone in Release in `build/release` (files read from `build/release/out`) | `VibeOrgan.exe`, VST3 and CLAP (in `Common Files\VST3` and `\CLAP`, or `%LOCALAPPDATA%\Programs\Common\...`), the example organs in `Organs` |
| `sources/windows/VibeOrganPlugins/installer/studio/VibeOrganStudio.iss` | VibeOrgan Studio Native in Release in `build/studio` | `vibeorgan_studio.exe`, its Tcl scripts, `factory-voices`, examples (organs, voices, stops, tonal libraries, reverb presets) |
| `sources/windows/VibeOrganPlugins/installer/vpo/VibeOrganVPO.iss` | `build/vpo` staged with `cmake --install build/vpo --config Release --component VibeOrganVPO --prefix build/stage/vpo` | `VibeOrganVPOApp.exe`, `VibeOrganVPO.exe`, PortAudio, the example organs in `Organs` |

For Studio, CMake copies only `studio.tcl`, `editors.tcl`, the icon and `factory-voices` next to the executable. On Windows it also copies `libportaudio64bit.dll`, `tcl86t.dll`, `tk86t.dll`, `zlib1.dll`, `vcruntime140.dll` and the Tcl/Tk `lib` folder from `dependencies/local` (see [its README](dependencies/local/README.md)), so `build/studio` is complete for the installer. From the repository root:

```powershell
ISCC.exe sources\windows\VibeOrganPlugins\installer\VibeOrgan.iss
ISCC.exe sources\windows\VibeOrganPlugins\installer\studio\VibeOrganStudio.iss
ISCC.exe sources\windows\VibeOrganPlugins\installer\vpo\VibeOrganVPO.iss
```

The installers are written to `build\installer\VibeOrgan-Setup-<version>-Windows-x64.exe`, `build\installer\VibeOrgan-Studio-Setup-<version>-Windows-x64.exe` and `build\installer\VibeOrgan-VPO-Setup-<version>-Windows-x64.exe`. Pass `/DBuildDir=<folder>` to ISCC to read the built files from another folder. The full release procedure (version files, tests, checksums, GitHub release) is in the [maintainer guide](docs/MAINTAINER_GUIDE.md#release-checklist). `ReadMe.txt` and `Lisez-moi.txt` next to each script are the user notes installed with the product. The installers are unsigned.

The `libportaudio64bit.dll` in `dependencies/local` is built with ASIO (Steinberg ASIO SDK, used under the GPLv3). Studio and VPO then list ASIO devices next to MME, DirectSound, WASAPI and WDM-KS. Their installers also install `GPL-3.0.txt` and `ASIO_SDK.txt` in their `licenses` folder; the plug-in installer installs `GPL-3.0.txt` only. All read-me files give the GPLv3 notice and the source location. See `sources/windows/VibeOrganVPO/README.md` for the VPO staging.

## Core regression without iPlug2
```powershell
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release "-DORGAN_TEST_BANK=$PWD/examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json"
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

## Limitations
The plug-ins, standalone, Studio Native and VPO are built and tested on Windows x64 with Visual Studio 2026 (MSVC 19.52); the CLAP and VST3 plug-ins pass the project's test hosts (`sources/windows/VibeOrganPlugins/tools/plugin_hosts`), but hosting in commercial DAWs is not validated. ASIO was tested with ASIO4ALL v2 only. `python/test_python_synthesis.py` compares the pipes of the Python and C++ synthesizers sample by sample; their late reverberations differ (the Python reference has one modulated FDN). The C++ parser validates core fields, types and bounds but is not a byte-for-byte reproduction of Python’s strict schema validation (for example duplicate JSON object keys). Existing DSP and interface limitations remain. See `docs/NATIVE_COEFFICIENT_PORT.md`.

- The native console view now includes playable manual keyboards and a playable pedalboard in the middle of the interface.

## Stability audit (0.0.1)
See [docs/AUDIT_STABILITY_0.0.1.md](docs/AUDIT_STABILITY_0.0.1.md) for the actual test results and outstanding limitations. Native console drawing, keyboard geometry, and atomic control state are separated from the plugin wrapper. Mouse notes and routine console controls are applied at audio-block boundaries; host MIDI event timing remains unchanged. The core benchmark is `organ_render_benchmark <instrument.organ.json>`. The current nlohmann/json migration and all iPlug2 targets still require a build with the real dependencies.

See [MIDI display and audio fixes](docs/MIDI_AUDIO_FIX.md) for the latest changes and validation limits.

## Rational tanh approximation
The Python/Numba and C++ flue and reed models share a rational approximation. See `docs/FAST_TANH_0.0.1.md` for earlier benchmarks and limitations.

## Maintenance and development
Start with [docs/MAINTAINER_GUIDE.md](docs/MAINTAINER_GUIDE.md) for the current architecture and regression commands. See `docs/MAINTENANCE.md` and `docs/MAINTENANCE_PYTHON.md` for historical context. The native DSP is split into private modules under `sources/windows/VibeOrganPlugins/src/dsp/`. The project includes `.clang-format` and `.editorconfig`.

## Compact monochrome console
The VST3, CLAP and standalone applications share a 736 x 520 logical layout, with manuals above division-specific stop pages. See `docs/PLUGIN_UI_COMPACT.md`. Interface terminology is English; historical drawknob labels are retained.

## Examples and tonal revision
The examples contain ten generic organs (Central German Baroque 1740, French Symphonic 1880, French Classical 1750 with four manuals, North German Baroque 1690, French Romantic 1850, German Romantic 1890, Italian Renaissance 1600, Iberian Baroque 1750, English Romantic 1900, French Neoclassical 1960), 8 composition templates, 31 neutral voices, 44 neutral stops and classical/romantic libraries. [GENERIC_ORGANS.md](docs/GENERIC_ORGANS.md) documents the research behind the organs, their relative stop levels and their speech; [examples/README.md](examples/README.md) lists their stops. The note-by-note tuning report of the ten organs is `docs/GENERIC_TUNING.json`. The former 50-organ catalogue is no longer part of VibeOrgan.

To regenerate the examples from the delivered calibrated factory:

```sh
cd python
python export_presets.py
python generic_organs.py tune
python test_generic_organs.py
```

The generators apply the factory pipe character table themselves. Run `python pipe_character.py` only after changing that table; see [PIPE_CHARACTER.md](docs/PIPE_CHARACTER.md). The `character_revision.py` script is a one-time migration for an older factory, not a step to rerun on this release. Historical stop labels remain in their original languages; English filenames are independent of synthesis model keys.

## Tuning and temperament

Open the plugin's **Tuning** page, the Organ Editor's **Tuning…** preview dialog, or the MIDI Offline **Audio** page. Choose a reference pitch (392–470 Hz) and one of eleven temperaments: Equal, quarter-, fifth- and sixth-comma meantone, Werckmeister III, Vallotti, Pythagorean, Kirnberger III, Kellner, Young II and Lehman Bach. In VPO the temperament applies as soon as it is chosen in Settings > Organ. Physical voice calibration remains at A440; the tuning converter preserves rank intervals and the room's fixed sample clock. See [TUNING_AND_STABILITY_AUDIT.md](docs/TUNING_AND_STABILITY_AUDIT.md) for measurements and historical mixture corrections.

## Pipe character and chiff

A voice can carry an optional, voice-wide `character` object. It holds a fixed-frequency formant (used for the Vox humana), slow wind wander, a response to the tremulant, a wind-dependent flue pitch and a flue chiff level. Every default is an exact bypass. The example organs, voices and stops carry factory values by pipe family; the flue stops have a discreet chiff, stronger on stopped flutes. The chiff was introduced in 0.3.1, raised on stopped flutes in 0.3.2, then lowered by 3 dB for every family in 0.3.3 then set in 0.3.7 to +1 dB for most flue stops, +0.5 dB for strings and +7 dB for stopped flutes. Since 0.3.7 the chiff is also shorter in the treble (20 periods of the pitch), varies slightly from pipe to pipe, and is 1 dB stronger on Classical-style stops. Tremulants also vary slightly from cycle to cycle. Both voice editors show these settings in their **Pipe character (whole voice)** section. Releases before 0.3.0 cannot open voices that carry the object, and 0.3.0 cannot open voices with a chiff setting. See [PIPE_CHARACTER.md](docs/PIPE_CHARACTER.md) for sources, measurements and limits.

## Church acoustics

Each side of each division has its own place in the church, with its own direct sound and wall reflections, and its pipes are spread in stereo along the windchest. All the zones share the late reverberation: two coupled volumes (a nave with its choir, transepts or aisles), or one single volume as an option. Each zone enters it on its own inputs, so the tails of two zones are uncorrelated, and an early diffuse field makes it diffuse from the direct sound on (since 0.7.2). The 40 [reverb presets](docs/REVERB_RESEARCH.md#the-40-presets) are generic European church types, from a 400 m³ chapel to a domed cathedral, set from published measurements. See [docs/REVERB_IMPLEMENTATION.md](docs/REVERB_IMPLEMENTATION.md). Organs of earlier versions open as before; their SDN settings are converted.

## Jet-drive flue pipes (0.4.0)

Since 0.4.0 the example flue pipes speak with a physical jet-drive model (Auvray et al. 2016): foot pressure, jet velocity, convected jet deflection at the labium and nonlinear mouth losses, coupled to the resonator. Attack transients, mode competition (the octave or twelfth that may lead the fundamental) and the speech of each tonal style come from the jet itself. The model is chosen per voice (`character.jet_drive`); the original loop model remains available and unchanged. Rendering costs 13 to 34 % more CPU than the original loop and about 45 % more memory. See [docs/jet_drive/JET_DRIVE_REPORT.md](docs/jet_drive/JET_DRIVE_REPORT.md) (French). Voices and banks saved by 0.4.0 cannot be opened by earlier releases.

Since 0.4.3 the reed stops of the example organs sit at their documented level above the Principal 8 of their division, with a compass slope (French Romantic Trompette +4 dB, Bombarde +5 dB, Voix humaine -4 dB; [docs/REED_LEVELS.md](docs/REED_LEVELS.md)). The flue pipes are voiced along the compass: softer treble, richer bass, faster principals, shorter pitch glide at attack and release, and harmonic flutes with a mid-length hole (voice setting `node_hole`, shown as **Mid-length hole** in the Air jet section of both voice editors; [docs/FLUE_COMPASS_VOICING.md](docs/FLUE_COMPASS_VOICING.md)). Voices, stops and organs saved by 0.4.3 cannot be opened by earlier releases.

## What's new in 0.7.8

- **Stronger chiff in the bass.** Low pipes were compared with pipes recorded one by one: below C4 the chiff of 0.7.7 was too weak. It is now 4 to 18 dB stronger in the C2 octave of the Classical principals, flutes, stopped flutes and strings, less on the Romantic ones. Nothing changes from C5 up, nor in the held notes ([docs/ATTACK_TRANSIENTS.md](docs/ATTACK_TRANSIENTS.md), in French).
- **New voice settings `mouth_tone_bass` and `chiff_bass`**, shown as **Mouth tone rise in the bass** and **Chiff rise in the bass** in the voice editors.
- **Compatibility.** Files of 0.7.7 open and sound the same. Files that contain the new settings, including the new example organs, cannot be opened by 0.7.7 and earlier.

## What's new in 0.7.7

- **Faster flue attack in the bass.** Low principals, flutes, stopped flutes and strings reach their full level 1.3 to 4 times sooner, close to pipes recorded one by one; the middle is a little faster and the top almost unchanged. At C2 the Classical Principal takes 264 ms instead of 501. Held notes keep their level and tuning; the lowest ones are slightly brighter ([docs/FLUE_ATTACK_SPEED.md](docs/FLUE_ATTACK_SPEED.md), in French).
- **New voice setting `jet_growth_slope`**, shown as **Jet growth rise in the bass** in the Air jet section of the voice editors.
- **More render threads by default.** VPO and Studio use half of the logical processors (1 to 8), the plug-ins 2 (1 on a dual-core processor). Existing sessions and projects keep their saved value.
- **Compatibility.** Files of 0.7.6 open and sound the same. Files that contain the new setting, including the new example organs, cannot be opened by 0.7.6 and earlier.

## What's new in 0.7.6

- **Slower flue attack.** Principals and flutes speak a little more slowly, stopped flutes and strings clearly more slowly, closer to recorded pipes. Held notes keep their timbre and level ([docs/FLUE_ATTACK_SPEED.md](docs/FLUE_ATTACK_SPEED.md), in French).
- **Natural chiff.** The chiff made by the jet is now irregular: it differs from pipe to pipe and from one attack to the next. It swells and fades into the note instead of preceding it, and is softer, above all in the treble ([docs/ATTACK_TRANSIENTS.md](docs/ATTACK_TRANSIENTS.md), in French).
- **Compatibility.** Files of 0.7.5 open. Organs saved from the earlier examples keep their voices and their attack speed, but play the new chiff; plug-in sessions keep the chiff of 0.7.5 until the organ is loaded again. The file format does not change: 0.7.5 opens the new example organs, but plays its own regular chiff.

## What's new in 0.7.5

- **Chiff made by the jet.** The flue pipes of the examples whistle briefly on the upper lip at the start of a note, as real pipes do. The length is counted in periods, so a low pipe whistles longer than a high one. It is light for the Classical voices, very light for the Romantic ones, and absent from the Romantic strings. Held notes do not change. Three voice fields set it in the Air jet section of the voice editors ([docs/ATTACK_TRANSIENTS.md](docs/ATTACK_TRANSIENTS.md), in French).
- **New Hautbois.** Its spectrum now has every partial of a conical resonator, instead of the hollow tone of a stopped cylinder ([docs/OBOE_VOICING.md](docs/OBOE_VOICING.md), in French).
- **Compatibility.** Files of 0.7.4 open unchanged. Files that contain the new fields, including the new example organs, cannot be opened by 0.7.4 and earlier.

## What's new in 0.7.4

- **Timbre along the keyboard.** The spectrum of the example stops now changes from bass to treble, from recorded pipes and published pipe scales. Reeds keep a long series of partials in the bass and lose them in the treble; open flutes and strings have a slightly richer bass and a softer treble; principals change only in the two lowest octaves. Stopped flutes and the Vox humana are unchanged ([docs/COMPASS_SPECTRUM.md](docs/COMPASS_SPECTRUM.md), in French).
- **Levels and tuning kept.** Voices, stops, tonal styles, the ten example organs and the eight composition demos are regenerated with the same perceived level per note; their rooms are unchanged.
- **Compatibility.** No engine or file format change. Organs, banks and plug-in sessions of 0.7.3 open unchanged; copies of the example organs saved earlier keep their previous voices.

## What's new in 0.7.3

- **Reverb presets fitted to measured churches.** The decay of each octave now follows churches measured per octave (Ilmenau from its organ loft, Cremona, Aachen, Murcia, Toledo, Notre-Dame, St Paul's, Leipzig, six Romanesque churches of Portugal). The treble of the small and medium rooms lasts longer, and the bass of the stone parish church is shorter ([docs/REVERB_RESEARCH.md](docs/REVERB_RESEARCH.md#decay-shapes-from-measured-churches)).
- **Presets, example organs and composition demos regenerated.** Mid-frequency decay, room sizes, coupling and clarity (C80) targets are unchanged; `late_gain` is recalibrated.
- **Compatibility.** No engine change. Organs, banks and plug-in sessions of 0.7.2 open unchanged; copies of the example organs saved earlier keep their previous room.

## What's new in 0.7.2

- **Each zone has its own late reverberation.** Every zone enters the late networks on its own inputs, so the tails of two zones are uncorrelated (cross-correlation 0.05 to 0.10 instead of 0.88 to 0.95), as from two places in a real church. About 0.7 % of one core more with eight zones sounding.
- **Late field diffuse from the start.** The late networks need 20 to 45 ms to answer and build their density. Velvet noise now fills, band by band, 35 % of the energy they have not built yet, so the late field is diffuse from the direct sound on: the echo density of the first 20 ms rises from 0.27-0.35 to 0.36-0.50. About 0.6 % of one core ([docs/REVERB_IMPLEMENTATION.md](docs/REVERB_IMPLEMENTATION.md#late-reverberation)).
- **Example organs recalibrated.** Their late level is 1.0 to 3.5 dB higher than in 0.7.1 (`late_gain` +12 to +50 %), to keep their clarity (C80) on the target of each church.
- **Compatibility.** Organs, banks and plug-in sessions of 0.7.1 open unchanged; only the sound of the late field differs.

## What's new in 0.7.1

- **Less boxy rooms.** Part of each early reflection is scattered, as by piers, mouldings and pews, into a short, dense cloud of echoes. The floor echo, which coloured the sound between 130 and 400 Hz, is at least 8 dB lower; reverberation times and the late field do not change ([docs/REVERB_IMPLEMENTATION.md](docs/REVERB_IMPLEMENTATION.md#scattering)).
- **Example organs recalibrated.** Their late level is 0.3 to 0.8 dB lower, to keep their clarity (C80) on the target of each church.
- **Faster unequal temperaments.** The pipes of the twelve pitch classes and the room are computed in one pass of the render threads: with 4 threads, 33 to 55 % less processor time. Equal temperament and a single thread are unchanged.
- **Compatibility.** Organs, banks and plug-in sessions of 0.7.0 open unchanged; only the sound of the early reflections differs.

## What's new in 0.7.0

- **New late reverberation.** Two coupled feedback delay networks replace the scattering delay network (SDN): a nave and the volumes open to it, each with its own decay. One network alone is an option, switchable while playing. It takes 7 to 8 % of one core (5 to 6 % with one network) instead of 13 to 19 % ([docs/REVERB_IMPLEMENTATION.md](docs/REVERB_IMPLEMENTATION.md)).
- **Stereo image sources.** Each zone has its own wall reflections, computed from both ends of its windchest. The chest width can be set (`source_width`).
- **Generic churches.** The 40 reverb presets are generic European church types set from published measurements; the example organs use them ([docs/REVERB_RESEARCH.md](docs/REVERB_RESEARCH.md)).
- **Compatibility.** 0.7.0 opens the organs, banks and session states of 0.6.x; their SDN settings are converted, so they sound close, not identical. Banks and C ABI have new versions (`ORGAN_NATIVE_8`, 5): earlier releases cannot open new ones.

## What's new in 0.6.6

- **Physical wind supply in the example organs.** Each division of the ten example organs has its own bellows, curtain valve, wind trunk and windchest: a large chord makes the pressure dip, bounce and recover. The capacity of each reservoir follows the measured air demand of its division ([docs/upgrade/WIND_SUPPLY_MODEL.md](docs/upgrade/WIND_SUPPLY_MODEL.md)). The optional `bellows` record of each reservoir is edited in Studio (Python and Native).
- **One wind for all source clocks.** With a temperament or an A4 other than 440 Hz, the reservoirs run once instead of once per source clock, in the C++ and Python engines.
- **Compatibility.** 0.6.6 opens the banks and session states of 0.6.x. Banks with bellows need 0.6.5 or later.

## What's new in 0.6.5

- **WAV recording in VibeOrgan VPO (Windows and Linux).** **Record** in the console header, or **Ctrl+R**, records the final mix as heard to a 24-bit stereo WAV file at the stream's sample rate, with a timestamped name in `Documents/VibeOrgan/Recordings`. **On 1st note** waits for the first note; **Stop** lets the reverberation ring out, and a second **Stop** ends at once ([VPO README](sources/windows/VibeOrganVPO/README.md#record-to-wav)). The engine, the example organs and the file formats are unchanged, so banks and plug-in session states of 0.6.x are compatible.

## What's new in 0.6.4

- **Richer Vox humana.** A livelier reed gives its own upper partials, the correctors add a first (vowel) formant, and the bass speaks faster ([docs/VOX_HUMANA_VOICING.md](docs/VOX_HUMANA_VOICING.md), in French). The example organs, voices and stops are regenerated; levels and tuning are refitted.
- **Complete pipe synthesis in Python.** The Python/Numba reference engine has every per-pipe feature of the C++ engine, and `python/test_python_synthesis.py` compares the two sample by sample. The C++ engine and the file formats are unchanged, so banks and plug-in session states of 0.6.x are compatible.

## What's new in 0.6.3

- **Brighter string stops.** The Gamba, Salicional and the ranks derived from them speak with a lower mouth loss and a slower jet convection in the jet-drive model, so the physical model itself gives them their upper partials; their harmonic correctors keep the delivered H2 to H6 and extend H7 and H8 along the family profile ([docs/STRING_VOICING.md](docs/STRING_VOICING.md), in French).
- **Evenly beating celestes.** The celeste ranks beat at 2 Hz at C4, slower in the bass and only slightly faster in the treble, instead of a fixed detune that doubled the beat at every octave. The Unda maris is tuned flat and beats more slowly.
- **Example organs.** The ten organs, the stops and the composition templates are regenerated with these voices; levels and tuning are refitted. The engine and the file formats are unchanged, so banks and plug-in session states of 0.6.x are compatible. Studio also includes the Python Studio layout of 0.6.2.

## What's new in 0.6.1

- **Seven new example organs.** `examples/organs` holds ten generic organs: the North German Baroque (Schnitger, 1690), French Romantic (1850), German Romantic (Sauer and Walcker, 1890), Italian Renaissance (Antegnati, 1600, ripieno of separate ranks and pull-down pedal), Iberian Baroque (1750, split registers and horizontal reeds), English Romantic (Willis, 1900, high-pressure Tuba) and French Neoclassical (Gonzalez, 1960) organs join the three existing ones, which are unchanged. Each has a room of its style, measured stop levels relative to its principal and reed levels by school ([GENERIC_ORGANS.md](docs/GENERIC_ORGANS.md)).
- **Installers and banks.** The installer read-me files give the right number of example organs. The engine is unchanged, so banks and plug-in session states of 0.6.0 and 0.6.1 are compatible.

## What's new in 0.6.0

- **Mouth radiation of the flue pipes.** The jet-drive flue model includes the radiation impedance of the mouth opening (an unflanged piston of the mouth's area) in the mouth junction, and the bore losses no longer count that radiation twice. The compiler retunes every pipe with it, and the pitch of the measured factory voices is within 0.51 cent below 9 kHz. Narrow and wide scales speak more steadily: the Octave 4 basses and three Bourdon basses that were unstable or mute now speak ([docs/jet_drive/06_IMPEDANCE_COUPLING.md](docs/jet_drive/06_IMPEDANCE_COUPLING.md), [docs/jet_drive/07_GEOMETRY.md](docs/jet_drive/07_GEOMETRY.md)). Engine cost is about +0.4 % on average (target 5 %). The previous coupling stays available for A/B comparisons with `VIBEORGAN_JET_COUPLING=legacy`.
- **Example organs.** The three generic organs are regenerated with the new model: levels and tuning refitted (2,993 pipes, no failure). Flue attacks are 1 to 3 periods slower; the reeds and rooms are unchanged ([GENERIC_ORGANS.md](docs/GENERIC_ORGANS.md)).
- **Banks.** Banks compiled by 0.6.0 (jet record 2) cannot be read by earlier releases; documents are unchanged.

## What's new in 0.5.0

- **Example organs.** `examples/organs` holds three generic organs written from style research instead of the 50-organ catalogue ([GENERIC_ORGANS.md](docs/GENERIC_ORGANS.md)). The reeds sit above the foundations as measured in historical organs, every flue stop has a measured level relative to the principal of its division, and the speech follows the style (fast with a light chiff for the baroque and classical organs, slower without chiff for the symphonic organ).
- **Five divisions.** The engine, the instrument format, Studio and the Python editors accept up to five divisions (ten zones), for example four manuals and pedal. The VPO console wraps the divisional pistons of narrow jambs onto a second row.
- **VPO keeps the computer awake.** The **While playing** option of Audio Settings (session `keep_awake`, command line `--keep-awake on|off`) prevents system sleep and keeps the display on while the audio stream runs. It is off by default and needs VPO to run as administrator; otherwise it returns to **Allow sleep**.
- **Source folders.** `VibeOrganPlugins`, `VibeOrganStudio` and `VibeOrganVPO` moved to `sources/windows/`. Configure with `cmake -S sources/windows/VibeOrganPlugins` (or `sources/windows/VibeOrganStudio`) and run ISCC on `sources\windows\VibeOrganPlugins\installer\...`. Build trees configured from the former folders must be reconfigured.

## Native DSP upgrade (December 2026)

See [upgrade reports](docs/upgrade/README.md) for measured performance, default native Python and worker configuration, wind supply, latency, and remaining validation requirements. This source distribution omits stale build outputs. Build fresh binaries before use.

## License

VibeOrgan is free software licensed under the GNU General Public License version 3; see
[LICENSE](LICENSE). Third-party components keep their own licenses: their notices are in
`sources/windows/VibeOrganPlugins/installer/licenses` and `sources/windows/VibeOrganPlugins/installer/studio/licenses`.
