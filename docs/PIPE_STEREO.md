# Individual pipe stereo

## Settings and portability

The Organ workspace in Studio exposes the global and per-zone **Stereo Width**
under **Church acoustics**. A zone also exposes **Pipe layout** and an editor
for the custom positions and rank offsets. The native console exposes global
width on **Tuning**, with per-zone width and layout under **Zone placement**.
The native host state retains those edits. Studio edits the portable organ JSON.
MIDI Offline uses the settings in the loaded document.

- `acoustics.stereo_width` is a percentage from 0 to 100. A missing value is 0.
- `acoustics.zones[].stereo_width` is a percentage from 0 to 100. A missing value is 100.
- `pipe_layout` accepts `Centered`, `Chromatic`, `Reverse chromatic`,
  `C / C-sharp sides`, `Symmetrical`, and `Custom`. A missing value is
  `Centered`. Chromatic layouts order pipes across the compass. The C /
  C-sharp layout places the bass farther from each zone centre. Symmetrical
  places the treble farther out.
- `pipe_positions` is empty or contains 128 values from −1 to +1 in MIDI key
  order. Custom uses these positions relative to the selected zone.
- `rank_offsets` contains up to 32 values from −1 to +1. Indices follow the
  pipe order of each stop section, including muted ranks. Mixture breaks can
  change which footage occupies a slot. Missing offsets are zero.

The effective width is the product of the global and zone percentages. Width
zero is the original zone-based acoustic image, including the listener,
stereo early paths and stereo late field. The established C/C-sharp routing
still determines which global source each physical pipe uses. Coupled keys
re-use the sounding division's physical pipe and its position.

## Signal flow

Each physical pipe still produces one mono sample. A fixed pan angle comes
from its compass position and rank offset. Mono-compatible Mid and Side
coefficients are cos(angle) and −sin(angle), using an angle range of ±π/4.
Decoding to Mid ± Side gives equal-power gains normalized so the unpanned
gain on each existing path is one. The direct signal and reflections each
pass once through their original propagation paths, with their original
delays, gains and directional microphone responses.

A left/right bus would also need two sums, but the centre-only path and
late feed would require a sum of the two channels. Mid/Side retains the
original mono accumulation at width zero and lets the pitch converter skip
silent Side lanes. The native room decodes to left/right before writing its
histories, allowing one interpolation per early path. The Python room
decodes at the path tap and skips Side once the history drains.

A pre-delayed Mid signal from each zone excites the single common late FDN.
This uses two source lanes and avoids a separate dry, unpanned lane.
The trade-off is that an individual off-centre pipe sends up to 3 dB less
amplitude into the mono late feed at the extreme setting. The zone gain,
wet control and reverb coefficients retain their original roles.

The 440 Hz equal-tempered path bypasses pitch conversion. At other tunings,
both components share the phase, source clock and FIR coefficient table
of their zone and pitch-class group. The zone propagation and FDN remain
on the acoustic clock. Native histories and lookup tables are allocated at
load time. Python prepares the tuning states and warms the kernels off the
callback. The existing Python callback uses NumPy scratch buffers and
Python object bookkeeping.

Width changes rotate live pan coefficients over about 25 ms on the
physical source clock. This keeps the level through the ramp and retains
the active pipe, propagation history and FDN. The native console applies
the same transition when switching a zone layout. In Studio, editing
positions or changing the room creates a new preview layout.

## Catalogue assumptions

All 30 historical instruments retain their stop names, existing case
coordinates, acoustic gains and voicing. Where within-zone windchest data
is unavailable, the assignments are editorial approximations:

| Context | Layout | Zone width |
| --- | --- | ---: |
| German Baroque and French Classical | C / C-sharp sides | 50% |
| English, Alsatian and French Romantic manuals | Mirrored chromatic runs | 32% |
| Neo-Baroque, Eclectic and Neoclassical manuals | Symmetrical | 44% |
| Pedal chests | C / C-sharp sides | 50% |

Every catalogue organ uses 75% global width and small alternating offsets
for up to five ranks. These settings describe a plausible arrangement
within each existing source cluster. See [the catalogue](CATALOGUE_30.md)
and [source placement notes](LAYOUT_RESEARCH.md) for historical context.

The seven chamber additions use 20% zone width and Great source centroids
0.90 m apart. This is a compact placement estimate. The eight educational
compositions inherit both the global width and the retained zones from Sézanne.


## Performance audit

The Windows x64 Release benchmark used the existing pre-change
`build-core-ninja/organ_core.lib` and the rebuilt native core. Both were
linked to the same benchmark source. Timing used 48 blocks per case after
4,096 warm-up frames at 48 kHz. The 99th percentile uses nearest rank,
which is the maximum of 48 observations. A deadline miss means that
rendering exceeded the block length divided by 48 kHz. Memory is process
working set sampled after loading the bank.

Run `organ_stereo_benchmark <instrument.organ.json> all|default [pipes frames]`
from a Release build. The default matrix requests 16, 32, 64, 128, 256 and
512 pipes with 64, 128, 256 and 512-frame blocks. The score selects keys from
MIDI 48 upward across divisions and retains the actual sounding-pipe count.
The matrices cover −80 and −6 dB wet, equal temperament at A440 and A415,
and Werckmeister III at A440.

| Registration | Zones | Actual sounding pipes | A440 median change in mean time | A440 median change in median time | Working set before → after |
| --- | ---: | --- | ---: | ---: | ---: |
| Harlton, all stops, flues only | 2 | 16, 32, 64, 128, 168 | +7.53% | +5.40% | 9.14 → 9.41 MiB |
| Le Havre, default foundations, flues only | 6 | 16, 32, 64, 128, 150 | +18.49% | +15.38% | 18.76 → 18.95 MiB |
| Rouen, all stops, mixtures, mutations and reeds | 8 | 13, 31, 62, 126, 251, 509 | +0.60% | +0.94% | 33.68 → 34.45 MiB |

Each percentage is the median of matched case changes at A440 equal
temperament across both wet settings and all block sizes. The working set
figures are medians across the matrix. The 5% goal was met in the Rouen
matrix and exceeded in the two smaller workload matrices. Host scheduling
and frequency drift were significant. Take the short-run timings as
comparative observations on this workstation.

Rouen used 4–125 reed pipes across the tested voice counts. Additional
Vimoutiers tutti measurements covered exactly 256 and 512 active pipes,
including 80 and 160 reeds, respectively. All 48 blocks missed the deadline
on both builds in each of these high-load cases. Representative A440 equal,
−6 dB wet results are in microseconds.

| Pipes | Block | Budget | Mean before → after | Median before → after | p99 before → after |
| ---: | ---: | ---: | ---: | ---: | ---: |
| 256 | 128 | 2,667 | 9,055 → 9,215 | 8,903 → 9,117 | 10,110 → 10,476 |
| 256 | 512 | 10,667 | 38,855 → 38,436 | 38,335 → 37,912 | 44,821 → 43,035 |
| 512 | 128 | 2,667 | 18,538 → 19,386 | 18,367 → 18,734 | 29,128 → 51,152 |
| 512 | 512 | 10,667 | 83,322 → 81,862 | 82,140 → 78,387 | 108,552 → 128,947 |

At 32 pipes with 128-frame blocks, a separate three-pass test ran the baseline,
the current engine at zero width, and the same engine at catalogue width.
Median render time at A440 was 735 → 869 → 694 µs at −80 dB wet and
662 → 1,142 → 701 µs at −6 dB wet. These timings varied too much to attribute
an end-to-end difference to the panner alone. At −6 dB wet the current stereo
run measured 701 µs at A440 equal, 822 µs at A415 equal, and 1,506 µs at A440
Werckmeister III. These comparisons include changes in source-sample count.
The native engine still advances its FDN when the wet output is muted.

A native kernel probe measured the components separately for 200 blocks of
128 frames, using Le Havre's acoustic coefficients and a fixed synthetic
input. The one-lane and two-lane pitch runs share one A415 clock. The early
comparison measures propagation overhead after the pipe accumulation.

| Isolated component | Mean µs | Median µs | p99 µs |
| --- | ---: | ---: | ---: |
| One early zone, Mid | 14.37 | 13.70 | 32.90 |
| One early zone, Mid/Side | 14.62 | 14.30 | 20.00 |
| Shared late FDN, active | 107.11 | 100.85 | 185.30 |
| Pitch conversion, one active lane | 16.08 | 16.10 | 17.50 |
| Pitch conversion, two active lanes | 25.87 | 25.60 | 27.50 |

A Python MIDI Offline spot check used a 10-pipe Le Havre registration with
flue, reed and mutation ranks. At A440 equal with −6 dB wet, 32 blocks of
256 frames gave mean / median / p99 times of 3.14 / 2.78 / 4.30 ms
before and 3.05 / 2.81 / 4.01 ms at catalogue width. This is a
representative single registration. Process memory figures above are native.

The complete [benchmark data](PIPE_STEREO_BENCHMARK.csv) provides mean,
median, p99, deadline misses, memory, clipping counts and stereo energy
for 966 workload rows. `before` is the pre-change core, `after` uses the
catalogue width, and `centered` is the current core at zero width.
Temperament indices 0 and 2 mean Equal and Werckmeister III.
See [benchmark source](../sources/windows/VibeOrganPlugins/tests/benchmark_pipe_stereo.cpp) for the
measurement procedure.

## Signal and compatibility audit

- At zero width the native La Clusaz render with 49 active pipes was
  bit-identical before and after the change (three seconds, two channels).
  Python MIDI Offline also reproduced the original samples exactly for
  Le Havre with ten pipes, six tuning/wet combinations and release tails.
  The Python reference came from the workspace's pre-change source archive.
  The current native reader also loaded and rendered a pre-change v2 bank.
- Across those six Python runs, widening changed stereo RMS by −0.072 to
  +0.011 dB and mono-fold RMS by −0.036 to +0.003 dB. Peak samples ranged
  from 0.070 to 0.324 at catalogue width. The source panner uses only
  positive left/right gains. Stereo phase differences still follow the
  room propagation and diffuse field.
- The 30-instrument full-division preview check enabled every stop and
  sampled MIDI 60, 61 and 69 within each division's compass. All previews
  stayed below clipping. The highest sample was 0.929611 in Sézanne.
  Heavily overloaded native registrations clipped on both revisions.
  Aggregate clipped-frame counts fell in the three full matrices. Some
  individual cases gained clipping, including the 512-pipe Vimoutiers
  case at A440, −6 dB wet and 512-frame blocks (1,884 → 1,905).
- The Python and native physical-pipe tests for Le Havre's Montre 8 used
  MIDI 60 at A440 equal, A415 equal, and A465 quarter-comma meantone.
  The maximum observed error was 0.013 cent. The Basson-Hautbois 8 at
  the same key and tunings stayed within 0.069 cent in native and MIDI
  Offline. The synthetic converter tests also exercise the supported
  pitch limits and temperaments.
- The native block-partition test compares samples exactly across six host
  rates with width transitions, tremulant, gate release and reattack,
  including at unequal temperament. Python's width test compares two
  block partitions through a held-note width change in each direction.
  These tests verify continuity of state and timing. No listening
  assessment was performed.
- The native coefficient comparison for Harlton covered 216 pipes and
  found a maximum absolute coefficient/response difference of
  1.35 × 10⁻¹² against the independent Python reference. Native and
  Python physical renders use different noise sequences, so their
  cross-engine waveform comparison is functional.
- Updated the portable regression checks for off-grid MIDI section splits,
  platform-dependent line endings and last-bit rounding of generated voice
  coefficients. The geometry checks compare the original zone coordinates
  independently of their new local stereo configuration.
- The native CLAP, VST3 and standalone targets built. All eight native
  CTest regressions passed, including loading all 38 catalogue and
  composition documents. The Studio GUI
  smoke test could not initialize Tcl/Tk in this environment. A visual
  inspection at 800 × 600 and host-driven plugin state restore remain
  unverified.
