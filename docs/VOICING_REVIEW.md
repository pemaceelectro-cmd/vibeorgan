# VibeOrgan 0.0.1 — Pipe character and English terminology review

## Scope and acoustical basis

This revision starts from the calibrated 30-organ catalogue. The tonal design is informed by the following sources, not a claim of measured historical reconstruction:

- Colin Pykett, [The physics of voicing organ flue pipes](https://www.colinpykett.org.uk/physics-of-voicing-organ-flue-pipes.htm): pipe scale, cut-up, wind and speech affect tone.
- Colin Pykett, [The Tonal Structure of Organ Reed Stops](https://www.colinpykett.org.uk/reedpipetones.htm): resonator-dependent tonal differences among reed families.
- American Guild of Organists, [A Young Person's Guide to the Pipe Organ](https://old.agohq.org/young-persons-guide/): different roles of principal, flute, string and reed ranks; Oboe, Clarinet, Krummhorn and Vox Humana.
- [How Reed Pipes Produce Sound](https://www.craftsmanpipeorgans.com/how-a-pipe-organ-works/pipes-and-tone-production/how-reed-pipes-produce-sound/): chorus/solo reed distinction and resonator length/shape.
- [Vox Humana Forms: Comparison of Two Historical Sound Concepts](https://www.voxhumanajournal.com/aumueller2020.html): variation in historical short-resonator reeds.

## Implementation

`character_revision.py` defines bounded relative trims to the H2–H8 post-oscillator radiation equalizer for each factory voice. `character_profiles.py` uses the same relative revisions in the offline spectral fitting targets. Only these filter gains are altered in the base factory: the calibrated delays, pressure, attack/chiff, reed mechanics, detune and output gain are retained. The final resulting RMS is not necessarily identical because the filters alter spectral energy. This is a conservative tonal revision rather than a new physical reed/pipe model. The same document coefficients are used by both engines, without adding DSP stages.

Open flutes and stopped foundations are made rounder; principals receive modest chorus reinforcement; strings receive more middle/upper partial energy. Trumpet/Clarion are brighter; Bombard and Bassoon retain more weight; Oboe, Cremona and Clarinet have differentiated odd/even balance. The existing pitch-dependent Vox humana formant model is retained unchanged, rather than replaced by a generic bright reed.

`catalogue_voicing.py` revises Chimney Flute, Quintadena, Spire Flute and Harmonic Flute variants, and adds distinct harmonic trumpet, German trumpet and German trombone profiles. Older French examples now use the dedicated harmonic-flute and harmonic-trumpet models where the published stop label indicates them. All are equivalent voicing profiles, not explicit simulations of chimney side branches, double-length harmonic pipes or measured German shallots. Weak partials cannot be created by an equalizer. The classical and romantic style libraries retain their separate voicing curves.

## English names

`example_names.py` separates English filenames from the stable internal synthesis keys and historic drawknob labels. Organ style prefixes are English (German Baroque, French Classical, French Romantic, etc.). Generic filename examples include Trumpet, Oboe, Clarion, Bassoon, Clarinet and Stopped Flute. Established organ terms such as Bourdon, Salicional, Quintadena and Vox humana remain valid rank names. Division labels are Great, Swell, Positive, Choir, Pedal. French/German historical stop names are preserved by design, as are earlier historical audit documents. Source comments and docstrings identified as French in the current Python and C++ code were translated. Old audit reports may retain French and older paths.

## Measured validation

- 30 organs, 664 stop controls, 40,009 pipe assignments, 4,574 distinct sounding configurations tested with Python/Numba at 48 kHz; maximum absolute pitch error 0.689295 cents; no out-of-range configurations, no failed cases and no offset corrections required. See the current `CATALOGUE_TUNING.json`, which now covers the 50 organs.
- 26 base voices compared at MIDI 57, 69 and 81 (78 cases), before/after, seed 91. Maximum observed absolute pitch change 0.001429 cents; maximum RMS change 0.997643 dB. The raw comparison is in `VOICING_REVIEW_MEASUREMENTS.json`.
- Verified all 30 instruments retain the original stop names, pipe assignments, compasses, couplers, master gain and acoustic parameters.
- Python character tests: 230 stable filter configurations and 33 measured family signatures. Tonal tests: 62 style voices, 88 style stops, reproducible style files, five measured tonal contrasts. Factory/stop integration, 10 original documented dispositions, catalogue coverage and eight compositions (20 division previews) passed.
- C++17 engine translation unit compiled independently; console layout test passed (165,120 keyboard layouts, 520 division configurations, 161 stop pages). Full iPlug2 GUI and nlohmann/json loader build not tested: dependencies unavailable. No Windows listening test or subjective listening validation performed. Earlier reports are historical and are not measurements of this release.

No SIMD or DSP architecture change was introduced. The 48 kHz internal reference, rational tanh, shared late FDN, compact monochrome console, and original file schema are retained. Further acoustic validation would need real measured spectra, transients and listening tests from representative instruments.
