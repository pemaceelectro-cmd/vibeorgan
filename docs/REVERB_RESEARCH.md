# Church acoustics and spatial routing — v20

> **Current state.** The next section describes the present presets. The sections after it keep the
> history of versions 0.3 and 0.4 to 0.6: their figures were measured on earlier engines.

## The 40 presets

Since December 2026 every preset is a generic type of church, not a copy of a named building. The dimensions, decays and coupling are design estimates that follow the published ranges quoted in this document and in the surveys collected for the former SDN presets ([SDN_EUROPEAN_CHURCHES.md](SDN_EUROPEAN_CHURCHES.md), [SDN_PORTUGUESE_CHURCHES.md](SDN_PORTUGUESE_CHURCHES.md)). The presets that were named after real churches became the type they illustrated.

- **T30** is the mean of 500 Hz and 1 kHz. The eight octave targets combine a surface decay, shaped by the construction, with the absorption of the air of an unheated church (15 °C, 70 % relative humidity). Six shapes, derived from churches measured per octave: see [Decay shapes from measured churches](#decay-shapes-from-measured-churches).
- **Volumes.** *Single*: chapels, small churches, single naves and hall churches, with one even decay. *Coupled*: churches with aisles, transepts, a deep choir or domes; the table gives the decay of the second volume relative to the first and the level of its decay. St Paul's, London, starts its second decay about 7 to 9 dB below the first (Anderson and Bratos-Anderson, 2000); smaller arches couple more weakly.
- **C80** (500 Hz and 1 kHz) follows 3.38 − 6.20 ln(T30), rounded to 0.5 dB ([clarity targets](#clarity-targets)). `church_presets.py` sets the late gain of each preset to meet it.

| Preset | Room (m) | Volume (m³) | T30 (s) | Construction | Volumes | C80 (dB) |
|---|---|---:|---:|---|---|---:|
| 01 Intimate Chapel | 8 × 14 × 6 | 672 | 1.45 | parish stone | single | +1.0 |
| 02 Parish Church Occupied | 14 × 28 × 10 | 3 920 | 2.25 | occupied | parish stone | −1.5 |
| 03 Parish Church Stone | 14 × 28 × 10 | 3 920 | 3.05 | parish stone | coupled, × 1.35, −12 dB | −3.5 |
| 04 Romanesque Abbey | 19 × 42 × 16 | 12 768 | 4.55 | stone | coupled, × 1.5, −10 dB | plaster |
| 05 Gothic Cathedral Occupied | 28 × 65 × 28 | 50 960 | 5.60 | stone | coupled, × 1.6, −9 dB | −7.5 |
| 06 Gothic Cathedral Empty | 28 × 65 × 28 | 50 960 | 7.30 | stone | coupled, × 1.6, −8 dB | −9.0 |
| 07 English Abbey Church | 22 × 48 × 20 | 21 120 | 4.50 | stone | coupled, × 1.5, −10 dB | −6.0 |
| 08 Domed Baroque Cathedral | 35 × 80 × 35 | 98 000 | 8.60 | stone | coupled, × 1.7, −8 dB | −10.0 |
| 09 Lutheran Gallery Church | 13 × 30 × 12 | 4 680 | 2.35 | timber, plaster on lath | single | −2.0 |
| 10 Timber-Roofed Village Church | 10 × 24 × 9 | 2 160 | 1.85 | timber, plaster on lath | single | −0.5 |
| 11 Southern Single-Nave Church | 13 × 32 × 15 | 6 240 | 3.70 | stone | single | −4.5 |
| 12 Baroque Abbey Church | 18 × 48 × 19 | 16 416 | 4.20 | timber, plaster on lath | coupled, × 1.5, −10 dB | parish stone |
| 13 Gothic Collegiate Church | 20 × 56 × 22 | 24 640 | 5.15 | stone | parish stone | −7.0 |
| 14 Small Romanesque Church | 7 × 19 × 7 | 931 | 2.30 | stone | single | −2.0 |
| 15 Romanesque Church with Aisles | 14 × 28 × 9 | 3 528 | 2.90 | parish stone | coupled, × 1.3, −12 dB | −3.0 |
| 16 Rural Stone Chapel | 6 × 13 × 5.5 | 429 | 1.65 | stone | single | +0.5 |
| 17 Barrel-Vaulted Church | 9 × 29 × 11.5 | 3 002 | 3.20 | parish stone | single | −4.0 |
| 18 Plastered Village Church | 8 × 22 × 8 | 1 408 | 2.10 | plaster | single | −1.0 |
| 19 Convent Chapel | 10 × 21 × 8 | 1 680 | 1.90 | plaster | single | −0.5 |
| 20 Monastic Church | 16 × 43 × 11 | 7 568 | 3.50 | stone | coupled, × 1.35, −11 dB | −4.5 |
| 21 Cistercian Abbey Church Bare | 20 × 40 × 15 | 12 000 | 6.20 | bare stone | coupled, × 1.3, −11 dB | −8.0 |
| 22 Cistercian Abbey Church Furnished | 20 × 40 × 15 | 12 000 | 4.30 | stone | coupled, × 1.35, −11 dB | −5.5 |
| 23 Gothic Parish Church | 18 × 45 × 16 | 12 960 | 4.20 | stone | coupled, × 1.5, −10 dB | −5.5 |
| 24 Gothic Hall Church | 22 × 48 × 18 | 19 008 | 4.90 | stone | single | −6.5 |
| 25 Flamboyant Town Church | 20 × 60 × 21 | 25 200 | 5.30 | stone | coupled, × 1.6, −9 dB | −7.0 |
| 26 High Gothic Cathedral with Ambulatory | 34 × 80 × 33 | 89 760 | 7.60 | stone | coupled, × 1.6, −8 dB | −9.0 |
| 27 Cathedral Choir | 14 × 38 × 28 | 14 896 | 5.20 | stone | coupled, × 1.8, −7 dB | −7.0 |
| 28 Renaissance Church | 24 × 60 × 24 | 34 560 | 5.80 | stone | coupled, × 1.5, −9 dB | −7.5 |
| 29 Single-Nave Brick Cathedral | 28 × 80 × 30 | 67 200 | 6.20 | plaster | single | −8.0 |
| 30 Romanesque Imperial Cathedral | 34 × 80 × 30 | 81 600 | 8.20 | stone | coupled, × 1.5, −9 dB | −9.5 |
| 31 Romanesque Trefoil Church | 24 × 60 × 20 | 28 800 | 6.60 | stone | coupled, × 1.5, −8 dB | −8.5 |
| 32 Benedictine Abbey Church | 20 × 60 × 16 | 19 200 | 5.20 | stone | coupled, × 1.5, −10 dB | −7.0 |
| 33 Neo-Gothic Town Church | 17 × 48 × 16 | 13 056 | 3.50 | plaster | coupled, × 1.4, −11 dB | −4.5 |
| 34 Protestant Preaching Church | 18 × 30 × 13 | 7 020 | 2.80 | occupied | single | −3.0 |
| 35 Modern Concrete Church | 18 × 30 × 12 | 6 480 | 3.20 | stone | single | −4.0 |
| 36 Palace Chapel | 12 × 22 × 12 | 3 168 | 1.95 | timber, plaster on lath | single | −1.0 |
| 37 Iberian Cathedral with Nave Choir | 34 × 75 × 22 | 56 100 | 4.70 | occupied | coupled, × 1.6, −8 dB | −6.0 |
| 38 Spanish Gothic Cathedral | 40 × 80 × 26 | 83 200 | 6.10 | stone | coupled, × 1.6, −8 dB | −8.0 |
| 39 Domed Baroque Church | 22 × 42 × 22 | 20 328 | 4.50 | plaster | coupled, × 1.7, −8 dB | −6.0 |
| 40 Neoclassical Basilica | 40 × 80 × 32 | 102 400 | 8.00 | stone | coupled, × 1.6, −8 dB | −9.5 |

`python python/test_zones.py --measure` checks every preset on the native engine. Measured in December 2026 with third-octave filters: T30 within 6 % of its target from 63 Hz to 8 kHz (energy summed over the zones), C80 on its target.

### Decay shapes from measured churches

Until 0.7.2 the shapes were design estimates. Compared with measured churches, the treble of the presets died too early (4 kHz about 20 % and 8 kHz 25 to 40 % too short in the smaller rooms) and the bass of the stone parish church lasted about 35 % too long. The shapes now follow measurements. For each church the air absorption is removed, 1/T_surface = 1/T − 1/T_air, and the result is divided by its 500 Hz / 1 kHz mean:

| Church | 125 Hz | 250 Hz | 500 Hz | 1 kHz | 2 kHz | 4 kHz | 8 kHz | Source of the T30 |
|---|---:|---:|---:|---:|---:|---:|---:|---|
| St. Jakobus, Ilmenau | 0.78 | 0.91 | 0.96 | 1.04 | 1.06 | 1.07 | 1.28 | Impulse responses from the organ loft to the nave, T30 computed here |
| Thomaskirche, Leipzig | 0.95 | 0.90 | 0.97 | 1.03 | 1.00 | 0.97 | 2.3 | Calibrated model, present day, empty (Boren 2021, table 7) |
| SS. Marcellino e Pietro, Cremona | 1.08 | 1.12 | 1.05 | 0.95 | 0.91 | 1.12 | air limit | ChurchIR, median of 90 responses, computed here |
| Nikolauskapelle, Aachen | 0.93 | 0.99 | 1.01 | 0.99 | 0.91 | 0.85 | 1.04 | Impulse responses from the gallery, computed here |
| Murcia cathedral | 0.95 | 0.99 | 1.02 | 0.98 | 0.88 | 0.87 | – | Girón et al., table 2 |
| Toledo cathedral | 1.02 | 1.03 | 1.05 | 0.95 | 0.84 | 0.83 | – | Girón et al., table 2 |
| Notre-Dame de Paris | 1.13 – 1.20 | 1.10 – 1.20 | 0.99 – 1.09 | 0.91 – 1.01 | 0.76 – 0.86 | 0.56 – 0.60 | – | Hamayon, Mercier |
| St Paul's, London (1984, 2022) | 0.74 – 0.85 | 0.92 – 0.95 | 1.02 – 1.03 | 0.97 – 0.98 | 0.85 – 0.92 | 0.70 – 1.09 | 0.45 – air limit | Foteinou et al. |
| Six Romanesque churches of Portugal, median | 0.82 | 0.83 | 1.00 | 1.00 | 0.98 | 0.93 | – | Carvalho et al., ICA 2019, table 2 |

"Air limit" means that the measured decay is as long as the air alone would allow under the assumed climate.

| Shape | 63 Hz | 125 Hz | 250 Hz | 500 Hz | 1 kHz | 2 kHz | 4 kHz | 8 kHz | Basis |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---|
| stone | 0.85 | 1.00 | 1.02 | 1.02 | 0.98 | 0.87 | 0.80 | 0.80 | Median of the large vaulted churches |
| parish stone | 0.80 | 0.92 | 0.90 | 1.01 | 0.99 | 0.95 | 0.91 | 1.00 | Portugal and Aachen |
| occupied | 0.85 | 0.95 | 0.98 | 1.01 | 0.99 | 0.90 | 0.87 | 1.00 | Murcia |
| timber | 0.80 | 0.86 | 0.91 | 0.97 | 1.03 | 1.03 | 1.00 | 1.30 | Ilmenau and Leipzig |
| plaster | 0.85 | 1.06 | 1.08 | 1.04 | 0.96 | 0.91 | 0.95 | 1.20 | Cremona |
| bare stone | 1.25 | 1.30 | 1.22 | 1.09 | 0.91 | 0.72 | 0.60 | 0.55 | Provençal Cistercian abbeys, unchanged |

The 63 Hz values rest on few measurements (Aachen, Cremona, Ilmenau, St Paul's in 1984) and are the least certain. `05 Gothic Cathedral Occupied` moved to *stone*, `12 Baroque Abbey Church` to *plaster* and `37 Iberian Cathedral with Nave Choir` to *occupied*, after the measured church of their type. The mid T30, the room sizes, the coupling and the C80 targets did not change.

The same responses check the rest of the reverberation:

- **Clarity.** From its organ loft, Ilmenau measures T30 2.1 s and a mid C80 of about −0.9 dB; the trend used here gives −1.2 dB.
- **Early echo density.** With an audible direct sound, the normalised echo density of the first 20 ms is 0.50 to 0.57 in Ilmenau (organ to nave) and 0.64 in Cremona, against 0.37 to 0.51 for the example organs. The value of 0.94 used as a reference until now came from `RI_aix_1_mesure.wav`. That file matches position S3-R4 of the Aachen data set, a source hidden by the gallery balustrade: without direct sound, the response is diffuse at once.

Data: [St. Jakobus, Ilmenau](https://zenodo.org/records/19496982) (CC BY-NC-SA 4.0), [ChurchIR](https://zenodo.org/records/14901751) (CC BY 4.0), [Nikolauskapelle, Aachen](https://zenodo.org/records/23312556) (CC BY 4.0), [Boren, table 7](https://acta-acustica.edpsciences.org/articles/aacus/full_html/2021/01/aacus200072/T7.html), [Romanesque churches of Portugal](https://pub.dega-akustik.de/ICA2019/data/articles/000249.pdf). Only decay times were taken from them; no impulse response is distributed or used by the engine.

### Assignments of the example organs

| Organ | Preset |
|---|---|
| 01 Central German Baroque - 1740 - Three manuals | 09 Lutheran Gallery Church |
| 02 French Symphonic - 1880 - Three manuals | 05 Gothic Cathedral Occupied |
| 03 French Classical - 1750 - Four manuals | 12 Baroque Abbey Church |
| 04 North German Baroque - 1690 - Three manuals | 13 Gothic Collegiate Church |
| 05 French Romantic - 1850 - Two manuals | 03 Parish Church Stone |
| 06 German Romantic - 1890 - Three manuals | 33 Neo-Gothic Town Church |
| 07 Italian Renaissance - 1600 - One manual | 11 Southern Single-Nave Church |
| 08 Iberian Baroque - 1750 - Two manuals | 37 Iberian Cathedral with Nave Choir |
| 09 English Romantic - 1900 - Three manuals | 07 English Abbey Church |
| 10 French Neoclassical - 1960 - Three manuals | 04 Romanesque Abbey |

The eight composition demos use `13 Gothic Collegiate Church`.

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

Since the December 2026 revision (below), each template has eight T30 targets and a mid-frequency C80 target, and `python test_zones.py --measure` checks them. T30 is measured on the rendered late field: octave-band Schroeder curve, slope from −5 to −35 dB, extrapolated to 60 dB. C80 is the mean of the 500 Hz and 1 kHz bands at the standard listener, summed over the cases of the template. The full response of the first case (direct sound, reflections and late field) gives the last three columns.

| Preset | Target T30, 63 Hz – 8 kHz (s) | Late T30 rendered (s) | C80 target / rendered (dB) | Full response: T30 mid, EDT mid (s), C80 mid (dB) |
|---|---|---|---:|---|
| 01 Intimate Chapel | 1.61 1.67 1.62 1.49 1.41 1.22 1.01 0.70 | 1.61 1.67 1.62 1.49 1.41 1.23 0.96 0.72 | +1.0 / +1.0 | 1.45, 1.45, +1.2 |
| 02 Parish Church Occupied | 2.36 2.39 2.39 2.32 2.18 1.86 1.43 0.86 | 2.36 2.39 2.39 2.32 2.18 1.88 1.37 0.89 | −1.5 / −1.5 | 2.25, 2.19, −1.5 |
| 03 Parish Church Stone | 3.51 3.61 3.49 3.16 2.94 2.47 1.84 1.01 | 3.51 3.61 3.49 3.16 2.94 2.50 1.85 1.02 | −3.5 / −3.5 | 3.05, 2.97, −3.4 |
| 04 Romanesque Abbey | 5.41 5.55 5.31 4.75 4.35 3.54 2.43 1.18 | 5.42 5.55 5.31 4.75 4.35 3.36 2.39 1.32 | −6.0 / −6.0 | 4.55, 4.39, −6.0 |
| 05 Gothic Cathedral Occupied | 6.31 6.36 6.22 5.87 5.33 4.24 2.73 1.23 | 6.31 6.36 6.22 5.87 5.34 3.91 2.62 1.29 | −7.5 / −7.5 | 5.61, 5.41, −7.3 |
| 06 Gothic Cathedral Empty | 9.23 9.41 8.84 7.72 6.88 5.30 3.21 1.34 | 9.23 9.41 8.84 7.72 6.89 4.98 3.35 1.51 | −9.0 / −9.0 | 7.31, 7.10, −8.7 |
| 07 Bath Abbey Inspired | 5.34 5.48 5.25 4.69 4.31 3.50 2.41 1.17 | 5.34 5.48 5.25 4.69 4.31 3.34 2.37 1.31 | −6.0 / −6.0 | 4.50, 4.32, −5.8 |
| 08 St Pauls Inspired | 11.40 9.80 11.00 11.00 9.60 7.20 4.10 1.90 | 11.40 9.80 11.00 11.00 9.63 6.96 3.92 1.93 | −11.0 / −11.0 | 10.32, 10.10, −11.0 |
| 09 Lutheran Gallery Church | 2.10 2.21 2.35 2.43 2.27 1.98 1.48 0.85 | 2.10 2.21 2.35 2.43 2.27 1.99 1.48 0.88 | −2.0 / −2.0 | 2.35, 2.28, −1.8 |
| 10 Timber-Roofed Village Church | 1.63 1.72 1.84 1.90 1.80 1.58 1.22 0.74 | 1.63 1.72 1.84 1.90 1.80 1.59 1.16 0.77 | −0.5 / −0.5 | 1.85, 1.82, −0.3 |
| 11 Southern Single-Nave Church | 4.32 4.44 4.27 3.84 3.56 2.94 2.11 1.09 | 4.32 4.44 4.27 3.84 3.56 3.00 2.25 1.17 | −4.5 / −4.5 | 3.70, 3.58, −4.6 |
| 12 Baroque Abbey Church | 3.90 4.10 4.32 4.37 4.03 3.36 2.27 1.10 | 3.90 4.10 4.32 4.37 4.03 3.16 2.27 1.23 | −5.5 / −5.5 | 4.20, 4.01, −5.3 |
| 13 Gothic Collegiate Church | 6.20 6.36 6.06 5.39 4.91 3.94 2.62 1.22 | 6.20 6.36 6.06 5.39 4.91 3.76 2.82 1.24 | −7.0 / −7.0 | 5.15, 4.94, −6.6 |

Up to 1 kHz the rendered T30 is within 0.3 % of its target. At 2, 4 and 8 kHz the error reaches 13 %: the eight band filters of the FDN overlap, so the slower decay of a band leaks into the band above it. `room_metrics.fit_decay` therefore searches the nominal 2, 4 and 8 kHz decays together (see its docstring), and the test accepts 15 % above 1 kHz. These figures validate the decay and clarity of the synthetic response, not perceptual realism or a replica of the named buildings. Listen and adjust the wet and output gains to taste.

## Decay and clarity revision (December 2026)

### Why

Until then, the templates had nominal FDN decays chosen by hand and broadband C80 targets. Measured as church surveys measure it (mean of 500 Hz and 1 kHz), their C80 was 2 to 6 dB lower than the target: −9.0 dB for `05 Gothic Cathedral Occupied` (target −4), −13.0 dB for `08 St Pauls Inspired` (target −7), −1.0 dB for `01 Intimate Chapel` (target +3). The broadband value is dominated by the high bands, where the direct sound is strong and the decay short. The high bands of the large rooms also decayed more slowly than in measured churches, where air absorbs the 4 and 8 kHz bands.

### Research basis

- St Paul's Cathedral, nave, empty (Foteinou, Stevens and Murphy, *Revisiting the Acoustics of St Paul's Cathedral, London*, Acoustics 7(3) 49, 2025: https://www.mdpi.com/2624-599X/7/3/49). T30 per octave, 63 Hz to 8 kHz: 1984 measurement 11.4, 10.7, 11.4, 11.2, 9.8, 7.1, 3.8, 1.4 s; 2022 measurement (125 Hz to 8 kHz) 8.9, 10.5, 10.7, 9.3, 7.2, 4.4, 2.4 s. Volume 152 000 m³.
- Notre-Dame de Paris (Katz and Weber, Acoustics 2(4) 44, 2020: https://www.mdpi.com/2624-599X/2/4/44). Literature values that match the 2015 measurement, 125 Hz to 4 kHz: 8.5, 8.0, 7.5, 6.0, 4.5, 2.7 s (Hamayon) and 8.5, 8.2, 6.5, 6.2, 4.7, 2.5 s (Mercier). T20 fell by 8 % from 1987 to 2015.
- Murcia cathedral, about 50 000 m³, occupied: T30 from about 4.5 s at 125 Hz to 2.3 s at 4 kHz; mid C80 about −3.8 dB. York, Salisbury, Canterbury and Durham cathedrals: 5.5 s at mid and high frequencies, up to 8 s at low frequencies. Both are quoted by Duran, Chambers and Kanellopoulos, *An Archaeoacoustics Analysis of Cistercian Architecture: The Case of the Beaulieu Abbey*, Acoustics 3(2) 18, 2021: https://www.mdpi.com/2624-599X/3/2/18. The same paper gives mid T30 for Cistercian abbey churches of 3 400 to 15 000 m³ between about 3.1 and 8 s; these table values were read only through a summary.
- Alberdi et al. 2024 (see below): mean T30 and C80 of 66 empty Baroque churches by plan. Single nave 2.81 s and −3.70 dB; Greek cross 3.79 s and −4.83 dB; central 4.10 s and −3.85 dB; Latin cross 4.39 s and −7.69 dB; basilica 5.17 s and −7.73 dB. Values are averaged over frequency (ISO 3382-1).
- San Petronio, Bologna, 170 000 m³: 10.6 s and C80 −11.3 dB (Di Loreto et al. 2025, see below).
- Bath Abbey, 23 220 m³: 4.5 s mid unoccupied, 3.9 s calculated occupied (Barron, Institute of Acoustics). Occupancy shortened St Paul's from about 11 s to 7.8 s at 500 Hz.
- ISO 9613-1, atmospheric absorption: at 20 °C and 50 % relative humidity, 2.7, 4.7, 9.9, 29.7 and 105 dB/km at 500 Hz, 1, 2, 4 and 8 kHz. Without surface absorption, a room could not decay more slowly than 17.7 s at 2 kHz, 5.9 s at 4 kHz and 1.7 s at 8 kHz.

The pages of Carvalho (University of Porto), the Institute of Acoustics, Academia and Acta Acustica refused automated reading, so their tables were not used. A search result quotes Carvalho's regression for 41 Portuguese churches as C80 = 2.876 − 5.572 ln(RT); it could not be checked against the paper.

### Decay targets

The mid T30 (500 Hz and 1 kHz) of each template stays as before, except two rooms:

- `05 Gothic Cathedral Occupied`: 6.85 s → 5.6 s. Murcia measures 4.3 to 4.5 s occupied, and occupancy shortens a Notre-Dame-like 6.5 to 7.5 s by 15 to 25 %.
- `06 Gothic Cathedral Empty`: 8.2 s → 7.3 s, the Notre-Dame values plus the 8 % measured before 1987–2015 changes.

The eight targets combine a surface decay, shaped by the construction, with air absorption: 1/T = 1/T_surface + 1/T_air (Sabine, T_air = 0.161 / 4m). Three shapes, relative to the mid surface decay from 63 Hz to 8 kHz:

| Shape | Ratios | Templates | Basis |
|---|---|---|---|
| stone | 1.08 1.12 1.10 1.02 0.98 0.88 0.82 0.80 | 01, 03, 04, 06, 07, 11, 13 | Longer bass under stone vaults: Notre-Dame (8.5 s at 125 Hz for 6.75 s mid), English cathedrals. |
| occupied | 1.00 1.02 1.03 1.02 0.98 0.88 0.80 0.75 | 02, 05 | Seated congregation and pews: flat bass, more high-frequency absorption (Murcia). |
| timber | 0.85 0.90 0.97 1.02 0.98 0.90 0.80 0.70 | 09, 10, 12 | Timber roofs, wooden galleries and plaster on lath absorb the low bands. |

With this model, the Notre-Dame stone shape at 6.75 s mid gives 8.6, 8.1, 7.1, 6.4, 5.0, 3.1 s from 125 Hz to 4 kHz, against 8.5, 8.0, 7.5, 6.0, 4.5, 2.7 s measured. `08 St Pauls Inspired` keeps the measured values instead: the mean of the 1984 and 2022 T30 per band, 63 Hz from 1984 (10.3 s mid). The largest change is the rendered 8 kHz decay of the large rooms (04 to 08, 12, 13): 1.2 to 1.5 s, 1.9 s for St Paul's, instead of 2.1 to 3.3 s.

### Clarity targets

A least-squares fit of the seven church values above (Alberdi's five plans, San Petronio, Murcia) gives C80 = 3.38 − 6.20 ln(T30) (r = −0.88). It agrees within 1 dB with the regression quoted for Carvalho's Portuguese churches between 1.5 and 10 s. Each template's target is this fit at its mid T30, rounded to 0.5 dB:

| Preset | Mid T30 (s) | C80 target before (broadband) | C80 target now (500 Hz – 1 kHz) | Mid C80 rendered before |
|---|---:|---:|---:|---:|
| 01 Intimate Chapel | 1.45 | +3 | +1.0 | −1.0 |
| 02 Parish Church Occupied | 2.25 | +1 | −1.5 | −3.1 |
| 03 Parish Church Stone | 3.05 | −1 | −3.5 | −4.8 |
| 04 Romanesque Abbey | 4.55 | −3 | −6.0 | −7.2 |
| 05 Gothic Cathedral Occupied | 5.6 (6.85) | −4 | −7.5 | −9.0 |
| 06 Gothic Cathedral Empty | 7.3 (8.2) | −6 | −9.0 | −11.2 |
| 07 Bath Abbey Inspired | 4.5 | −3 | −6.0 | −7.3 |
| 08 St Pauls Inspired | 10.3 (10.1) | −7 | −11.0 | −13.0 |
| 09 Lutheran Gallery Church | 2.35 | +1 | −2.0 | −2.7 |
| 10 Timber-Roofed Village Church | 1.85 | +2 | −0.5 | −1.8 |
| 11 Southern Single-Nave Church | 3.7 | −2 | −4.5 | −6.1 |
| 12 Baroque Abbey Church | 4.2 | −3 | −5.5 | −7.2 |
| 13 Gothic Collegiate Church | 5.15 | −4 | −7.0 | −8.1 |

"Mid C80 rendered before" is the first case of the previous template. Every template is now 0.7 to 2.2 dB clearer at mid frequencies: the late gain is lower. The C80 floor described for 0.3.4 no longer limits any template, because the mid-frequency targets need less late energy than the broadband ones did.

The fit uses room averages; C80 varies with distance and these sources give no single-position values. Five of the seven points come from Baroque churches, and Murcia is occupied while the others are empty. The 01 target extrapolates the fit below the smallest measured church.

### Example organs

`reassign_rooms.py` rewrote the acoustics of the 50 example organs from the new templates (room, decays and C80 late gain) and `export_compositions.py` the eight demos, then `recalibrate_examples.py` set every late gain on its room's C80 target; stops, voices and compasses are unchanged.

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

| Preset | Room (m) | Volume (m³) | Mid RT60 (s) | Target C80 in 0.3.4 (dB, broadband) | Design basis |
|---|---|---:|---:|---:|---|
| 09 Lutheran Gallery Church | 13 × 30 × 12 | 4 680 | 2.35 | +1 | Wooden galleries and a flat timber ceiling: more absorption on the walls and ceiling, a flat bass (no rise below 250 Hz), clear speech. |
| 10 Timber-Roofed Village Church | 10 × 24 × 9 | 2 160 | 1.85 | +2 | Stone walls under an open timber roof. The roof absorbs the low bands. Between the chamber and the parish church. |
| 11 Southern Single-Nave Church | 13 × 32 × 15 | 6 240 | 3.70 | −2 | Wide stone-vaulted single nave of the Midi, with few soft surfaces. Longer than the Baroque single-nave mean (2.81 s) because of the stone vault. |
| 12 Baroque Abbey Church | 18 × 48 × 19 | 16 400 | 4.20 | −3 | Plastered Latin-cross church, after the 4.39 s mean of Alberdi et al. Plaster on lath lowers the 63 Hz band below the mid bands. |
| 13 Gothic Collegiate Church | 20 × 56 × 22 | 24 600 | 5.15 | −4 | Large Gothic town or collegiate church, stone vaults over a seated nave. Between the Romanesque abbey and the occupied cathedral. |

The C80 targets followed the existing broadband scale. For a room, the diffuse late field set a floor on broadband C80: with VibeVerb's direct and early sound, about −5.2 dB for 12 at the maximum late gain of 4 since the all-pass diffusers were added (−3.6 dB before). Its target stayed −3 dB, the target of 04, whose decay is similar. The December 2026 revision replaced these targets with mid-frequency ones (see [Decay and clarity revision](#decay-and-clarity-revision-december-2026)); 12 now aims at −5.5 dB.

`06 Gothic Cathedral Empty` was lowered from a 9.40 s to an 8.20 s mid RT60 (7.3 s since December 2026), closer to the Notre-Dame values above (whose 2015 measurement was made with furniture in place) and still longer than `05 Gothic Cathedral Occupied`. Only organ 06 uses it.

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
