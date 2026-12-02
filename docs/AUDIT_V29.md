# Organ Studio v29 — source depth audit

## Findings and changes

The existing DSP/GUI Y coordinate conversion is consistent: positive Y goes from the rear wall behind the main case toward the default listener. The original generated pedal depth (23% of church depth) put the pedal well in front of Great (12%), and Positive (26%) was forward but often far too far forward. Church size incorrectly scaled the case itself. `organ_layout.py` now defines physical metre offsets, with bounded lateral spacing and reduced longitudinal offsets only for very small rooms. `instrument_placement.py` owns example-specific decisions, separate from the stop dispositions and DSP. `export_organs.py` delegates placement to that module. The standard template retains 6 zones; Classical adds the dorsal Positive (8 zones). The GUI uses local wall labels and groups exactly overlapping markers, while individual source editing remains unchanged. See LAYOUT_RESEARCH.md for references and documented vs inferred placement.

## Validation

- Full `xvfb-run -a python -u run_regression.py --gui`: exit 0, 20 suites passed. The added placement suite tested 8 templates, 10 examples, and all 62 source-to-microphone direct flight times. Its GUI extension was also run separately after the grouped-marker change; passed.
- 62 manual/pedal previews, 93 full-division renders, 10 portable examples and 384 standard C/C-sharp routes verified. Highest measured full-division peak 0.363911 (Paris choir organ); no numerical clipping.
- Compared all 250 JSON/voice files with v28. 232 are byte-identical; the 18 rewritten documents are structurally identical outside `acoustics.zones`. Thus the room decay targets, materials, listener, wet, stop definitions, registration and compasses remain unchanged. The DSP kernels, tuning algorithms and voice banks are unchanged. No format version bump or migration.
- Regression log includes a 256-sample all-division diagnostic with P95 6.86 ms (5.33 ms budget). This is not a real-time guarantee; the 1024-sample Full Great diagnostic had P95 9.36 ms versus 21.33 ms budget.

## Limitations

Positions are estimated half-division source centroids, not measured locations; relative layout alone is documented for some instruments. Pedal borrowing remains approximated through co-located logical zones at Le Havre and Lyon Sacré-Cœur (Lyon manual attribution inferred), or a manual midpoint at Caen. Chester's Choir is correctly remote as a division; its main-case Tromba exception is not routed individually. The local rectangular room does not model actual side-wall building orientation or enclosure. Close markers may crowd the full-room plan of large churches. No hardware audition, acoustic site survey, exhaustive retuning, or new RT60 measurement campaign was conducted. Existing custom organ files are not changed automatically.
