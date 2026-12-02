# V31 — Unison coupler implementation

- Direct directional coupling, from sounding division to played keyboard; both compasses enforced.
- Native and coupled stops are gathered in registration order, without duplicate transmission or recursion. Existing DSP and acoustic zones are preserved.
- Tk Couplers dialog: Apply/Cancel, active count, improved empty-registration message.
- Organ schema 6, all 18 organ documents updated, all couplers initially off. Voice and stop formats unchanged. No v5 organ compatibility.
- Tests: test_couplers.py --gui (Xvfb), test_organ_model.py, test_organ_playback.py passed. Physical Windows audio and full regression suite not tested. No octave couplers or polyphonic preview added.
