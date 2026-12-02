# Organ Studio v25 audit — documented stop dispositions

## Scope
Replaced the eight generic complete-instrument examples with named, published stop dispositions. The data manifest `documented_organs.py` separates source metadata and exact speaking-stop names from synthesis-model mappings. `export_organs.py` now builds all examples from that manifest, creates only the necessary paired acoustic zones, sets published manual/pedal compasses, and removes only known superseded generated examples. All organ documents remain standalone. The 31 independent voice banks, 44 generic stops, eight acoustic templates, DSP, tuning algorithms and UI are unchanged from v24. No migration or additional legacy schema support was introduced. The existing v5 organ schema suffices.

## Findings and changes
- Previous complete instruments were generic historical-style compositions, not transcriptions of real stoplists. Replaced with eight sourced dispositions (167 speaking controls, 24 divisions).
- Rank counts and documented pitches are retained, including the two different Chester mixtures. Unpublished mixture breaks are reconstructed, not attributed to the actual organ. Paris Fourniture II and Cymbale IV are new embedded generic recipes.
- Celeste ranks are independent of their companions, with a conventional tenor-C start and +5 cent offset where unspecified. No additional celestial reference ranks invented.
- Chester harmonic bass is simulated by a resultant, not an independent 32-foot pipe. Borrowed controls are independent copies. Harlton's permanently coupled pedal is not separately simulated.
- Acoustic layouts, tonal parameters, pitch standard and gains remain model choices. See ORGAN_RESEARCH.md for all source URLs and per-stop mappings.

## Verification
The 14 existing suites passed under Xvfb; the new dedicated disposition test passed separately (167 controls and 10,611 playable rank/key assignments). It checks counts, names, compasses, nominal single-rank footage, compound rank counts, treble and celeste behaviour, and Chester's documented starting intervals. The complete runner now includes this test. All eight instruments also passed a separate full-division render on three notes per division (72 cases); maximum recorded preclip peak 0.440836. See TEST_RESULTS.txt. No new exhaustive tuning, real soundcard, polyphonic stress test or listening/recording comparison was done. A documentary match does not imply a measured tonal replica.
