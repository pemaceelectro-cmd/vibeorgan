# Shared late FDN — VibeOrgan 0.0.1

> **Scope.** This document describes the single modulated network of versions up to 0.3, which remains the
> Python reference path. For the native engine, see [REVERB_IMPLEMENTATION.md](REVERB_IMPLEMENTATION.md).

Direct and early paths retain per-zone geometry, gain and physical propagation.
Each zone's late excitation is tapped at its own predelay, weighted by zone gain,
room output gain and late gain, then summed into a single eight-band, eight-line
per-band FDN. The common room's decay, diffusion, modulation and microphone
response remain unchanged. Wet gain is applied after the network to preserve
mix automation on existing tails. The native engine allocates FDN delay storage
only for the first room record (common room parameters); Python uses one Engine
for the late field and lightweight EarlyZone histories for multi-zone buses.
Single-zone Python previews retain the existing Engine path.

## Input all-pass diffusers

Four series Schroeder all-pass filters process the summed late excitation
before the band split (`RoomAcoustics.h`, `vibeverb_dsp.py`). Delays are 113,
79, 197 and 149 samples at 44.1 kHz (about 12 ms in total), scaled to the
sample rate but not to room size. Base gains .75, .75, .625 and .625 are scaled
by diffusion / 0.85. Each filter has a flat magnitude response, so the late
energy is unchanged; they raise the echo density of the first 100 ms.

The diffusers also smooth the undamped first passes of the FDN, which moved
late energy before 80 ms. The C80 calibration therefore asks for a lower late
gain to reach the same targets. Recalibrated templates and example organs have
late gains 1 to 5 dB lower and tails 1 to 4.7 dB lower in the late window
(largest for 07, 12 and 13). Native and Python late fields agree to 3e-15.

This shares a diffuse field rather than spatializing the late field independently.
It is equivalent by linear superposition when all networks have the same time
varying coefficients and synchronized clocks; independent activation clocks may
produce different late waveforms. The direct/early geometry is unchanged.

## Measurements
Linux, 48 kHz, native g++ -O3 C++17, median of three trials. Native fixture:
Le Havre Sacre Coeur, 18 stops, precompiled bank. One second measured after warmup.
Native: one zone/6 pipes 55.7903 -> 53.3309 ms; six zones/40 pipes 562.190 ->
310.156 ms; tail only after release and one second of drain 268.027 -> 25.355 ms.
Python Numba, 188 blocks of 256 samples per trial, summed independent Engine
reference versus ZoneBus, synthetic noise, median of three, excludes synthesis:
1 zone 58.7065 -> 57.0959 ms; 2 zones 112.859 -> 61.2819 ms;
6 zones 342.537 -> 103.428 ms. Results are hardware-dependent.

Tests: native compilation and finite output in benchmark; Python test_shared_fdn,
test_zones.check_routing, test_preview_wet.run passed. C++ native fixture bypasses
JSON/iPlug2; full Windows GUI/plugin build not tested. No JSON changes.
Existing sample-rate converter and tuning work remain as in RationalTanh.
