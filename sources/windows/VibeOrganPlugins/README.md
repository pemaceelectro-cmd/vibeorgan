# VibeOrgan native engine and plug-ins

This folder contains the shared C++17 engine (`organ_core`) and the iPlug2 adapter for the
VibeOrgan CLAP and VST3 plug-ins and the standalone application.

| Path | Contents |
| --- | --- |
| `src/` | Engine, instrument loader and coefficient compilers; private DSP modules in `src/dsp/`. |
| `VibeOrgan.cpp`, `VibeOrgan.h`, `config.h` | iPlug2 integration, plug-in identifiers and version (`PLUG_VERSION_STR`). |
| `ui/` | Native console of the plug-ins and the standalone. |
| `tests/` | CTest regressions and benchmarks. |
| `tools/plugin_hosts/` | CLAP and VST3 test hosts; see [its README](tools/plugin_hosts/README.md). |
| `installer/` | Inno Setup scripts of the plug-in, Studio and VPO installers. |
| `cmake/`, `resources/` | iPlug2 target definitions, icons and resources. |

## Download

The Windows x64 installer `VibeOrgan-Setup-0.4.3-Windows-x64.exe` (standalone, CLAP and VST3
plug-ins and the example organs) is in the
**[VibeOrgan 0.4.3](https://github.com/pemaceelectro-cmd/vibeorgan/releases/tag/v0.4.3)**
release, with `SHA256SUMS.txt`. The
[latest release](https://github.com/pemaceelectro-cmd/vibeorgan/releases/latest) and
[all releases](https://github.com/pemaceelectro-cmd/vibeorgan/releases) are on GitHub.

## Build and test

`ORGAN_BUILD_APPS` (on by default) builds the iPlug2 targets and needs iPlug2;
`ORGAN_BUILD_VPO` (off by default) adds VibeOrgan VPO. See the main README for the
[native build](../../../README.md#native-build-windows), the
[core regression without iPlug2](../../../README.md#core-regression-without-iplug2), the
[build folders](../../../README.md#build-folders) and the
[Windows installers](../../../README.md#windows-installers). The
[maintainer guide](../../../docs/MAINTAINER_GUIDE.md) describes the code map, the audio invariants
and the validation.
