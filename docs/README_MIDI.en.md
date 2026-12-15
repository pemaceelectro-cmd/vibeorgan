# Organ MIDI Offline V5

[Français](README_MIDI.md) · English

Python 3.10+ with Tkinter. Extract the whole folder, then:

    python -m pip install -r requirements.txt
    python organ_midi_offline.py

All DSP modules remain external. The organ version 6 format and the MIDI project version 2 format are unchanged. The Numba cache is rebuilt locally; do not move the Python files separately.

## Fixes
- Importing MIDI before the organ: routing is initialized once both documents exist. A new MIDI file does not reuse the previous assignments. A new organ resets the assignments and asks for confirmation before deleting the old automation.
- Rendering without mutating the source organ. References to stops, divisions, couplers, tempo, pressure and routing are validated on load, render and save.
- Indexed tempo map with binary search; late time-signature events and other messages are added to the duration.
- Tremulant pressure computed per sample with Numba, with a phase independent of block boundaries and an analytic evolution when off. Pipes keep their nominal pressure. The model remains a modulation of the pressure parameter, not a model of the pneumatic network.
- Wet/dry initialized before the first samples, with no ramp from the organ's setting.
- PCM24 quantization and packing with Numba; Float64 spool. Atomic export cancellation, diagnostics for silent previews and positions beyond the duration. CC121 resets the sustain pedal.
- Interface: track selection refreshed, cursor validation, current tempo offered, narrower columns and compact help.

## Tests
`python -m unittest discover -s tests -p test_offline.py -v`

The audio tests use `examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json`; set the ORGAN_TEST_FILE environment variable to test another organ that has a Montre 8 on the Great and a Basson-Hautbois 8 on the Swell. The GUI test is a separate script (see its header). Actual results are in TEST_RESULTS.txt.

## Limitations
Sequential pipe rendering. The overall V4/V5 performance gain has not been measured. Late previews recompute the history to preserve the states of the pipes and of VibeVerb. The Float64 spool uses 768,000 bytes/s. The first launch compiles the kernels. MIDI controllers other than CC64, CC120, CC121 and CC123 are kept but not interpreted; CC120/123 release the pipes without an instant cut-off, and their MIDI semantics are not fully reproduced. Velocity does not modulate the wind. The 20 Hz frequency limit is unchanged (low 32-foot pipes excluded). No exhaustive validation of the interface or of Windows audio output. Piano keys do not stay fixed while scrolling. Couplers remain direct, without cascading.

### Preview alignment
`Preview from (s)` is a lower bound in playback seconds (after tempo scaling).
Preview 10 s starts at the next routed MIDI note-on, ignoring muted routes and
notes outside the MIDI range after transposition. Held notes alone do not count
as new attacks. Earlier DSP events are still rendered to preserve held notes,
automation and reverberation. No next attack produces an explicit error.
This does not guarantee that the selected registration produces audible pipes.
Full WAV export is unchanged.
