# VibeOrgan upgrade — December 2026

This source snapshot is based on the supplied latest archive `VibeOrgan(1).zip`. The original examples and acoustic voicing parameters were retained. All figures below are measured in a Linux container, not in a Windows DAW. Generated build trees and obsolete binaries are not distributed. Build locally before use.

## Status and navigation

- [Performance](PERFORMANCE_REPORT.md), [DSP](DSP_OPTIMIZATION_REPORT.md), [threading](REALTIME_THREADING_REPORT.md)
- [Latency](LATENCY_REPORT.md), [release and gain](RELEASE_AND_GAIN_REPORT.md)
- [Native Python integration](NATIVE_PYTHON_INTEGRATION.md)
- [Wind supply](WIND_SUPPLY_MODEL.md), [acoustic validation](ACOUSTIC_VALIDATION_REPORT.md)
- [Regression and outstanding work](FINAL_REGRESSION_REPORT.md)

The native worker pool is on by default in VPO, Studio and the plug-ins (see [REALTIME_THREADING_REPORT.md](REALTIME_THREADING_REPORT.md)); Python keeps one thread unless `VIBEORGAN_RT_THREADS` is set. The Python native backend is now the default (see migration follow-up below). The dynamic wind model is disabled unless explicitly enabled in the organ document (since 0.6.5 the ten example organs enable a physical bellows reservoir per division; since 0.6.6 the reservoirs are shared between source clocks). VPO enables the worker pool by default (see the threading report). The plugin uses fixed algorithmic latency compensation. The shared late reverberation (coupled FDNs since 0.7.0, per-zone inputs and an early diffuse field since 0.7.2), individual pipe stereo and organ catalogue remain in place. No blanket reduction in oversampling quality, voice stealing or acoustic parameter changes was used to improve benchmarks.

## Python migration and tuning audit (follow-up)

- [PYTHON_MIGRATION_REPORT.md](PYTHON_MIGRATION_REPORT.md): ABI 2, default shared DSP, native acoustic monitor, stop batch mixing and calibration.
- [NATIVE_TUNING_REPORT.md](NATIVE_TUNING_REPORT.md): complete nominal bank scan, reachable organ configurations and independent verification; CSV measurements and test logs are provided.

## Maintainability follow-up

See [maintainer guide](../MAINTAINER_GUIDE.md) and [refactor report](MAINTAINABILITY_REPORT.md) for the latest source layout, tests and remaining maintenance risks.
