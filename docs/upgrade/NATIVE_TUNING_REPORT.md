# Native physical tuning audit — 48 kHz, nominal wind, A440 equal temperament

## Scope and method

Scanned 11,735 unique combinations of physical model, nominal frequency and complete parameter row across factory presets, 93 standalone `.voice.organ` documents and nested banks in the shipped stop/organ/example JSON documents. Identical physical rows were measured once. The existing independent autocorrelation/spectral pitch estimator did not receive the nominal target. First pass: seed 1729, at least 0.55 s (30 cycles) settling, at least 0.25 s (12 cycles) observation. The 103 unresolved/out-of-tolerance rows were independently rechecked using seeds 42 and 7391, at least 1 s (64 cycles) settling, and two independent 0.4 s (20 cycles) windows per seed. Results are in `native-tuning.csv` and `native-tuning-recheck.csv`.

The organ audit separately resolved every reachable rank/key in all 48 documents under `examples/organs`, regardless of initial registration state, including compass, section, gain, footage, and intentional detune. Silent and frequency-guarded pipes were excluded. It found 47,932 physical assignments, corresponding to 5,282 distinct playable configurations (5,101 nominal + 181 intentionally detuned; 4,014 Flue and 1,268 Reed). Identical configurations reuse the nominal scan when valid. Each was also independently rendered using seed 42, sustained settling, and two measurement windows, producing `organ-tuning-independent.csv`. Intentional detune was included in the target frequency and was not classified as a pitch error.

## Results

| Scope | Cases | Within 1 cent | Max absolute measured error |
|---|---:|---:|---:|
| Complete bank scan | 11,735 | 11,632 | 2,181.884 cents (suspected wrong mode on extreme notes, not a reliable fundamental estimate) |
| Bank scan, Flue | 8,422 | 8,319 | see CSV |
| Bank scan, Reed | 3,313 | 3,313 | see CSV |
| Actual playable organ configurations, first pass | 5,282 | 5,282 | 0.901751 cents |
| Actual playable organ configurations, independent sustained pass | 5,282 | 5,282 | 0.707676 cents |
| Intentional detune configurations, first pass | 181 | 181 | 0.272611 cents |
| Intentional detune configurations, independent pass | 181 | 181 | 0.275347 cents |

Absolute median/P95/P99 for playable configurations: 0.0442/0.1709/0.2880 cents first pass; 0.0494/0.1778/0.2997 cents independent pass. The 103 bank exceptions all belong to Flue models, and none became a verified pass in the longer two-seed recheck; three had at least one unresolved independent measurement. Some extreme high notes have substantial confirmed errors (largest finite absolute recheck error 235.0694 cents). They are outside the actual playable configurations of the shipped organs, though they can be reached by editing voice banks or extending an instrument. See the CSV files for exact register, MIDI key, target and signed error. Examples include HarmonicFlute4 [Romantic], Rohrflute4 [Classical], Gambe4 [Romantic], Chamber Stopped Flute 4 and Chamber Wood Principal. Some exceptions also occur at low MIDI indices with high footage multipliers. No bank has been silently retuned or removed: the requested task was verification, and extreme physical/estimator limits require careful correction and separate validation.

These are measured steady-state nominal results, not a mathematical guarantee for arbitrary wind settings, arbitrary user-edited banks, additional compass extensions, all noise seeds, or every host sample rate. The native pitch-resampler regression covers the supported tuning ratios separately; dynamic pressure intentionally changes pitch. The native MIDI integration test also validates a rendered note at A415. Physical models and presets are unchanged from the measured code.

## Reproduction

Build the native library first. From the project root:

```
python python/audit_native_tuning.py --workers 4
python python/recheck_native_tuning.py
python python/audit_organ_tuning.py
python python/verify_organ_tuning.py
```

The bank scan deduplicates by type, exact double frequency and parameter row. The organ CSV includes occurrence counts and first source path for each configuration. No external audio recordings were involved.
