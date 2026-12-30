# VibeOrgan VPO test report

## Stopped-flute chiff and release 0.3.2 (2026-12-08)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Release tree | `build/release` rebuilt from clean at 0.3.2; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.3.2. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 and 1/1 passed. |
| Studio Native | `ctest` in `build/studio` | 14/14 passed. |
| Python | `python run_regression.py --gui`, with the stopped flutes at +12 dB | 29 suites passed. |
| Installers | Plug-ins, Studio and VPO 0.3.2, from the current `examples` | Built with ISCC; not test-installed. |

## Audible chiff and release 0.3.1 (2026-12-08)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core | `ctest` in `build/core` | 10/10 passed; `voice_character_regression` covers `chiff_db`. |
| Release tree | `build/release` rebuilt from clean at 0.3.1; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.3.1. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 and 1/1 passed. |
| Studio Native | `ctest` in `build/studio`; `--smoke` with `EditorSmoke.tcl` | 14/14 passed; extended GUI smoke passed. |
| Python | `python run_regression.py --gui` | 29 suites passed. |
| Coefficients | `tests/compare_native_coefficients.py` on Le Havre | Identical (pipe 1.3e-15). |
| Installers | Plug-ins, Studio and VPO 0.3.1, from the current `examples` | Built with ISCC; not test-installed. |

## Pipe character and release 0.3.0 (2026-12-08)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core | `ctest` in `build/core` | 10/10 passed, with the new `voice_character_regression`. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 passed; `vibeorgan_vpo_ui` passed (29 s). |
| Release tree | `build/release` rebuilt from clean at 0.3.0; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank (`ORGAN_NATIVE_5`) from `build/release/organ_compile_test.exe` | 24 passed checks each, 0 failures; the plug-in reports 0.3.0. The hosts' bank parser now reads the version 5 wind flag. |
| Studio Native | `ctest` in `build/studio`; `vibeorgan_studio.exe examples --smoke` with `EditorSmoke.tcl` | 14/14 passed; extended GUI smoke passed, with its new character block. |
| Python | `python run_regression.py --gui` | 29 suites passed. |
| Coefficients | `tests/compare_native_coefficients.py` on Le Havre (1,056 pipes) and Sézanne (2,714 pipes, Vox humana formant) | Maximum difference 1.3e-12 (room filters); voicing 4.4e-16. |
| Installers | Plug-ins and Studio 0.3.0, VPO 0.3.0 (staged from `build/vpo`), from the current `examples` | Built with ISCC; not test-installed. |

Not tested: a listening comparison with real organs, DAW hosting, physical MIDI devices.

## ASIO and release 0.2.0 (2026-12-08)

Same machine and toolchain as below. PortAudio is now built with ASIO (`dependencies/local`).

| Scope | Command or tree | Result |
| --- | --- | --- |
| VPO tests | `ctest -R "^vibeorgan_vpo_"` in `build/vpo`, after each change | 11/11 passed. `vibeorgan_vpo_ui` also checks that `ShowAudioControlPanel` is refused without live audio. |
| Release tree | `ctest` in `build/release` (core and VPO, iPlug2 targets at 0.2.0) | 20/20 passed. |
| Studio Native | `ctest` in `build/studio` with the ASIO DLL | 13/13 passed. |
| Plugin hosts | `build/hosts/clap_test_host.exe` and `vst3_test_host.exe`, Chester bank from `build/release/organ_compile_test.exe` | 24 passed checks each, 0 failures. VibeOrgan.exe, .clap and .vst3 report version 0.2.0. |
| Live streams | `VpoAudioHost` probe on the first device of each driver | MME, DirectSound, ASIO (ASIO4ALL v2), WASAPI and WDM-KS streams started and rendered blocks. |
| ASIO panel | probe, then by hand in `VibeOrganVPOApp.exe` | ASIO4ALL returns at once and keeps its window; host recreation and a new ASIO stream work; the application exits normally (`TerminateProcess` after the session is saved). |
| Audio Settings lists | ctypes script on the GUI, then by hand on the installed 0.2.2 | Driver list holds all five drivers; a selected driver lists only its outputs; System default lists all. |
| Installers | VPO 0.2.2 staged from `build/vpo`; Studio 0.2.0 from `build/studio`; plug-ins 0.2.0 from `build/release` | Built and published in the GitHub release `v0.2.0` with `SHA256SUMS.txt` (downloaded and verified). VPO 0.2.0, 0.2.1 and 0.2.2 were installed by hand for all users; the plug-in and Studio installers were not test-installed. |

Not tested: ASIO drivers other than ASIO4ALL v2, multichannel ASIO routing, a listening test at
normal level, physical MIDI devices, DAW hosting.

## Final validation after the Claude Code takeover (2026-12-07)

Every check below was executed on 2026-12-07 on the final code of the takeover, on Windows 10
Home 19045 (Intel Core i7-7700HQ), Visual Studio 2026 Community, MSVC 19.52, Ninja, Python
3.14.6. The Le Havre organ is the fixture unless stated.

| Scope | Command or tree | Result |
| --- | --- | --- |
| Release, fresh tree, with `ORGAN_TEST_BANK` | `build-claude-p5` (core, VPO, Python native library) | 20/20 CTest passed, rebuilt incrementally after the last fixes and passed again. Warnings: C4702 (existing, `NativeBankReader.h`); C4456 is fixed. |
| Debug + AddressSanitizer | `build-claude-asan` (`/fsanitize=address`, `ASAN_OPTIONS=detect_leaks=0:halt_on_error=1`) | 19/20 passed on the first run; no AddressSanitizer report. `vibeorgan_vpo_ui` aborted on a Debug STL check: `std::clamp` received inverted bounds in `UI/ConsoleGeometry.cpp` (pedalboard placement, float rounding). Fixed; the test then passed under ASan (58 organs at 11 sizes and the controller round trips). |
| Desktop smoke | `Tests/test_windows_gui.py` on `build-claude-p5/VibeOrganVPO/VibeOrganVPOApp.exe` | Passed: icon, six tabs, resize, native room and zone forms, JSON toggle, session restore, isolated PATH. |
| Offline benchmark | `vibeorgan_vpo_benchmark`, both organs, 1 and 4 threads | Completed; see `PERFORMANCE_REPORT.md`. The tutti exceeds real time on this CPU. |
| Python | `VIBEORGAN_NATIVE_LIBRARY=build-claude-p5/vibeorgan_native.dll python python/run_regression.py` | 22/22 suites passed. |
| Studio Native | fresh `build-claude-studio-cli` (`-DSTUDIO_GUI=OFF`) | 13/13 CTest passed. The Tcl/Tk desktop build was not rebuilt. |
| CLAP, VST3, standalone | fresh `build-claude-plugins` (iPlug2, `IPLUG_DEPLOY_PLUGINS=OFF`) | All five targets built (`VibeOrgan-clap`, `-vst3`, `-app`, `VibeOrganVPO`, `VibeOrganVPOApp`). |
| Plugin hosts | `build-hosts/clap_test_host.exe` and `vst3_test_host.exe` with the Chester bank compiled by `build-claude-p5/organ_compile_test.exe` | Both exit 0 with 24 passed checks each. The host executables are the existing `build-hosts` binaries of `cpp/tools/plugin_hosts`; they were not rebuilt. |

Test helpers added in the takeover: `VPO_TEST_TIMEOUT_SCALE` stretches the UI test waits and
`VPO_TEST_TRACE` prints its phases and waits; the UI test now reports `std::terminate` and
Debug CRT assertions on stderr instead of exiting silently.

### Not tested

- Physical MIDI devices (WinMM reports no MIDI input on this machine), hot-plug of real
  devices, manufacturer feedback protocols. No commercial console compatibility is claimed.
- Live audio under heavy load, ASIO (not in the PortAudio build of that date; see the 2026-12-08 section), interfaces other
  than the default Windows output, sample rates other than 48 kHz in the live app.
- Touch screens and mixed-DPI multi-monitor moves, Linux, macOS.
- The installer, the legacy standalone app's window, DAW hosting, the Studio Tcl/Tk desktop.
- `VibeOrganVPOApp` itself under AddressSanitizer (only the CTest executables were built
  with the sanitizer).

## Earlier validation by Codex (stages 1–11, not re-run unless listed above)

### Environment

Validation ran on Windows x64 on 2026-12-07 with Visual Studio 2026, MSVC 19.52, Ninja and CMake 4.5.1. The Release build used the repository's nlohmann/json 3.12.0 header. The PortAudio DLL matched the non-ASIO PortAudio V19.7.0-devel binary installed with python-sounddevice. The Windows test machine reported a Realtek audio output and the Microsoft GS Wavetable MIDI output. WinMM reported zero MIDI inputs. MIDI device tests used the simulated backend.

### VPO results

| Scope | Executed check and observation |
| --- | --- |
| Release integration | A fresh CMake tree built `VibeOrganVPO`, `VibeOrganVPOApp`, the shared core and the regression executables with plugin builds disabled. All 19 CTest entries passed. The deliberately invalid `IPLUG2_DIR` was unused. A second fresh tree built the two VPO targets together with the legacy CLAP, VST3 and standalone targets. |
| Portable installation | `cmake --install` staged both Windows executables, the supplied PortAudio DLL, the README and dependency notices. `dumpbin /dependents` on both executables and the PortAudio DLL showed Windows system dependencies and the supplied audio DLL. The staged CLI loaded Le Havre with a Windows-only PATH and returned exit 1 for an absent document. The staged GUI started and restored its session with the same restricted PATH. |
| Build without PortAudio | A separate Release tree with GUI and plugin targets disabled built `VibeOrganVPO`. The CLI help, Le Havre load and missing-session recovery CTest checks passed. |
| MIDI | `vibeorgan_vpo_midi` passed. Tests exercised multiple simulated devices, channel and note routing, overlapping ownership, mappings, MIDI Learn conflict decisions, velocity-zero Note On, disconnect and reconnect, MIDI feedback and echo handling, loss of a Note Off, and queue recovery. |
| Musical console | `vibeorgan_vpo_console`, `vibeorgan_vpo_audio` and `vibeorgan_vpo_registration` passed. Checks covered multiple and cyclic couplers, stop changes during held chords, expression and tremulants, crescendo, general and divisional combinations, sequencer navigation, release voices, state queue overflow and Panic. The audio test exercised exchange of a new organ during rendering. |
| JSON and instruments | `vibeorgan_vpo_session` passed, including profile and registration round trips, unavailable endpoints, atomic saves, transposition and session acoustic overrides. `organ_documents_48k` compiled the 58 example instruments. The CLI missing-instrument and missing-session cases ran. |
| GUI | `vibeorgan_vpo_ui` passed with 58 instrument layouts at 11 sizes and control-thread settings checks. The staged Windows executable passed the desktop smoke test. It verified the icon, navigation through all six tabs at 800 × 600, resizing to 1280 × 800, applying and saving PortAudio and VibeVerb edits, and reopening the saved session with pitch and transposition restored. |

### Existing applications and shared DSP

| Scope | Executed check and observation |
| --- | --- |
| Studio Native | The fresh Release tree passed all 13 CTest checks, including the four Studio workflow, calibration, editor and scope tests. `vibeorgan_studio.exe examples --smoke` completed its 800 × 600 desktop workflow and exited 0. |
| Python Studio and MIDI Offline | `python/tests/gui_smoke.py` opened and checked MIDI Offline and the piano roll. `python/tests/test_bridge.py` passed the Studio-to-MIDI Offline transfer, registration, acoustics and routing checks. The targeted pytest command passed 13 tests and 4 subtests with Le Havre set as the offline fixture. |
| VibeVerb | The shared late-field, zone routing, wet/dry, filter and tail checks ran in the Python numerical suite and the C++ rendering tests. The Python runner passed all 22 suites against the rebuilt native DLL. The installed VPO GUI also applied and saved a room absorption change and an acoustic zone gain change. |
| CLAP and VST3 | Both host executables returned 0 with the Chester bank after the clean build. They verified activation, state round trips and rejection, audible render, release, pitch, block-size and instance determinism, no stuck note on restart, and tuning at 44.1 and 96 kHz. |
| Legacy standalone | The clean `VibeOrgan-app` executable opened a visible VibeOrgan window and closed with exit 0. This separate startup check did not play its console. |

The initial incremental legacy builds produced intermittent plugin silence and a Studio workflow failure. Ninja's dependency database had no header record for the existing `OrganEngine.cpp.obj` and the build output still contained the localized MSVC include lines. Fresh builds recompiled every engine object and cleared the Studio, CLAP and VST3 failures without DSP changes. The shared core now declares the private-layout header as an explicit build dependency for its three engine translation units. The VPO CLI also now applies the room and zone overrides saved by the GUI, and discards overrides when switching instruments.

### Commands executed

Run the build commands from an x64 Visual Studio developer prompt. The example uses the local test machine's PortAudio import library and DLL paths.

```powershell
$fixture = (Get-ChildItem 'examples/organs/02*Le Havre*.organ.json')[0].FullName
$audio = "-DVPO_PORTAUDIO_LIBRARY=$PWD/build-studio/local-deps/portaudio.lib"
$dll = "-DVPO_PORTAUDIO_RUNTIME=$PWD/build-studio/libportaudio64bit.dll"
cmake -S cpp -B build-vpo-validation -G Ninja -DCMAKE_BUILD_TYPE=Release -DORGAN_BUILD_VPO=ON -DORGAN_BUILD_APPS=OFF -DBUILD_TESTING=ON -DIPLUG2_DIR=C:/missing-iplug $audio $dll
cmake --build build-vpo-validation --config Release --parallel 6
ctest --test-dir build-vpo-validation -C Release --output-on-failure -j 4
cmake --install build-vpo-validation --config Release --component VibeOrganVPO --prefix build-vpo-validation/stage
python VibeOrganVPO/Tests/test_windows_gui.py build-vpo-validation/stage/VibeOrganVPOApp.exe $fixture

cmake -S cpp -B build-vpo-validation/offline -G Ninja -DCMAKE_BUILD_TYPE=Release -DORGAN_BUILD_VPO=ON -DORGAN_BUILD_APPS=OFF -DVPO_BUILD_GUI=OFF -DBUILD_TESTING=ON
cmake --build build-vpo-validation/offline --config Release --target VibeOrganVPO --parallel 3
ctest --test-dir build-vpo-validation/offline -C Release --output-on-failure -R 'vibeorgan_vpo_(help|load|missing_organ)$'

cmake -S cpp -B build-vpo-validation/integrated -G Ninja -DCMAKE_BUILD_TYPE=Release -DORGAN_BUILD_APPS=ON -DORGAN_BUILD_VPO=ON -DIPLUG_DEPLOY_PLUGINS=OFF $audio $dll
cmake --build build-vpo-validation/integrated --config Release --parallel 6 --target VibeOrgan-clap VibeOrgan-vst3 VibeOrgan-app VibeOrganVPO VibeOrganVPOApp
cmake -P build-vpo-validation/compile-plugin-fixture.cmake
build-hosts/clap_test_host.exe build-vpo-validation/integrated/out/VibeOrgan.clap build-vpo-validation/plugin-check/chester.bank build-vpo-validation/plugin-check
build-hosts/vst3_test_host.exe build-vpo-validation/integrated/out/VibeOrgan.vst3 build-vpo-validation/plugin-check/chester.bank build-vpo-validation/plugin-check
```

The `compile-plugin-fixture.cmake` script ran `build-vpo-validation/organ_compile_test.exe 48000 "examples/organs/08 English Romantic - Chester - St Werburgh.organ.json"` via `execute_process(OUTPUT_FILE ...)` to preserve the bank encoding. The plugin hosts came from the existing `build-hosts` tree for [cpp/tools/plugin_hosts](../cpp/tools/plugin_hosts).

```powershell
$tcl = "$env:LOCALAPPDATA/Python/pythoncore-3.14-64/tcl"
cmake -S cpp_studio -B build-vpo-validation/studio -G Ninja -DCMAKE_BUILD_TYPE=Release "-DSTUDIO_TCL=$tcl/tcl86t.lib" "-DSTUDIO_TK=$tcl/tk86t.lib" "-DSTUDIO_PORTAUDIO=$PWD/build-studio/local-deps/portaudio.lib"
cmake --build build-vpo-validation/studio --config Release --parallel 4
cmake -E copy_if_different build-studio/tcl86t.dll build-studio/tk86t.dll build-studio/zlib1.dll build-studio/libportaudio64bit.dll build-vpo-validation/studio/
ctest --test-dir build-vpo-validation/studio -C Release --output-on-failure -j 4

$env:TCL_LIBRARY = "$tcl/tcl8.6"
$env:TK_LIBRARY = "$tcl/tk8.6"
build-vpo-validation/studio/vibeorgan_studio.exe (Resolve-Path examples).Path --smoke

$env:VIBEORGAN_NATIVE_LIBRARY = (Resolve-Path build-vpo-validation/vibeorgan_native.dll).Path
python python/run_regression.py
python python/tests/gui_smoke.py
python python/tests/test_bridge.py
$env:ORGAN_TEST_FILE = $fixture
python -m pytest -q -rs python/tests/test_offline.py python/tests/test_native_migration.py python/tests/test_maintenance_refactor.py
```

### Validation limits

- Physical MIDI inputs, multi-device physical reconnect and manufacturer-specific feedback were unavailable. The WinMM enumeration check saw only the Windows software synth output. The simulated-device tests cover the corresponding control and routing behavior.
- Physical multitouch, mixed-DPI multi-monitor moves, Linux and macOS binaries and non-Windows audio were not tested. WSL did not provide a usable Linux environment on this machine.
- CLAP and VST3 were exercised with the project's Windows test hosts. DAW-specific scanning, editor hosting and commercial installer/signing workflows were outside the available test setup.
- Release distribution rights for the project code, icon and instrument assets still require confirmation. Third-party terms and the staged dependency notices are described in [README.md](README.md).

## Chiff lowered by 3 dB and release 0.3.3 (2026-12-08)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core tree | `ctest` in `build/core` | 10/10 passed. |
| Release tree | `build/release` rebuilt from clean at 0.3.3; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.3.3. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 and 1/1 passed. |
| Studio Native | `ctest` in `build/studio` | 14/14 passed. |
| Python | `python run_regression.py --gui`, with the chiff 3 dB lower | 29 suites passed. |
| Installers | Plug-ins, Studio and VPO 0.3.3, from the current `examples` | Built with ISCC; not test-installed. |

## Reverb presets and release 0.3.4 (2026-12-08)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core tree | `ctest` in `build/core` | 10/10 passed. |
| Release tree | `build/release` rebuilt from clean at 0.3.4; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.3.4. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 and 1/1 passed. |
| Studio Native | `ctest` in `build/studio` | 14/14 passed. |
| Python | `python run_regression.py --gui`, with the 13 reverb templates and the reassigned organs | 29 suites passed. |
| Reverb templates | `test_zones.measure_presets()` | Rendered mid T20 within 0.03 s of the target for all 13 templates. |
| Installers | Plug-ins, Studio and VPO 0.3.4, from the current `examples` | Built with ISCC; not test-installed. |

## All-pass diffusers and release 0.3.5 (2026-12-11)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core tree | `ctest` in `build/core` | 10/10 passed. |
| Release tree | `build/release` rebuilt from clean at 0.3.5; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.3.5. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 and 1/1 passed. |
| Studio Native | `ctest` in `build/studio` | 14/14 passed. |
| Python | `python run_regression.py --gui`, with the all-pass diffusers and recalibrated late gains | 29 suites passed. |
| Installers | Plug-ins, Studio and VPO 0.3.5, from the current `examples` | Built with ISCC; not test-installed. |

## Reverb decay and clarity revision and release 0.3.6 (2026-12-11)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Reverb templates | `python test_zones.py --measure` | Late T30 within 0.3 % of target up to 1 kHz and within 13 % at 2-8 kHz; mid C80 within 0.05 dB of target for all 13 templates. |
| Core tree | `ctest` in `build/core` | 10/10 passed. |
| Release tree | `build/release` rebuilt from clean at 0.3.6; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.3.6. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 and 1/1 passed. |
| Studio Native | `ctest` in `build/studio` | 14/14 passed. |
| Python | `python run_regression.py --gui`, with the revised templates and example organs | 29 suites passed. |
| Installers | Plug-ins, Studio and VPO 0.3.6, from the current `examples` | Built with ISCC; not test-installed. |

## Chiff level, length, spread and release 0.3.7 (2026-12-11)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Chiff table | `python test_pipe_character.py` | Passed: family values, Classical +1 dB, chiff length (20 periods, 30 ms floor), per-pipe spread. |
| Chiff fields | `voice_character_regression` | Passed: explicit defaults bypass, length and spread change the bank and the render, bounds rejected. |
| Coefficients | `tests/compare_native_coefficients.py` on Le Havre (1,056 pipes) | Identical: pipe 1.3e-15, room filters 1.3e-12. |
| Attack noise | Scratchpad `chiff/measure.py`, 11 factory voices, MIDI 36-96 | Median within 1 dB of the previous chiff for every family. |
| Core tree | `ctest` in `build/core` | 10/10 passed. |
| Release tree | `build/release` rebuilt from clean at 0.3.7; `ctest` | 21/21 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.3.7. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest` without the UI test, then `vibeorgan_vpo_ui` | 20/20 and 1/1 passed. |
| Studio Native | `ctest` in `build/studio` | 14/14 passed. |
| Python | `python run_regression.py --gui`, with the new chiff values | 29 suites passed. |
| Installers | Plug-ins, Studio and VPO 0.3.7, from the current `examples` | Built with ISCC; not test-installed. |

## Jet-drive flue pipes, styles and release 0.4.0 (2026-12-13)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Styles | `build/listening/jet-drive-step5/style_profile.py`, styled example voices against their base, 5 families × 2 styles × 3 notes | Profile error at most 0.4 dB on H2-H8 except the Gamba (up to 1.8 dB on a weak partial); speech: Principal C4 t50 106 ms (base), 79 ms (Classical), 127 ms (Romantic). |
| Tremulant | `engine_audit.py` tremulant, organ 47 | Jet level swing 9.35 dB peak to peak (original loop 9.55 dB). |
| Core tree | `ctest` in `build/core` | 14/14 passed. |
| Release tree | `build/release` rebuilt from clean at 0.4.0; `ctest` | 25/25 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.4.0. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest`, including `vibeorgan_vpo_ui` | 25/25 passed. |
| Studio Native | `ctest` in `build/studio` | 18/18 passed. |
| Python | `run_regression.py --gui`, after the release (2026-12-14) | 33 suites passed, after refreshing `docs/CATALOGUE_TUNING.json` for the styled voices (`tune_catalogue.py --update`: 0 corrections) and aligning `test_tonal_styles.py` with the jet held pressure. |
| Installers | Plug-ins, Studio and VPO 0.4.0, from the current `examples` | Built with ISCC; not test-installed. |

## Release 0.4.1 (2026-12-14)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core tree | `ctest` in `build/core` | 14/14 passed. |
| Release tree | `build/release` rebuilt from clean at 0.4.1; `ctest` | 25/25 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.4.1. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest`, including `vibeorgan_vpo_ui` | 25/25 passed. |
| Studio Native | `ctest` in `build/studio` | 18/18 passed. |
| Python | `run_regression.py` | Not run for this release (user request); last run, after 0.4.0 at commit `e164ccc`: 33 suites passed. |
| Installers | Plug-ins, Studio and VPO 0.4.1, from the current `examples` | Built with ISCC; not test-installed. |

## String level and release 0.4.2 (2026-12-14)

| Scope | Command or tree | Result |
| --- | --- | --- |
| String level | Scratchpad `strings_engine.py` (organs 47 and 38, each stop alone, three 6-note chords, room bypassed) and `strings_level.py` (per pipe) | Strings within -0.6 to +0.8 dB of the original loop in the full engine (before: -0.4 to -1.6 dB); per pipe within 0.1 dB. |
| Python | `run_regression.py --gui` at commit `0175fcb` | 33 suites passed (not rerun after the version change). |
| Core tree | `ctest` in `build/core` | 14/14 passed. |
| Release tree | `build/release` rebuilt from clean at 0.4.2; `ctest` | 25/25 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.4.2. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest`, including `vibeorgan_vpo_ui` | 25/25 passed. |
| Studio Native | `ctest` in `build/studio` | 18/18 passed. |
| Installers | Plug-ins, Studio and VPO 0.4.2, from the current `examples` | Built with ISCC; not test-installed. |

## Reeds, flue compass voicing, temperaments and release 0.4.3 (2026-12-15)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Tuning | `tune_catalogue.py --update` after the regeneration | 0 corrections, 0 failures. |
| Python | 27 suites of `run_regression.py`, its 6 GUI suites and the `--gui` variants, at commit `cc684f7` | All passed (not rerun after the version change). |
| Core tree | `ctest` in `build/core` | 14/14 passed. |
| Release tree | `build/release` reconfigured and rebuilt at 0.4.3 (the clean step left two test files held by a stopped run); `ctest` | 25/25 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, Chester bank | 24 passed checks each, 0 failures; the plug-in reports 0.4.3. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest`, including `vibeorgan_vpo_ui` | 25/25 passed. |
| Studio Native | `ctest` in `build/studio` | 18/18 passed. |
| Installers | Plug-ins, Studio and VPO 0.4.3, from the current `examples` | Built with ISCC; not test-installed. |

## Generic example organs, five divisions, sources/windows and release 0.5.0 (2026-12-15)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | 26 suites of `run_regression.py`, at commit `6cbbe86` | All passed (not rerun after the version change). |
| pytest | `python -m pytest -q` from `python/` | 69 passed, 1 skipped; `test_couplers.py` and `test_organ_playback.py` need `VIBEORGAN_NATIVE=0`, as `run_regression.py` sets, and pass with it. |
| Core tree | `build/core` rebuilt from clean at 0.5.0; `ctest` | 14/14 passed. |
| Release tree | `build/release` rebuilt from clean at 0.5.0; `ctest` | 24/24 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.5.0. |
| VPO tree | `build/vpo` rebuilt from clean; `ctest`, including `vibeorgan_vpo_ui` | 24/24 passed. |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 18/18 passed. |
| Installers | Plug-ins, Studio and VPO 0.5.0, three example organs | Built with ISCC; not test-installed. |

## Jet-drive impedance coupling, regenerated example organs and release 0.6.0 (2026-12-15)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | 26 suites of `run_regression.py` | All passed (before the version change). |
| Example organs | `generic_organs.py tune`, `test_generic_organs.py` | 2,993 pipe cases, 73 corrections, 0 failures, 0 out of range; PASS. |
| Core tree | `build/core` rebuilt from clean; `ctest` | 16/16 passed after the `acoustic_integration` fix. |
| Release tree | `build/release` rebuilt from clean at 0.6.0; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.6.0. |
| VPO tree | `build/vpo` rebuilt from clean at 0.6.0; `ctest -R vibeorgan_vpo` | 10/10 passed, including `vibeorgan_vpo_ui`. Full suite before the version change: 25/26, then `acoustic_integration` passed after the fix. |
| Studio Native | `build/studio`; `ctest` | 19/20, then `acoustic_integration` passed after the fix. |
| Linux | `build/linux-release` (WSL Debian 13); `ctest` | 35/35 passed; `vibeorgan_vpo_ui` failed twice under load from a parallel Windows build and passed alone. |
| Debian packages | `cpack`, `lintian` | `vibeorgan-vpo_0.6.0_amd64.deb` and `vibeorgan-studio_0.6.0_amd64.deb`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.6.0 | Built with ISCC; not test-installed. |

## Seven new generic example organs (2026-12-16, released in 0.6.1)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Example organs | `generic_organs.py tune` (update mode), `test_generic_organs.py` | 10 organs, 3,966 pipe cases, 124 corrections, 0 failures, 0 out of range; PASS, reproducible export. Organs 01-03 byte-identical to before. |
| Levels | `measure_levels`, `reed_levels.measure` on organs 04-10 | Every reed at its target within 0.1 dB; flues within 1 dB except four high ranks capped at +9 dB (-1.9 to -6.1 dB). |
| Speech | `tests/generic_speech_report.py` | Flue attack medians 5.4-8.3 periods (classical style), 19.9-23.2 (romantic); releases 53-393 ms. |
| Python | `run_regression.py` | 26/26 suites passed (final run, after the last export). |
| pytest | `python -m pytest -q tests/` from `python/` | 26 passed, 1 skipped. |
| Native compile | `organ_compile_test.exe 48000` on organs 04-10 | All seven compile. |
| Core tree | `build/core` reconfigured; `ctest -R organ_documents_48k` | Passed (ten organs and the compositions). |
| VPO tree | `build/vpo` reconfigured; `ctest -R vibeorgan_vpo_ui` | Passed (every example organ loaded in the console). |
| Not run | Linux tree, plug-in hosts, installers | The engine and C++ sources are unchanged; only `examples/organs` and Python tools changed. |

## Release 0.6.1 (2026-12-16)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | `run_regression.py --gui` | 32/32 suites passed, including the GUI smoke test. |
| Core tree | `build/core` rebuilt; `ctest` | 16/16 passed. |
| Release tree | `build/release` rebuilt from clean at 0.6.1; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.6.1. |
| VPO tree | `build/vpo` rebuilt from clean at 0.6.1; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt; `ctest` | 20/20 passed. |
| Linux | `build/linux-release` (WSL Debian 13) at 0.6.1; `ctest` | 35/35 passed (run without a parallel Windows build). |
| Debian packages | `cpack`, `lintian` | `vibeorgan-vpo_0.6.1_amd64.deb` (ten example organs) and `vibeorgan-studio_0.6.1_amd64.deb`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.6.1, ten example organs | Built with ISCC; not test-installed. |
| Reissued assets | ISCC on the unchanged 0.6.1 binaries; `cpack`, `lintian`, `dpkg -f` | Installers and packages rebuilt with the US patent notice (read-me files, Debian copyright and descriptions); `lintian` unchanged; the five assets and `SHA256SUMS.txt` replaced on the release and checked with `sha256sum -c` after download. |
| Second reissue | ISCC on the unchanged 0.6.1 binaries; `cpack`, `lintian`, `dpkg -c` | Read-me files and Debian copyright link `PATENTS.md`; `lintian` unchanged; VPO package with the ten organs; the five assets and `SHA256SUMS.txt` replaced and checked with `sha256sum -c` after download. |

## Release 0.6.3 (2026-12-18)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | `run_regression.py --gui` | 32/32 suites passed, including the GUI smoke test. |
| Core tree | `build/core` rebuilt; `ctest` | 16/16 passed. |
| Release tree | `build/release` rebuilt from clean at 0.6.3; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.6.3. |
| VPO tree | `build/vpo` rebuilt from clean at 0.6.3; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt; `ctest` | 21/21 passed. |
| Linux | `build/linux-release` (WSL Debian 13) at 0.6.3; `ctest` | 36/36 passed (run without a parallel Windows build). |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.6.3_amd64.deb` (ten example organs) and `vibeorgan-studio_0.6.3_amd64.deb`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.6.3 | Built with ISCC; not test-installed. |

## Release 0.6.4 (2026-12-19)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | `run_regression.py --gui` | 33/33 suites passed, including `test_python_synthesis.py` and the GUI smoke test. |
| Core tree | `build/core` rebuilt; `ctest` | 16/16 passed. |
| Release tree | `build/release` rebuilt from clean at 0.6.4; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.6.4. |
| VPO tree | `build/vpo` rebuilt from clean at 0.6.4; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt; `ctest` | 21/21 passed. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt at 0.6.4; `ctest` | 36/36 passed (run without a parallel Windows build). |
| Debian packages | `cpack`, `lintian`, `dpkg-deb -x` | `vibeorgan-vpo_0.6.4_amd64.deb` and `vibeorgan-studio_0.6.4_amd64.deb`, each with the ten example organs identical to `examples/organs`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.6.4 | Built with ISCC; not test-installed. |

## Release 0.6.5 (2026-12-19)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | `run_regression.py --gui` | 33/33 suites passed. |
| Core tree | `build/core` up to date (sources unchanged); `ctest` | 16/16 passed. |
| Release tree | `build/release` rebuilt from clean at 0.6.5; `ctest` | 27/27 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.6.5. |
| VPO tree | `build/vpo` rebuilt from clean at 0.6.5; `ctest` | 27/27 passed, including `vibeorgan_vpo_ui` and the new `vibeorgan_vpo_recording`. |
| Studio Native | `build/studio` up to date (sources unchanged); `ctest` | 21/21 passed. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.6.5; `ctest` in two runs | 37/37 passed: 28 tests during the Windows tests, then the 9 load-sensitive ones (interface, audio, recording, MIDI, benchmark) on an idle machine. |
| Debian packages | `cpack`, `lintian`, `dpkg-deb -x` | `vibeorgan-vpo_0.6.5_amd64.deb` and `vibeorgan-studio_0.6.5_amd64.deb`, each with the ten example organs identical to `examples/organs`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.6.5 | Built with ISCC; not test-installed. |

WAV recording was not tried by ear in the application.

## Release 0.6.6 (2026-12-19)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | `run_regression.py --gui` | 33/33 suites passed. The closing "Unsaved voices" dialog of `test_character_panel.py` had to be answered by hand (also the case with the 0.6.5 sources). |
| Core tree | `build/core` rebuilt from clean; `ctest` | 16/16 passed. |
| Release tree | `build/release` rebuilt from clean at 0.6.6; `ctest` | 27/27 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank (wind flag 2) | 24 passed checks each, 0 failures; the plug-in reports 0.6.6. |
| VPO tree | `build/vpo` rebuilt from clean at 0.6.6; `ctest` | 27/27 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 21/21 passed. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.6.6; `ctest` in two runs | 37/37 passed: 28 tests during the Windows tests, then the 9 load-sensitive ones on an idle machine. |
| Debian packages | `cpack`, `lintian`, `dpkg-deb -x` | `vibeorgan-vpo_0.6.6_amd64.deb` and `vibeorgan-studio_0.6.6_amd64.deb`, each with the ten example organs identical to `examples/organs`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.6.6 | Built with ISCC; not test-installed. |

The wind supply was not compared by ear with a real organ.

## Release 0.7.0 (2026-12-20)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | `run_regression.py --gui` | 33/33 suites passed. |
| Core tree | `build/core` rebuilt from clean at 0.7.0; `ctest` | 15/15 passed. |
| Release tree | `build/release` rebuilt from clean at 0.7.0; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.7.0. |
| VPO tree | `build/vpo` rebuilt from clean at 0.7.0; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 20/20 passed. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.0; `ctest` in two runs | 36/36 passed: 27 tests during the Windows tests, then the 9 load-sensitive ones on an idle machine. |
| Debian packages | `cpack`, `lintian`, `dpkg-deb -x` | `vibeorgan-vpo_0.7.0_amd64.deb` and `vibeorgan-studio_0.7.0_amd64.deb`, each with the ten example organs identical to `examples/organs`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.0 | Built with ISCC; not test-installed. |

The reverberation was measured (T30 and C80 of the 40 presets, levels), not validated by ear.

## Engine optimisation, version 0.7.1 (2026-12-20, not released)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Output identity | 0.7.0 (`8f7f48b`) and 0.7.1 built with the same MSVC; banks of the ten example organs, then 4 s renders: equal and unequal temperament, 1 and 4 threads, block 512; organ 02 also block 333 with fixed latency | 54/54 comparisons identical bit for bit. |
| Core tree | `build/core`; `ctest` | 15/15 passed. |
| Release tree | `build/release`; `ctest` | 26/26 passed (`vibeorgan_vpo_benchmark_smoke` after a relink: the first link could not open the locked executable). |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.7.1. |
| VPO tree | `build/vpo`; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio`; `ctest` | 20/20 passed. |
| Python | `run_regression.py --gui` (the close question of `test_character_panel.py` answered Yes by a wrapper) | 33/33 suites passed. |
| Linux | `build/linux-release` (WSL Debian 13); `ctest` in two runs | 36/36 passed: 27, then the 9 load-sensitive ones on an idle machine. |

Windows timing, organ 02 with every stop and 343 pipes, block 256, median of five alternated
runs, processor time per second of audio while the chord is held / during the release:

| Temperament | Threads | 0.7.0 | 0.7.1 |
| --- | ---: | --- | --- |
| Equal | 1 | 5.20 / 1.08 s | 5.19 / 1.09 s |
| Equal | 4 | 1.76 / 0.45 s | 1.78 / 0.46 s |
| Unequal | 1 | 5.09 / 1.23 s | 5.10 / 1.21 s |
| Unequal | 4 | 2.72 / 0.99 s | 1.83 / 0.51 s (−33 % / −49 %) |

With MSVC, only unequal temperaments with several threads gain; the other cases are unchanged
within 2.5 %, which is within the spread of the runs.

## Release 0.7.1 (2026-12-21)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Python | `run_regression.py --gui` (the close question of `test_character_panel.py` answered Yes by a wrapper) | 33/33 suites passed after the recalibration of the example organs; before it, `test_generic_organs.py` failed (late gain off its C80 target). |
| Core tree | `build/core` rebuilt from clean at 0.7.1; `ctest` | 15/15 passed. |
| Release tree | `build/release` rebuilt from clean at 0.7.1; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank | 24 passed checks each, 0 failures; the plug-in reports 0.7.1. |
| VPO tree | `build/vpo` rebuilt from clean at 0.7.1; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 20/20 passed. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.1; `ctest` in two runs | 36/36 passed: 27 tests during the Windows tests, then the 9 load-sensitive ones on an idle machine. |
| Debian packages | `cpack`, `lintian`, `dpkg-deb -x` | `vibeorgan-vpo_0.7.1_amd64.deb` and `vibeorgan-studio_0.7.1_amd64.deb`, each with the ten example organs identical to `examples/organs`; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.1 | Built with ISCC; not test-installed. |

All C++ and Python suites ran twice: after the clean build, and again after the recalibration
(incremental build). The scattering was checked by measurement and short A/B renders, not in a
full listening test.

## Release 0.7.2 (2026-12-21)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Room calibration | `update_example_rooms.py`, then C80 of each room from `late_calibration` | C80 on target in the ten example organs and the composition demos (-2.0 to -7.5 dB); no `late_gain` at the 4.0 ceiling. `test_generic_organs.py` and `test_tonal_styles.py` passed. |
| Core tree | `build/core` rebuilt from clean at 0.7.2; `ctest` | 15/15 passed. |
| Release tree | `build/release` deleted and configured again at 0.7.2; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank from `organ_compile_test.exe` | 24 passed checks each, 0 failures; the plug-in reports 0.7.2. |
| VPO tree | `build/vpo` deleted and configured again at 0.7.2; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 20/20 passed. |
| Python | `run_regression.py --gui` | 33/33 suites passed. |
| Linux | `build/linux-release` (WSL Debian 13) at 0.7.2; `ctest` on an idle machine | 36/36 passed. |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.7.2_amd64.deb` and `vibeorgan-studio_0.7.2_amd64.deb`; the VPO package lists the ten example organs; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.2 | Built with ISCC; not test-installed. |

All C++ and Python suites also passed on the working branch before the version change. The
per-zone inputs and the early diffuse field were checked by measurement, not in a full listening
test.

## Release 0.7.3 (2026-12-22)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Reverb presets | `test_zones.py --measure` | The 40 presets meet their T30 and C80 targets. |
| Core tree | `build/core` rebuilt from clean at 0.7.3; `ctest` | 15/15 passed (see below). |
| Release tree | `build/release` deleted and configured again at 0.7.3; `ctest` | 26/26 passed (see below). |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank from `organ_compile_test.exe` | 24 passed checks each, 0 failures; the plug-in reports 0.7.3. |
| VPO tree | `build/vpo` deleted and configured again at 0.7.3; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui` (see below). |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 20/20 passed. |
| Python | The 33 suites of `run_regression.py --gui`, with its arguments and environment, in four parallel lanes | 33/33 suites passed. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.3; `ctest` on an idle machine | 36/36 passed. |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.7.3_amd64.deb` and `vibeorgan-studio_0.7.3_amd64.deb`; the VPO package lists the ten example organs; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.3 | Built with ISCC; not test-installed. |

The four Windows CTest suites first ran side by side, during the Linux build.
`voice_character_regression` then failed in the core, release and VPO trees (shared temporary
folder in use), and `vibeorgan_vpo_midi` in the release and VPO trees (1 ms wake-up measured under
load). Run again one tree at a time, and on an idle machine for the MIDI test, they passed without
any change. The new rooms were approved after three before/after renders (organs 01, 03 and 05),
not after a full listening test.

## Release 0.7.4 (2026-12-22)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core tree | `build/core` rebuilt from clean at 0.7.4; `ctest` | 15/15 passed. |
| Release tree | `build/release` deleted and configured again at 0.7.4; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank from `organ_compile_test.exe` | 24 passed checks each, 0 failures; the plug-in reports 0.7.4. |
| VPO tree | `build/vpo` deleted and configured again at 0.7.4; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 20/20 passed. |
| Python | The 33 suites of `run_regression.py --gui`, with its arguments and environment, in four parallel lanes | 33/33 suites passed (second run, see below). |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.4; `ctest` | 36/36 passed. |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.7.4_amd64.deb` and `vibeorgan-studio_0.7.4_amd64.deb`; the VPO package lists the ten example organs; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.4 | Built with ISCC; not test-installed. |

The CTest suites ran one tree at a time. In the first Python run 31 of 33 suites passed:
`test_tonal_styles.py` and `test_generic_organs.py` failed on `assert generated == delivered`,
because the exact keys of `flue_loudness.json` did not survive last-bit differences between
machines. After the correction of `voice_key` the 33 suites were run again. No test, threshold,
example or measured level was changed. The C++, host and Linux checks were not rerun: no C++ source
or example file changed after them. Regeneration was checked on Windows only. The dialog of
`test_character_panel.py` was answered "Yes" by a script. The new timbres were checked by
measurement, not in a listening test.

## Release 0.7.5 (2026-12-23)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Core tree | `build/core` rebuilt from clean at 0.7.5; `ctest` | 15/15 passed. |
| Release tree | `build/release` deleted and configured again at 0.7.5; `ctest` | 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank from `organ_compile_test.exe` | 24 passed checks each, 0 failures; the plug-in reports 0.7.5. |
| VPO tree | `build/vpo` deleted and configured again at 0.7.5; `ctest` | 26/26 passed, including `vibeorgan_vpo_ui`. |
| Studio Native | `build/studio` rebuilt from clean; `ctest` | 20/20 passed. |
| Studio Native, voice editor | Editor smoke test, run on the same sources before the version change | The three mouth tone fields show in the Air jet section and accept a value; no Tcl error. |
| Python | The 33 suites of `run_regression.py --gui`, with its arguments and environment, in parallel lanes; the export of `test_generic_organs.py` spread over processes | 33/33 suites passed. |
| Older files | Example organs 02 and 03 of 0.7.4 compiled by `organ_compile_test.exe` 0.7.5 | Both open. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.5; `ctest` | 36/36 passed. |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.7.5_amd64.deb` and `vibeorgan-studio_0.7.5_amd64.deb`; the VPO package lists the ten example organs; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.5 | Built with ISCC; not test-installed. |

The CTest suites ran one tree at a time. The project owner listened to a build of the same sources
before the release and approved the chiff; there was no full listening test of the ten organs. The
plug-ins were not tried in a DAW.

## Slower flue attack and natural chiff (2026-12-25, released in 0.7.6)

Commit 450e357, still labelled 0.7.5. The next commit changes documents and one help text only.

| Scope | Command or tree | Result |
| --- | --- | --- |
| Windows CTest | `build/core`, `build/vpo`, `build/studio`, `build/release`, one after another | 15/15, 26/26, 20/20 and 26/26 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, French Symphonic bank | 23 of 24 checks passed each. "chord pitch classes" fails: C, E, B instead of C, E, G. |
| Python | `run_regression.py` without `--gui` | 27/27 suites passed. |
| Mouth tone | `mouth_tone.py --check` (Linux) | 80 voices, no unsafe note. |
| Linux | WSL Debian 13, `build/linux-release` | 36/36 passed. |
| Debian packages | `cpack`; installed in WSL Debian | Both packages installed. |

The failing check depends on phase: with all Great stops, the held G3 fundamental is about 9 to 13 dB
weaker than in 0.7.5 between 1 and 2 s, then rises again. Stop by stop it moves by 2 dB at most. The
same chord on 14 other roots passes, with the fifth 0.9 dB weaker on average. The failure starts at
1d8a5b9 (slower attack), not with the chiff. The Windows programs were not opened by hand.

## Release 0.7.6 (2026-12-25)

Built from edc03eb with MSVC 19.52.37029; the later commits change documents only.

| Scope | Command or tree | Result |
| --- | --- | --- |
| Windows CTest | `build/core`, `build/release`, `build/vpo`, `build/studio` rebuilt from clean, one after another | 15/15, 26/26, 26/26 and 20/20 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank | 23 of 24 checks passed each; the plug-in reports 0.7.6. "chord pitch classes" fails (C, E, B), as described in the previous section. |
| Python | The 33 suites of `run_regression.py --gui`, with its arguments and environment, in parallel lanes | 33/33 suites passed. |
| Older files | Example organs 02 and 03 of 0.7.5 compiled by `organ_compile_test.exe` 0.7.6 | Both open. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.6; `ctest` | 36/36 passed. |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.7.6_amd64.deb` and `vibeorgan-studio_0.7.6_amd64.deb`; the VPO package lists the ten example organs; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.6 | Built with ISCC; not test-installed. |

The project owner chose the settings from excerpts of single voices. There was no full listening test
of the ten organs, and the plug-ins were not tried in a DAW.

## More render threads by default (2026-12-25)

| Scope | Command or tree | Result |
| --- | --- | --- |
| Windows | `build/core`, `build/release` (plug-ins and VPO) and `build/studio` rebuilt from clean; `ctest` one after another | 15/15, 26/26 and 20/20 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host`, organ 02, with the default (2 threads) and with `VIBEORGAN_RT_THREADS=1` | 23 of 24 checks passed each time; "chord pitch classes" fails as in 0.7.6. The WAV files of both settings are identical. |
| Python | The 33 suites of `run_regression.py --gui`, in parallel lanes | 33/33 suites passed. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean; `ctest` in two parts | 34/34 and 2/2 passed. |

No test checked the former defaults, so none was changed. The plug-ins were not tried in a DAW.

## Release 0.7.7 (2026-12-29)

Built from fd02ee1 with MSVC; the later commits change documents only.

| Scope | Command or tree | Result |
| --- | --- | --- |
| Windows CTest | `build/core`, `build/release`, `build/vpo`, `build/studio` rebuilt from clean, one after another | 15/15, 26/26, 26/26 and 20/20 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank | 24 of 24 checks passed each; the plug-in reports 0.7.7. "chord pitch classes" passes again: C 0, E -2.2, G -11.1, B -15.5 dB (measured on 7be4f79, same engine), so the margin of G over B is only 4.4 dB. |
| Python | `run_regression.py --gui` | 33/33 suites passed. |
| Older files | Example organs 02 and 03 of 0.7.6 compiled by `organ_compile_test.exe` 0.7.7 | Both open. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.7; `ctest` | 36/36 passed. |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.7.7_amd64.deb` and `vibeorgan-studio_0.7.7_amd64.deb`; the VPO package lists the ten example organs; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.7 | Built with ISCC; not test-installed. |

Speech regime and held tones of the flue voices: `docs/FLUE_ATTACK_SPEED.md`, section 6. The project
owner chose the setting from excerpts of single voices. There was no full listening test of the ten
organs, and the plug-ins were not tried in a DAW.

## Release 0.7.8 (2026-12-30)

Built from cba5ce8 with MSVC; the later commit changes documents only.

| Scope | Command or tree | Result |
| --- | --- | --- |
| Windows CTest | `build/core`, `build/release`, `build/vpo`, `build/studio` rebuilt from clean, one after another | 15/15, 26/26, 26/26 and 20/20 passed. |
| Plugin hosts | `clap_test_host` and `vst3_test_host` rebuilt from clean, French Symphonic bank | 24 of 24 checks passed each; the plug-in reports 0.7.8. "chord pitch classes": C 0, E -2.6, G -9.1, B -15.6 dB. |
| Python | `run_regression.py` without `--gui`, on c845025 (same engine and examples) | 27/27 suites passed. Not run again on the version commit, at the user's request. |
| Older files | Example organs 02 and 03 of 0.7.7 compiled by `organ_compile_test.exe` 0.7.8 | Both open. |
| Linux | `build/linux-release` (WSL Debian 13) rebuilt from clean at 0.7.8; `ctest` | 36/36 passed. |
| Debian packages | `cpack`, `lintian`, `dpkg -c` | `vibeorgan-vpo_0.7.8_amd64.deb` and `vibeorgan-studio_0.7.8_amd64.deb`; the VPO package lists the ten example organs; only the known maintainer-contact errors and missing manual pages. |
| Installers | Plug-ins, Studio and VPO 0.7.8 | Built with ISCC; not test-installed. |

Levels and speech regime of the flue voices: `docs/ATTACK_TRANSIENTS.md`. The project owner chose the
setting from excerpts of single voices; there was no full listening test of the ten organs.
