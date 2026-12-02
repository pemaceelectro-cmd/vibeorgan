# Organ Studio v30 — targeted Vox humana audit

## Scope

Rebuilt the Vox humana 8' neutral factory rank and both tonal variants. The corresponding independent voice/stop files and exactly two autonomous organ files (Sézanne, Lyon Ahrend) change. All other 235 example and acoustic-preset documents are byte-identical to v29 (243 total: 31 neutral voices, 44 neutral stops, 150 tonal files, 10 organs, 8 acoustic templates). Only Vox humana changes in the internal factory records. The organ compositions, stops' nominal ratios, acoustics, layouts, and DSP kernels remain unchanged. No document format changes. Reed lengthRatio range is extended down to 0.01; compact delay storage remains determined by the actual delay. The original factory bank and validation rows for this rank are an offline calibration reference, not a runtime dependency.

## Numerical validation

336 independent note measurements (112 per bank), seed 20261213. Max pitch errors: neutral 0.3359, Classical 0.3357, Romantic 0.3359 cents. Max adjacent RMS differences: 0.0684, 0.4803, 0.4164 dB respectively. Max common-harmonic differences (analysis floor -45 dB): 3.5920, 3.6026, 3.4915 dB. All notes pass the +/-2 cent, 0.5 dB, 8 dB and audibility thresholds. The original H5-at-every-pitch test is replaced by tests of the measured travelling spectral envelope at three pitches. Separate checks confirm embedded banks and the corrected equivalent bore over MIDI 36–88. See `vox_humana_validation.json` for per-note results.

The full GUI regression runner passed 21 suites, including the new targeted rank test, 75 stop sections, 62 division/side previews, all 10 documented instruments in full divisions, and the 78 compact/full buffer comparisons. Test results are in TEST_RESULTS.txt. The new report is based on actual rendered signals; no actual sound-card or listening test was performed. The prior full-bank reports are retained for unchanged ranks, with revised per-rank seed metadata for the updated rank.

## Remaining limitations

The upper-harmonic formant in the deep bass cannot be independently controlled beyond H8 in the existing model; the new equivalent geometry helps but does not guarantee a prominent measured peak there. The geometry is reduced-order and is not an exact recreation of any individual historical stop. No automatic tremulant was added. See VOX_HUMANA_RESEARCH.md for references and full caveats.
