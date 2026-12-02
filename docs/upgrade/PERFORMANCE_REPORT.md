# Performance report

Environment: AMD EPYC 9V74 virtual CPU, Linux container, GCC 14.2, Release, cgroup CPU allowance equivalent to 4 cores, 48 kHz, 128 frames, 8 acoustic zones. Instrument: Vimoutiers, all stops. Each configuration: 48 timed blocks following preparation. This is a short microbenchmark; P99 and P99.9 equal maximum for this sample count and are not robust long-session estimates.

| Active pipes | Workers (including caller) | A440 equal, wet -6 dB median ms | Max ms | Overruns / 48 |
| --- | ---: | ---: | ---: | ---: |
| 128 original | 1 | 3.028 | 4.381 | 48 |
| 128 updated | 1 | 2.880 | 3.588 | 48 |
| 128 updated | 2 | 1.698 | 2.339 | 0 |
| 128 updated | 4 | 1.332 | 4.537 | 1 |
| 256 updated | 1 | 5.702 | 11.041 | 48 |
| 256 updated | 2 | 3.141 | 5.785 | 48 |
| 256 updated | 4 | 1.868 | 2.486 | 0 |
| 512 updated | 1 | 13.491 | 17.665 | 48 |
| 512 updated | 2 | 7.242 | 10.755 | 48 |
| 512 updated | 4 | 3.893 | 5.321 | 48 |

Budget 2.667 ms. The 256-pipe equal tuning trial passed, not the general real-time target. For 256 pipes at Werckmeister III with four workers, median 6.465 ms, 48 overruns; the small pitch-group scheduling granularity is a substantial remaining bottleneck. A440 wet -80 also had five overruns at 256 pipes/four workers. 512 pipes remain above budget. At 128 pipes the four-worker median is 2.27x faster than baseline; peak latency remains a concern. No claim of 70%-budget P99. The output energies in the CSV match between worker configurations at the tested registrations, apart from printed rounding; this does not establish waveform equivalence for all notes. The new benchmark reports above-full-scale samples rather than silently clipping them.

Raw data: baseline.csv and benchmark-*.csv. The baseline uses the original benchmark, whose reported p99 is its upper sample, not a population percentile; its Linux RSS field was unavailable. The new benchmark reports process resident memory (~26–27 MB for this instrument), not per-pipe allocation or peak RSS. The full requested 1–1024-pipe / 32–1024-frame matrix, load-time comparison, long DAW sessions and multi-instance tests were not run.

Reproduce from repository root after building the core:

```
organ_stereo_benchmark "examples/organs/25 French Romantic - Vimoutiers - Notre Dame 1899.organ.json" all 256 128 4 2000
organ_pipe_profile "examples/voices/01 Principal.voice.organ" "examples/voices/02 Bourdon.voice.organ" "examples/voices/07 Trumpet.voice.organ"
```

Use the executable path for the local build, repeat trials without competing workloads, and inspect actual active count. The profile CSV isolates selected kernels with synthetic state; isolated timings are not additive and include noise generation. See DSP report.
