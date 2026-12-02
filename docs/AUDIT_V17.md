# v17 audit — pipe character and numerical continuity

## Findings and corrections

| Finding | Change |
|---|---|
| v16 fundamental-dominated spectra made different families sound alike; principal and string H2 were weak, and the chorus reed lacked strong partials. | Research-informed target envelopes for all 26 banks. Shared, bounded, stateful radiation trims, not duplicated in the engines. |
| Existing physical calibration had already stabilized the oscillators. Changing source feedback risks new wrong modes. | Preserve source controls, delay/offset values, geometry and oversampling. Change only radiation trims and output-level compensation. |
| Initial character fit exposed weak/unstable source partials. Large boosts and abrupt high-frequency fades reintroduced adjacent-note spectral steps. | Constrain attainable targets, slope-limit their audible envelope, fit individual notes, emphasize low partials, limit boosts of weak lines, fade voicing gradually before Nyquist. |
| Initial gain normalization muted the highest playable note for some high footages when the measurement returned no partials. | Preserve existing level for an empty analysis. Full-range validation now tests every playable note, not only A4. |
| Adding seven filter controls risked stale positional tests and reed kernel parameter unpacking. | Expose seven shared voicing parameters in a distinct GUI group; pass only mechanical parameters to the compiled reed kernel. Update GUI schema tests. |
| Rebuilding the factory using the physical-only path could otherwise erase character. | Apply profiles after raw continuity and independently validate coloured banks before replacement. The full fresh rebuild route remains untested. |
| Legacy stop-byte comparison cannot load intentionally incompatible v17 schemas. | Replace with a raw DSP regression that runs v16 and v17 separately, with equal gain and exact filter bypass. |
| Previously shipped continuity reports described v15. | Replace the stale report with a fresh full v17 validation and a labelled before/after summary. |

## Numerical audit and limitations

All 2,879 playable rows pass the final independent two-window test, seed 32452843, within +/-2 cents. Max error 1.971047 cents. Max adjacent RMS step 0.240205 dB; zero >3 dB. Max common H2–H8 step, floored at -45 dB, 4.205339 dB. This meets the existing 0.5 dB / 8 dB regression thresholds. Relative to v16's prior seed, max RMS step is slightly higher (0.087 dB previously); pitch and spectral continuity remain within the thresholds. The distinction between reeds, principals, strings and flutes is now more pronounced in the measured low-order spectra. The new family signature test checks 33 equal-sounding-pitch cases (220, 440 and 880 Hz). The optional v16 comparison tests 78 raw renders and 1,277,952 samples at equal gain/zero trims, bit-identical. No correction is asserted for every possible seed or every custom control combination.

The new layer adds up to seven second-order sections and a SciPy SOS pass, increasing processing cost; its coefficients and state are separate from feedback. It is not allocation-free. The weak source harmonics in some strings cannot reach the requested high-partial targets without noise amplification. This release intentionally relaxes those targets; no additive synthesis is hidden in the DSP. Real instruments also vary by builder and recording conditions, so the profiles are not historical measurements. No real-time audio hardware, Windows scaling, maximum 32-pipe CPU benchmark, or perceptual validation with recorded organ ranks was available. See CHARACTER_RESEARCH.md and TEST_RESULTS.txt.
