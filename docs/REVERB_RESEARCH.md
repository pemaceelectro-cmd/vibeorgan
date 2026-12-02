# Church acoustics and spatial routing — v20

## Research basis

- BYU Organ Types and Components: https://www.organ.byu.edu/orpipe.html — stops activate ranks in divisions such as Great, Swell and Pedal. Physical divisions need not have universally fixed positions.
- St George's Austin pipe organ: https://www.stgeorgeschurch.org/sing-a-new-song/the-austin-pipe-organ/ — an example of a five-division instrument with an exposed antiphonal division at the rear of the nave.
- Martellotta et al., *Guidelines for acoustical measurements in churches*, Applied Acoustics (2009): https://www.sciencedirect.com/science/article/pii/S0003682X08000832 — source/receiver positioning affects measured acoustic descriptors. A single global RT value is insufficient to specify local reflections and clarity.
- *Church Acoustics and the Influence of Occupancy*: https://www.arauacustica.com/files/publicaciones_relacionados/pdf_esp_60.pdf (see also https://www.academia.edu/53190340/Church_acoustics_and_the_influence_of_occupancy) — occupied and empty churches have different decay spectra. Reported mid-frequency times include approximately 1.1 s for occupied Cheseaux, 2.3 s for occupied Pasquart, and 4.4 s for occupied Sacré-cœur; empty Sacré-cœur has substantially longer decay. These are references for scale, not copied IRs.
- M. Barron, *Investigation of acoustics for unamplified music in a cathedral-type space with a flat floor*, Institute of Acoustics: https://www.ioa.org.uk/system/files/publications/M%20Barron%20INVESTIGATION%20OF%20ACOUSTICS%20FOR%20UNAMPLIFIED%20MUSIC%20IN%20A%20CATHEDRAL-TYPE%20SPACE%20WITH%20A%20FLAT%20FLOOR.pdf — Bath Abbey mid-frequency RT reported as 4.5 s unoccupied.
- *Some acoustical properties of St Paul's Cathedral, London*, Journal of Sound and Vibration (1984): https://www.sciencedirect.com/science/article/pii/0022460X84905625 — 500 Hz RT about 11 s empty and 7.8 s full.
- A. Foteinou, F. Stevens and D. Murphy, *Revisiting the Acoustics of St Paul's Cathedral, London*, Acoustics (2025): https://www.mdpi.com/2624-599X/7/3/49 — coupled subspaces and position-dependent decay, plus stronger air absorption at high frequencies. St Paul's actual volume is far beyond many ordinary churches.

## Design decisions

The included VibeVerb 5.1 source was provided by the project user. `vibeverb_dsp.py` is its `dsp.py` with the unused application-specific preset-library import and object removed; DSP functions are unchanged. The engine is a rectangular-room approximation with fractional direct delays, 24 image-source reflections through second order, and eight octave-band FDNs (eight lines per band) with independent decay, level and modulation. Each configured zone uses one full engine. The sum of dry pipe signals is taken before the engine. A common room, material absorption and microphone pair are shared; source X/Y/Z and zone level differ. This is not a simulation of coupled wave fields between zones; the late FDN instances are independent. Changing a layout to a different configuration intentionally clears its acoustic state; changing registration does not. The 48 kHz callback skips idle engines after their conservative tail window. The maximum zone count is eight, not a claim that eight zones are always realtime on a given CPU.

Layout coordinates are metres; X is lateral, Y runs west/gallery to east/chancel and Z is above floor. The common microphone centre is normalized in X/Y (as in the supplied engine), with height/spacing in metres. The shared room in `.organ.json` v3 omits `sx`, `sy`, `sz`. The runtime reconstructs those VibeVerb source coordinates from each zone when DSP targets are generated. A compact chapel may use one division pair; the gallery uses six zones (Great, Swell and Pedal, two each), and an antiphonal division adds two more. Sources are editable illustrative defaults, not a survey of an actual case. There is no swell-box model in this version.

## Divided windchests (v19)

- Organ Historical Society, [Ranks and Divisions](https://organhistoricalsociety.org/OrganHistory/works/works05.htm): documents split ranks and the C and C-sharp sides of a Great division.
- *The Diapason*, [Residence Organ](https://www.thediapason.com/content/residence-organ): describes the even semitone group C, D, E, F-sharp, G-sharp, A-sharp on the left and the complementary group on the right, with treble pipes in the centre.
- *The Diapason*, [Lewtak Pipe Organ Builders](https://www.thediapason.com/content/cover-feature-lewtak-pipe-organ-builders): documents a Swell split into C and C-sharp halves on opposite ends of the organ chamber.
- [Bonnyrigg Catholic](https://www.sydneyorgan.com/Bonnyrigg.html): an example of reversed pedal chest orientation, with C on the right.

These examples support diatonic division placement, not fixed source coordinates. Each division has two physical point-source approximations; the C group uses even MIDI keys and the C-sharp group odd keys. All ranks triggered by the same keyboard note use the same side, regardless of sounding footage or fine detune. The user can exchange their 3D source coordinates to reverse the physical orientation. Actual organs may use chromatic chests, offsets, or more complicated planting. Those arrangements are not represented in this release.


`church_presets.py` defines eight original room parameter sets. Room dimensions, eight-band decay profiles, absorption and gain settings are design estimates informed by the references, not measured replicas or imported impulse responses. In particular VibeVerb limits its rectangular room to 80 m depth and 35 m height; St Paul's is much more complex than this approximation. Occupied and empty profiles differ in floor absorption and late decay. Low modulation preserves sustained organ tones. A common listener at mid-nave is the default. Settings are editable and are saved exclusively in an organ JSON. The eight church presets are also organ documents with no stops.

## Measured synthetic decay

The following are retained v18 numerical measurements of the **late component** of VibeVerb's generated impulse response at 48 kHz, not architectural measurements. For each octave, a bandpass and Schroeder energy integration were used; the regression from -5 to -25 dB was extrapolated to 60 dB. The mid value averages the 500 and 1000 Hz estimates.

| Preset | Target mid RT60 (s) | Rendered mid T20 extrapolation (s) |
|---|---:|---:|
| Intimate Chapel | 1.45 | 1.43 |
| Parish Church Occupied | 2.25 | 2.27 |
| Parish Church Stone | 3.05 | 3.06 |
| Romanesque Abbey | 4.55 | 4.58 |
| Gothic Cathedral Occupied | 6.85 | 6.84 |
| Gothic Cathedral Empty | 9.40 | 9.39 |
| Bath Abbey Inspired | 4.50 | 4.51 |
| St Pauls Inspired | 10.10 | 10.11 |

See `TEST_RESULTS.txt` for all eight octave estimates. These results validate nominal decay implementation, not perceptual realism, measured C80 or precise replica quality. High-frequency estimates can exceed the nominal FDN target owing to filter overlap/leakage and the analysis method. Listen and adjust the wet and output gains to taste.
