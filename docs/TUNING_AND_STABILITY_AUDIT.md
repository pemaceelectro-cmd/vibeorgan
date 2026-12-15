# Reference pitch, temperament and compound-stop audit

## Implementation

Native plugin: the **Tuning** tab selects A4 from 392 to 470 Hz in 0.1 Hz steps and one of eleven temperaments: Equal, quarter-, fifth- and sixth-comma meantone, Werckmeister III, Vallotti, Pythagorean, Kirnberger III, Kellner, Young II and Lehman Bach (the first four only before 0.4.3). The list is `organ::temperamentNames` in `PitchResampler.h`, shared by the plug-in, Studio and VPO. Changes are applied only after the pipes and conversion tails have released; the parameters are not automatable. Host state saves the two settings. The instrument JSON remains a calibrated A440 source; settings are not embedded in that file. Previous host-state compatibility is not validated. Studio's Organ Editor has session-only Preview tuning; MIDI Offline has tuning settings in its Audio page, saved in the MIDI project. Voice calibration stays A440.

The native engine and Python paths use a 64-tap, 1024-phase Blackman-windowed sinc. Each key class advances its own physical source clock; the eight zone histories retain spatial separation. Equal temperament needs only one source clock. A440 Equal completely bypasses the tuning converter. The room and shared late FDN remain at 48 kHz. The ratio applies to the played key, not individual mixture ranks, preserving harmonic intervals and celeste beating ratios. The fixed 0.88-Nyquist cutoff protects the full supported ratio range. The conversion adds about 32 source samples of latency (under 1 ms); this variable delay is not reported separately to the host. Attacks/releases and formants are also scaled. Tremulant speed is kept in real time. No explicit SIMD or new external dependencies. The native source groups are reserved at load; no allocation in the conversion loop. Empty buses advance their clock without performing a convolution.

## Historical check

The published dispositions for the eight Silbermann organs, the French inventories and the Chester parish specification were checked against catalogue recipes. No additional missing speaking mutation or mixture controls were identified. The Harlton example intentionally represents the older four-stop instrument rather than the 2009 reconstruction, which has a different disposition. Do not mix the two dates. The existing generic mixtures remain approximations when rank tables are unavailable. Historical compasses, borrowed ranks and split stops retain previous modelling limitations.

Houdan: the restoration inventory (printed pp. 65–66) gives the actual break tables: https://inventaire-des-orgues.fr/media/78/FR-78310-HOUDA-SSJRCE1-T/fichiers/FR-78310-HOUDA-SSJRCE1-T.pdf . The Great Fourniture IV and Positive Plein-Jeu V now follow these documented pitches and breaks. The latter is a single control combining Fourniture III and Cymbale II, including the two unison 1/3-foot ranks at low C. The editor and native parser now support chromatic section boundaries, including F; octave and half-octave grids remain available. No invented stop was added. Existing source links for the other instruments are in CATALOGUE_30.md. Examples of documented reference pitch: Rivesaltes A415, Vimoutiers A435, Saint-Chinian A396 (its three-pure-third temperament is not identical to the supplied quarter-comma preset). Settings are selectable by the user, not automatically imposed.

## Validation

- Catalogue: 30 organs, 664 stop controls, 40,009 pipe assignments, 4,575 distinct calibrated configurations. Previous matching measurements retained; one new configuration measured. Maximum absolute reference error 0.6892944 cent, no new offset corrections. All 30 documents loaded and matched the measurement report.
- Native synthetic conversion: 240 cases (5 reference pitches x 4 temperaments x 12 key classes), maximum added error 0.00003251 cent before idle-bus optimization. Native physical probe: 40 measurements (Montre and Trompette, four notes, five tuning settings) after idle-bus optimization, worst absolute error 0.117384 cent. These are sample tests, not exhaustive native measurements of every pipe.
- Python: 240 converter cases and partition tests; six actual Montre preview/offline measurements, worst absolute error 0.01241 cent. Release and finite output checks passed. Five existing offline tests passed before preview integration. Mutation regression: 488 identical-frequency bank rows, three extension rows, 36 measured pitches, 1,518 compound rank assignments, complete compasses.
- Native tuned render partition invariance at 44.1/48/88.2/96/176.4/192 kHz (before silent-bus shortcut). Console geometry: 64 combinations/orders, 161 pages, 165,120 keyboard layouts, 520 division configurations. Native test bank compiled using the existing independent Python reference compiler, not the native JSON loader. No iPlug2 SDK or nlohmann/json header installed; full plugin build, native JSON parser integration, real hardware/DAW and host-state testing remain open.

## Performance

AMD EPYC 9V74 virtualized Linux, single audio thread, C++17 -O3, compiler auto-vectorization disabled. 48 kHz, 256 frames, 5.333 ms deadline, FDN enabled, all stops active, chromatic notes on each division, 15 warmup + 40 timed blocks. Median milliseconds (one run, virtualization introduces jitter):

| Instrument | Active pipes | A440 Equal | A415 Equal | A440 meantone | A465 meantone |
|---|---:|---:|---:|---:|---:|
| Reinhardtsgrimma | 23 | .615 | .629 | .725 | .745 |
| Reinhardtsgrimma | 69 | 1.530 | 1.532 | 1.811 | 1.988 |
| Reinhardtsgrimma | 138 | 3.131 | 2.996 | 3.395 | 3.792 |
| Rouen | 44 | 2.007 | 1.847 | 2.095 | 2.171 |
| Rouen | 132 | 5.569 | 5.256 | 5.845 | 6.082 |
| Rouen | 264 | 11.918 | 11.111 | 11.766 | 12.823 |

Release, deferred tuning, reset and finite-output checks passed in these 24 benchmark cases. Some p95 times exceed the deadline even when the median does not; the virtual machine is not a real-time test. The largest Rouen registrations exceed the budget even in the original path. This patch does not add multithreading or sacrifice voicing/oversampling accuracy. A longer full-polyphony audit on the target machine is required.

## Reproduction

`python -m unittest discover -s tests -p test_pitch_resampler.py` from `python/`, with dependencies installed. `test_catalogue.py` and `test_mutations.py` verify catalogue coverage. `VibeOrganPlugins/tests/pitch_resampler_test.cpp` builds independently of the plugin SDK. For engine-only benchmarks, use `python/tests/reference_compile_organ.py` to compile the native bank, then compile `VibeOrganPlugins/src/OrganEngine.cpp`, `VibeOrganPlugins/src/OrganEngineControls.cpp`, `VibeOrganPlugins/src/OrganEngineRender.cpp` and `VibeOrganPlugins/tests/tuning_engine_test.cpp` with C++17, `-pthread` and `-Icpp/src`. Pass the native bank file as the sole argument. The `render_tile_test` CMake target exercises both tuning modes; define `TILE_TEST_BANK` when using a reference bank instead of the native JSON compiler.
