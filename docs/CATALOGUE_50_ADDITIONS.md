# Catalogue additions 41–50

These ten self-contained instruments bring the catalogue to 50. The recipes
are in `python/catalogue_extra.py`. The visible stop names, their order, the
division sizes and the compasses follow the cited pages, which were read on
3 December 2026. Rank models, mixture breaks, relative levels and room
settings are editorial estimates. The models use the engine's A440
equal-tempered reference. Historical pitch and temperament from the sources
are noted below.

| No. | Instrument | Source evidence and model decisions |
| --- | --- | --- |
| 41 | Freiberg Cathedral, Gottfried Silbermann 1714 (III/44) | The Hauptwerk is on the great ID, the Oberwerk on swell and the Brustwerk on positive. The C, D – c3 / C, D – c1 compasses are kept, so low C-sharp is silent. The Untersatz 32 is a 16 + 10 2/3 resultant. The Echo V uses the Cornet model, and the ranks of the six-rank Pedalmixtur are editorial. The Quintadehn 8 is a 1933 Jehmlich remake. The source gives a¹ = 476.3 Hz and a meantone-like temperament. [Silbermann Society](https://silbermann.org/orgel/freibergdom-grosse-orgel/) |
| 42 | Glauchau, St. Georgen, Silbermann 1730 (II/27) | This is the disposition after the 1997/98 Eule reconstruction. The Cymbel, Sesquialtera and Vox humana are reconstructions. Low C-sharp is silent. The source gives 463.6 Hz and a modified Silbermann-Sorge temperament. [Silbermann Society](https://silbermann.org/orgel/glauchau-georgenkirche/) |
| 43 | Crostau, Silbermann 1732 (II/20) | The chromatic C–d3 manuals and C–c1 pedal are as published, and the Hinterwerk is on swell. The source gives 466 Hz and Neidhardt II. [Silbermann Society](https://silbermann.org/orgel/crostau/) |
| 44 | Rötha, St. Georgen, Silbermann 1721 (II/23) | The source prints no Oberwerk compass, so it is assumed equal to the Hauptwerk. Low C-sharp is silent. The organ has been in equal temperament since 1832. [Silbermann Society](https://silbermann.org/orgel/roetha-georgenkirche/) |
| 45 | Marmoutier, Andreas Silbermann 1710 (III/P, 28) | Each (B+D) bass/treble pair is one stop control. The Récit is C3–C5 and the pedal is 27 notes. The source gives A392. [Inventaire](https://inventaire-des-orgues.fr/detail/orgue-marmoutier-eglise-saint-etienne-fr-67283-marmo-stetie1-x/) |
| 46 | Ebersmunster, Andreas Silbermann 1732 (III/P, 29) | The Echo is on the swell ID. The Quarte 2 uses the flute model of the Quarte de Nazard. The source gives A392 and an unequal temperament. [Inventaire](https://inventaire-des-orgues.fr/detail/orgue-ebersmunster-eglise-saint-maurice-fr-67116-ebers-stmaur1-x/) |
| 47 | Paris, Saint-Antoine-des-Quinze-Vingts (III/P, 47) | Merklin installed Cavaillé-Coll's 1894 material here in 1909. The expressive Positif is on the positive ID, and the manuals are 61 notes with a 32-note pedal. The Bourdon 32 is a resultant. The Cor anglais uses the oboe model and the Fourniture III-V uses the harmonic II-V mixture. [Inventaire](https://inventaire-des-orgues.fr/detail/orgue-paris-eglise-saint-antoine-des-quinze-vingts-fr-75056-paris-stanto1-t/) |
| 48 | Decazeville, Cavaillé-Coll 1874 (II/P, 12) | The 20-note pedalboard has no ranks of its own, so the Great-to-Pedal coupler is enabled. [Inventaire](https://inventaire-des-orgues.fr/detail/orgue-decazeville-eglise-notre-dame-fr-12089-decaz-ndamev1-x/) |
| 49 | Bayeux Cathedral, choir organ, Cavaillé-Coll 1861 (II/P, 12) | The 2003 pedalboard has no ranks, so the Great-to-Pedal coupler is enabled. [Inventaire](https://inventaire-des-orgues.fr/detail/orgue-bayeux-cathedrale-notre-dame-fr-14047-bayeu-ndamev1-c/) |
| 50 | Les Andelys, Notre-Dame, Cavaillé-Coll 1891–92 (II/P, 24) | The current inventory disposition. The Montre 16 uses the principal bass model. [Inventaire](https://inventaire-des-orgues.fr/detail/orgue-les-andelys-eglise-notre-dame-fr-27016-andel-ndamev1-t/) |

Couplers other than the automatic pedal coupler of 48 and 49, and
tremulants, are not modelled. As for the earlier
instruments, all couplers can be engaged from the console.

Regenerate the ten files without touching the other examples:

```
cd python
python -c "from export_organs import export, ROOT; from catalogue_extra import EXTRA; export(ROOT, EXTRA)"
```
