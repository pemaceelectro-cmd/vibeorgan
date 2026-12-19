# VibeOrgan VPO for Linux

The virtual pipe organ console on Linux: `VibeOrganVPOApp`, the Qt 6 console, and
`VibeOrganVPO`, the command line. The console, its pages and the session files are those of
the Windows application, so the [Windows user guide](../../windows/VibeOrganVPO/README.md)
(loading an organ, MIDI Learn, registrations, crescendo, audio and organ settings) applies.
This page lists what differs on Linux. Build instructions are in the
[Linux README](../README.md).

> **US patent.** The late reverberation of VibeOrgan is a scattering delay network (SDN), patented in the United States (US 8,908,875 B2, until about 2032 according to Google Patents). In the United States, using, distributing or building on VibeOrgan may require a licence from the patent holders. Whether VibeOrgan falls under the claims has not been assessed by a patent attorney. Details: [US patent on the SDN](../../../docs/SDN_IMPLEMENTATION.md#us-patent-on-the-sdn); other patents: [PATENTS.md](../../../PATENTS.md).

## Run

```sh
VibeOrganVPOApp [instrument.organ.json] [--session FILE]
VibeOrganVPO --help
```

Without an organ, the application restores the last session from
`$XDG_CONFIG_HOME/vibeorgan/vpo/last.vpo.json` (default `~/.config/vibeorgan/vpo`). Set
`VPO_SESSION_FILE` or pass `--session` to use another file. **Load organ…** starts in
`VIBEORGAN_ORGANS_DIR` when set, then in the installed examples
(`/usr/share/vibeorgan-vpo/organs` with the package), then in the repository's `examples/organs`.

The window has the console and five settings pages (**MIDI Settings**, **Registrations**,
**Audio Settings**, **Organ Settings**, **Performance**), chosen with the buttons along the
bottom. The console is drawn by the same code as on Windows and scales down to fit a smaller
window. Right-click a console control for MIDI Learn. Touch screens play several keys at once.

In the terminal, `VibeOrganVPO --play organ.organ.json` plays without a window: press **P**
for panic and **Q** or Ctrl+C to quit (no Enter needed).

## MIDI

Inputs and outputs are ALSA sequencer ports, shown as `Client: Port` (for example
`USB MIDI Interface: USB MIDI Interface MIDI 1`). Their identifiers, such as
`alsa:USB MIDI Interface/USB MIDI Interface MIDI 1#1`, use names rather than ALSA client
numbers, so a saved session finds the device again after it is plugged back in. **All inputs**
listens to every readable port except the system ports and VibeOrgan's own. Ports that appear
or disappear while the application runs are picked up; a removed port counts as an input
loss, which releases the keys held on it. `VibeOrganVPO --list-midi` prints the identifiers to
use with `--midi`. Software sources (a sequencer, a virtual keyboard) connect like hardware
ports.

## Audio

**Audio Settings** lists the PortAudio drivers available on the system (ALSA, JACK when the
JACK server runs, and PulseAudio or PipeWire through the ALSA `default` device). There is no
ASIO and no **ASIO panel** button. For low latency, use a JACK or PipeWire-JACK setup, or a
direct ALSA `hw:` device with a small buffer.

**While playing → Prevent sleep, keep display on** asks systemd-logind for a `sleep:idle`
inhibitor and the desktop for a screen saver inhibitor while the stream runs. No
administrator rights are needed. `systemd-inhibit --list` shows the request as
"VibeOrgan VPO is playing". Without a D-Bus session or logind, the option reports that it is
unavailable and sleep stays allowed.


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

## Tests

`ctest --test-dir build/linux-release -R vibeorgan_vpo` runs the VPO tests; `vibeorgan_vpo_qt`
opens the window with Qt's offscreen platform, loads the fixture organ, toggles a stop and
plays a key with the mouse, and visits every settings page. Set
`VPO_QT_SCREENSHOTS=<folder>` to save the window images.
