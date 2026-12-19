# Vox humana: research and modelling choices (v30)

## Sources and interpretation

* Colin Pykett, *The Vox Humana stop on the Gabler organ at Weingarten Abbey*, revised 2019: https://colinpykett.org.uk/weingarten-vox-humana.htm . The measured prominent formant varies roughly from 1.8 to 4.4 kHz over the reported compass; the harmonic number of the formant decreases as pitch increases. This is a useful acoustic principle, not a universal tonal specification.
* Aumüller, *Vox Humana Forms: Comparison of Two Historical Sound Concepts* (2020): https://www.voxhumanajournal.com/aumueller2020.html . Short cylindrical/conical resonators and different closures lead to different vowel-like colours. The historical examples are not all alike.
* Colin Pykett, *The Tonal Structure of Organ Reed Stops*: https://colinpykett.org.uk/reedpipetones.htm . Short resonators emphasize upper partials, with variable prominence.
* Encyclopedia of Organ Stops, *Vox Humana*: https://www.organstops.com/v/Vox_Humana.html . The French classical registration pairs this reed with Bourdon 8', often a flute/prestant 4', and a soft tremulant.

## Implementation

The former rank used a constant length ratio of 0.36 and an envelope dominated by H3/H5. This did not represent the slower movement of an acoustic formant in absolute frequency. `vox_humana_profile.py` defines an engineering target `F = clamp(1800*(f/139)^0.44, 1250, 5500)` Hz. This is an inspired approximation of the reported *trend*, not a fit to measurements at Sézanne or Lyon. An equivalent cylindrical quarter-wave length (including an approximate end correction) is derived from `c/(4*F)`. Lowering the reed ratio bound to 0.01 avoids excessive lengths at normal bass pitches. The nominal equivalent bore is about 6.64 cm at MIDI 36, 4.89 cm at 48, 2.87 cm at 69 and 2.12 cm at 81. These are **equivalent acoustic lengths**, not dimensional measurements of the pipes. At extremely high MIDI notes, the geometry is smoothly blended back toward the validated original controls from MIDI 88 to 110; at the lowest non-organ extension the length-ratio minimum may also constrain the model.

The reed remains a beating mechanical oscillator. The rest opening is reduced and the direct contribution increased to maintain enough upper-partial energy in the source after shortening the resonator. A frequency-dependent target includes a spectral trough preceding the broad formant. The bounded H2–H8 trims are fitted to actual generated spectra, slope-limited across keys and faded near Nyquist. Gain is normalized by measured RMS and pitch is checked independently. The Classical variation emphasizes the formant more strongly; the Romantic variant attenuates its upper range slightly. These are editorial variants, not a universal difference between historical builders. No artificial voice oscillator, vocal sample, tremulant or formant pitch correction is inserted.

## Limitations

The effective resonator is not a full geometric model of a capped, perforated or multi-conical resonator. The existing per-harmonic equalizer ends at H8. In the lower compass the desired formant may lie much higher (e.g. H20 at MIDI 36); measured energy there remains weak despite the corrected equivalent bore. A separate adjustable broadband resonator or a richer reed excitation model would be needed for more complete bass reproduction. These banks should therefore be treated as improved approximations, not measured historical replicas. Tremulant and expressive enclosure remain outside this change. No subjective listening comparison with the historical instruments was performed.

## Update: fixed-frequency formant and gentle tremulant

The limitation above (no formant energy above H8 in the bass) is addressed by an optional fixed-frequency formant in the voice `character` object, together with a reduced tremulant response (`wind_sensitivity` 0.6). The H2-H8 trims are re-solved so that their compiled response is unchanged. See `PIPE_CHARACTER.md` for the sources, the measurements and the style variants.

## Update: richer reed, vowel formant and faster speech

The reed source, a first (vowel) formant in the trims and the wind attack were revised in December 2026. See `VOX_HUMANA_VOICING.md` (French).
