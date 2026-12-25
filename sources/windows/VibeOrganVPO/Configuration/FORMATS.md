# VibeOrgan VPO configuration files

VPO uses UTF-8 JSON. The new formats all use integer version `1`. Existing `.voice.json`, `.stop.json` and `.organ.json` files retain their original formats. Configuration files are limited to 4 MiB. Parsing rejects duplicate object keys, unsupported versions, invalid types and out-of-range values. Optional properties may be omitted. Omitted preferences use VPO defaults.

| Suffix | Format identifier | Contents |
| --- | --- | --- |
| `.console.json` | `vpo-console` | Portable MIDI hardware roles, wire messages and feedback frames |
| `.registration.json` | `vpo-registration` | Registration banks, captured combinations and current registration |
| `.vpo.json` | `vpo-session` | Organ reference, preferences, console profile, assignments and registration |

## Hardware profiles

The following profile plays a manual on MIDI channel 1, reads a drawstop on channel 8 and sends its lamp state on a named output.

```json
{
  "format": "vpo-console",
  "version": 1,
  "name": "Generic console",
  "ports": {
    "desk": { "input": "replace-with-input-id", "output": "replace-with-output-id" }
  },
  "keyboards": { "manual1": { "port": "desk", "channel": 0 } },
  "controls": {
    "drawstop1": {
      "device": "desk", "channel": 7, "type": "control_change", "number": 20,
      "mode": "explicit_on_off"
    }
  },
  "feedback": {
    "lamp1": { "port": "desk", "echo_port": "desk", "on": [183, 20, 127], "off": [183, 20, 0] }
  }
}
```

Use `--list-midi` to obtain input and output endpoint IDs. A named port may have separate IDs for each direction. A missing endpoint ID leaves that direction unassigned. A disconnected endpoint with a saved ID becomes active when it returns. A keyboard or input rule may omit its port selector to use the session MIDI preference or accept any input when there is no preference.

MIDI channels and byte positions are zero-based. Keyboards support optional `low`, `high` and `transpose` fields, with a default range of 0–127 and no transposition. `controls` contains MIDI rules. Each rule can filter `device` (a hardware port alias), `channel`, `type`, `number`, `value`, `minimum`, `maximum`, `edge` (`rising` or `falling`) and `sysex` with an optional `sysex_value_byte`. The available types are `note_off`, `note_on`, `poly_pressure`, `control_change`, `program_change`, `channel_pressure`, `pitch_bend`, `bank_select`, `rpn`, `nrpn`, `sysex`, `all_sound_off`, `reset_all_controllers` and `all_notes_off`. Rules accept the modes `momentary`, `toggle`, `explicit_on_off`, `continuous`, `increment`, `decrement`, `value_range`, `press_only` and `release_only`. An explicit state or step can be specified with `explicit_state` or `step`.

Feedback requires a named output `port`. A binary control uses `on` and `off` frames. A continuous control uses an `on` template and replaces its `value_byte` with a value between 0 and 127. Use decimal MIDI bytes, including 240 and 247 around SysEx data. An optional `echo_port` names the input on which the transmitted frame can be suppressed as an echo. The format stores declarative frames. Host-supplied encoder callbacks are runtime code.

The [examples directory](../Examples/) contains seven generic hardware profiles for single and multiple manuals, separate or shared devices, CC and note-driven drawstops, and MIDI feedback. The profiles are generic templates. Replace placeholder endpoint IDs before using a named port.

## Registration files

Bank indices are zero-based. Piston IDs are stable console IDs. Each registration contains optional `stops` and `couplers` objects of Boolean flags and a `tremulants` object keyed by tremulant ID, with `rate` and `depth` values.

```json
{
  "format": "vpo-registration",
  "version": 1,
  "banks": 2,
  "active_bank": 0,
  "slots": [
    {
      "bank": 0,
      "piston": "piston/1",
      "registration": { "stops": { "stop/5:great/10:Bourdon 16/1": true } }
    }
  ]
}
```

The document can also store `manual` (a registration), `expression` (pedal ID to position), `crescendo` (position), `active_general` and `active_divisional` (division ID to piston ID). Positions range from 0 to 1. VPO applies known controls and skips IDs that are unavailable on the loaded organ. It restores neither key presses nor momentary activations. See the [Le Havre bank example](../Examples/french-symphonic.registration.json).

## Session files

A playable session needs an `organ` path to an existing `.organ.json`. Relative paths are resolved relative to the session file. A minimal example is

```json
{
  "format": "vpo-session",
  "version": 1,
  "organ": "../../../../examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json",
  "audio": { "sample_rate": 48000, "buffer_frames": 256, "left": 0, "right": 1 }
}
```

The `audio` object can also contain `device` and `driver` display names. VPO matches names to the current backend indices. Buffer size 0 lets the driver choose. Audio output channels are zero-based in JSON. `render_threads` (0–8, default 0) sets how many threads share pipe rendering, including the audio thread: 0 picks half the logical processors, at most 8 (`Engine::defaultWorkerCount`); 1 renders on the audio thread only. The Audio Settings tab keeps the session value. Top-level preferences include `midi_input` (endpoint ID), `gain_db`, `wet_db`, `keep_awake` (boolean, default `false`: while the audio stream runs, prevent system sleep and keep the display on; only honoured when VPO runs as administrator, otherwise read and saved as `false`), `tuning` with `a4` and `temperament`, and `recording` with `start_on_first_note` (boolean, default `false`) and an optional `folder` for WAV recordings (default `Documents/VibeOrgan/Recordings`; Linux uses the XDG documents directory). The integer temperament IDs match the command-line help. The optional `console.transpose` field shifts screen and MIDI notes by -24 to +24 semitones before resolving couplers. The optional `acoustics.room` object and `acoustics.zones` array override VibeVerb settings for the session. Their fields follow the organ document format. The zone list must keep the instrument's authored zone IDs and order.

`profile` and `registrations` are embedded, versioned documents. `console` can set `banks`, `general_pistons`, `division_pistons`, `pedal_divisions`, `expression_divisions`, `reversible` and `crescendo`. The bank count must agree with the registration document when both are supplied. A reversible piston has `id`, `kind` (`stop`, `coupler` or `tremulant`), `target` and optional `tremulant_depth`. Each crescendo level may specify `add_stops`, `add_couplers`, `remove_stops` and `remove_couplers`.

Organ-specific assignments are stored separately under `mapping`. The following example matches the generic console profile above to controls in the French Symphonic example organ.

```json
{
  "default_keyboards": false,
  "keyboards": { "manual1": "great" },
  "controls": { "drawstop1": { "kind": "stop", "id": "stop/5:great/10:Bourdon 16/1" } },
  "feedback": { "lamp1": { "kind": "stop", "id": "stop/5:great/10:Bourdon 16/1" } }
}
```

Other target kinds are `coupler`, `tremulant`, `piston`, `expression`, `crescendo`, `next_registration`, `previous_registration`, `combination_set`, `combination_bank`, `general_cancel` and `reversible_piston`. The singleton Set, Cancel and navigation commands can omit `id`. `learned` contains MIDI Learn records with `target`, `mode` and the saved `keyboard` or `rule`. A learned keyboard's `port` and a learned rule's `device` carry actual endpoint IDs. VPO records default channels that MIDI Learn replaces in `disabled_default_channels`.

The [complete French Symphonic session](../Examples/french-symphonic.vpo.json) combines these formats with a one-keyboard profile.

## Automatic save and recovery

- Starting VPO without arguments restores the last session when available. `--resume FILE` resumes and autosaves to the specified session file. Opening a `.vpo.json` as a positional argument restores it and saves subsequent changes to the last-session file.
- `--play ORGAN --session FILE` reads and writes an alternate last-session file. Add `--profile FILE` or `--registrations FILE` to import a standalone file. Profiles with the roles `manual1`, `manual2`, `manual3` and `pedal` can populate initial keyboard assignments when no explicit assignments exist. Audio and the portable console profile carry over when choosing a different organ.
- `--export-console FILE` and `--export-registrations FILE` export from the last session. On Windows the default last-session file is `%LOCALAPPDATA%/VibeOrgan/VPO/last.vpo.json`. On other platforms it is in the user's configuration directory. `VPO_SESSION_FILE` overrides this path.
- After playback starts, VPO saves changed state roughly once a second and on normal exit. Writes stage a complete validated file in the same directory tree before atomically replacing the destination. If the last organ is missing, VPO leaves the saved session in place and shows how to select another organ.
- A missing saved audio device falls back to system stereo while the saved choice is retained. An unresolved organ MIDI reference leaves the affected binding inactive and reports a warning. A physically missing MIDI device can reconnect without turning its binding into an unrestricted input.
