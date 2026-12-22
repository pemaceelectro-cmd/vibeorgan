# Room acoustics: image sources and coupled volumes

How the native engine renders the church, since the scattering delay network (SDN) of versions
0.4 to 0.6 was replaced (December 2026). The design values and their sources are in
[REVERB_RESEARCH.md](REVERB_RESEARCH.md); the SDN documents (`SDN_*.md`) are historical.

## Signal path

```
pipes of a zone -> stereo bus of the chest (C end, C-sharp end, positions of the pipes)
    -> direct sound
    -> image sources, orders 1 and 2, of both ends of the chest to both microphones
       specular part -> early reflections
       scattered part -> five all-passes per microphone -> early reflections
    -> late send
sum of the late sends -> three all-pass diffusers per channel
    -> LateReverb: one network, or two in parallel
    -> microphone coherence, width, band gains -> wet mix
```

| File (`sources/windows/VibeOrganPlugins/src`, mirrored in `sources/linux/core/engine/src`) | Role |
| --- | --- |
| `dsp/RoomAcoustics.h` | Direct sound and image sources of each zone, scattering of the early reflections. |
| `reverb/LateReverb.*` | Shared late field: both modes, switching, microphone coherence. |
| `reverb/FeedbackDelayNetwork.*`, `Float4.h` | One 32-line network, four lines at a time. |
| `reverb/BandFilter.*`, `Bands.h` | Eight-band filters (gain and seven shelves). |
| `reverb/Atmosphere.*` | Air absorption, ISO 9613-1. |
| `reverb/LegacySpaces.h` | Decays of the 24 retired SDN spaces, document upgrade. |
| `RoomCompiler.cpp` | Geometry and gains written in the bank. |

## Image sources of each zone

Every zone (one side of a division) has its own position in the room, hence its own direct sound
and its own reflections from the walls, floor and ceiling (24 images of orders 1 and 2).

A windchest is wide. The zone is therefore a stereo source: the pipe layout spreads the pipes
between the two ends of the chest, and the images are computed separately for each end and each
microphone (four lists per zone). Pipes at the two ends reach the listener with different delays
and levels, in the reflections as well as in the direct sound. With both ends fed equally the
early energy is the one of a point source.

The optional zone field `source_width` gives the distance between the two ends, 0 to 20 m. When
it is absent, the distance to the other side of the division is used, limited to 0.5 to 6 m
(2 m for a zone without a partner). The stereo width settings of the zone and of the organ keep
their meaning (see [PIPE_STEREO.md](PIPE_STEREO.md)).

### Scattering

A church is not a box with smooth walls. Piers, vaults, mouldings, chapels and pews scatter part
of the sound at every bounce. Purely specular images of a box sounded boxy (December 2026): the
floor reflection reached the microphones 2 to 4 ms after the direct sound and only 0.5 to 1.5 dB
below it, a comb filter with notches between 130 and 400 Hz, and the first 50 ms were a handful of
isolated echoes.

Each image keeps a specular part, `(1 - s)^k` of its energy for `k` bounces, with `s` = 0.5 for
walls and ceiling and 0.85 for the floor (pews and chairs at grazing incidence). The rest keeps its
delay but goes to a separate sum per microphone, which five Schroeder all-passes (gain 0.6,
1.3 to 14 ms, scaled by the mean free path / 12 m, between 0.6 and 1) spread into a dense cluster of
the same energy. The two microphones use different lengths, so the scattered field is
decorrelated. The early energy is kept, the late field and the decay times are unchanged; C80
falls by 0.4 to 0.7 dB because the clusters reach past 80 ms. To keep the example organs on their
C80 target, release 0.7.1 calibrated their `late_gain` again: 5 to 9 % lower (0.3 to 0.8 dB), and
12 % lower for the composition demos. The table below was measured before that recalibration.
The per-zone inputs of the late networks (see below) changed the late level at the microphones
by organ, so the example organs were calibrated once more: `late_gain` moved by -13 % to +10 %
(0.05 to 1.2 dB), and by -6 % for the composition demos. The early diffuse field of the late networks
(see below) raised C80, so release 0.7.2 calibrated them again: `late_gain` is 12 to 50 % higher
than in 0.7.1 (1.0 to 3.5 dB), and 29 % higher for the composition demos. Release 0.7.3
regenerated the rooms with the [measured decay shapes](REVERB_RESEARCH.md#decay-shapes-from-measured-churches);
`late_gain` moved by -5 to +2 %. The example rooms are
calibrated on Windows, with `python python/update_example_rooms.py` on the native library of
`build/core`.

Example organs 02 (cathedral) and 05 (stone church), impulse on the Great:

| | Strongest reflection | Coloration, 0 to 20 ms (1/6 octave, std) | Echo density, 0 to 50 ms | C80 |
| --- | ---: | ---: | ---: | ---: |
| 02, specular (0.7.0) | −6 dB | 3.8 dB | 0.09 | −1.3 dB |
| 02, scattered | −8 dB | 1.7 dB | 0.44 | −2.0 dB |
| 05, specular (0.7.0) | −0.5 dB | 2.8 dB | 0.26 | +2.5 dB |
| 05, scattered | −6 dB | 1.7 dB | 0.65 | +2.1 dB |

Echo density is the normalised echo density of Abel and Huang (1 for a diffuse field). In the
cathedral the music is about 2.5 dB quieter (RMS) than in 0.7.0, because the floor reflection no
longer doubles the bass of the direct sound.

## Late reverberation

All the zones share one late field. `acoustics.room.late_network` selects it:

| Value | Networks | Decay |
| --- | --- | --- |
| `"single"` | One feedback delay network (FDN) | One exponential: chapels, single naves, hall churches. |
| `"coupled"` | Two FDNs in parallel | Sum of two exponentials: a nave coupled to aisles, transepts, choir or domes. |

Without the field, rooms of at least 2 500 m³ are coupled. The mode can be changed while
playing, without a click: the previous network fades out and the other one takes the input.

Two diffuse volumes joined by an opening have exactly this solution: each decay is a sum of two
exponentials. The second, slower one belongs mostly to the volume behind the arches. It starts
below the first and dominates the end of the decay.

| Field | Range | Default | Meaning |
| --- | --- | --- | --- |
| `coupled_decay_ratio` | 1 to 4 | 1.6 | Decay time of the second volume relative to the first, without air absorption. |
| `coupled_level_db` | −40 to 0 | −9 | Level of the slow decay relative to the fast one, at the start. |
| `direct_gain` | 0 to 4 | 1 | Level of the direct sound. |
| `air_temperature`, `air_humidity` | °C, % | 20, 50 | Air absorption shared by both volumes. |

- **Decay.** `rt60_bands` is the T30 (−5 to −35 dB) of the late field in both modes. In the
  coupled mode the two decay times are solved per octave so that their sum has this T30. Air
  absorption is common to both volumes, so their decays converge at 8 kHz.
- **Level.** Both modes have the same late energy per octave band. `late_gain` and
  `band_gain_db` scale it.
- **Network.** 32 delays with a short all-pass each, an eight-band attenuation filter per line,
  random signs and a 32 × 32 Hadamard matrix. The matrix is constant: the FDN is not modulated,
  because a moving matrix made held notes fluctuate by 5 to 6 dB (less than 2 dB here).
- **Inputs of the zones.** Each zone enters the networks on its own pair of unit input vectors
  (random signs seeded by the zone, leaning towards the output on its side by half its lateral
  position, measured by the time difference of its direct sound). The tails of two zones are
  therefore uncorrelated (largest cross-correlation 0.05 to 0.10 against 0.88 to 0.95 with one
  shared input), as from two places in a real church, and each zone puts the same energy in the
  network. The lean is small in practice: seen from the microphones, the zones of a case are close
  together (0.1 to 0.3 dB between left and right in the first 300 ms). Cost: about 0.7 % of one
  core more with eight zones sounding.
- **Early diffuse field.** A network returns its input only after its shortest line (about half
  the mean free path), and its echo density builds up over a few passes: alone, the late field
  starts 20 to 45 ms after the direct sound and is sparse until then. At `prepare`, the impulse
  response of each network is analysed in octave bands against the exponential of the band's
  own decay, fitted where the network is mixed. 35 % of the missing energy
  (`LateReverb::earlyFieldShare`) is filled with velvet noise (pulses of random place and sign,
  0.5 ms apart for the first 10 ms, then up to 2 ms apart) fed by the inputs before the diffusers
  and coloured by the network's output filter. The fill stops where the network reaches 95 % of
  its asymptote (75 to 300 ms in the example organs). The coupled mode has one field for the fast
  and slow networks together. A full fill would make the late field a whole exponential from the
  direct sound on; with the direct sound and the image sources, C80 would then stay 1.5 to 2.8 dB
  above the trend of measured churches whatever `late_gain`. With 35 %, the echo density of the
  first 20 ms of the example organs rises from 0.27–0.35 to 0.36–0.50 (the image sources still
  dominate there). Cost: about 0.6 % of one core.
- **Stereo.** The two outputs are decorrelated. A mid/side stage then restores, below the
  frequency set by the microphone spacing, the coherence that the two microphone patterns have
  in a diffuse field. `stereo` scales the width.
- **Silence.** A network stops computing after its tail (1.4 times the longest decay plus one
  second), so an idle room costs nothing.

`size`, `diffusion`, `modulation`, `spin` and `wander` only drive the Python reference path
(`vibeverb_dsp.py`, one modulated FDN); the editors hide them.

## Cost

Intel i7-7700HQ, 48 kHz, every zone sounding: direct sound, image sources and late field of an
example organ, share of one core. Pipes are not included.

| Late reverberation | One core |
| --- | ---: |
| One FDN | 5 to 6 % |
| Coupled volumes | 7 to 8 % |
| SDN (0.6.6) | 13 to 19 % |

`organ_late_reverb_benchmark` measures it.

## Level compared with 0.6.6

Six chords on the full Great of the ten example organs, A-weighted: the mean level is the same as
in 0.6.6 (0.1 dB), each organ within 3 dB because most rooms changed. An unweighted meter can
read up to 5 dB less: the SDN amplified the content below 20 Hz, which is inaudible, by about
20 dB.

The same 14 seconds of music, with the same stops, on three example organs (0.7.0 against 0.6.6):

| Organ | Level, A-weighted | Final decay | Left/right correlation, 100 to 200 Hz |
| --- | ---: | ---: | ---: |
| 02 French Symphonic, cathedral | −1.6 dB | 7.0 s (6.3 s) | 0.77 (0.56) |
| 01 Central German Baroque, gallery church | +0.6 dB | 2.4 s (2.3 s) | 0.57 (0.28) |
| 05 French Romantic, stone church | −1.7 dB | 3.5 s (3.3 s) | 0.80 (0.41) |

The bass is more centred than before, because two microphones close to each other receive nearly
the same long waves. Higher bands vary with the organ. These are measurements, not a listening test.

## Using it

- **Plug-in:** Acoustics page, *Single volume (one FDN)* or *Coupled volumes (two FDNs)*. The
  parameter keeps its index. Sessions saved by 0.4 to 0.6 open with the coupled volumes.
- **VibeOrgan Studio (Windows, Linux, Python):** acoustics window, *Late reverberation* tab. The
  *Chest width* field is with the selected source.
- **VPO:** the room and zone forms of the organ editor.
- **C++:** `Engine::setLateNetwork`, `lateNetwork`, `defaultLateNetwork`. **C ABI 5 and Python:**
  `vo_late_network`, `vo_late_default`, `NativeEngine.set_late_network`.

## Documents and banks of earlier versions

Organ documents need no change. At loading, `late_engine`, `sdn_space`, `sdn_decay` and the
`sdn_*allpass*` fields are removed. If the document used the decay of its SDN space, this decay is
written in `rt60_bands` (`legacySpaces`); otherwise the RT60 bands already describe the room. The
volumes then follow the size of the room. The result sounds close, not identical.

Compiled banks are now `ORGAN_NATIVE_8`. Banks of versions 1 to 7, stored in the sessions of the
plug-in, still load. Earlier releases cannot open documents saved with the new fields.

## Tests

- `reverb_regression`: T30 per band in both modes, level, early diffuse field, coherence,
  independence from the block size, silence, live switching, legacy documents.
- `acoustic_integration`: image sources of the two ends of a chest, equal loudness of the two
  modes, older banks, switching while playing.
- `python python/test_zones.py --measure`: T30 and C80 of the 40 presets on the native engine.

## Adding or changing a preset

Edit `PROFILES` in `python/church_presets.py`, build `vibeorgan_native`, run the module
(it calibrates the late gain on the C80 target), then `python/update_example_rooms.py` to copy
the rooms into the example organs.
