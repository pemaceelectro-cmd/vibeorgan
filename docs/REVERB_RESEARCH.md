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


`church_presets.py` defines thirteen original room parameter sets (eight until 0.3.3; see [Church types added in 0.3.4](#church-types-added-in-034)). Room dimensions, eight-band decay profiles, absorption and gain settings are design estimates informed by the references, not measured replicas or imported impulse responses. In particular VibeVerb limits its rectangular room to 80 m depth and 35 m height; St Paul's is much more complex than this approximation. Occupied and empty profiles differ in floor absorption and late decay. Low modulation preserves sustained organ tones. A common listener at mid-nave is the default. Settings are editable and are saved exclusively in an organ JSON. The church presets are also organ documents with no stops.

## Measured synthetic decay

The following are retained v18 numerical measurements of the **late component** of VibeVerb's generated impulse response at 48 kHz, not architectural measurements. For each octave, a bandpass and Schroeder energy integration were used; the regression from -5 to -25 dB was extrapolated to 60 dB. The mid value averages the 500 and 1000 Hz estimates.

| Preset | Target mid RT60 (s) | Rendered mid T20 extrapolation (s) |
|---|---:|---:|
| 01 Intimate Chapel | 1.45 | 1.43 |
| 02 Parish Church Occupied | 2.25 | 2.27 |
| 03 Parish Church Stone | 3.05 | 3.06 |
| 04 Romanesque Abbey | 4.55 | 4.58 |
| 05 Gothic Cathedral Occupied | 6.85 | 6.84 |
| 06 Gothic Cathedral Empty | 8.20 | 8.20 |
| 07 Bath Abbey Inspired | 4.50 | 4.51 |
| 08 St Pauls Inspired | 10.10 | 10.11 |
| 09 Lutheran Gallery Church | 2.35 | 2.35 |
| 10 Timber-Roofed Village Church | 1.85 | 1.84 |
| 11 Southern Single-Nave Church | 3.70 | 3.71 |
| 12 Baroque Abbey Church | 4.20 | 4.22 |
| 13 Gothic Collegiate Church | 5.15 | 5.16 |

The rows for 06 and 09–13 were measured on 8 December 2026 with `test_zones.measure_presets()`; the others are unchanged from v18 and were measured again on the same day with the same results.

See `TEST_RESULTS.txt` for all eight octave estimates. These results validate nominal decay implementation, not perceptual realism, measured C80 or precise replica quality. High-frequency estimates can exceed the nominal FDN target owing to filter overlap/leakage and the analysis method. Listen and adjust the wet and output gains to taste.

## Church types added in 0.3.4

### Research basis

- Alberdi, Galindo, León-Rodríguez and León, *Acoustics in Baroque Catholic Church Spaces*, Acoustics 6(4) (2024): https://www.mdpi.com/2624-599X/6/4/51 — 66 empty Baroque churches. Mean T30 by plan: single nave 2.81 s (0.7–8.5 × 10³ m³), Greek cross 3.79 s, central 4.10 s, Latin cross 4.39 s (mean volume 20 670 m³), basilica 5.17 s. Mean C80: about −3.7 dB for single naves, about −7.7 dB for Latin crosses and basilicas. The paper also quotes Beranek's optimum for religious music, T = 0.55 log V − 0.14, which every typology exceeds.
- B. Boren, *Acoustic simulation of J.S. Bach's Thomaskirche in 1723 and 1539*, Acta Acustica 5, 14 (2021): https://acta-acustica.edpsciences.org/10.1051/aacus/2021006 — a calibrated model of the Thomaskirche, Leipzig. The galleries that the Lutherans added reduced the reverberation time compared with the pre-Reformation church, in a tradition that favoured intelligible speech.
- B. Katz and A. Weber, *An Acoustic Survey of the Cathédrale Notre-Dame de Paris before and after the Fire of 2019*, Acoustics 2(4) (2020): https://www.mdpi.com/2624-599X/2/4/44 — a building about 130 × 48 × 35 m. The literature values it quotes for 125–4000 Hz are 8.5, 8.0, 7.5, 6.0, 4.5 and 2.7 s; the authors' own measurements show an 8 % decrease from 1987 to 2015 and 20 % after the fire.
- Di Loreto et al., *Impact of Architectural Styles on Acoustic Characteristics in Selected European Churches*, Architecture 5(1) (2025): https://www.mdpi.com/2673-8945/5/1/5 — 83 churches. Length, volume and the number of naves weigh most on the acoustic parameters. San Petronio, Bologna (170 000 m³) has a reverberation time of 10.6 s and a C80 of −11.3 dB.
- A. Sygulska, *Acoustics of contemporary Catholic churches*, Archives of Acoustics (2019): https://journals.pan.pl//Content/110271/PDF/aoa.2019.126363.pdf — truss (timber) ceilings give reverberation times near the recommended values; concrete ceilings give long ones. Measured churches range from 1.6 to 5.9 s.
- Cirillo and Martellotta, Romanesque churches in Apulia (volumes 1 500–32 000 m³): https://iris.poliba.it/handle/11589/924 — cited for scale only; their numbers were not available.

These sources give orders of magnitude by church type, not values for the named buildings. The five new presets are design estimates, like the first eight.

### New presets

| Preset | Room (m) | Volume (m³) | Mid RT60 (s) | Target C80 (dB) | Design basis |
|---|---|---:|---:|---:|---|
| 09 Lutheran Gallery Church | 13 × 30 × 12 | 4 680 | 2.35 | +1 | Wooden galleries and a flat timber ceiling: more absorption on the walls and ceiling, a flat bass (no rise below 250 Hz), clear speech. |
| 10 Timber-Roofed Village Church | 10 × 24 × 9 | 2 160 | 1.85 | +2 | Stone walls under an open timber roof. The roof absorbs the low bands. Between the chamber and the parish church. |
| 11 Southern Single-Nave Church | 13 × 32 × 15 | 6 240 | 3.70 | −2 | Wide stone-vaulted single nave of the Midi, with few soft surfaces. Longer than the Baroque single-nave mean (2.81 s) because of the stone vault. |
| 12 Baroque Abbey Church | 18 × 48 × 19 | 16 400 | 4.20 | −3 | Plastered Latin-cross church, after the 4.39 s mean of Alberdi et al. Plaster on lath lowers the 63 Hz band below the mid bands. |
| 13 Gothic Collegiate Church | 20 × 56 × 22 | 24 600 | 5.15 | −4 | Large Gothic town or collegiate church, stone vaults over a seated nave. Between the Romanesque abbey and the occupied cathedral. |

The C80 targets follow the existing scale. For a room, the diffuse late field sets a floor on C80: with VibeVerb's direct and early sound, about −5.2 dB for 12 at the maximum late gain of 4 since the all-pass diffusers were added (−3.6 dB before). Its target stays −3 dB, the target of 04, whose decay is similar. The −7.7 dB that Alberdi et al. measured over all positions is not reachable with this model.

`06 Gothic Cathedral Empty` was lowered from a 9.40 s to an 8.20 s mid RT60, closer to the Notre-Dame values above (whose 2015 measurement was made with furniture in place) and still longer than `05 Gothic Cathedral Occupied`. Only organ 06 uses it.

### Assignments

`python/room_assignments.py` chooses each catalogue organ's template from its building type: size, vault or timber ceiling, galleries, and whether a choir organ speaks into a cathedral. `python/reassign_rooms.py` applies it to the example organs. It rewrites only the acoustics section (the room, the case positions derived from it, the pipe stereo and the C80 late gain), which is the section `export_organs.py` would build; stops, voices, compasses and couplers are unchanged. The choices are editorial: none of these rooms was measured.

| Template | Organs |
|---|---|
| 01 Intimate Chapel | 31–34, 37 (chamber organs in rooms or small chapels) |
| 02 Parish Church Occupied | 05 |
| 03 Parish Church Stone | 02, 08, 20–23, 25, 30, 38, 40, 47, 48 |
| 04 Romanesque Abbey | 10, 45 |
| 05 Gothic Cathedral Occupied | 03, 09, 49 (choir organs of cathedrals), 41 |
| 06 Gothic Cathedral Empty | 06 |
| 07 Bath Abbey Inspired, 08 St Pauls Inspired | none (reference rooms) |
| 09 Lutheran Gallery Church | 11–18, 42–44 (Saxon Silbermann churches) |
| 10 Timber-Roofed Village Church | 01, 35, 36 (English parish churches) |
| 11 Southern Single-Nave Church | 04, 26–28 |
| 12 Baroque Abbey Church | 39, 46 |
| 13 Gothic Collegiate Church | 07, 19, 24, 29, 50, and the eight `compositions` demos, which take the layout of 07 |

Until 0.3.3, 34 of the 50 organs used `03 Parish Church Stone`; 12 still do. The 29 organs that changed template now sound in a room closer to their building type. Choir organs of cathedrals had been placed in a parish church; Silbermann's village churches now have the shorter, flatter decay of a gallery church.
