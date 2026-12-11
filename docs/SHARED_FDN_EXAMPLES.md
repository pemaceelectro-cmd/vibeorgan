# Shared FDN — recalibration of supplied examples

This is the first calibration, kept as a record. The targets are now mid-frequency C80 values (500 Hz and 1 kHz); see `REVERB_RESEARCH.md`, section "Decay and clarity revision (December 2026)".

All ten instruments and eight church templates already had one common room in the version 6 schema. The old late_gain=0.35 was uniform. The new offline calibration selects a fixed room late_gain based on broadband synthetic C80 (energy before/after 80 ms relative to first direct arrival, summed over separately excited equal-energy zones). Design targets range from +3 dB for the chapel to -7 dB for the St Paul's-inspired room; they are illustrative, not measurements or architectural replicas. RT60, geometry, wet, output gain, zone gain, registration and pipe parameters are unchanged. No division-count normalization is used: coherent sources can still add coherently. C80 does not guarantee peak headroom or perceptual realism. The calibration uses a shifted unit impulse response of the modulated late network as an approximation; direct runtime measurements on Harlton and Paris agreed within 0.00001 dB. The generator scripts apply the same calibration on regeneration. No DSP changes, and no additional runtime cost.

Results (target C80 dB, old C80 dB, new C80 dB, late_gain linear):

```
01 Harlton - Bishop and Starr 1869.organ.json 3.0000 13.4725 3.0000 3.3922
02 Le Havre - Sacre Coeur.organ.json -1.0000 5.8422 -1.0000 1.5337
03 Moulins - Notre Dame choir.organ.json -1.0000 6.2846 -1.0000 1.4875
04 Porto Vecchio - Saint Jean Baptiste.organ.json -1.0000 5.8128 -1.0000 1.4514
05 Lyon - Sacre Coeur.organ.json 1.0000 7.4999 1.0000 1.1682
06 Paris - Notre Dame choir.organ.json -6.0000 -3.7024 -6.0000 0.5775
07 Sezanne - Saint Denis.organ.json -3.0000 2.5340 -3.0000 1.2973
08 Chester - St Werburgh.organ.json -1.0000 5.0055 -1.0000 1.3675
09 Lyon - Ahrend classical choir.organ.json -3.0000 2.7594 -3.0000 1.2915
10 Caen - Abbaye aux Dames romantic.organ.json -3.0000 2.5331 -3.0000 1.3102
01 Intimate Chapel.organ.json 3.0000 13.5304 3.0000 2.7423
02 Parish Church Occupied.organ.json 1.0000 6.8978 1.0000 1.1266
03 Parish Church Stone.organ.json -1.0000 5.8128 -1.0000 1.4514
04 Romanesque Abbey.organ.json -3.0000 2.5152 -3.0000 1.2981
05 Gothic Cathedral Occupied.organ.json -4.0000 -2.4939 -4.0000 0.4795
06 Gothic Cathedral Empty.organ.json -6.0000 -3.3020 -6.0000 0.6037
07 Bath Abbey Inspired.organ.json -3.0000 1.5236 -3.0000 1.1742
08 St Pauls Inspired.organ.json -7.0000 -4.3814 -7.0000 0.6625

```

Validation: all 18 documents decoded; semantic comparison to previous archive confirms only late_gain changed. Python shared FDN regression passed (superposition, block invariance, release). Native Windows/iPlug2 and subjective listening not verified.
