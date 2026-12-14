# Étape 5 — Résultats des tests et de la validation finale

Toutes les valeurs ci-dessous sont **mesurées** sur la machine décrite dans `BENCHMARK_RESULTS.md` § 1, avec le code final de l'étape 5 (non commité). Les hypothèses sont signalées **[hypothèse]**. Les tests qui n'ont pas pu être faits sont listés au § 7.

Fichiers de mesure (non versionnés) : `build/listening/jet-drive-step5/`.

## 1. Compilation et tests automatiques

| Cible | Build | Commande | Résultat |
|---|---|---|---|
| Cœur C++ (`organ_core`, DLL, outils) | `build/core`, Release | `ctest --test-dir build/core -C Release` | **14/14** (`ctest_core.log`) |
| VibeOrgan Studio Native (Tcl/Tk, éditeurs) | `build/studio`, Release | `ctest --test-dir build/studio -C Release` | **18/18** (`ctest_studio.log`), dont `organ_documents_48k` |
| VibeOrgan VPO (`ORGAN_BUILD_VPO=ON`) | `build/vpo`, Release | `ctest --test-dir build/vpo -C Release` | **25/25** (`ctest_vpo.log`), dont `jet_drive_regression`, `acoustic_integration`, `vibeorgan_vpo_*` |
| Plugins CLAP, VST3, Standalone (iPlug2) | `build/release`, Release | `cmake --build … --target VibeOrgan-clap VibeOrgan-vst3 VibeOrgan-app` | compilés sans erreur (`build_release.log`) |
| Hôte de test CLAP | `build/hosts` | `clap_test_host VibeOrgan.clap chester.bank out` | **24 contrôles, 0 échec** (`hosts/clap.txt`) |
| Hôte de test VST3 | `build/hosts` | `vst3_test_host VibeOrgan.vst3 chester.bank out` | **24 contrôles, 0 échec** (`hosts/vst3.txt`) |
| Applications Python (Studio, éditeurs, MIDI Offline) avec la DLL finale | — | `python python/run_regression.py --gui` | **33 suites, toutes PASS** (`regression_opt.txt`) |
| Générateur MIDI hors ligne (tests) | — | `pytest tests/test_offline.py tests/test_offline_parallel.py`, `ORGAN_TEST_FILE` = orgue 02 (Le Havre) | **6 réussis**, 0 ignoré |
| Générateur MIDI hors ligne (ligne de commande) | — | `vibeorgan_midi_offline.py --organ <47> --midi test.mid --route 1:*:great --workers 4` | WAV 48 kHz 24 bits stéréo, 12,35 s, 16 tuyaux, crête 0,276 avant normalisation, sans écrêtage |

Les hôtes de test contrôlent : instanciation, état par défaut, silence sans banque, chargement d'état (inactif et actif), aller-retour d'état exact, niveau, décroissance et hauteurs d'un accord, indépendance vis-à-vis de la taille de bloc (64/512/1000), déterminisme entre instances, rejet d'un état tronqué, grappe de 61 touches finie, absence de note bloquée après désactivation, la4 à 44,1 et 96 kHz.

**Incident corrigé pendant la validation.** Les hôtes de test présents dans `build/hosts` dataient d'avant le passage du format de banque à `ORGAN_NATIVE_7` (étape 2) : l'hôte CLAP lisait mal l'en-tête et plantait (taille d'état absurde, 9,2 Go). Le correctif était déjà dans `host_common.cpp` (non commité) ; une fois les hôtes recompilés, les deux formats passent. Ce n'était pas un défaut du plugin.

### 1.1 Aucune dépendance à Python

`dumpbin /dependents` sur les binaires finaux :

| Binaire | DLL importées |
|---|---|
| `VibeOrgan.exe` (Standalone) | DSOUND, WINMM, SHLWAPI, COMCTL32, WININET, KERNEL32, USER32, GDI32, SHELL32, ole32, COMDLG32, ADVAPI32, OPENGL32 |
| `VibeOrgan.clap`, `VibeOrgan.vst3` | les mêmes, sans DSOUND ni WINMM |
| `vibeorgan_studio.exe` (Studio Native) | tk86t, tcl86t, libportaudio64bit, WINMM, KERNEL32 |
| `VibeOrganVPO.exe`, `VibeOrganVPOApp.exe` | WINMM, libportaudio64bit, KERNEL32 (+ gdiplus, COMDLG32, SHELL32, ADVAPI32, USER32, GDI32 pour l'application) |

Aucun binaire C++ n'importe `python*.dll`. Les sources C++ ne mentionnent Python que dans des commentaires.

## 2. Validation de l'optimisation (version de l'étape 4 → version finale)

Outil : `compare_dll.py` (non versionné). Les 274 tuyaux jet-drive des voix d'exemple (familles × notes), rendus avec la DLL de l'étape 4 puis avec la DLL finale, même graine, même orgue.

| Grandeur | Écart maximal | Remarque |
|---|---|---|
| Niveau tenu | 0,000 dB | |
| Diapason tenu | 0,000 cent | |
| t50 de H1 (attaque) | 0,021 ms | 1 échantillon à 48 kHz |
| Crête | 0,002 dB | |
| Forme d'onde (différence / signal) | −58 dB en médiane, −41 dB au pire | la dérive de phase vient du pas long du pied pendant le maintien |

La version précédente du pas long, appliquée partout, a été **rejetée** sur ce même test (`BENCHMARK_RESULTS.md` § 5.2) : t50 +3,4 ms en moyenne, jusqu'à +53 ms dans le grave, crête −3,8 dB. La variabilité naturelle entre graines (écart-type du t50 : 5,6 ms, symétrique) ne l'expliquait pas : le retard était systématique.

## 3. Audit temps réel

### 3.1 Lecture du code (chemin audio : `Engine::render` → `Pipe::tick` → `jetFlue`)

| Point | Constat |
|---|---|
| Allocations | aucune dans le chemin audio ; les tampons du jet (`jd.slots`, résonateur) sont alloués à la lecture de la banque. Les groupes de hauteur sont réservés à l'avance. |
| Verrous, E/S, journaux | aucun ajouté par le jet. Les fils de travail du moteur gardent leur conception existante (`notify_all`, attente active puis `yield`). |
| Dénormaux | `ScopedDenormals` (FTZ/DAZ) dans `render` et dans l'API native. |
| Valeurs non finies | garde `isfinite` dans `tick()` : le tuyau est remis à zéro, la sortie reste finie. 0 sortie non finie dans toute la matrice de mesure. |
| Bornes | indices de tampons masqués (puissances de deux) ; nombre d'échantillons émis borné. |
| Coût variable | `jd.reset` efface les tranches (≤ 32 Kio) à une attaque depuis le silence : coût ponctuel, borné. Le pas long du pied se désactive pendant les attaques : le coût d'une attaque est celui de l'étape 4, jamais plus. |
| Relâchement | fenêtre bornée : 0,6 s au plus de résonance libre, puis 150 ms de fondu (§ 4.2). |

### 3.2 Mesures (moteur complet, un seul fil, `BENCHMARK_RESULTS.md`)

- **Pire cas mesuré** (510 tuyaux, réattaques, 48 kHz, blocs de 256) : jet p99,9 32,5 ms contre 26,7 ms pour la boucle, pour un budget de 5,3 ms. Aucun des deux modèles ne tient 510 tuyaux sur un seul cœur.
- **Jusqu'à 60 tuyaux** : aucun dépassement avec blocs de 256. Avec blocs de 64, deux blocs sur 750 dépassent (tremblant, p99,9 1,43 ms pour 1,33 ms), et un sur 750 pour les réattaques ; aucun pour la boucle.
- **À 128 tuyaux** : la boucle tient en moyenne (86 à 94 % du budget) ; le jet non (111 à 131 %). La capacité d'un cœur passe d'environ 139 à 118 tuyaux tenus.
- **Gigue** : le rapport p99,9 / moyenne est du même ordre pour les deux modèles (1,1 à 1,9 selon la configuration). Le jet n'ajoute pas de pics.

**Conclusion** : le jet-drive respecte les règles du temps réel (pas d'allocation, de verrou ni d'E/S, coût borné). Son coût moyen est plus élevé de 13 à 34 % dans le moteur ; la polyphonie maximale doit compter sur la répartition multifil, qui n'a pas été remesurée (§ 7).

## 4. Audit acoustique final

### 4.1 Moteur complet (orgue 47, salle contournée, `engine_audit.py`)

| Contrôle | Ancienne boucle | Jet-drive | Lecture |
|---|---|---|---|
| Tempéraments (égal, mésotonique 1/4, Werckmeister III, Vallotti), écart max, vent fixe | 0,12 à 0,20 cent | 1,2 à 1,4 cent | Le jet ne dépasse 0,15 cent qu'à MIDI 36 (−1,42) et 40 (−0,32), mesurés entre 0,45 et 0,9 s, donc dans l'attaque (t50 du Principal 36 : 431 ms). Mesuré entre 1,2 et 2,0 s : +0,06 cent. |
| Tempéraments, vent du réservoir | 0,19 à 0,22 cent | 1,3 à 1,5 cent | même cause |
| Tremblant 5,5 Hz, profondeur 0,5 : modulation d'amplitude | 9,6 dB crête à crête | 3,0 dB, **9,4 dB après correction** | le jet seul modulait trois fois moins l'amplitude (§ 6) |
| Tremblant : modulation de fréquence | 53,9 cents c. à c. | 50,5 cents (50,6 après correction) | comparable |
| Vent ±5 %, Principal C4 | ±2,5 cents, ±0,4 dB | ±2,0 cents, ±0,08 dB (±0,38 dB après correction) | même sens |
| Vent ±5 %, Bourdon C4 | ±4,6 cents, ±0,28 dB | ±4,8 cents, ±0,05 dB (±0,36 dB après correction) | même sens |
| Réattaques rapides (25 ms de silence toutes les 100 ms) | finies ; indice de clic 1,06 | finies ; indice de clic 1,54 | voir plus bas |
| Fondamentales 8' (15 jeux, 102 tuyaux) : dérive de niveau sur 3 s | 0,24 dB | 0,60 dB | finie, sans écrêtage |
| Plein-jeu du grand-orgue (9 jeux, 82 tuyaux) | 1,43 dB | 1,69 dB | idem |
| Tutti (47 jeux, 358 tuyaux) | 0,05 dB, crête 0,44 | −0,15 dB, crête 0,50 | idem |

**Réattaques.** L'indice de clic du jet est plus élevé (1,54 contre 1,06). Son maximum tombe environ 38 ms après la reprise : c'est le transitoire du jet, pas une discontinuité. La part d'énergie au-dessus de 8 kHz juste après la reprise est de −80,3 dB, contre −79,3 dB en régime tenu : **pas de clic**.

**Niveaux dans l'orgue** (orgue 47, version de HEAD → version finale, accords de 6 notes, régime tenu) :
- par jeu :
  - Montre 8 −0,3 dB, Bourdon 8 −0,6, Prestant 4 −0,4, Fourniture −0,5 ;
  - Doublette −1,8 dB ;
  - cordes : Salicional −2,7 dB, Violoncelle −3,0 dB ;
- mélanges, moyenne sur 7 transpositions :
  - plein-jeu du grand-orgue +1,0 dB ;
  - fonds +1,0 dB ;
  - écart de −1,6 à +2,6 dB d'un accord à l'autre.

[hypothèse] La somme des jeux change parce que les phases relatives entre rangs ne sont plus les mêmes : la boucle démarrait tous les tuyaux d'une même note dans une relation de phase fixe, alors que le jet les fait démarrer chacun sur sa propre dynamique. À une même note, les rendus séparés Montre et Bourdon de HEAD sont corrélés à −0,89. Ceux du jet sont corrélés à +0,2/+0,7. Ce point n'a pas été approfondi.

### 4.2 Relâchements

`organ_jet_benchmark release` (tuyau seul, 48 kHz). « Fenêtre » : durée maximale de la voix après la fin du vent. Les temps à −60 dB sont mesurés à partir de la fin du vent.

| Jeu | MIDI | Boucle : fenêtre / −60 dB (ms) | Jet : fenêtre / −60 dB (ms) |
|---|---|---|---|
| Principal | 36 | 422 / 251 | 722 / 721 |
| Principal | 48 | 361 / 122 | 661 / 643 |
| Principal | 60 | 331 / 69 | 422 / 380 |
| Principal | 72 | 330 / 40 | 330 / 148 |
| Principal | 84 | 330 / 30 | 330 / 75 |
| Bourdon | 36 | 422 / 171 | 722 / 718 |
| Bourdon | 60 | 331 / 41 | 367 / 348 |
| Gambe | 36 | 422 / 268 | 722 / 709 |
| Gambe | 60 | 331 / 92 | 331 / 219 |

- **Lecture.** La queue du jet est la résonance libre du tuyau, après la chute du jet : le résonateur sonne avec ses seules pertes. Celle de la boucle s'éteignait 2 à 5 fois plus vite. Dans le grave, la résonance libre mesurée sans borne atteint −60 dB en 2,5 s au Principal C2, en 0,99 s à C3 et en 0,38 s à C4.
- **Fenêtre bornée.** Pour le temps réel, la fenêtre est bornée à 0,6 s de plus que l'enveloppe de relâchement. Au-delà, la queue est terminée par un fondu de 150 ms. C'est pourquoi, au grave, −60 dB tombe à la fin de la fenêtre.
- **Pourquoi pas plus long.** Une première version allongeait la fenêtre jusqu'à 3 s. Elle faisait échouer trois tests existants : `jet_drive_regression` (silence en fin de queue), `organ_core` (voix bloquée) et le test de console (note bloquée). Elle a été remplacée par la borne actuelle, et ces trois tests passent.

### 4.3 Comparaison avec l'étape 1 (`baseline.json` → `final.json`)

`final_baseline.py` refait les mesures de l'étape 1 sur le produit final : Principal 8, Bourdon 8 et Gambe 8, styles `base` et `classical`, MIDI 36 à 84. Tableaux complets : `build/listening/jet-drive-step5/compare_baseline.md`.

**Timbre tenu, style `base`** (la voix d'origine) :
- H1 à ±0,7 dB ;
- H2 à H5 relatifs à ±0,9 dB pour le Principal et la Gambe ;
- H3 et H5 du Bourdon à ±0,2 dB.

Les correcteurs résiduels de l'étape 4 conservent donc le timbre.

**Harmoniques pairs du Bourdon** : −88 → −37 à −63 dB re H1. Le tuyau bouché du jet n'est plus parfaitement symétrique [hypothèse : déflexion moyenne du jet non nulle, comme sur un vrai tuyau]. À −40 dB et plus bas, l'effet est faible.

**Timbre tenu, style `classical`** : il s'écarte davantage.
- Principal : H3 +3 à +4 dB, H5 +6 à +9 dB ;
- Gambe : H3 jusqu'à +9,6 dB.

Les correcteurs résiduels ont été ajustés sur le style de base. Le style classique change le jet (étape 3) sans que les correcteurs le suivent (§ 6).

**Attaques** (t50 de H1, en ms et en périodes T) :

| Jeu | MIDI | Étape 1 | Final |
|---|---|---|---|
| Principal | 36 | 193 ms (12,6 T) | 431 ms (28,2 T) |
| Principal | 60 | 28 ms (7,3 T) | 106 ms (27,7 T) |
| Principal | 84 | 5,6 ms (5,8 T) | 25 ms (26,3 T) |
| Bourdon | 48 | 24 ms (3,1 T) | 42 ms (5,5 T) |
| Bourdon | 72 | 5,0 ms (2,6 T) | 12,5 ms (6,6 T) |
| Gambe | 60 | 70 ms (18,2 T) | 76 ms (19,8 T) |
| Flûte ouverte | 60 | 65 ms (17,1 T) | 36 ms (9,4 T) |

Ordre de grandeur publié (Keeler, cité par Castellengo 1999 [secondaire]) : 25 à 30 périodes pour les flûtes, 50 pour les principaux, plus de 40 pour les gambes. Comparé à l'étape 1, le jet-drive rapproche les principaux de cet ordre de grandeur (de 6 à 13 T, on passe à 26 à 28 T). Les bouchés et les flûtes restent plus rapides que ces valeurs.

**Diapason tenu** : il reste à 0,11 cent au plus de la cible, avec un écart-type ≤ 0,14 cent. La fenêtre 50–200 ms tombe dans l'attaque des notes graves. Le jet y montre une dérive plus grande :
- Principal 36 : +4,5 cents ;
- Bourdon 36 : +16 cents ;
- Gambe 48 : +1559 cents. Le suiveur de hauteur s'accroche à un partiel supérieur pendant l'attaque, alors que H2 dépasse H1 de 3,7 dB [hypothèse].

**CPU par ctypes** (un tuyau, Python) : 150 à 160 → 182 à 208 ns par échantillon.

### 4.4 Mode suivant et croissance précoce des partiels supérieurs

Figures avant/après : `docs/jet_drive/figures/attack_*.png` (enveloppes H1 à H4). Résumé : `figures/attack_summary.txt`.

Critère des figures (`jet_drive_transients.py`, `03_TRANSIENTS.md` § 1) : écart, en périodes, entre les instants où H1 et Hk franchissent −20 dB sous H1 tenu ; positif quand Hk part le premier. Le critère de § 4.3 (t50 de chaque partiel rapporté à son propre niveau tenu) donne d'autres valeurs, parfois de signe différent (Principal 84 : +3,1 → +0,5 T) : les deux mesurent des choses différentes, et seul celui-ci dit quel partiel est audible en premier.

| Tuyau | Avance du mode suivant, HEAD (ancienne boucle) → final | Crête Hk/H1 pendant l'attaque |
|---|---|---|
| Principal 60 | H2 +1,6 T → −11,5 T | +7,1 → −8,7 dB |
| Principal 84 | H2 +0,3 T → +4,9 T | +8,2 → +12,5 dB à 6 ms |
| Gambe 60 | H2 +7,6 T → +1,6 T | +20,0 → +3,1 dB |
| Bourdon 48 / 72 | H3 −1,9 / −1,8 T → −5,1 / −4,9 T | H3 toujours en retard, sans accrochage |

**La croissance précoce des partiels supérieurs est-elle physique ?** Oui, pour trois raisons :
1. **Pas de précurseur artificiel.** `jetFlue` n'utilise aucun terme artificiel de précurseur : ni `jetTilt`, ni `FundamentalMode`, ni précurseur d'octave. Ceux-là n'existent que dans l'ancien noyau `flue()`.
2. **Mécanisme.** Quand H2 précède, c'est par la compétition des modes : pendant la montée du pied, le jet lent a un retard de convection plus long, qui place la condition de phase plus près du mode 2. Le mode 2 croît alors linéairement plus vite que le fondamental, jusqu'à ce que la saturation du jet par le fondamental l'éteigne. Sur la figure du Principal 84, l'avance de H2 coïncide avec cette fenêtre de croissance linéaire.
3. **Cohérence avec la littérature.** Le comportement correspond à la littérature [secondaire] :
   - avance de l'octave dans l'attaque des principaux aigus (Castellengo) ;
   - bouffée du mode suivant maximale pour une montée de pression de 1 à 10 périodes (Nolle & Finch 1992).

**Réduction des avances artificielles.** Les avances excessives de l'ancien modèle disparaissent. La Gambe 60 avait H2 +20 dB pendant 36 ms ; le Principal 60 avait une octave en tête de 7 dB.

## 5. Exemples audio avant/après

Fichiers non versionnés, dans `build/listening/jet-drive-step5/` :
- **`audio/`** : 136 paires (272 fichiers WAV) par famille et par registre, de « avant » (HEAD, ancienne boucle) à « après » (jet-drive final). Mêmes tuyaux qu'à l'étape 4, régénérés avec la DLL finale (`audio_pairs.py`, journal `audio_pairs.txt`).
- **`audio_organ/`** : orgue 47 entier, salle comprise, 48 kHz 24 bits stéréo, 7 scènes × avant/après (`audio_engine.py`) :
  - accord de fonds ;
  - gamme au Montre ;
  - notes répétées au Bourdon ;
  - plein-jeu ;
  - mélodie à la Flûte harmonique ;
  - Gambe et Voix céleste avec tremblant ;
  - pédale (Soubasse et Flûte 16).
- **`offline/test.wav`** : rendu du générateur MIDI hors ligne.

**Aucune écoute n'a été faite** par l'auteur de ce rapport. Le jugement auditif reste à faire (§ 7).

## 6. Défauts et limites relevés par la validation

1. **Tremblant — corrigé après la validation.**
   - Constat : la modulation d'amplitude était trois fois plus faible avec le jet (3,0 contre 9,6 dB crête à crête).
   - [hypothèse] La saturation du jet régule l'amplitude contre les variations de pression lentes : c'est le même mécanisme qui réduisait l'effet du vent sur le niveau (±0,08 contre ±0,4 dB).
   - Correction : le niveau rayonné du jet suit vent^0,7 (`JET_DRIVE_REPORT.md` § 6.4). Résultat : 9,35 dB de modulation d'amplitude, ±0,38 dB pour ±5 % de vent ; son tenu sans tremblant inchangé à 0,005 dB près.
2. **Relâchement borné** à 0,6 s + 150 ms de fondu. La résonance libre des basses est plus longue (2,5 s à C2). En salle, la réverbération masque la coupure. Sans salle, elle peut s'entendre.
3. **Attaques lentes des basses des principaux** : 431 ms à C2. Ce compromis avec la stabilité du fondamental est documenté à l'étape 3.
4. **Style `classical`** : il écartait le timbre tenu des principaux et des gambes de 3 à 10 dB sur H3 à H5 (§ 4.3). **Corrigé après la validation**, avec le style `romantic` (`JET_DRIVE_REPORT.md` § 6.5) : le style ne change plus la pression tenue du jet, et ses profils de timbre sont appliqués exactement (≤ 0,4 dB, 1,8 dB au pire sur un partiel faible de gambe).
5. **Cordes** :
   - leur niveau dans l'orgue baissait de 2,7 à 3,0 dB : **corrigé** (`JET_DRIVE_REPORT.md` § 6.6). Les voix stylées gardent le changement de volume que leur style avait sur l'ancienne boucle ; les cordes sont à ±0,8 dB dans l'orgue ;
   - leurs partiels viennent surtout des correcteurs (23 à 26 dB).
6. **Hauteur pendant l'attaque du grave** : 1,4 cent à MIDI 36 jusqu'à 0,9 s, 16 cents au Bourdon 36 entre 50 et 200 ms. Le régime tenu reste juste.
7. **Coût** : +13 à +34 % de CPU dans le moteur, mémoire +45 %, compilation ×3,8 (`BENCHMARK_RESULTS.md`).

### 6.1 Après la correction des styles (14 décembre 2026)

La correction des styles (`JET_DRIVE_REPORT.md` § 6.5) a été suivie d'un passage complet de `python python/run_regression.py --gui` : **33 suites, toutes PASS** (`build/listening/release-0.4.0/regression3.log`). Deux mises à jour étaient nécessaires :
- `docs/CATALOGUE_TUNING.json` : les voix stylées régénérées ont de nouvelles empreintes ; `tune_catalogue.py --update` les a mesurées (0 correction, 0 échec), sinon `test_catalogue.py` échoue ;
- `test_tonal_styles.py` : il vérifiait encore `pressure` × `windSustain` constant et mesurait le contraste des styles avec la référence Python (ancienne boucle seulement). Il vérifie désormais `pressure` inchangé pour les voix jet et les rend avec le moteur natif et leur caractère.

## 7. Tests non faits

| Test | Raison |
|---|---|
| Écoute (avant/après, réglages, registrations) | aucune écoute faite par l'agent ; fichiers prêts (§ 5) |
| Plugins dans un vrai hôte (DAW), automation, interface graphique ouverte | pas de DAW piloté ici ; validation par les hôtes de test en ligne de commande seulement |
| Interface graphique du Standalone et du VPO ouverte à la main | non faite ; les tests `vibeorgan_vpo_ui` et `console_layout` passent |
| Installateurs (Inno Setup) | **volontairement non lancés** : une installation de test silencieuse désinstalle les installations VibeOrgan réelles de l'utilisateur |
| Rendu multifil sous charge (workers) | non remesuré pour le jet ; les benchmarks sont sur un seul fil |
| Autres plateformes (macOS, Linux, ARM) | non disponibles |
| Référence Python du jet-drive | n'existe pas : le jet n'a qu'une implémentation (C++) ; les tests Python passent par la DLL |
| Pédalier et claviers MIDI réels, latence de bout en bout | pas de matériel connecté |
