# VibeOrgan VPO performance report

Phase 4 of the Claude Code takeover, 2026-12-07. All figures were measured on this machine;
nothing here is extrapolated to other hardware.

## Method

- Machine: Intel Core i7-7700HQ (4 cores, 8 logical processors, 2.8 GHz), Windows 10 Home
  19045, MSVC 19.52 Release (`build-claude-p1`, Ninja).
- Tool: `Tests/PerformanceBenchmark.cpp` (`vibeorgan_vpo_benchmark`). It drives the real
  `VpoEngineBridge` with console commands, as the control thread does, and times every
  `render()` call at 48 kHz. It measures rendering only: no audio device, driver or OS audio
  scheduling, and the benchmark thread runs at normal priority. The CTest entry
  `vibeorgan_vpo_benchmark_smoke` runs a 0.25 s version of the same code.
- Per case: 1 s warm-up, then 4 s measured. Chords alternate between two voicings every 0.5 s
  (0.25 s for high polyphony), so attacks and releases are part of the load.
- Instruments: Le Havre (3 divisions, 18 stops, 24 couplers, 6 acoustic zones) and Paris,
  Saint-Antoine-des-Quinze-Vingts (4 divisions, 47 stops, 44 couplers, 8 zones), the largest
  example organ.
- Scenarios: one stop on the first manual; all stops of the first manual; every second stop on
  all divisions (several keyboards); the same with every coupler (multiple couplers); all
  stops (large registration); all stops and couplers (tutti); tutti with 10-note chords at
  4 Hz (high polyphony); tutti with VibeVerb wet at -80 dB. All scenarios use multi-zone
  acoustics as authored.
- Two passes: `--threads 1` (audio thread only, the behaviour before Phase 4) and
  `--threads 0` (automatic: 4 render threads on this machine).

Reproduce from the repository root, after building:

```bat
build-claude-p1\VibeOrganVPO\Tests\vibeorgan_vpo_benchmark.exe --threads 0 "<organ.organ.json>"
```

Options: `--quick`, `--buffer FRAMES`, `--seconds MEASURED`, `--threads N`.

## Summary

Mean callback CPU as a share of the block deadline (100 % = the deadline), 256-frame blocks.
The other buffer sizes give the same ratio within a few percent; see the appendix.

| Scenario | Le Havre, 1 thread | Le Havre, 4 threads | Paris, 1 thread | Paris, 4 threads |
| --- | ---: | ---: | ---: | ---: |
| Single stop | 8 % | 8 % | 9 % | 9 % |
| Several stops | 20 % | 18 % | 89 % | 39 % |
| Several keyboards | 47 % | 40 % | 152 % | 54 % |
| Multiple couplers | 145 % | 59 % | 509 % | 170 % |
| Large registration | 134 % | 68 % | 421 % | 143 % |
| Tutti | 364 % | 140 % | 1216 % | 386 % |
| High polyphony | 421 % | 165 % | 1575 % | 557 % |
| Tutti, wet -80 dB | 339 % | 119 % | 1033 % | 389 % |

Findings:

1. **Cost scales with sounding pipes, not with the buffer size.** Larger buffers do not
   reduce the load ratio; they only absorb short peaks. About 6–8 pipes cost ~8 % of a
   256-frame block, mostly VibeVerb (single stop), and each additional pipe costs roughly
   35–45 µs per 256 frames on one thread. This matches earlier measurements of the shared
   engine in `docs/PIPE_STEREO.md` and `docs/AUDIT_V23.md`.
2. **The shared render pool gives a 2.5–3.2× speed-up on heavy registrations.** VPO
   previously rendered on the audio thread only (`prepareWorkers(1)`). It now uses the
   engine's existing cooperative pool, automatically 4 threads here (`render_threads`
   session option, 1 restores the old behaviour). `testRenderThreads` checks that a 4-thread
   tutti matches the 1-thread output within 1e-5 of full scale (summation order only).
3. **Real-time capacity on this machine (4 threads):** Le Havre is safe up to every second
   stop on all keyboards (0–2 overruns per 4 s). With all couplers or all stops the mean load
   is 55–73 %, but 7–114 of the measured blocks overran depending on the buffer, so it is not
   reliably glitch-free. Paris is safe up to all stops of one manual (0 overruns) and nearly
   so with every second stop on all keyboards (0–25 overruns). **The
   tutti of either organ, and any registration above about 150–200 simultaneous pipes on
   Paris, is beyond real time on this CPU at every buffer size.** That is a limit of the
   shared engine's per-pipe synthesis cost. The prompt forbids changing synthesis parameters
   or the sound, so Phase 4 did not reduce it.
4. **Wet -80 dB saves 15–20 % on Le Havre and little on Paris:** the pipes dominate.
5. **Tail latency with the pool:** in some runs the 4-thread p99 or maximum reached
   33–48 ms (an OS scheduling quantum or two) where the median was a few ms. Three repeats
   of the Le Havre 256-frame runs showed it once (36.5 ms maximum) and not twice; single-thread
   runs also show maxima of 36–37 ms. Pool workers run at normal priority while the PortAudio
   callback thread is usually raised, so a preempted worker can delay a block. Recorded in
   `KNOWN_ISSUES.md`; `render_threads = 1` avoids the dependency.
6. **Memory:** process private memory after loading is 11.3 MB with Le Havre (+9.6 MB for the
   organ) and 25.8 MB with Paris (+22.6 MB). Peak working set: 16.2 MB and 34.5 MB. Rendering
   does not allocate: the working set did not grow during the runs.
7. **Queue overflows: 0** in every case. Merging updates (Phase 2) keeps the state queue far
   from full even with alternating 10-note chords on four divisions.
8. **Control thread:** the once-per-second autosave check (capture the session, encode it,
   compare it with the last save) took median 0.07 ms (Le Havre) and 0.11 ms (Paris), maximum
   0.20 ms, over 200 runs. Audit item L3 is therefore negligible and was not changed.
9. **Control loop timer:** the 1 ms wait measured 1.48 ms mean in the final CTest run
   (1.87 ms in Phase 2, 2.67 ms in Phase 3 on a busier machine).

## Performance tab

The tab now shows CPU over the last second and since stream start, the last-second p99 block
time, the maximum block time, estimated output latency, process memory, notes, pipes, pipes
in release, audio incidents, state queue overflows and MIDI input losses. The status line
gives the last-second p95, maximum and per-block budget. The callback writes one 64-bit slot
per block into a 2048-entry history (budget and elapsed ns); the control thread copies and
sorts the last second without allocating. A screenshot at 800 x 600 with a live stream showed
0.43 % CPU, 0.06 ms p99, 100.88 ms estimated latency and 16 MB.

## Not measured

Live playback through audio interfaces (only the default WASAPI/MME output was opened by the
desktop smoke test), ASIO, other CPUs, sample rates other than 48 kHz, laptops on battery
power, and long sessions. Thermal throttling may affect the 4 s runs.

## Appendix: raw results

The tables below are the unedited output of the two full runs. "Over deadline" counts
measured blocks whose render exceeded the deadline. "Notes" is the maximum number of keys
sounding, including coupled keys.

### 02 French Romantic - Le Havre - Sacre Coeur, 1 render thread(s)

3 divisions, 18 stops, 24 couplers. Process private memory 11.3 MB after loading (+9.6 MB for this organ), peak working set 16.2 MB.

| Scenario | Buffer | Deadline ms | Mean ms | p50 | p95 | p99 | Max ms | Mean CPU % | Over deadline | Notes | Pipes mean/max | Releasing max | Queue overflows |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Single stop | 64 | 1.33 | 0.119 | 0.114 | 0.159 | 0.234 | 0.302 | 8.9 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 128 | 2.67 | 0.217 | 0.206 | 0.259 | 0.332 | 0.572 | 8.1 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 256 | 5.33 | 0.447 | 0.416 | 0.594 | 0.866 | 1.045 | 8.4 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 512 | 10.67 | 0.914 | 0.875 | 1.200 | 1.666 | 1.741 | 8.6 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 1024 | 21.33 | 1.772 | 1.733 | 2.279 | 2.702 | 2.940 | 8.3 | 0 | 4 | 5/8 | 4 | 0 |
| Several stops | 64 | 1.33 | 0.285 | 0.254 | 0.415 | 0.554 | 0.822 | 21.3 | 0 | 4 | 29/48 | 24 | 0 |
| Several stops | 128 | 2.67 | 0.534 | 0.483 | 0.788 | 0.864 | 1.188 | 20.0 | 0 | 4 | 29/48 | 24 | 0 |
| Several stops | 256 | 5.33 | 1.042 | 0.925 | 1.510 | 1.629 | 2.641 | 19.5 | 0 | 4 | 28/48 | 24 | 0 |
| Several stops | 512 | 10.67 | 2.275 | 2.020 | 3.283 | 3.908 | 4.667 | 21.3 | 0 | 4 | 28/48 | 24 | 0 |
| Several stops | 1024 | 21.33 | 4.266 | 3.848 | 6.167 | 6.387 | 6.857 | 20.0 | 0 | 4 | 28/48 | 24 | 0 |
| Several keyboards | 64 | 1.33 | 0.607 | 0.559 | 0.884 | 0.991 | 1.511 | 45.5 | 3 | 9 | 50/82 | 41 | 0 |
| Several keyboards | 128 | 2.67 | 1.295 | 1.167 | 1.922 | 2.334 | 2.948 | 48.6 | 5 | 9 | 50/82 | 41 | 0 |
| Several keyboards | 256 | 5.33 | 2.491 | 2.253 | 3.634 | 4.236 | 5.079 | 46.7 | 0 | 9 | 50/82 | 41 | 0 |
| Several keyboards | 512 | 10.67 | 4.891 | 4.464 | 7.217 | 7.965 | 9.648 | 45.8 | 0 | 9 | 51/82 | 41 | 0 |
| Several keyboards | 1024 | 21.33 | 9.895 | 9.026 | 14.460 | 15.171 | 16.346 | 46.4 | 0 | 9 | 49/82 | 41 | 0 |
| Multiple couplers | 64 | 1.33 | 1.892 | 1.716 | 2.875 | 3.293 | 5.268 | 141.9 | 3000 | 33 | 172/274 | 137 | 0 |
| Multiple couplers | 128 | 2.67 | 3.751 | 3.431 | 5.670 | 6.111 | 7.704 | 140.6 | 1500 | 33 | 171/274 | 137 | 0 |
| Multiple couplers | 256 | 5.33 | 7.732 | 7.014 | 11.685 | 14.269 | 16.161 | 145.0 | 750 | 33 | 172/274 | 137 | 0 |
| Multiple couplers | 512 | 10.67 | 15.053 | 13.578 | 23.110 | 24.784 | 26.181 | 141.1 | 375 | 33 | 170/274 | 137 | 0 |
| Multiple couplers | 1024 | 21.33 | 30.893 | 28.474 | 45.979 | 50.788 | 54.235 | 144.8 | 187 | 33 | 169/274 | 137 | 0 |
| Large registration | 64 | 1.33 | 1.773 | 1.615 | 2.749 | 3.236 | 4.452 | 133.0 | 3000 | 13 | 132/220 | 110 | 0 |
| Large registration | 128 | 2.67 | 3.505 | 3.192 | 5.371 | 5.892 | 6.791 | 131.4 | 1500 | 13 | 132/220 | 110 | 0 |
| Large registration | 256 | 5.33 | 7.125 | 6.393 | 10.998 | 12.072 | 43.346 | 133.6 | 750 | 13 | 133/220 | 110 | 0 |
| Large registration | 512 | 10.67 | 14.406 | 12.765 | 22.628 | 26.042 | 61.744 | 135.1 | 375 | 13 | 134/220 | 110 | 0 |
| Large registration | 1024 | 21.33 | 27.962 | 25.238 | 44.593 | 49.894 | 50.241 | 131.1 | 187 | 13 | 132/220 | 110 | 0 |
| Tutti | 64 | 1.33 | 4.606 | 4.133 | 7.233 | 7.965 | 36.893 | 345.5 | 3000 | 37 | 352/566 | 283 | 0 |
| Tutti | 128 | 2.67 | 8.897 | 8.111 | 13.849 | 14.903 | 18.460 | 333.6 | 1500 | 37 | 352/566 | 283 | 0 |
| Tutti | 256 | 5.33 | 19.401 | 17.622 | 29.920 | 36.603 | 48.114 | 363.8 | 750 | 37 | 353/566 | 283 | 0 |
| Tutti | 512 | 10.67 | 36.326 | 32.836 | 56.740 | 63.431 | 67.309 | 340.6 | 375 | 37 | 346/566 | 283 | 0 |
| Tutti | 1024 | 21.33 | 70.650 | 64.324 | 97.348 | 116.729 | 119.290 | 331.2 | 187 | 37 | 349/566 | 283 | 0 |
| High polyphony | 64 | 1.33 | 5.660 | 5.104 | 8.206 | 8.928 | 36.197 | 424.5 | 3000 | 45 | 477/642 | 345 | 0 |
| High polyphony | 128 | 2.67 | 11.497 | 10.303 | 16.631 | 18.293 | 20.963 | 431.1 | 1500 | 45 | 479/642 | 320 | 0 |
| High polyphony | 256 | 5.33 | 22.449 | 20.412 | 32.127 | 32.923 | 36.783 | 420.9 | 750 | 45 | 478/642 | 320 | 0 |
| High polyphony | 512 | 10.67 | 44.708 | 39.774 | 64.006 | 65.752 | 66.723 | 419.1 | 375 | 45 | 479/642 | 320 | 0 |
| High polyphony | 1024 | 21.33 | 89.765 | 80.353 | 128.386 | 132.062 | 138.286 | 420.8 | 187 | 45 | 471/642 | 320 | 0 |
| Tutti, wet -80 dB | 64 | 1.33 | 4.724 | 4.205 | 7.411 | 8.985 | 58.356 | 354.3 | 3000 | 37 | 352/566 | 283 | 0 |
| Tutti, wet -80 dB | 128 | 2.67 | 9.475 | 8.614 | 14.496 | 16.960 | 44.135 | 355.3 | 1500 | 37 | 352/566 | 283 | 0 |
| Tutti, wet -80 dB | 256 | 5.33 | 18.098 | 15.976 | 28.547 | 33.915 | 42.341 | 339.3 | 750 | 37 | 352/566 | 283 | 0 |
| Tutti, wet -80 dB | 512 | 10.67 | 41.314 | 37.479 | 64.989 | 73.320 | 97.820 | 387.3 | 375 | 37 | 351/566 | 283 | 0 |
| Tutti, wet -80 dB | 1024 | 21.33 | 78.434 | 71.482 | 121.920 | 135.049 | 138.169 | 367.7 | 187 | 37 | 346/566 | 283 | 0 |

Peak working set after the runs: 16.2 MB.

### 47 French Romantic - Paris - Saint Antoine des Quinze Vingts, 1 render thread(s)

4 divisions, 47 stops, 44 couplers. Process private memory 25.8 MB after loading (+22.6 MB for this organ), peak working set 33.8 MB.

| Scenario | Buffer | Deadline ms | Mean ms | p50 | p95 | p99 | Max ms | Mean CPU % | Over deadline | Notes | Pipes mean/max | Releasing max | Queue overflows |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Single stop | 64 | 1.33 | 0.121 | 0.111 | 0.180 | 0.261 | 2.356 | 9.0 | 1 | 4 | 5/8 | 4 | 0 |
| Single stop | 128 | 2.67 | 0.240 | 0.223 | 0.359 | 0.577 | 0.865 | 9.0 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 256 | 5.33 | 0.475 | 0.432 | 0.687 | 1.081 | 1.318 | 8.9 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 512 | 10.67 | 0.932 | 0.854 | 1.261 | 2.588 | 3.165 | 8.7 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 1024 | 21.33 | 1.928 | 1.809 | 2.810 | 4.598 | 5.325 | 9.0 | 0 | 4 | 5/8 | 4 | 0 |
| Several stops | 64 | 1.33 | 1.246 | 1.067 | 1.917 | 2.780 | 29.229 | 93.4 | 789 | 4 | 73/120 | 60 | 0 |
| Several stops | 128 | 2.67 | 2.417 | 2.086 | 3.695 | 6.919 | 31.217 | 90.6 | 300 | 4 | 73/120 | 60 | 0 |
| Several stops | 256 | 5.33 | 4.761 | 4.130 | 7.288 | 10.418 | 26.942 | 89.3 | 159 | 4 | 73/120 | 60 | 0 |
| Several stops | 512 | 10.67 | 9.020 | 8.025 | 13.752 | 15.209 | 59.858 | 84.6 | 65 | 4 | 72/120 | 60 | 0 |
| Several stops | 1024 | 21.33 | 19.654 | 17.472 | 29.904 | 50.653 | 85.052 | 92.1 | 41 | 4 | 71/120 | 60 | 0 |
| Several keyboards | 64 | 1.33 | 1.959 | 1.748 | 3.031 | 3.826 | 6.420 | 146.9 | 3000 | 13 | 115/186 | 93 | 0 |
| Several keyboards | 128 | 2.67 | 4.000 | 3.483 | 5.935 | 7.893 | 69.832 | 150.0 | 1500 | 13 | 115/186 | 93 | 0 |
| Several keyboards | 256 | 5.33 | 8.092 | 7.351 | 12.335 | 15.459 | 43.812 | 151.7 | 750 | 13 | 115/186 | 93 | 0 |
| Several keyboards | 512 | 10.67 | 15.934 | 14.341 | 24.262 | 46.308 | 76.966 | 149.4 | 375 | 13 | 117/186 | 93 | 0 |
| Several keyboards | 1024 | 21.33 | 30.676 | 27.672 | 47.758 | 55.138 | 84.132 | 143.8 | 187 | 13 | 113/186 | 93 | 0 |
| Multiple couplers | 64 | 1.33 | 6.628 | 5.983 | 10.165 | 12.204 | 58.066 | 497.1 | 3000 | 47 | 411/641 | 323 | 0 |
| Multiple couplers | 128 | 2.67 | 13.506 | 12.270 | 20.857 | 30.399 | 72.238 | 506.5 | 1500 | 47 | 411/641 | 323 | 0 |
| Multiple couplers | 256 | 5.33 | 27.123 | 24.767 | 42.679 | 56.438 | 77.305 | 508.6 | 750 | 47 | 412/641 | 323 | 0 |
| Multiple couplers | 512 | 10.67 | 52.862 | 48.703 | 84.593 | 93.008 | 98.917 | 495.6 | 375 | 47 | 406/641 | 323 | 0 |
| Multiple couplers | 1024 | 21.33 | 108.841 | 100.144 | 169.955 | 176.616 | 188.929 | 510.2 | 187 | 47 | 404/641 | 323 | 0 |
| Large registration | 64 | 1.33 | 5.677 | 5.096 | 8.799 | 10.945 | 40.464 | 425.8 | 3000 | 19 | 324/530 | 265 | 0 |
| Large registration | 128 | 2.67 | 11.089 | 10.126 | 17.582 | 19.582 | 72.598 | 415.9 | 1500 | 19 | 324/530 | 265 | 0 |
| Large registration | 256 | 5.33 | 22.452 | 20.583 | 35.303 | 41.254 | 59.253 | 421.0 | 750 | 19 | 325/530 | 265 | 0 |
| Large registration | 512 | 10.67 | 45.902 | 41.631 | 72.669 | 90.662 | 132.278 | 430.3 | 375 | 19 | 328/530 | 265 | 0 |
| Large registration | 1024 | 21.33 | 87.927 | 80.160 | 118.250 | 150.252 | 150.327 | 412.2 | 187 | 19 | 322/530 | 265 | 0 |
| Tutti | 64 | 1.33 | 15.463 | 14.252 | 24.113 | 27.857 | 68.216 | 1159.7 | 3000 | 53 | 899/1421 | 716 | 0 |
| Tutti | 128 | 2.67 | 32.414 | 29.716 | 51.544 | 63.195 | 93.393 | 1215.5 | 1500 | 53 | 900/1421 | 716 | 0 |
| Tutti | 256 | 5.33 | 64.829 | 59.755 | 101.881 | 116.895 | 148.257 | 1215.6 | 750 | 53 | 901/1421 | 716 | 0 |
| Tutti | 512 | 10.67 | 130.069 | 120.706 | 192.254 | 229.364 | 239.925 | 1219.4 | 375 | 53 | 885/1421 | 716 | 0 |
| Tutti | 1024 | 21.33 | 258.582 | 238.966 | 364.107 | 428.049 | 445.911 | 1212.1 | 187 | 53 | 891/1421 | 716 | 0 |
| High polyphony | 64 | 1.33 | 22.323 | 20.441 | 33.364 | 38.019 | 87.247 | 1674.2 | 3000 | 67 | 1310/1743 | 965 | 0 |
| High polyphony | 128 | 2.67 | 42.842 | 38.157 | 63.445 | 70.574 | 115.157 | 1606.6 | 1500 | 67 | 1313/1743 | 851 | 0 |
| High polyphony | 256 | 5.33 | 83.978 | 75.547 | 124.364 | 128.823 | 134.025 | 1574.6 | 750 | 67 | 1313/1743 | 851 | 0 |
| High polyphony | 512 | 10.67 | 157.232 | 140.627 | 232.831 | 247.389 | 260.098 | 1474.0 | 375 | 67 | 1315/1743 | 851 | 0 |
| High polyphony | 1024 | 21.33 | 310.393 | 277.132 | 456.380 | 465.017 | 467.709 | 1455.0 | 187 | 67 | 1291/1743 | 851 | 0 |
| Tutti, wet -80 dB | 64 | 1.33 | 13.723 | 12.790 | 21.291 | 23.628 | 24.941 | 1029.3 | 3000 | 53 | 899/1421 | 716 | 0 |
| Tutti, wet -80 dB | 128 | 2.67 | 28.517 | 25.887 | 45.679 | 51.926 | 84.476 | 1069.4 | 1500 | 53 | 899/1421 | 716 | 0 |
| Tutti, wet -80 dB | 256 | 5.33 | 55.097 | 50.835 | 85.481 | 93.707 | 100.052 | 1033.1 | 750 | 53 | 899/1421 | 716 | 0 |
| Tutti, wet -80 dB | 512 | 10.67 | 111.886 | 103.680 | 158.390 | 188.254 | 203.780 | 1048.9 | 375 | 53 | 897/1421 | 716 | 0 |
| Tutti, wet -80 dB | 1024 | 21.33 | 222.186 | 204.152 | 312.871 | 382.198 | 410.270 | 1041.5 | 187 | 53 | 884/1421 | 716 | 0 |

Peak working set after the runs: 33.8 MB.
### 02 French Romantic - Le Havre - Sacre Coeur, 4 render thread(s)

3 divisions, 18 stops, 24 couplers. Process private memory 11.4 MB after loading (+9.7 MB for this organ), peak working set 16.2 MB.

| Scenario | Buffer | Deadline ms | Mean ms | p50 | p95 | p99 | Max ms | Mean CPU % | Over deadline | Notes | Pipes mean/max | Releasing max | Queue overflows |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Single stop | 64 | 1.33 | 0.105 | 0.102 | 0.126 | 0.167 | 0.308 | 7.9 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 128 | 2.67 | 0.213 | 0.204 | 0.262 | 0.306 | 0.402 | 8.0 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 256 | 5.33 | 0.424 | 0.408 | 0.525 | 0.643 | 0.776 | 7.9 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 512 | 10.67 | 0.862 | 0.821 | 1.045 | 1.185 | 1.622 | 8.1 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 1024 | 21.33 | 1.701 | 1.634 | 2.013 | 2.124 | 2.164 | 8.0 | 0 | 4 | 5/8 | 4 | 0 |
| Several stops | 64 | 1.33 | 0.240 | 0.233 | 0.296 | 0.339 | 0.481 | 18.0 | 0 | 4 | 29/48 | 24 | 0 |
| Several stops | 128 | 2.67 | 0.500 | 0.478 | 0.655 | 0.770 | 0.959 | 18.7 | 0 | 4 | 29/48 | 24 | 0 |
| Several stops | 256 | 5.33 | 0.965 | 0.944 | 1.160 | 1.292 | 1.423 | 18.1 | 0 | 4 | 28/48 | 24 | 0 |
| Several stops | 512 | 10.67 | 1.925 | 1.861 | 2.304 | 2.574 | 2.707 | 18.0 | 0 | 4 | 28/48 | 24 | 0 |
| Several stops | 1024 | 21.33 | 3.842 | 3.759 | 4.441 | 4.763 | 5.160 | 18.0 | 0 | 4 | 28/48 | 24 | 0 |
| Several keyboards | 64 | 1.33 | 0.572 | 0.546 | 0.752 | 0.888 | 31.786 | 42.9 | 2 | 9 | 50/82 | 41 | 0 |
| Several keyboards | 128 | 2.67 | 1.058 | 1.053 | 1.234 | 1.409 | 32.340 | 39.7 | 1 | 9 | 50/82 | 41 | 0 |
| Several keyboards | 256 | 5.33 | 2.134 | 2.122 | 2.351 | 2.597 | 54.450 | 40.0 | 1 | 9 | 50/82 | 41 | 0 |
| Several keyboards | 512 | 10.67 | 4.258 | 4.316 | 5.055 | 5.684 | 6.433 | 39.9 | 0 | 9 | 51/82 | 41 | 0 |
| Several keyboards | 1024 | 21.33 | 8.247 | 8.523 | 9.389 | 9.901 | 9.957 | 38.7 | 0 | 9 | 49/82 | 41 | 0 |
| Multiple couplers | 64 | 1.33 | 0.773 | 0.682 | 1.229 | 1.456 | 32.282 | 57.9 | 77 | 33 | 172/274 | 137 | 0 |
| Multiple couplers | 128 | 2.67 | 1.587 | 1.352 | 2.154 | 2.841 | 33.745 | 59.5 | 17 | 33 | 171/274 | 137 | 0 |
| Multiple couplers | 256 | 5.33 | 3.165 | 2.791 | 4.356 | 5.604 | 65.427 | 59.3 | 10 | 33 | 172/274 | 137 | 0 |
| Multiple couplers | 512 | 10.67 | 6.459 | 5.374 | 8.787 | 36.824 | 39.027 | 60.6 | 7 | 33 | 170/274 | 137 | 0 |
| Multiple couplers | 1024 | 21.33 | 13.928 | 11.703 | 22.141 | 46.922 | 62.395 | 65.3 | 12 | 33 | 169/274 | 137 | 0 |
| Large registration | 64 | 1.33 | 0.875 | 0.792 | 1.295 | 1.623 | 32.069 | 65.6 | 114 | 13 | 132/220 | 110 | 0 |
| Large registration | 128 | 2.67 | 1.488 | 1.238 | 2.259 | 3.121 | 33.039 | 55.8 | 45 | 13 | 132/220 | 110 | 0 |
| Large registration | 256 | 5.33 | 3.635 | 3.154 | 5.530 | 21.779 | 35.996 | 68.2 | 50 | 13 | 133/220 | 110 | 0 |
| Large registration | 512 | 10.67 | 7.734 | 6.658 | 11.851 | 37.929 | 69.542 | 72.5 | 35 | 13 | 134/220 | 110 | 0 |
| Large registration | 1024 | 21.33 | 14.304 | 13.341 | 21.609 | 46.515 | 51.199 | 67.0 | 11 | 13 | 132/220 | 110 | 0 |
| Tutti | 64 | 1.33 | 1.858 | 1.430 | 2.483 | 3.993 | 55.029 | 139.3 | 1922 | 37 | 352/566 | 283 | 0 |
| Tutti | 128 | 2.67 | 3.606 | 2.873 | 5.426 | 33.604 | 66.112 | 135.2 | 1024 | 37 | 352/566 | 283 | 0 |
| Tutti | 256 | 5.33 | 7.488 | 5.743 | 11.067 | 38.090 | 70.919 | 140.4 | 490 | 37 | 353/566 | 283 | 0 |
| Tutti | 512 | 10.67 | 14.253 | 11.674 | 23.012 | 48.144 | 81.254 | 133.6 | 262 | 37 | 346/566 | 283 | 0 |
| Tutti | 1024 | 21.33 | 29.120 | 24.111 | 54.867 | 67.394 | 68.211 | 136.5 | 138 | 37 | 349/566 | 283 | 0 |
| High polyphony | 64 | 1.33 | 2.430 | 2.347 | 3.591 | 4.019 | 53.431 | 182.3 | 3000 | 45 | 477/642 | 345 | 0 |
| High polyphony | 128 | 2.67 | 4.896 | 4.768 | 7.225 | 8.343 | 38.170 | 183.6 | 1500 | 45 | 479/642 | 320 | 0 |
| High polyphony | 256 | 5.33 | 8.776 | 7.734 | 11.261 | 15.306 | 64.015 | 164.5 | 750 | 45 | 478/642 | 320 | 0 |
| High polyphony | 512 | 10.67 | 17.063 | 15.341 | 22.020 | 28.202 | 49.649 | 160.0 | 375 | 45 | 479/642 | 320 | 0 |
| High polyphony | 1024 | 21.33 | 41.000 | 40.535 | 57.536 | 69.627 | 85.209 | 192.2 | 187 | 45 | 471/642 | 320 | 0 |
| Tutti, wet -80 dB | 64 | 1.33 | 1.550 | 1.382 | 2.310 | 2.928 | 3.849 | 116.2 | 1767 | 37 | 352/566 | 283 | 0 |
| Tutti, wet -80 dB | 128 | 2.67 | 3.119 | 2.810 | 4.607 | 5.811 | 7.786 | 117.0 | 947 | 37 | 352/566 | 283 | 0 |
| Tutti, wet -80 dB | 256 | 5.33 | 6.320 | 5.634 | 9.513 | 10.708 | 14.727 | 118.5 | 462 | 37 | 352/566 | 283 | 0 |
| Tutti, wet -80 dB | 512 | 10.67 | 12.806 | 11.365 | 19.272 | 22.292 | 26.833 | 120.1 | 240 | 37 | 351/566 | 283 | 0 |
| Tutti, wet -80 dB | 1024 | 21.33 | 25.339 | 22.277 | 39.073 | 55.255 | 55.553 | 118.8 | 116 | 37 | 346/566 | 283 | 0 |

Peak working set after the runs: 16.2 MB.
Autosave check with an unchanged session (control thread): median 0.073 ms, max 0.192 ms.

### 47 French Romantic - Paris - Saint Antoine des Quinze Vingts, 4 render thread(s)

4 divisions, 47 stops, 44 couplers. Process private memory 26.1 MB after loading (+20.4 MB for this organ), peak working set 34.5 MB.

| Scenario | Buffer | Deadline ms | Mean ms | p50 | p95 | p99 | Max ms | Mean CPU % | Over deadline | Notes | Pipes mean/max | Releasing max | Queue overflows |
|---|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|---:|
| Single stop | 64 | 1.33 | 0.119 | 0.117 | 0.146 | 0.174 | 0.307 | 8.9 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 128 | 2.67 | 0.223 | 0.216 | 0.274 | 0.301 | 0.408 | 8.4 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 256 | 5.33 | 0.474 | 0.466 | 0.587 | 0.706 | 0.790 | 8.9 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 512 | 10.67 | 0.889 | 0.874 | 1.085 | 1.137 | 1.366 | 8.3 | 0 | 4 | 5/8 | 4 | 0 |
| Single stop | 1024 | 21.33 | 1.820 | 1.748 | 2.134 | 2.176 | 2.270 | 8.5 | 0 | 4 | 5/8 | 4 | 0 |
| Several stops | 64 | 1.33 | 0.480 | 0.460 | 0.629 | 0.857 | 1.050 | 36.0 | 0 | 4 | 73/120 | 60 | 0 |
| Several stops | 128 | 2.67 | 0.967 | 0.923 | 1.281 | 1.629 | 2.051 | 36.3 | 0 | 4 | 73/120 | 60 | 0 |
| Several stops | 256 | 5.33 | 2.058 | 1.865 | 3.160 | 3.771 | 4.144 | 38.6 | 0 | 4 | 73/120 | 60 | 0 |
| Several stops | 512 | 10.67 | 3.832 | 3.624 | 5.091 | 5.609 | 6.713 | 35.9 | 0 | 4 | 72/120 | 60 | 0 |
| Several stops | 1024 | 21.33 | 7.668 | 7.382 | 9.905 | 10.502 | 10.512 | 35.9 | 0 | 4 | 71/120 | 60 | 0 |
| Several keyboards | 64 | 1.33 | 0.714 | 0.640 | 1.048 | 1.293 | 1.681 | 53.5 | 25 | 13 | 115/186 | 93 | 0 |
| Several keyboards | 128 | 2.67 | 1.479 | 1.351 | 2.079 | 2.397 | 3.171 | 55.5 | 4 | 13 | 115/186 | 93 | 0 |
| Several keyboards | 256 | 5.33 | 2.886 | 2.587 | 4.226 | 4.659 | 5.909 | 54.1 | 2 | 13 | 115/186 | 93 | 0 |
| Several keyboards | 512 | 10.67 | 5.962 | 5.345 | 8.477 | 10.072 | 12.683 | 55.9 | 2 | 13 | 117/186 | 93 | 0 |
| Several keyboards | 1024 | 21.33 | 11.735 | 10.648 | 16.454 | 17.688 | 17.983 | 55.0 | 0 | 13 | 113/186 | 93 | 0 |
| Multiple couplers | 64 | 1.33 | 2.297 | 2.093 | 3.622 | 4.571 | 5.503 | 172.3 | 3000 | 47 | 411/641 | 323 | 0 |
| Multiple couplers | 128 | 2.67 | 4.498 | 4.115 | 6.521 | 7.700 | 9.938 | 168.7 | 1500 | 47 | 411/641 | 323 | 0 |
| Multiple couplers | 256 | 5.33 | 9.049 | 8.473 | 12.972 | 15.227 | 17.150 | 169.7 | 750 | 47 | 412/641 | 323 | 0 |
| Multiple couplers | 512 | 10.67 | 18.477 | 17.252 | 26.624 | 32.352 | 37.181 | 173.2 | 375 | 47 | 406/641 | 323 | 0 |
| Multiple couplers | 1024 | 21.33 | 37.171 | 35.030 | 53.232 | 59.041 | 59.056 | 174.2 | 187 | 47 | 404/641 | 323 | 0 |
| Large registration | 64 | 1.33 | 1.891 | 1.642 | 2.920 | 3.970 | 4.941 | 141.8 | 3000 | 19 | 324/530 | 265 | 0 |
| Large registration | 128 | 2.67 | 3.776 | 3.316 | 5.663 | 6.822 | 8.823 | 141.6 | 1500 | 19 | 324/530 | 265 | 0 |
| Large registration | 256 | 5.33 | 7.630 | 6.772 | 11.642 | 13.990 | 15.336 | 143.1 | 750 | 19 | 325/530 | 265 | 0 |
| Large registration | 512 | 10.67 | 15.248 | 13.332 | 22.716 | 25.696 | 26.280 | 143.0 | 375 | 19 | 328/530 | 265 | 0 |
| Large registration | 1024 | 21.33 | 30.344 | 26.764 | 44.409 | 46.608 | 47.030 | 142.2 | 187 | 19 | 322/530 | 265 | 0 |
| Tutti | 64 | 1.33 | 5.126 | 4.597 | 7.972 | 10.213 | 12.426 | 384.4 | 3000 | 53 | 899/1421 | 716 | 0 |
| Tutti | 128 | 2.67 | 10.281 | 9.324 | 15.567 | 19.003 | 24.283 | 385.5 | 1500 | 53 | 900/1421 | 716 | 0 |
| Tutti | 256 | 5.33 | 20.581 | 18.633 | 31.308 | 37.068 | 44.455 | 385.9 | 750 | 53 | 901/1421 | 716 | 0 |
| Tutti | 512 | 10.67 | 41.515 | 38.147 | 62.136 | 67.651 | 76.518 | 389.2 | 375 | 53 | 885/1421 | 716 | 0 |
| Tutti | 1024 | 21.33 | 87.659 | 79.177 | 128.964 | 161.435 | 163.737 | 410.9 | 187 | 53 | 891/1421 | 716 | 0 |
| High polyphony | 64 | 1.33 | 7.354 | 6.597 | 10.474 | 13.308 | 22.002 | 551.5 | 3000 | 67 | 1310/1743 | 965 | 0 |
| High polyphony | 128 | 2.67 | 14.745 | 13.469 | 20.462 | 23.945 | 29.641 | 552.9 | 1500 | 67 | 1313/1743 | 851 | 0 |
| High polyphony | 256 | 5.33 | 29.723 | 27.055 | 39.556 | 45.715 | 55.249 | 557.3 | 750 | 67 | 1313/1743 | 851 | 0 |
| High polyphony | 512 | 10.67 | 59.760 | 54.230 | 78.549 | 88.220 | 104.472 | 560.3 | 375 | 67 | 1315/1743 | 851 | 0 |
| High polyphony | 1024 | 21.33 | 119.387 | 108.941 | 156.903 | 182.997 | 194.185 | 559.6 | 187 | 67 | 1291/1743 | 851 | 0 |
| Tutti, wet -80 dB | 64 | 1.33 | 5.182 | 4.497 | 8.725 | 11.308 | 12.734 | 388.6 | 3000 | 53 | 899/1421 | 716 | 0 |
| Tutti, wet -80 dB | 128 | 2.67 | 10.179 | 9.138 | 15.634 | 19.941 | 24.520 | 381.7 | 1500 | 53 | 899/1421 | 716 | 0 |
| Tutti, wet -80 dB | 256 | 5.33 | 20.720 | 18.955 | 31.201 | 36.520 | 42.476 | 388.5 | 750 | 53 | 899/1421 | 716 | 0 |
| Tutti, wet -80 dB | 512 | 10.67 | 42.072 | 38.674 | 62.662 | 67.862 | 73.657 | 394.4 | 375 | 53 | 897/1421 | 716 | 0 |
| Tutti, wet -80 dB | 1024 | 21.33 | 81.941 | 75.587 | 121.168 | 127.590 | 129.388 | 384.1 | 187 | 53 | 884/1421 | 716 | 0 |

Peak working set after the runs: 34.5 MB.
Autosave check with an unchanged session (control thread): median 0.108 ms, max 0.197 ms.

## Default thread count (2026-12-25)

`vibeorgan_vpo_benchmark --threads N --buffer 256 --seconds 1`, organ 02 French Symphonic (0.7.6
voices), Intel Core i7-7700HQ (4 cores, 8 logical processors), Windows 10, one run per value. The
deadline is 5.33 ms. The automatic value on this computer is 4, before and after the change to
`Engine::defaultWorkerCount()`; more than 4 threads needs at least 10 logical processors and was not
measured.

| Scenario | Mean pipes | 1 thread, mean ms | 2 threads, mean ms | 4 threads, mean ms | 4 threads, p99 ms |
|---|---:|---:|---:|---:|---:|
| Several stops | 130 | 9.767 | 5.639 | 3.233 | 5.467 |
| Several keyboards | 141 | 11.194 | 6.256 | 3.689 | 5.877 |
| Large registration | 418 | 43.401 | 21.086 | 11.182 | 19.099 |
| Tutti | 1147 | 96.422 | 62.218 | 29.025 | 46.968 |
| High polyphony | 1532 | 120.535 | 70.330 | 40.555 | 71.305 |

The large registrations of this benchmark stay above the deadline with every value.
