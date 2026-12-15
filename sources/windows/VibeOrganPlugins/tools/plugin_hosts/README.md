# Minimal VST3 and CLAP test hosts

Two small command-line hosts that load the VibeOrgan plug-in, restore a session state containing a compiled organ, play notes offline and check the audio. They share one test suite (`host_common.cpp`), so the CLAP and VST3 results can be compared line by line. Windows only (`module_win32.cpp`, `LoadLibrary`).

## Build

From a Visual Studio developer prompt (vcvars64), at the repository root:

```
cmake -S sources/windows/VibeOrganPlugins/tools/plugin_hosts -B build/hosts -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/hosts
```

The VST3 SDK and CLAP headers come from `dependencies/iPlug2/Dependencies/IPlug` (override with `-DIPLUG_DEPS=...`).

## Run

The plug-in state stores a compiled bank, not the `.organ.json` file. Compile the organ first:

```
build/release/organ_compile_test.exe 48000 "examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json" > symphonic.bank
build/hosts/clap_test_host.exe build/release/out/VibeOrgan.clap symphonic.bank out_dir
build/hosts/vst3_test_host.exe build/release/out/VibeOrgan.vst3 symphonic.bank out_dir
```

The exit code is 0 when every check passes. Reference renders are written as `out_dir/<FORMAT>_chord_48k.wav`.

Other modes: `<host> <plugin> --dump-state file` writes the default state and lists the parameters. `<host> <plugin> --load-state file` restores a state and lists the parameters (VST3 only).

To mimic less thorough VST3 hosts, set `VST3_HOST_SKIP_AUDIO_BUS`, `VST3_HOST_SKIP_EVENT_BUS`, `VST3_HOST_SKIP_CONTEXT` or `VST3_HOST_CONTROLLER_STATE_ONLY` to 1.

## Checks

The suite checks, in order:
- instantiation and default state;
- silence without a bank;
- state load while inactive and while active;
- byte-exact state round trip;
- chord level, release decay and pitch classes;
- output independent of the host block size (64/512/1000);
- determinism across instances;
- rejection of a truncated state, with the loaded organ kept;
- a 61-key cluster that stays finite;
- no stuck notes after deactivate/activate;
- A4 at 44.1 kHz and 96 kHz.
