# Patents and VibeOrgan

This page lists the patents that could concern the techniques used by VibeOrgan, and their
status. It was written on 2026-12-16 from public sources (Google Patents, papers and
manufacturer pages). It is not legal advice: no patent attorney has read it, and the search
is not a freedom-to-operate study. Google Patents marks its legal status as an assumption,
not a legal finding; check any date that matters on the patent office's own register
(USPTO, EPO).

## Summary

| Technique in VibeOrgan | Patent | Holder | Status (Google Patents) | Assessment |
| --- | --- | --- | --- | --- |
| Scattering delay network (SDN): late reverberation of versions 0.4.0 to 0.6.6, since removed | [US 8,908,875 B2](https://patents.google.com/patent/US8908875B2/en) | E. De Sena, Z. Cvetković, H. Hacıhabiboğlu | Active, United States only, until about 2032-11-28 | Concerns those versions only. See [the SDN patent](#the-sdn-patent-us-8908875-b2). |
| Parameter fitting of the pipe models | [US 11,615,774 B2](https://patents.google.com/patent/US11615774B2/en) and family (EP 3837680 B1, CN, JP, KR) | Viscount International, Università Politecnica delle Marche | Active until about 2040-04-18 | Not used: VibeOrgan has no neural network and does not fit parameters to recordings. |
| Physical model of the flue pipes | [US 7,442,869 B2](https://patents.google.com/patent/US7442869B2/en), [EP 1609133 B1](https://patents.google.com/patent/EP1609133B1/en) | Viscount International | Expired on 2024-03-25; lapsed in every European state | Free. |
| Late reverberation: feedback delay networks (FDN), one or two in parallel | [US 5,491,754](https://patents.google.com/patent/US5491754) | France Telecom (J.-M. Jot, A. Chaigne) | Expired (filed in 1993) | Free. |
| Digital waveguides (resonators, delay lines) | Stanford and Yamaha portfolio (Sondius) | Stanford University, Yamaha | Early patents expired | Free for the classic techniques. |
| Wind supply and its pitch effects | [US 5,508,472](https://patents.google.com/patent/US5508472A/en) | (1996 patent) | Expired | Free. |
| Other active reverberation patents found | [US 8,204,240 B2](https://patents.google.com/patent/US8204240B2/en), [US 10,043,509 B2](https://patents.google.com/patent/US20170323632A1/en), [US 11,049,482 B1](https://patents.google.com/patent/US11049482B1/en) | B. Neunaber; Fraunhofer; J. S. Abel | Active until 2031, about 2030 and 2034 | Other structures; not used by VibeOrgan. |
| Piano model of Modartt | [US 7,915,515 B2](https://patents.google.com/patent/US7915515B2/en) | Modartt | Active until about 2027-10-20 | Strings and soundboard only; not used. |

A rule of thumb: in the United States, a patent filed before December 2006 has expired today
(20 years from filing; 17 years from grant for applications filed before June 1995), except
for rare term extensions. A patent still in force cannot validly claim a technique that was
public more than one year before its filing, but it can claim a later improvement of it.

## The SDN patent (US 8,908,875 B2)

The source code of VibeOrgan no longer contains an SDN: feedback delay networks replaced it in
December 2026. The notes below concern versions 0.4.0 to 0.6.6, which remain published.

- *Electronic device with digital reverberator and method*, filed on 2012-02-02 by King's
  College London, granted on 2014-12-09, assigned to the three inventors in 2018. The
  12th-year maintenance fee was paid on 2026-06-03, so no fee is left to pay. The 2015
  TASLP paper on the SDN states that its method is protected by this patent.
- No family member outside the United States. A US patent covers making, using, selling,
  offering or importing in the United States only.
- The independent claims require surfaces with junctions, each junction connected to every
  other junction by a bidirectional delay line, a source node and a receiver node connected
  by unidirectional delay lines, and absorption filters on the lines.
- VibeOrgan's SDN had nodes on the surfaces, injection and output taps, and absorption
  filters on every line. Its presets did not connect every node to every other node (2 to
  8 connections per node), its lines carried all-pass sections and its volumes were coupled
  through openings. These differences do not settle the question (a court may also apply
  the doctrine of equivalents).
- The coupled-volume SDN (Atalay et al., 2022) and the later SDN papers of the same
  authors are publications; no other patent of these authors on reverberation was found.

Full note: [docs/SDN_IMPLEMENTATION.md](docs/SDN_IMPLEMENTATION.md#us-patent-on-the-sdn).

## Other patents, technique by technique

### Pipe synthesis

- **Viscount, US 7,442,869 B2 and EP 1609133 B1** (Physis organs). Filed in 2004, priority
  2003-03-28 (Italy). Claim 1 builds a harmonic sequence from a sinusoidal oscillator,
  shapes a noise sequence with it, and passes both through a closed delay loop. The
  whole family has expired or lapsed (US and EP on 2024-03-25; Canada, Japan and Korea for
  unpaid fees; GB, France, Germany, Italy and the Netherlands in 2022-2023). It no longer
  restricts anyone.
- **Viscount and Università Politecnica delle Marche, US 11,615,774 B2**, *Generation system
  of synthesized sound in music instruments* (Physis Plus). Priority 2018-08-13 (Italy),
  granted 2023-03-28, active until about 2040-04-18. Family: EP 3837680 B1 (granted on
  2022-04-06; status in each state not checked), CN, JP and KR (active). Claim 1 estimates
  the parameters of a physical model (for example an organ pipe) from features of a
  recorded sound with several neural networks, keeps the model closest to the recording by
  acoustic distance, then refines the parameters by a random search.
  - VibeOrgan does not do this. Its tools (`python/generic_organs.py`, `reed_levels.py`,
    `style_levels.py`, `jet_drive_trims.py`) fit levels, tuning and trims by rendering
    VibeOrgan's own model and comparing it with numeric targets taken from the literature.
    There is no neural network and no recorded sound.
  - Keep it that way: estimating pipe parameters from recordings with neural networks
    would come close to this patent, also in Europe.
- **Jet-drive flue model** (Coltman 1968, Fletcher 1976, Auvray et al. 2016), **mouth
  radiation impedance** (Levine and Schwinger 1948) and the reed model: academic work; no
  patent was found on them. The jet-drive model is also the basis of Modartt's Organteq,
  for which no organ patent was found.
- **Modartt, US 7,915,515 B2** (Pianoteq): a presynthesis module computes the damping and
  frequency of each partial from string and soundboard parameters, then a real-time module
  adds the partials. It concerns stringed keyboard instruments and modal synthesis, which
  VibeOrgan does not use. Active until about 2027-10-20 (European family ceased).
- **Digital waveguides**: the early Stanford patents licensed to Yamaha (Sondius-XG, more
  than 400 patents and applications in 1997) have expired for the classic techniques
  (bidirectional delay lines, loss filters, nonlinear excitation).

### Wind, tremulant and console

- **US 5,508,472** (1996) emulates the pitch effects of the wind regulators of a pipe organ
  in an electronic organ, with groups of voices sharing a regulator model. Expired.
- No recent patent of Allen, Rodgers, Johannus or Roland on wind or tremulant simulation was
  found. Allen describes its tremulants as sampled.
- Temperaments, couplers, combination pistons and the crescendo pedal are old organ
  practice and are not patentable as such.

### Room acoustics

- **Image sources** for the early reflections (Allen and Berkley 1979), **Schroeder
  all-pass diffusers** (1961), **Hadamard and Householder mixing**, **Eyring decay** and **ISO 9613-1
  air absorption**: published decades ago; no patent in force.
- **Feedback delay network**, US 5,491,754 (Jot and Chaigne, France Telecom, filed in 1993):
  expired. VibeOrgan uses one such network, or two in parallel for coupled volumes. The
  parallel sum of two reverberators is an old technique; no patent on it was searched for
  specifically.
- **US 8,204,240 B2** (Neunaber, until 2031): a specific topology of N-1 filtered delay
  branches summed in an amplifier that feeds the branches back, plus a separate output
  chain. Not VibeOrgan's structure.
- **US 10,043,509 B2** (Fraunhofer, published as US 2017/0323632 A1, about 2030): a
  reverberator that splits the signal into subbands, each with its own loop delay.
  VibeOrgan filters eight bands inside one network with the same delays for all bands; it
  does not split the signal into subband reverberators. The status of the granted patent
  itself was not checked.
- **US 11,049,482 B1** (Abel, until 2034): reverberation by parallel resonant mode filters.
  VibeOrgan does not use modal reverberation.

## Formats and libraries (licences, not patents)

- **VST 3**: SDK 3.8.1, under the MIT licence since version 3.8 (October 2025). "VST" is a
  trademark of Steinberg; follow `VST3_Usage_Guidelines.pdf` of the SDK.
- **ASIO**: the ASIO SDK is compiled into the PortAudio DLL under its GPLv3 option; see
  [sources/windows/VibeOrganVPO/README.md](sources/windows/VibeOrganVPO/README.md).
  "ASIO" is a trademark of Steinberg.
- **CLAP** (MIT), **PortAudio** (MIT), **nlohmann/json** (MIT), **iPlug2** (zlib-like
  licence), **MIDI**: no patent licence is known to be needed.

## What was not done

- No search in the full-text databases of the EPO, JPO or CNIPA, and no search of patents
  that exist only in Asia.
- No reading of every claim of every patent: several claim summaries come from the Google
  Patents pages, not from the official documents.
- No opinion on validity or infringement.

## Before a commercial release in the United States

1. Ask a patent attorney for a freedom-to-operate opinion on the version to be released.
2. Do not release versions 0.4.0 to 0.6.6 there without an opinion on US 8,908,875 B2, or a
   licence. Because VibeOrgan is under the GPL v3, a licence that does not cover every
   recipient cannot be used (section 12 of the GPL).

Sources:
[Google Patents](https://patents.google.com/) (pages linked above);
C. Pykett, [observations on physical modelling patent US7442869](http://www.colinpykett.org.uk/physical-modelling-viscount-organ-patent.htm);
De Sena et al., [Efficient synthesis of room acoustics via scattering delay networks](https://arxiv.org/abs/1502.05751) (2015);
[Modartt company](https://www.modartt.com/about) and [Organteq physical modelling](https://www.modartt.com/organteq_physical_modeling);
[Digital waveguide synthesis](https://en.wikipedia.org/wiki/Digital_waveguide_synthesis) and [Stanford News, Sondius-XG](https://news.stanford.edu/pr/97/970709sondiusxg.html);
[VST 3 licence](https://steinbergmedia.github.io/vst3_dev_portal/pages/VST+3+Licensing/VST3+License);
[Allen Organ Company, about](https://allenorgan.com/about.html).
