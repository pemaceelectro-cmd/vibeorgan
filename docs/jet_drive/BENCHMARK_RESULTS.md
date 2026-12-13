# Étape 5 — Résultats de performance

Toutes les valeurs sont **mesurées** sur cette machine, sauf mention contraire. Aucune n'est extrapolée.

## 1. Conditions

- **Machine** : Intel64 Family 6 Model 158 (Coffee Lake), Windows 10 Famille 22H2 (19045), alimentation secteur. Un seul fil de rendu, priorité haute (`HIGH_PRIORITY_CLASS`, `THREAD_PRIORITY_HIGHEST`). Aucune autre charge lourde pendant les mesures.
- **Build** : Release, MSVC (Visual Studio 18), Ninja, `/O2 /Ob2`, sans `/arch` (SSE2) ni `/fp:fast`. Code de l'étape 5, optimisations comprises (§ 5).
- **Outil** : `VibeOrganPlugins/tests/benchmark_jet_drive.cpp` (cible `organ_jet_benchmark`, développement uniquement). Les deux modèles tournent **dans le même binaire** : l'outil réécrit l'orgue en mémoire avec `jet_drive = 0` (ancienne boucle) ou `1` (jet-drive) pour toutes les voix à bouche ; tout le reste du moteur est identique.
- **Instrument** : orgue d'exemple 47 (Saint-Antoine des Quinze-Vingts, 47 jeux, 4 claviers). Les exemples n'ont pas d'alimentation : l'outil ajoute un réservoir commun activé, aux valeurs par défaut de `python/wind_supply.py` (750 Pa, 40 cm², chute 0,04, 0,18 s), pour que le scénario « pression » fasse varier le vent (mesuré : 0,962 à 1,000).
- **Salle** : réverbération contournée (`setReverbBypass`), pour mesurer les tuyaux. Le coût de la salle est le même pour les deux modèles.
- **Polyphonie** : jeux à un rang de bouche, touches ajoutées en alternant les claviers à partir de C3, jusqu'au nombre demandé. Demandé → obtenu : 1 → 1, 16 → 16, 64 → 60, 128 → 128, 256 → 253, 512 → 510 tuyaux.
- **Scénarios** (une même chronologie, à chaque fréquence, taille de bloc et polyphonie) :
  - `attack` : 0,3 s après l'enfoncement simultané de toutes les touches ;
  - `steady` : 1 s de régime tenu ;
  - `tremulant` : 1 s, tremblant 5,5 Hz, profondeur 0,5 ;
  - `pressure` : la moitié des touches répétée (75 ms enfoncées, 75 ms relâchées), l'autre moitié tenue, 7 cycles : le réservoir varie ;
  - `reattack` : toutes les touches relâchées 25 ms toutes les 100 ms, 10 cycles ;
  - `release` : 0,8 s après le relâchement de toutes les touches.
- **Mesure** : temps mural de `Engine::render` par bloc (`steady_clock`). Budget = taille du bloc / fréquence. Un **dépassement** est un bloc plus long que le budget.
- **Matrice** : 44,1, 48 et 96 kHz × blocs de 64, 128, 256, 512 × 1 à 510 tuyaux × 6 scénarios × 2 modèles (CSV : `build/listening/jet-drive-step5/engine_full.csv`, non versionné ; tableaux régénérés par `bench_tables.py`). Une passe par configuration : la dispersion d'une passe à l'autre est de l'ordre de ±10 % sur les moyennes (§ 5.3).

**Lecture des dépassements.** Le moteur répartit normalement les tuyaux sur plusieurs fils (`prepareWorkers`) ; ici, un seul fil est utilisé pour comparer les modèles. Au-delà d'environ 120 tuyaux, un seul cœur ne suffit plus, avec l'un ou l'autre modèle : les dépassements mesurent la capacité d'un cœur, pas un défaut du moteur.

## 2. Synthèse

| Grandeur | Ancienne boucle | Jet-drive | Écart |
|---|---|---|---|
| Moteur complet, régime tenu, 510 tuyaux, 48 kHz, blocs de 256 : ns par tuyau et par échantillon | 150 | 177 | **+18 %** |
| Surcoût moyen du jet sur les scénarios hors relâchement (toutes tailles de bloc), selon la polyphonie | — | — | **+13 à +34 %** (16 à 510 tuyaux) |
| Tuyaux tenus en temps réel sur un cœur, 48 kHz, blocs de 256 (moyenne < 100 % du budget) [calculé à partir de la ligne 1] | ≈ 139 | ≈ 118 | −15 % |
| Relâchement (`release`), 510 tuyaux, 48 kHz, blocs de 256 : temps moyen par bloc | 3,8 ms | 12,5 ms | ×3,3 |
| Tuyau seul, tick complet, ×1 (moyenne de 30 tuyaux de 6 familles) | 141 ns | 164 ns | +16 % |
| Tuyau seul, noyau physique, ×1 | 56 ns | 105 ns | ×1,9 |
| Tuyau seul, tick complet, ×4 (moyenne de 11 tuyaux) | 343 ns | 522 ns | +52 % |
| Mémoire de l'orgue 47 chargé (ensemble de travail) | 32,5 Mo | 47,0 Mo | +14,5 Mo (+45 %) |
| Retards par tuyau, MIDI 36 (Principal / Bourdon / Soubasse) | 8 / 4 / 8 Kio | 40 / 36 / 72 Kio | ×5 à ×9 |
| Compilation de l'orgue 47 (48 kHz) | 0,66 s | 2,48 s | ×3,8 |
| Chargement de la banque compilée | 0,87 s | 0,82 s | ≈ |
| Sorties non finies, toutes configurations | 0 | 0 | — |

Lecture :
- **Le surcoût dans le moteur (+13 à +34 %) est bien plus faible que celui du noyau (×1,9)**, parce que le noyau n'est qu'une partie du coût d'un tuyau : rayonnement, correcteurs, décimateur, enveloppe de bord, panoramique et mélange sont communs aux deux modèles.
- **Les aigus suréchantillonnés coûtent davantage** (+52 % à ×4) : le noyau jet y est exécuté 4 à 16 fois par échantillon de sortie.
- **Le relâchement coûte 3 à 4 fois plus** : la queue du jet est la résonance libre du tuyau, plus longue que celle de l'ancienne boucle (`TEST_RESULTS.md` § 4.2). Ce n'est pas un coût par échantillon mais une durée de vie plus longue des voix relâchées ; elle est bornée (0,6 s au plus après la fin du vent).
- **1 tuyau** : le coût fixe du moteur (mélange, première réflexion, convertisseurs) domine ; les deux modèles sont dans le bruit de mesure (−23 % à +9 %).

## 3. Tuyau seul

`organ_jet_benchmark pipe` : un tuyau compilé seul (sans moteur), 48 kHz, note tenue après 0,1 s de chauffe, meilleur de 3 essais sur 1 s, ns par échantillon de sortie. « Noyau » : `flue` ou `jetFlue` seul (×facteur). Compilation : moyenne de 20 compilations du tuyau. Retards : tampons du résonateur, du retard de jet (ancienne boucle) et des tranches de convection (jet), en octets alloués.

| Jeu | MIDI | Facteur | Tick complet boucle → jet (ns) | Noyau boucle → jet (ns) | Compilation boucle → jet (µs) | Retards boucle → jet (Kio) |
|---|---|---|---|---|---|---|
| Principal | 36 | 1 | 137 → 162 | 58 → 101 | 658 → 1700 | 8.0 → 40.0 |
| Principal | 60 | 1 | 152 → 162 | 60 → 99 | 816 → 1659 | 2.0 → 10.0 |
| Principal | 84 | 1 | 142 → 159 | 57 → 104 | 671 → 1533 | 1.0 → 2.5 |
| Principal | 96 | 4 | 344 → 521 | 207 → 397 | 809 → 1543 | 1.0 → 5.0 |
| Principal | 108 | 4 | 353 → 489 | 220 → 404 | 831 → 1640 | 1.0 → 2.5 |
| Bourdon | 36 | 1 | 133 → 158 | 52 → 105 | 813 → 1596 | 4.0 → 36.0 |
| Bourdon | 60 | 1 | 126 → 159 | 54 → 100 | 676 → 1525 | 1.0 → 9.0 |
| Bourdon | 84 | 1 | 130 → 161 | 52 → 103 | 633 → 1443 | 0.5 → 2.2 |
| Bourdon | 96 | 4 | 328 → 525 | 208 → 414 | 583 → 1441 | 0.5 → 4.2 |
| Bourdon | 108 | 4 | 314 → 515 | 218 → 408 | 624 → 1607 | 0.5 → 2.2 |
| Gambe | 36 | 1 | 135 → 154 | 52 → 94 | 810 → 1644 | 8.0 → 24.0 |
| Gambe | 60 | 1 | 144 → 163 | 52 → 99 | 679 → 1510 | 2.0 → 6.0 |
| Gambe | 84 | 1 | 134 → 153 | 55 → 98 | 652 → 1580 | 1.0 → 2.5 |
| Gambe | 96 | 4 | 345 → 531 | 214 → 414 | 638 → 1546 | 1.0 → 5.0 |
| Gambe | 108 | 4 | 334 → 505 | 211 → 412 | 600 → 1546 | 1.0 → 2.5 |
| Open Flute | 36 | 1 | 134 → 156 | 50 → 107 | 591 → 2099 | 8.0 → 40.0 |
| Open Flute | 60 | 1 | 135 → 159 | 51 → 110 | 674 → 1547 | 2.0 → 10.0 |
| Open Flute | 84 | 1 | 139 → 169 | 55 → 106 | 694 → 1622 | 1.0 → 2.5 |
| Open Flute | 96 | 4 | 341 → 550 | 215 → 431 | 748 → 1740 | 1.0 → 4.5 |
| Open Flute | 108 | 4 | 361 → 532 | 227 → 421 | 701 → 1612 | 1.0 → 2.2 |
| Subbass | 36 | 1 | 145 → 168 | 56 → 105 | 728 → 1698 | 8.0 → 72.0 |
| Subbass | 60 | 1 | 140 → 185 | 58 → 112 | 683 → 1718 | 2.0 → 18.0 |
| Subbass | 84 | 1 | 150 → 177 | 59 → 112 | 757 → 1686 | 0.5 → 4.5 |
| Subbass | 96 | 1 | 144 → 172 | 58 → 111 | 634 → 1564 | 0.5 → 2.2 |
| Subbass | 108 | 4 | 340 → 541 | 231 → 414 | 713 → 1595 | 0.5 → 4.2 |
| Nazard | 36 | 1 | 151 → 173 | 62 → 110 | 696 → 1826 | 4.0 → 18.0 |
| Nazard | 60 | 1 | 157 → 173 | 65 → 110 | 963 → 1735 | 1.0 → 2.5 |
| Nazard | 84 | 4 | 373 → 529 | 233 → 437 | 639 → 1701 | 1.0 → 2.5 |
| Nazard | 96 | 4 | 343 → 511 | 226 → 401 | 709 → 1692 | 0.5 → 1.2 |
| Nazard | 108 | 16 | 1193 → 1905 | 943 → 1573 | 706 → 1580 | 1.0 → 2.5 |

sizeof(Pipe) = 1816 octets

## 4. Moteur complet : matrice

Format des cellules : « moyenne / p99,9 » en % du budget, ancienne boucle → jet-drive. Le scénario de régime tenu (`steady`) est donné pour toutes les fréquences et tailles de bloc ; tous les scénarios sont détaillés à 48 kHz pour des blocs de 256 et 64 échantillons. Les autres combinaisons sont dans le CSV.

### 4.1 44100 Hz — régime tenu, % du budget (moyenne / p99,9), boucle → jet

| Tuyaux | 64 éch. | 128 éch. | 256 éch. | 512 éch. |
|---|---|---|---|---|
| 1 | 3,2 / 5,1 → 2,3 / 5,9 | 2,3 / 4,1 → 2,3 / 4,8 | 2,9 / 4,5 → 2,3 / 4,9 | 3,0 / 4,2 → 2,2 / 4,6 |
| 16 | 15,2 / 22,5 → 14,7 / 32,2 | 15,9 / 23,2 → 14,4 / 25,8 | 14,0 / 20,0 → 16,0 / 23,9 | 12,6 / 18,3 → 14,2 / 22,6 |
| 60 | 44,9 / 76,5 → 50,9 / 90,1 | 44,8 / 85,3 → 56,1 / 117,1 | 52,4 / 75,3 → 50,1 / 64,9 | 44,2 / 58,1 → 51,1 / 67,9 |
| 128 | 96,0 / 150,4 → 105,1 / 147,9 | 96,5 / 163,1 → 104,7 / 150,0 | 93,7 / 132,8 → 105,0 / 128,7 | 95,3 / 141,4 → 106,7 / 133,5 |
| 253 | 202,2 / 305,5 → 204,3 / 288,9 | 167,8 / 199,7 → 208,3 / 280,4 | 184,8 / 251,3 → 226,6 / 268,7 | 195,0 / 279,7 → 209,4 / 258,3 |
| 510 | 377,0 / 605,7 → 443,6 / 569,4 | 395,5 / 626,3 → 465,6 / 651,6 | 377,8 / 449,1 → 434,5 / 570,7 | 365,5 / 440,9 → 499,7 / 682,6 |

### 4.2 48000 Hz — régime tenu, % du budget (moyenne / p99,9), boucle → jet

| Tuyaux | 64 éch. | 128 éch. | 256 éch. | 512 éch. |
|---|---|---|---|---|
| 1 | 1,6 / 3,7 → 1,8 / 3,5 | 1,6 / 2,8 → 1,6 / 2,7 | 1,8 / 3,1 → 1,5 / 2,6 | 1,9 / 4,1 → 1,6 / 3,1 |
| 16 | 11,8 / 23,2 → 13,2 / 19,3 | 12,5 / 20,1 → 14,1 / 48,3 | 13,0 / 15,6 → 13,5 / 25,2 | 11,3 / 16,8 → 13,7 / 19,5 |
| 60 | 50,9 / 77,4 → 55,7 / 80,5 | 48,0 / 80,7 → 47,7 / 69,8 | 43,8 / 54,2 → 52,0 / 81,2 | 43,6 / 55,6 → 52,0 / 66,3 |
| 128 | 90,2 / 139,1 → 106,5 / 160,2 | 93,4 / 134,7 → 112,0 / 146,9 | 91,2 / 137,8 → 112,4 / 149,8 | 87,9 / 99,1 → 118,3 / 164,6 |
| 253 | 171,4 / 216,7 → 251,5 / 387,1 | 176,9 / 267,4 → 212,3 / 308,1 | 177,8 / 231,9 → 211,5 / 301,4 | 188,3 / 225,7 → 264,1 / 301,5 |
| 510 | 388,8 / 564,4 → 436,7 / 559,4 | 375,3 / 591,8 → 434,6 / 551,1 | 366,2 / 471,6 → 432,9 / 509,2 | 374,1 / 436,5 → 432,9 / 474,3 |

### 4.3 96000 Hz — régime tenu, % du budget (moyenne / p99,9), boucle → jet

| Tuyaux | 64 éch. | 128 éch. | 256 éch. | 512 éch. |
|---|---|---|---|---|
| 1 | 3,2 / 6,1 → 3,1 / 12,4 | 3,9 / 9,8 → 3,7 / 8,3 | 3,3 / 6,2 → 3,2 / 7,2 | 2,9 / 5,9 → 2,9 / 6,3 |
| 16 | 16,4 / 35,7 → 15,4 / 35,4 | 15,1 / 23,4 → 17,4 / 24,5 | 15,2 / 22,5 → 16,9 / 27,2 | 15,2 / 24,8 → 15,0 / 21,9 |
| 60 | 48,2 / 75,7 → 54,0 / 105,0 | 45,5 / 73,9 → 58,0 / 87,6 | 45,8 / 69,7 → 53,5 / 76,6 | 48,4 / 67,2 → 65,0 / 81,1 |
| 128 | 89,5 / 170,5 → 113,9 / 201,0 | 92,7 / 141,0 → 134,8 / 174,0 | 88,0 / 117,1 → 119,4 / 156,6 | 90,9 / 121,9 → 121,8 / 163,2 |
| 253 | 178,2 / 298,2 → 220,4 / 351,9 | 177,3 / 244,1 → 222,1 / 333,6 | 180,8 / 254,2 → 224,2 / 327,3 | 188,8 / 287,8 → 218,5 / 281,7 |
| 510 | 407,7 / 641,2 → 430,9 / 608,3 | 364,8 / 535,5 → 452,2 / 645,9 | 360,9 / 541,4 → 464,4 / 643,2 | 358,8 / 461,0 → 424,3 / 537,7 |

### 4.4 Scénarios, 48000 Hz, 256 échantillons (µs par bloc ; budget 5333 µs)

| Tuyaux | Scénario | Modèle | Moyenne | p95 | p99 | p99,9 | Max | % budget (moy.) | Dépassements / blocs |
|---|---|---|---|---|---|---|---|---|---|
| 1 | attack | boucle | 85 | 99 | 105 | 120 | 120 | 1,6 | 0 / 56 |
| 1 | attack | jet | 83 | 89 | 99 | 100 | 100 | 1,6 | 0 / 56 |
| 1 | steady | boucle | 94 | 153 | 166 | 167 | 167 | 1,8 | 0 / 188 |
| 1 | steady | jet | 82 | 91 | 106 | 140 | 140 | 1,5 | 0 / 188 |
| 1 | tremulant | boucle | 103 | 159 | 176 | 187 | 187 | 1,9 | 0 / 188 |
| 1 | tremulant | jet | 98 | 114 | 126 | 161 | 161 | 1,8 | 0 / 188 |
| 1 | pressure | boucle | 95 | 145 | 162 | 163 | 163 | 1,8 | 0 / 196 |
| 1 | pressure | jet | 87 | 97 | 137 | 148 | 148 | 1,6 | 0 / 196 |
| 1 | reattack | boucle | 81 | 128 | 138 | 163 | 163 | 1,5 | 0 / 190 |
| 1 | reattack | jet | 89 | 98 | 112 | 155 | 155 | 1,7 | 0 / 190 |
| 1 | release | boucle | 79 | 130 | 158 | 164 | 164 | 1,5 | 0 / 150 |
| 1 | release | jet | 81 | 100 | 108 | 113 | 113 | 1,5 | 0 / 150 |
| 16 | attack | boucle | 746 | 894 | 926 | 1008 | 1008 | 14,0 | 0 / 56 |
| 16 | attack | jet | 811 | 974 | 1043 | 1051 | 1051 | 15,2 | 0 / 56 |
| 16 | steady | boucle | 694 | 756 | 801 | 833 | 833 | 13,0 | 0 / 188 |
| 16 | steady | jet | 722 | 843 | 1161 | 1345 | 1345 | 13,5 | 0 / 188 |
| 16 | tremulant | boucle | 689 | 758 | 852 | 928 | 928 | 12,9 | 0 / 188 |
| 16 | tremulant | jet | 782 | 897 | 956 | 994 | 994 | 14,7 | 0 / 188 |
| 16 | pressure | boucle | 679 | 769 | 828 | 835 | 835 | 12,7 | 0 / 196 |
| 16 | pressure | jet | 777 | 925 | 1058 | 1522 | 1522 | 14,6 | 0 / 196 |
| 16 | reattack | boucle | 633 | 783 | 887 | 971 | 971 | 11,9 | 0 / 190 |
| 16 | reattack | jet | 835 | 1027 | 1165 | 1326 | 1326 | 15,7 | 0 / 190 |
| 16 | release | boucle | 194 | 676 | 746 | 766 | 766 | 3,6 | 0 / 150 |
| 16 | release | jet | 669 | 952 | 1206 | 1295 | 1295 | 12,5 | 0 / 150 |
| 60 | attack | boucle | 2290 | 2413 | 2477 | 2734 | 2734 | 42,9 | 0 / 56 |
| 60 | attack | jet | 2774 | 3148 | 3207 | 3441 | 3441 | 52,0 | 0 / 56 |
| 60 | steady | boucle | 2337 | 2564 | 2802 | 2892 | 2892 | 43,8 | 0 / 188 |
| 60 | steady | jet | 2771 | 3129 | 3952 | 4329 | 4329 | 52,0 | 0 / 188 |
| 60 | tremulant | boucle | 2505 | 3081 | 3553 | 3783 | 3783 | 47,0 | 0 / 188 |
| 60 | tremulant | jet | 2895 | 3346 | 3534 | 3715 | 3715 | 54,3 | 0 / 188 |
| 60 | pressure | boucle | 2353 | 2588 | 2743 | 3596 | 3596 | 44,1 | 0 / 196 |
| 60 | pressure | jet | 2937 | 3233 | 3602 | 3858 | 3858 | 55,1 | 0 / 196 |
| 60 | reattack | boucle | 2256 | 2391 | 2439 | 2462 | 2462 | 42,3 | 0 / 190 |
| 60 | reattack | jet | 2948 | 3381 | 3584 | 3707 | 3707 | 55,3 | 0 / 190 |
| 60 | release | boucle | 633 | 2373 | 2724 | 2882 | 2882 | 11,9 | 0 / 150 |
| 60 | release | jet | 2153 | 4132 | 4286 | 4366 | 4366 | 40,4 | 0 / 150 |
| 128 | attack | boucle | 4800 | 5236 | 5336 | 5647 | 5647 | 90,0 | 2 / 56 |
| 128 | attack | jet | 5926 | 6710 | 7245 | 7720 | 7720 | 111,1 | 55 / 56 |
| 128 | steady | boucle | 4865 | 5519 | 5982 | 7350 | 7350 | 91,2 | 19 / 188 |
| 128 | steady | jet | 5996 | 7160 | 7676 | 7990 | 7990 | 112,4 | 181 / 188 |
| 128 | tremulant | boucle | 5004 | 5640 | 6500 | 6858 | 6858 | 93,8 | 27 / 188 |
| 128 | tremulant | jet | 6993 | 8820 | 9408 | 9594 | 9594 | 131,1 | 188 / 188 |
| 128 | pressure | boucle | 4624 | 4957 | 5236 | 5992 | 5992 | 86,7 | 1 / 196 |
| 128 | pressure | jet | 6564 | 8102 | 8634 | 8840 | 8840 | 123,1 | 196 / 196 |
| 128 | reattack | boucle | 4991 | 5773 | 6498 | 6879 | 6879 | 93,6 | 20 / 190 |
| 128 | reattack | jet | 6695 | 8218 | 8536 | 9298 | 9298 | 125,5 | 190 / 190 |
| 128 | release | boucle | 1103 | 4528 | 4661 | 4706 | 4706 | 20,7 | 0 / 150 |
| 128 | release | jet | 4247 | 7400 | 8464 | 8900 | 8900 | 79,6 | 53 / 150 |
| 253 | attack | boucle | 9487 | 10598 | 11116 | 11901 | 11901 | 177,9 | 56 / 56 |
| 253 | attack | jet | 11191 | 11949 | 12309 | 12323 | 12323 | 209,8 | 56 / 56 |
| 253 | steady | boucle | 9483 | 10753 | 11753 | 12368 | 12368 | 177,8 | 188 / 188 |
| 253 | steady | jet | 11279 | 12490 | 15811 | 16075 | 16075 | 211,5 | 188 / 188 |
| 253 | tremulant | boucle | 9980 | 11456 | 13186 | 14744 | 14744 | 187,1 | 188 / 188 |
| 253 | tremulant | jet | 12458 | 14010 | 14571 | 15747 | 15747 | 233,6 | 188 / 188 |
| 253 | pressure | boucle | 9341 | 10313 | 10966 | 12182 | 12182 | 175,1 | 196 / 196 |
| 253 | pressure | jet | 11781 | 12753 | 13209 | 14159 | 14159 | 220,9 | 196 / 196 |
| 253 | reattack | boucle | 9616 | 10517 | 11244 | 12404 | 12404 | 180,3 | 190 / 190 |
| 253 | reattack | jet | 12971 | 16093 | 17061 | 17339 | 17339 | 243,2 | 190 / 190 |
| 253 | release | boucle | 1952 | 8947 | 9238 | 9315 | 9315 | 36,6 | 23 / 150 |
| 253 | release | jet | 8545 | 14760 | 16604 | 16678 | 16678 | 160,2 | 117 / 150 |
| 510 | attack | boucle | 18888 | 19920 | 20345 | 21076 | 21076 | 354,1 | 56 / 56 |
| 510 | attack | jet | 22613 | 24918 | 25338 | 25938 | 25938 | 424,0 | 56 / 56 |
| 510 | steady | boucle | 19529 | 21043 | 22624 | 25150 | 25150 | 366,2 | 188 / 188 |
| 510 | steady | jet | 23086 | 24574 | 25491 | 27157 | 27157 | 432,9 | 188 / 188 |
| 510 | tremulant | boucle | 20916 | 26748 | 28441 | 31416 | 31416 | 392,2 | 188 / 188 |
| 510 | tremulant | jet | 25118 | 27872 | 29306 | 30661 | 30661 | 471,0 | 188 / 188 |
| 510 | pressure | boucle | 19896 | 21823 | 25977 | 28134 | 28134 | 373,0 | 196 / 196 |
| 510 | pressure | jet | 24381 | 26179 | 27737 | 30343 | 30343 | 457,1 | 196 / 196 |
| 510 | reattack | boucle | 19580 | 21138 | 24420 | 26667 | 26667 | 367,1 | 190 / 190 |
| 510 | reattack | jet | 25090 | 27610 | 28643 | 32515 | 32515 | 470,4 | 190 / 190 |
| 510 | release | boucle | 3774 | 20372 | 21788 | 21886 | 21886 | 70,8 | 39 / 150 |
| 510 | release | jet | 12500 | 24613 | 27099 | 30682 | 30682 | 234,4 | 122 / 150 |

### 4.5 Scénarios, 48000 Hz, 64 échantillons (µs par bloc ; budget 1333 µs)

| Tuyaux | Scénario | Modèle | Moyenne | p95 | p99 | p99,9 | Max | % budget (moy.) | Dépassements / blocs |
|---|---|---|---|---|---|---|---|---|---|
| 1 | attack | boucle | 27 | 41 | 55 | 56 | 56 | 2,1 | 0 / 225 |
| 1 | attack | jet | 28 | 44 | 56 | 60 | 60 | 2,1 | 0 / 225 |
| 1 | steady | boucle | 21 | 22 | 35 | 50 | 50 | 1,6 | 0 / 750 |
| 1 | steady | jet | 23 | 37 | 40 | 46 | 47 | 1,8 | 0 / 750 |
| 1 | tremulant | boucle | 25 | 27 | 39 | 44 | 72 | 1,8 | 0 / 750 |
| 1 | tremulant | jet | 27 | 43 | 52 | 58 | 58 | 2,1 | 0 / 750 |
| 1 | pressure | boucle | 23 | 26 | 39 | 43 | 53 | 1,7 | 0 / 784 |
| 1 | pressure | jet | 26 | 40 | 50 | 79 | 79 | 1,9 | 0 / 784 |
| 1 | reattack | boucle | 22 | 22 | 42 | 47 | 47 | 1,6 | 0 / 750 |
| 1 | reattack | jet | 25 | 38 | 42 | 46 | 58 | 1,9 | 0 / 750 |
| 1 | release | boucle | 14 | 21 | 22 | 35 | 40 | 1,0 | 0 / 600 |
| 1 | release | jet | 22 | 40 | 41 | 52 | 53 | 1,6 | 0 / 600 |
| 16 | attack | boucle | 148 | 209 | 241 | 271 | 271 | 11,1 | 0 / 225 |
| 16 | attack | jet | 212 | 257 | 266 | 271 | 271 | 15,9 | 0 / 225 |
| 16 | steady | boucle | 157 | 220 | 257 | 310 | 628 | 11,8 | 0 / 750 |
| 16 | steady | jet | 175 | 193 | 233 | 258 | 292 | 13,2 | 0 / 750 |
| 16 | tremulant | boucle | 176 | 210 | 279 | 296 | 300 | 13,2 | 0 / 750 |
| 16 | tremulant | jet | 202 | 258 | 282 | 314 | 649 | 15,1 | 0 / 750 |
| 16 | pressure | boucle | 168 | 202 | 243 | 307 | 316 | 12,6 | 0 / 784 |
| 16 | pressure | jet | 189 | 211 | 245 | 276 | 277 | 14,2 | 0 / 784 |
| 16 | reattack | boucle | 163 | 249 | 308 | 351 | 358 | 12,2 | 0 / 750 |
| 16 | reattack | jet | 204 | 273 | 396 | 490 | 532 | 15,3 | 0 / 750 |
| 16 | release | boucle | 44 | 158 | 229 | 285 | 351 | 3,3 | 0 / 600 |
| 16 | release | jet | 169 | 217 | 263 | 280 | 281 | 12,7 | 0 / 600 |
| 60 | attack | boucle | 605 | 657 | 741 | 840 | 840 | 45,4 | 0 / 225 |
| 60 | attack | jet | 671 | 886 | 1096 | 1178 | 1178 | 50,3 | 0 / 225 |
| 60 | steady | boucle | 679 | 976 | 1013 | 1033 | 1054 | 50,9 | 0 / 750 |
| 60 | steady | jet | 743 | 973 | 1016 | 1073 | 1105 | 55,7 | 0 / 750 |
| 60 | tremulant | boucle | 714 | 982 | 1043 | 1128 | 1182 | 53,6 | 0 / 750 |
| 60 | tremulant | jet | 792 | 1020 | 1136 | 1432 | 1470 | 59,4 | 2 / 750 |
| 60 | pressure | boucle | 638 | 898 | 984 | 1011 | 1013 | 47,9 | 0 / 784 |
| 60 | pressure | jet | 728 | 836 | 938 | 1005 | 1103 | 54,6 | 0 / 784 |
| 60 | reattack | boucle | 614 | 893 | 990 | 1044 | 1198 | 46,0 | 0 / 750 |
| 60 | reattack | jet | 739 | 912 | 1045 | 1100 | 1370 | 55,4 | 1 / 750 |
| 60 | release | boucle | 187 | 651 | 966 | 998 | 1013 | 14,0 | 0 / 600 |
| 60 | release | jet | 475 | 775 | 902 | 991 | 1003 | 35,6 | 0 / 600 |
| 128 | attack | boucle | 1150 | 1226 | 1260 | 1277 | 1277 | 86,3 | 0 / 225 |
| 128 | attack | jet | 1462 | 1804 | 1963 | 2008 | 2008 | 109,7 | 179 / 225 |
| 128 | steady | boucle | 1202 | 1431 | 1690 | 1855 | 1868 | 90,2 | 58 / 750 |
| 128 | steady | jet | 1420 | 1768 | 1980 | 2136 | 2160 | 106,5 | 492 / 750 |
| 128 | tremulant | boucle | 1219 | 1356 | 1721 | 1883 | 1931 | 91,4 | 46 / 750 |
| 128 | tremulant | jet | 1570 | 1961 | 2174 | 2484 | 2492 | 117,8 | 642 / 750 |
| 128 | pressure | boucle | 1261 | 1748 | 1868 | 1951 | 1961 | 94,5 | 152 / 784 |
| 128 | pressure | jet | 1499 | 1740 | 2057 | 2393 | 2719 | 112,4 | 758 / 784 |
| 128 | reattack | boucle | 1255 | 1352 | 1511 | 1807 | 1820 | 94,1 | 52 / 750 |
| 128 | reattack | jet | 1593 | 1944 | 2291 | 2494 | 2741 | 119,5 | 708 / 750 |
| 128 | release | boucle | 273 | 1121 | 1264 | 1367 | 1394 | 20,5 | 2 / 600 |
| 128 | release | jet | 1046 | 1802 | 2302 | 2380 | 2421 | 78,4 | 184 / 600 |
| 253 | attack | boucle | 2435 | 2854 | 3409 | 3629 | 3629 | 182,6 | 225 / 225 |
| 253 | attack | jet | 2979 | 3856 | 3971 | 4036 | 4036 | 223,4 | 225 / 225 |
| 253 | steady | boucle | 2285 | 2464 | 2669 | 2890 | 2904 | 171,4 | 750 / 750 |
| 253 | steady | jet | 3353 | 4435 | 4931 | 5162 | 5231 | 251,5 | 750 / 750 |
| 253 | tremulant | boucle | 2343 | 2697 | 3271 | 3470 | 3634 | 175,8 | 750 / 750 |
| 253 | tremulant | jet | 3245 | 3958 | 4273 | 4448 | 4458 | 243,4 | 750 / 750 |
| 253 | pressure | boucle | 2390 | 2702 | 3204 | 3514 | 3627 | 179,2 | 784 / 784 |
| 253 | pressure | jet | 2966 | 3341 | 3677 | 4021 | 4026 | 222,4 | 784 / 784 |
| 253 | reattack | boucle | 2459 | 3126 | 3531 | 3754 | 3780 | 184,4 | 750 / 750 |
| 253 | reattack | jet | 3024 | 3528 | 3894 | 4136 | 4185 | 226,8 | 750 / 750 |
| 253 | release | boucle | 528 | 2380 | 2536 | 2780 | 2822 | 39,6 | 99 / 600 |
| 253 | release | jet | 1847 | 3225 | 3637 | 4028 | 4175 | 138,5 | 454 / 600 |
| 510 | attack | boucle | 4894 | 5261 | 5685 | 6503 | 6503 | 367,1 | 225 / 225 |
| 510 | attack | jet | 5856 | 6563 | 7277 | 7816 | 7816 | 439,2 | 225 / 225 |
| 510 | steady | boucle | 5184 | 6520 | 7108 | 7525 | 7548 | 388,8 | 750 / 750 |
| 510 | steady | jet | 5823 | 6404 | 6786 | 7459 | 8040 | 436,7 | 750 / 750 |
| 510 | tremulant | boucle | 4992 | 5678 | 6431 | 7405 | 7558 | 374,4 | 750 / 750 |
| 510 | tremulant | jet | 6489 | 7588 | 8138 | 8531 | 8632 | 486,6 | 750 / 750 |
| 510 | pressure | boucle | 4871 | 5520 | 6031 | 6789 | 6813 | 365,3 | 784 / 784 |
| 510 | pressure | jet | 6115 | 6826 | 7537 | 8353 | 8457 | 458,6 | 784 / 784 |
| 510 | reattack | boucle | 4885 | 5382 | 6086 | 7525 | 8085 | 366,4 | 750 / 750 |
| 510 | reattack | jet | 6282 | 6952 | 7922 | 9182 | 9325 | 471,1 | 750 / 750 |
| 510 | release | boucle | 931 | 4878 | 5305 | 6047 | 6097 | 69,8 | 144 / 600 |
| 510 | release | jet | 3147 | 6573 | 6767 | 7106 | 7367 | 236,0 | 488 / 600 |

### 4.6 Surcoût du jet (temps moyen jet / boucle − 1), toutes tailles de bloc

| Tuyaux | 44100 Hz | 48000 Hz | 96000 Hz |
|---|---|---|---|
| 1 | -23 % | -3 % | +9 % |
| 16 | +13 % | +21 % | +20 % |
| 60 | +13 % | +18 % | +28 % |
| 128 | +15 % | +34 % | +33 % |
| 253 | +26 % | +33 % | +29 % |
| 510 | +34 % | +25 % | +26 % |

### 4.7 Relâchement (scénario release), temps moyen par bloc, 256 échantillons

| Tuyaux | 44100 Hz boucle → jet (µs) | 48000 Hz boucle → jet (µs) | 96000 Hz boucle → jet (µs) |
|---|---|---|---|
| 1 | 117 → 128 | 79 → 81 | 63 → 81 |
| 16 | 263 → 759 | 194 → 669 | 128 → 384 |
| 60 | 819 → 2100 | 633 → 2153 | 339 → 1186 |
| 128 | 1321 → 4227 | 1103 → 4247 | 593 → 2087 |
| 253 | 2128 → 7804 | 1952 → 8545 | 1061 → 3755 |
| 510 | 3895 → 14766 | 3774 → 12500 | 1822 → 6113 |

### 4.8 Vent, sorties, compilation et chargement

| Fréquence | Modèle | Pression min–max | Sorties finies | Compilation (ms) | Chargement (ms) | Ensemble de travail (Mo) |
|---|---|---|---|---|---|---|
| 44100 | boucle | 0,962–1,000 | oui | 771 | 990 | 34,5 |
| 44100 | jet | 0,962–1,000 | oui | 2455 | 786 | 47,4 |
| 48000 | boucle | 0,962–1,000 | oui | 658 | 865 | 32,5 |
| 48000 | jet | 0,962–1,000 | oui | 2484 | 815 | 47,0 |
| 96000 | boucle | 0,962–1,000 | oui | 696 | 811 | 31,8 |
| 96000 | jet | 0,962–1,000 | oui | 2549 | 864 | 47,1 |

### 4.9 Optimisation : jet avant → après (48 kHz, temps moyen par bloc, µs)

| Tuyaux | Bloc | Scénario | Jet avant | Jet après | Écart |
|---|---|---|---|---|---|
| 1 | 64 | attack | 26 | 28 | +8 % |
| 1 | 64 | pressure | 22 | 26 | +16 % |
| 1 | 64 | reattack | 21 | 25 | +19 % |
| 1 | 64 | release | 20 | 22 | +7 % |
| 1 | 64 | steady | 21 | 23 | +11 % |
| 1 | 64 | tremulant | 24 | 27 | +12 % |
| 1 | 256 | attack | 85 | 83 | -3 % |
| 1 | 256 | pressure | 89 | 87 | -2 % |
| 1 | 256 | reattack | 85 | 89 | +4 % |
| 1 | 256 | release | 80 | 81 | +1 % |
| 1 | 256 | steady | 83 | 82 | -1 % |
| 1 | 256 | tremulant | 96 | 98 | +3 % |
| 16 | 64 | attack | 197 | 212 | +8 % |
| 16 | 64 | pressure | 202 | 189 | -6 % |
| 16 | 64 | reattack | 206 | 204 | -1 % |
| 16 | 64 | release | 189 | 169 | -11 % |
| 16 | 64 | steady | 200 | 175 | -12 % |
| 16 | 64 | tremulant | 204 | 202 | -1 % |
| 16 | 256 | attack | 844 | 811 | -4 % |
| 16 | 256 | pressure | 847 | 777 | -8 % |
| 16 | 256 | reattack | 841 | 835 | -1 % |
| 16 | 256 | release | 774 | 669 | -14 % |
| 16 | 256 | steady | 850 | 722 | -15 % |
| 16 | 256 | tremulant | 871 | 782 | -10 % |
| 60 | 64 | attack | 737 | 671 | -9 % |
| 60 | 64 | pressure | 729 | 728 | -0 % |
| 60 | 64 | reattack | 728 | 739 | +2 % |
| 60 | 64 | release | 521 | 475 | -9 % |
| 60 | 64 | steady | 754 | 743 | -1 % |
| 60 | 64 | tremulant | 755 | 792 | +5 % |
| 60 | 256 | attack | 2841 | 2774 | -2 % |
| 60 | 256 | pressure | 2929 | 2937 | +0 % |
| 60 | 256 | reattack | 3070 | 2948 | -4 % |
| 60 | 256 | release | 2276 | 2153 | -5 % |
| 60 | 256 | steady | 2983 | 2771 | -7 % |
| 60 | 256 | tremulant | 2899 | 2895 | -0 % |
| 128 | 64 | attack | 1556 | 1462 | -6 % |
| 128 | 64 | pressure | 1536 | 1499 | -2 % |
| 128 | 64 | reattack | 1555 | 1593 | +2 % |
| 128 | 64 | release | 1152 | 1046 | -9 % |
| 128 | 64 | steady | 1583 | 1420 | -10 % |
| 128 | 64 | tremulant | 1554 | 1570 | +1 % |
| 128 | 256 | attack | 6043 | 5926 | -2 % |
| 128 | 256 | pressure | 6188 | 6564 | +6 % |
| 128 | 256 | reattack | 6186 | 6695 | +8 % |
| 128 | 256 | release | 4527 | 4247 | -6 % |
| 128 | 256 | steady | 6162 | 5996 | -3 % |
| 128 | 256 | tremulant | 6177 | 6993 | +13 % |
| 253 | 64 | attack | 2946 | 2979 | +1 % |
| 253 | 64 | pressure | 2974 | 2966 | -0 % |
| 253 | 64 | reattack | 3234 | 3024 | -6 % |
| 253 | 64 | release | 2018 | 1847 | -8 % |
| 253 | 64 | steady | 3076 | 3353 | +9 % |
| 253 | 64 | tremulant | 3022 | 3245 | +7 % |
| 253 | 256 | attack | 11683 | 11191 | -4 % |
| 253 | 256 | pressure | 13012 | 11781 | -9 % |
| 253 | 256 | reattack | 13276 | 12971 | -2 % |
| 253 | 256 | release | 9145 | 8545 | -7 % |
| 253 | 256 | steady | 12424 | 11279 | -9 % |
| 253 | 256 | tremulant | 12900 | 12458 | -3 % |
| 510 | 64 | attack | 7045 | 5856 | -17 % |
| 510 | 64 | pressure | 6600 | 6115 | -7 % |
| 510 | 64 | reattack | 6727 | 6282 | -7 % |
| 510 | 64 | release | 3912 | 3147 | -20 % |
| 510 | 64 | steady | 6866 | 5823 | -15 % |
| 510 | 64 | tremulant | 6843 | 6489 | -5 % |
| 510 | 256 | attack | 26744 | 22613 | -15 % |
| 510 | 256 | pressure | 27109 | 24381 | -10 % |
| 510 | 256 | reattack | 27214 | 25090 | -8 % |
| 510 | 256 | release | 15756 | 12500 | -21 % |
| 510 | 256 | steady | 26771 | 23086 | -14 % |
| 510 | 256 | tremulant | 27243 | 25118 | -8 % |

## 5. Profil et optimisations

### 5.1 Profil du noyau jet (avant optimisation)

Méthode : variantes « ablation » compilées hors du dépôt, chacune retirant un étage de `jetFlue` (le son n'a alors plus de sens ; seul le temps compte), sur Principal et Bourdon, MIDI 36–108, deux passes. Noyau complet : 123,5 à 124,1 ns par échantillon interne.

| Étage retiré | Noyau (ns) | Gain |
|---|---|---|
| aucun (référence) | 123,5 / 124,1 | — |
| pied (2 √, 4 divisions, récurrence d'un échantillon au suivant) | 98,7 / 96,4 | **≈ −26 ns (−21 %)** |
| tanh de la déflexion | 110,0 / 106,8 | ≈ −15 ns |
| filtres de sortie (passe-haut) | 117,1 / 117,5 | ≈ −7 ns |
| jonction de bouche (√ et division) | 114,7 / 115,3 | ≈ −9 ns à ×1, 0 à ×4 |
| recherche de l'indice de convection | 123,4 / 120,7 | ≈ −2 ns |
| bruit d'attaque (filtre d'excitation) | 123,2 / 123,8 | ≈ 0 |
| bruit de turbulence | 123,5 / 121,9 | ≈ 0 |

Lecture : le noyau (≈ 450 cycles) est limité par la **latence** de ses récurrences (pression du pied, vitesse de bouche, états des filtres) et par les branchements de `fastTanh`, pas par le nombre d'opérations. Retirer une division ou une racine hors d'une récurrence ne change rien.

Points examinés et sans objet ici :
- `exp` : aucun dans la boucle (le gain A est précalculé) ;
- interpolation fractionnaire : Lagrange d'ordre 3 sur 4 tranches contiguës, ≈ 2 ns ;
- coefficients du jet : tous précalculés à la compilation (`jetDrive`) ;
- suréchantillonnage : inchangé (×4 au-delà de 2 kHz) ; le baisser changerait le son des aigus ;
- trafic mémoire : les tampons du jet tiennent en L1/L2 pour un tuyau ; voir § 5.2 pour leur disposition.

### 5.2 Optimisations essayées

Chaque essai a été mesuré seul, au même endroit (`organ_jet_benchmark pipe`, Principal et Bourdon), puis vérifié acoustiquement contre la version de l'étape 4 sur les 274 tuyaux jet des voix d'exemple (`compare_dll.py` : niveau, diapason, t50, crête, écart de forme d'onde).

| Essai | Noyau ×1 (ns) | Tick complet ×1 (ns) | Son | Décision |
|---|---|---|---|---|
| Référence (étape 4) | 123–126 | 178–181 | — | — |
| Tampons `eta`/`phase` entrelacés (une ligne de cache par lecture) | 123–127 | 178–182 | identique (sommes de contrôle à 1e-9) | **gardé** (neutre, plus simple) |
| Pied réécrit avec 3 divisions au lieu de 5 | 123,0 | 178,4 | identique à l'arrondi | annulé : aucun gain |
| `tanh` sans branchement (mêmes valeurs) | 128–132 | — | identique au bit | annulé : aucun gain |
| Pied à pas long partout (1/16 de sa constante de temps, ≤ 8) | 99–101 | 152–154 | **attaques modifiées** : t50 +3,4 ms en moyenne, 51 tuyaux > +5 ms, jusqu'à +53 ms et crête −3,8 dB dans le grave | **rejeté** |
| Pied à pas long **près de l'équilibre seulement** | 103–104 | 159–161 | identique : niveau 0,000 dB, diapason 0,000 cent, t50 ≤ 0,021 ms (1 échantillon), crête ≤ 0,002 dB ; forme d'onde −58 dB (médiane), −41 dB au pire | **gardé** |

Le pas long du pied est la seule optimisation retenue qui change le calcul. Il s'applique quand l'enveloppe de vent est en maintien et que la pression varie de moins de 2·10⁻⁴ par échantillon (régime tenu, tremblant, réservoir, dérive lente). Pendant l'attaque, le relâchement et les réattaques, le pied est intégré à chaque échantillon, au bit près comme avant. La raison du rejet de la première version est physique : la loi d'orifice (√p) est raide près de la pression nulle, bien plus rapide que la constante de temps nominale du pied ; un pas long pendant la montée la ralentit.

Gain mesuré de la version retenue, tuyau seul (Principal et Bourdon, 3 passes) :
- noyau ×1 : 123–124 → 103–104 ns (**−17 %**) ;
- tick complet ×1 : 178–179 → 159–161 ns (**−11 %**) ;
- tick complet ×4/×8 : 590–595 → 510–520 ns (**−13 %**).

### 5.3 Gain dans le moteur

48 kHz, une passe par configuration, jet avant optimisation (binaire de l'étape 5 avant le pas long du pied, `engine_base.csv`) → jet après. Sur 72 couples (polyphonie × bloc × scénario), la médiane est −3 % ; à 510 tuyaux, −5 à −21 % ; à 1 tuyau, le coût fixe du moteur domine et les écarts (±15 %) sont du bruit de mesure. La dispersion d'une passe unique est donc de l'ordre de ±10 % ; seules les grandes polyphonies montrent un gain net. Le relâchement de la version « avant » utilisait encore une fenêtre de 3 s (§ 6 de `TEST_RESULTS.md`), d'où son écart plus grand.

### 5.4 Ce qui n'a pas été fait

- SIMD explicite, désactivation du jet après l'attaque, remplacement par un oscillateur simplifié : interdits par le cahier des charges.
- Traitement entrelacé de plusieurs tuyaux pour masquer la latence des récurrences : c'est la piste la plus prometteuse (le noyau est limité par la latence), mais elle demande de réorganiser la boucle de mélange du moteur ; non tenté.
- Réduction des tampons de convection (suivis jusqu'à u = 1/8) : elle changerait le début de l'attaque, quand le jet est lent.

## 6. Mémoire

- **Par tuyau** (§ 3) : les tranches de convection (phase et déviation, 16 octets par échantillon interne, ≥ 8 fois le retard de convection, puissance de deux) s'ajoutent au résonateur. L'ancien retard de jet est libéré. Total : ×2,5 à ×9 selon la note, de 1,2 à 72 Kio par tuyau. Taille de l'objet `Pipe` : 1816 octets pour les deux modèles.
- **Orgue entier** (ensemble de travail après chargement, Windows) : orgue 47, 32,5 → 47,0 Mo à 48 kHz ; orgue 41 (Freiberg), 32,8 → 44,0 Mo. Mesure système, à ±1 Mo près (pages réutilisées d'un chargement à l'autre) ; pour le petit orgue 01, l'écart se perd dans ce bruit.
- **Banque compilée** : orgue 47, 6,86 → 7,29 Mo (+6 %).

## 7. Ce qui n'a pas pu être mesuré ici

- **Machines ARM, macOS, Linux, autres processeurs x86** : non disponibles.
- **Plusieurs fils de rendu** : les mesures sont sur un seul fil, pour comparer les modèles ; le passage à l'échelle des workers n'a pas été remesuré pour le jet.
- **Hôtes réels** (DAW) : les plugins CLAP/VST3 ont été compilés (voir `TEST_RESULTS.md`), pas mesurés dans un hôte en charge.
- **Salle** : contournée ; son coût est indépendant du modèle de tuyau.
