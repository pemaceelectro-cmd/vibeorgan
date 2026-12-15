# VibeOrgan 0.0.1 — optimisations scalaires et stabilité

Base : SharedFDN_Examples. Les exemples, l'accord nominal, la précision double,
les facteurs de suréchantillonnage, les durées de relâchement et le schéma JSON
sont conservés. Aucun noyau SIMD explicite ajouté, aucun fast-math global.

## Moteur natif
- Rendu par tuiles de 64 échantillons, tuyau par tuyau, avec accumulation des
  zones dans l'ordre initial des tuyaux. Meilleure localité mémoire, sans
  stockage dynamique dans le rendu ni calcul anticipé au-delà d'un événement MIDI.
- Noyaux spécialisés à la compilation pour bouche ouverte/bouchée, anche et
  facteurs 1/4/8/16. Enveloppes et inverses de normalisation précalculés.
- Mélange wet/dry mis en cache et LFO récursif lorsque la fréquence est stable,
  resynchronisé tous les 256 échantillons ; lissage conservé pendant les variations.
- Trajets acoustiques précalculés et buffers d'historique ajustés au délai maximal.
- Cache incrémental des touches MIDI et cache des conversions gain/wet en dB.
- Tables du convertisseur FIR partagées et précalculées hors rendu.
- RealtimeExchange : transfert de propriété par pointeurs atomiques, publication
  côté contrôle, consommation à la frontière de bloc et récupération différée.
  Le callback ProcessBlock ne prend plus le mutex de chargement/sauvegarde.
  Le dernier moteur retiré peut rester en mémoire jusqu'au prochain rafraîchissement
  GUI, chargement ou destruction du plugin si l'interface est fermée. Le host doit
  respecter le cycle de vie normal (pas de destruction concurrente au rendu).

## Python
- FDN : curseurs circulaires incrémentaux, calcul conditionnel des coefficients
  fixes, index des premières réflexions sans modulo par trajet.
- Historique des zones limité au plus long trajet ; cache de la géométrie du jet.
- Rendu MIDI hors ligne : workers optionnels 1 à 16, pool persistant pendant le
  rendu, regroupement des tuyaux par facteur de suréchantillonnage, réduction
  dans l'ordre d'origine. Le chemin par défaut reste séquentiel. Utilisation :
  `--workers 4` en CLI ou champ Offline workers de l'éditeur MIDI.

## Mesures Linux
GCC C++17 -O3, banque native précalculée du Havre (ancienne calibration à 48 kHz,
pas une nouvelle compilation des JSON). Benchmark shared FDN : médianes de 3
mesures, temps de calcul pour une seconde audio, avant/après.

| Scénario | Avant | Après |
|---|---:|---:|
| 1 zone, 6 tuyaux | 57.111 ms | 45.676 ms |
| 6 zones, 40 tuyaux | 320.238 ms | 268.033 ms |
| Queue seule | 29.962 ms | 23.871 ms |

Python/Numba : 188 blocs de 256 échantillons, médiane de 5 mesures, FDN partagé
avant et après, signaux pseudo-aléatoires identiques, sans synthèse des tuyaux.

| Zones | Avant | Après |
|---|---:|---:|
| 1 | 56.816 ms | 40.197 ms |
| 2 | 61.098 ms | 41.668 ms |
| 6 | 105.656 ms | 65.805 ms |

Offline : 80 tuyaux, 24 blocs de 1024, notes et relâchements, 1 worker 260 ms,
4 workers 354 ms (bit à bit identique). La parallélisation n'est donc pas activée
par défaut. Résultats indicatifs, dépendants de la machine.

## Tests
- Comparaison C++ de 308400 valeurs float stéréo : 30 valeurs différentes,
  erreur maximale 3.7253e-9, RMS 6.9251e-12, aucune valeur non finie.
- Invariance bit à bit selon le découpage des blocs à 44100, 48000, 88200,
  96000, 176400 et 192000 Hz, notes/réattaques et tremblant.
- Console : 16512 combinaisons de claviers, MIDI/souris, routage, Panic.
- Échange atomique : 100000 publications, récupération concurrente,
  compteur de destructions exact, ASan/UBSan sans diagnostic sur ce test.
- Python : superposition FDN, continuité par blocs, wet/dry, désaccordage,
  comparaison workers, 5 tests MIDI offline.
- Pas de compilation iPlug2/Windows ni du chargeur JSON dans cet environnement.
  Le test de concurrence n'est pas une preuve formelle de sûreté ni un test TSAN.

## Reproduction
`sources/windows/VibeOrganPlugins/tests/benchmark_shared_fdn.cpp` prend une banque native en argument.
`sources/windows/VibeOrganPlugins/tests/render_comparison.cpp` prend la banque native puis un chemin de sortie
brute pour comparer les versions. `render_tile_test` prend un JSON en CMake ou
une banque native en compilation indépendante avec TILE_TEST_BANK.
`python/benchmark_scalar_optimizations.py` mesure les 1/2/6 zones.
`python/tests/test_offline_parallel.py` compare les workers.

## Travaux non réalisés
Pas de pool multicœur dans le callback natif : dépendances d'ordonnancement
hôte et risques de dépassement d'échéance non validés. Pas de nouvelle réduction
adaptative du suréchantillonnage ni de raccourcissement des relâchements :
ils exigent une nouvelle calibration acoustique et des tests de clics. La
réorganisation mémoire est limitée au parcours par tuiles, pas une conversion
intégrale SoA. Le test d'accord exhaustif de tous les exemples reste distinct.
