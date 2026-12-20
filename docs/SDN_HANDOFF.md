# SDN work: handoff notes (updated 2026-12-16)

> **Historical.** This document describes the scattering delay network of versions 0.4.0 to 0.6.6. Coupled
> feedback delay networks replaced it: see [REVERB_IMPLEMENTATION.md](REVERB_IMPLEMENTATION.md).

This page is for an agent (Codex or Claude) taking over the SDN work. Read it first,
then `docs/SDN_IMPLEMENTATION.md` (architecture, "Step 4" and "Step 6") and
`docs/SDN_ACOUSTIC_RESEARCH.md` (sources, conventions, calibration results).

## État actuel (2026-12-16, version 0.6.1)

- **Tout est commité et publié.** Le SDN est entré dans le dépôt avec `a7e41a9` et a été publié en 0.4.0 (`cb38837`). Les versions suivantes (0.4.1 à 0.6.1) n'ont pas modifié le SDN lui-même. Il n'y a plus de travail SDN en attente dans le working tree.
- **Le SDN est le seul moteur tardif proposé.** Le FDN reste dans le code, mais seulement comme référence interne pour les tests, `sdn_audit` et le chemin Python. La clé `late_engine` est lue mais plus écrite (étape 6, ci-dessous).
- **Deux copies du moteur.** Depuis le portage Linux (`60c3d57`), `sources/linux/core/engine` contient une copie de `sources/windows/VibeOrganPlugins/src`, de ses tests et de ses outils. Toute modification du SDN doit être faite dans les deux arbres et testée sur les deux plateformes. Au 2026-12-16, les deux `src/` sont identiques, sauf `NativeApi.h` (macro d'export).
- **Exemples.** Depuis 0.5.0, `examples/organs` ne contient que des orgues génériques : trois en 0.5.0, dix depuis 0.6.1. Chacun utilise un preset de salle et un espace SDN en `sdn_decay: "room"`. La liste complète est dans [GENERIC_ORGANS.md](GENERIC_ORGANS.md) ; voici les trois premiers :
  - 01 Baroque allemand : `09 Lutheran Gallery Church`, `church_clear` ;
  - 02 Symphonique français : `05 Gothic Cathedral Occupied`, `cathedral_warm` ;
  - 03 Classique français : `12 Baroque Abbey Church`, `church_clear`.

  Les 50 orgues de l'ancien catalogue sont générés dans `bonus/organs`, ignoré par git et hors produit. Les 40 presets de salle de `examples/presets/reverb` sont inchangés.
- **Derniers résultats** (release 0.6.0, 2026-12-15, détail dans `sources/windows/VibeOrganVPO/TEST_REPORT.md`) :
  - `build/core` 16/16, `build/release` 26/26 ;
  - Studio Native et VPO réussis ;
  - hôtes CLAP et VST3 (banque French Symphonic) : 24 contrôles chacun, 0 échec ;
  - Linux (WSL Debian 13) 35/35 ;
  - `run_regression.py` : 26 suites.
- **Brevet américain.** Le SDN est protégé aux États-Unis par le brevet US 8,908,875 B2 (De Sena, Cvetković, Hacıhabiboğlu). Selon Google Patents, il est en vigueur jusqu'au 2032-11-28 environ et n'a pas d'équivalent hors des États-Unis. Avant toute diffusion commerciale aux États-Unis, il faut demander l'avis d'un conseil en brevets. Voir [SDN_IMPLEMENTATION.md](SDN_IMPLEMENTATION.md#us-patent-on-the-sdn).
- **Prochaine action.** Aucune tâche SDN n'est en cours. Les points ouverts sont listés à la fin de cette page. Le plus important est l'écoute comparative des salles.

## Étape 6 : volumes couplés, SDN seul (2026-12-12)

Cette section et les trois suivantes sont l'historique de l'étape 6. Les comptes d'exemples (58 orgues, Chester) datent d'avant 0.5.0.

- **Volumes couplés.** `src/sdn/SdnCoupling.*` attribue à chaque ouverture un poids de port tiré de sa surface (Atalay et al. 2022). Chaque volume a sa cible Eyring, ouvertures fermées (`SdnPresetDefinition::volumeRt60`, `SdnDecayFit::volumeRatio`), et son absorption est ajustée sur son propre réseau. `rt60` est la cible du volume 0, où se trouve l’auditeur. Le détail et les mesures sont dans `SDN_IMPLEMENTATION.md`, « Step 6 ».
- **Coût.** Aucun écart mesurable : il reste dans la dispersion de la machine, en réseau isolé comme dans le moteur complet. La préparation prend environ 0,4 s de plus, hors temps réel.
- **Calibration** relancée en entier après ces changements : 0 bande invalide, 0 échec d’ordre, double pente sur 18/18 positions pour Cathedral, 16 à 18/18 pour Chapel et 3 à 11/18 pour Church.
- **Plus de FDN tardif pour l’utilisateur.** Le moteur construit le SDN pour toute banque. Les interfaces (plugin, Studio Native, VPO, éditeur Python) n’offrent plus de choix de moteur et masquent les paramètres propres au FDN. La clé `late_engine` est obsolète : elle est encore lue mais plus écrite. Sans `sdn_decay`, un document fait pour le FDN passe en `room` et garde ses RT60. Le code FDN reste interne, comme référence des tests, de `sdn_audit` et du chemin Python.
- **Documents.** Les 40 presets de salle et les 58 orgues d’exemple n’ont plus `late_engine`. Les presets 01 à 13 gardent leur espace et passent en `sdn_decay: "room"`, ce que `python/church_presets.py` écrit aussi.
- **Tests.**
  - Résultats :
    - core : 13/13 ;
    - Studio : 17/17 ;
    - VPO : 24/24 ;
    - hôtes CLAP et VST3 (Chester) : 0 échec ;
    - pytest (`test_native_migration`, `test_offline`, `test_maintenance_refactor`) : 11 réussis, 2 ignorés ;
    - `run_regression.py` : 23 suites sur 23.
  - `test_instrument_placement.py` a été adapté. L’attendu se calcule désormais avec les recettes de `export_organs.py`, qui appliquent les affectations de salles, puis avec `example_sdn_layout`, comme le fait `reassign_rooms.py`. L’orgue 06, chœur de Notre-Dame de Paris, voit ainsi ses zones redimensionnées vers la salle de 1987. Les dimensions de salle des dix orgues contrôlés sont aussi vérifiées.

### Décisions de l’utilisateur (étape 6)

- Demande : « intègre-le avec un poids par ouverture. Mets à jour les presets et les orgues d’exemple. Désormais, il n’y aura plus le fdn tardif. »
- Réponses aux questions posées :
  - **Portée** : le FDN est retiré des interfaces et des documents seulement. Son code reste, comme référence de test et de mesure.
  - **Migration** : un document `"fdn"` ou sans `late_engine` reçoit l’espace SDN choisi automatiquement d’après le volume, avec `sdn_decay: "room"`.
  - **Cibles** : une cible par volume (Eyring, ouvertures fermées), avec un ajustement par volume.
- Ensuite : adapter `test_instrument_placement.py` pour l’orgue de Paris, fait.

### Fichiers de l’étape 6

- **Nouveaux** : `sources/windows/VibeOrganPlugins/src/sdn/SdnCoupling.h` et `SdnCoupling.cpp`.
- **Moteur** :
  - `SdnGeometry.*` : `connectionOpening`, `volumeSurface`, `openingArea` ;
  - `SdnNetwork.*` : diffusion pondérée, ajustement par groupe, `volumeRatio` ;
  - `SdnPresets.*` : `volumeRt60`, `sdnPresetVolumeRt60`, `sdnVolumeRatios` ;
  - `OrganEngine.cpp` et `OrganEngineControls.cpp` : SDN toujours actif ;
  - `RoomCompiler.cpp` : moteur 1, migration de `sdn_decay` ;
  - `OrganSchema.h` : `defaultSdnDecay` ;
  - `CMakeLists.txt`.
- **Générés** : `SdnPresetCalibration.inc` et `docs/sdn_calibration_report.json`, par `sdn_calibrate`. Seul le texte des conventions du rapport a été retouché, à l’identique dans `tools/sdn_calibration/sdn_calibrate.cpp`.
- **Interfaces** :
  - plugin : `VibeOrgan.cpp`, `ui/ConsoleLayout.h`, `ui/ConsolePanel.cpp` ;
  - Studio Native : `src/Main.cpp`, `ui/editors.tcl` ;
  - VPO : `UI/JsonForm.cpp`, `Tests/UiTest.cpp` ;
  - Python : `organ_layout.py`, `organ_editor.py`, `vibeverb_dsp.py`, `export_organs.py`, `church_presets.py`, `native_organ.py`.
- **Tests** :
  - `tests/sdn_test.cpp` : `checkGroupFit`, `testCoupledVolumes` ;
  - `tests/acoustic_integration_test.cpp` : migration ;
  - `tests/console_layout_test.cpp`, `tests/sdn_audit.cpp` ;
  - `python/test_instrument_placement.py`.
- **Documents d’exemple** : 40 presets de salle, 50 orgues, 8 compositions.
- **Documentation** : `SDN_IMPLEMENTATION.md` (« Step 6 »), `SDN_ACOUSTIC_RESEARCH.md`, `MAINTAINER_GUIDE.md`, `examples/README.md`, `sources/windows/VibeOrganVPO/PROGRESS.md`, ce fichier.

### Traces et reproduction

- **Mesures et journaux** : `build/listening/sdn_coupling/` (non versionné). Son `README.md` décrit le diagnostic `coupling_diag.cpp` et ses journaux, avec et sans poids. Bandes à double pente sur 4 par preset, avec poids puis uniforme : Cathedral 4/4/4 contre 2/2/3, Chapel 2/4/4 contre 0/1/2, Church 1/2/2 contre 1/1/2.
- **Calibration** : `build/listening/sdn_calibration/calibration_cv.log`. Pour relancer, compter environ 17 min : utiliser la commande complète de la section « Building and running », puis tout reconstruire (`organ_core` compile la table).
- **Hôtes de plugins** : `build/listening/plugin_hosts_cv/`. La banque est produite par `organ_compile_test.exe 48000 <orgue> > chester.bank`. Les dossiers `clap/` et `vst3/` doivent exister, sinon l’écriture du WAV échoue.
- **Régression Python** : `build/listening/python_regression.log`.
- **Prototype antérieur** (copie de travail dans le dossier temporaire de session) : non conservé, il est remplacé par l’intégration.

## Salles, exemples et pièges connus

### Catalogue de salles

- `examples/presets/reverb/` contient 40 fichiers. Les 13 premiers sont les références historiques. Les fichiers 14 à 23 couvrent dix églises portugaises, 24 à 30 sept françaises, 31 à 37 sept allemandes, et 38 à 40 les trois espagnoles (Murcie, Tolède et Cadix). Le dépôt ne contenait aucun preset espagnol identifié avant cette sélection, donc aucun ancien preset n’a été supprimé.
- Ces fichiers sont des presets de **salle** chargeables dans l’éditeur d’acoustique de Studio. Le sélecteur **Architectural SDN** conserve ses 24 espaces intégrés. Les nouveaux fichiers sélectionnent un graphe existant et utilisent `sdn_decay: "room"` pour les dimensions et les cibles RT60 du document. Les mesures, approximations et octaves estimées sont détaillées dans [SDN_PORTUGUESE_CHURCHES.md](SDN_PORTUGUESE_CHURCHES.md) et [SDN_EUROPEAN_CHURCHES.md](SDN_EUROPEAN_CHURCHES.md).
- Les 27 presets 14 à 40 ont été validés par Studio Native et essayés avec le SDN sur l’orgue du Havre, qui est maintenant dans `bonus/`. Cette validation ne mesure pas l’écart entre les cibles RT60 et la réponse effectivement synthétisée pour chaque église. L’écoute comparative reste à faire.

### Orgues d’exemple et outils

- **Orgues génériques (produit).** `python/generic_organs.py` écrit les dix orgues de `examples/organs` avec leur salle et leur espace SDN (voir « État actuel »). Pour changer leur acoustique, modifier ce script et le relancer, puis lancer `test_generic_organs.py`.
- **Catalogue (bonus, hors produit).** Règle d’affectation : Chamber pour les instruments en petite salle ; Chapel pour les églises compactes à tribune, à charpente ou à nef unique ; Church pour les paroisses et abbatiales plus grandes ; Cathedral pour les cathédrales. La variante Clear, Neutral ou Warm suit le style. L’orgue de chœur de Notre-Dame de Paris utilise la salle mesurée en 1987.
  - `python/export_organs.py` et `python/reassign_rooms.py` appliquent cette règle par `example_sdn_layout` et écrivent dans `bonus/organs`.
  - `python/export_compositions.py` lit encore la salle de l’orgue 07 de Sézanne dans `bonus/organs`. Ce dossier doit donc exister pour régénérer les huit compositions de `examples/organs/compositions`.
- **Tests liés au catalogue.** Ils ont été retirés en 0.5.0 : les dispositions documentées de `test_instrument_placement.py`, et la borne « à 5 dB du FDN » d’`acoustic_integration`, qui ne valait que dans la salle du Havre. Les écarts de niveau tardif sont toujours affichés.
- **Schéma SDN.** `prompt_image/schéma sdn.svg` (non suivi) illustre une église à 12 nœuds. Le graphe Church du moteur est le plus proche, avec 13 nœuds. Les notes MIDI paires vont dans la zone `_c`, les impaires dans `_cs`, et les positions de l’orgue fixent la latéralité. Une zone alimente les deux microphones par le réseau. Le champ précoce est calculé par sources images.

### Pièges de build et de test

- Une compilation incrémentale MSVC/Ninja avait conservé des objets antérieurs à une modification de la disposition mémoire de `SdnNetwork`. Symptômes observés lors de l’activation par défaut du SDN : violation mémoire à la fermeture de l’export MIDI et échecs de `sdn_calibration_studio` et `acoustic_integration`. Une compilation neuve puis la reconstruction du build habituel ont rétabli ces tests. `sources/windows/VibeOrganPlugins/CMakeLists.txt` déclare maintenant les dépendances explicites de ces objets au type SDN et celles de `SdnPresets.cpp` à la table générée. En cas de retour du symptôme, comparer l’âge des objets et refaire un build propre.
  Le même problème vient de tout fichier `.h` modifié : après une modification d’en-tête, compiler avec `--clean-first`.
- `acoustic_integration_test.cpp` (banque `ORGAN_TEST_BANK`, par défaut French Symphonic) choisit le FDN interne comme référence. Il vérifie la migration d’un document FDN vers le SDN en `room`, impose les modes room et space dans leurs comparaisons respectives, et affiche le niveau tardif de chaque espace par rapport au FDN sans le borner.
  - Depuis 0.6.0, son critère de clic compare la bascule SDN/FDN au même passage rendu sans bascule. L’ancien critère échouait à tort, parce que les basses 16′ s’établissent plus lentement avec le couplage par impédance.
- Pour les mesures de l’audit initial, voir [SDN_FINAL_REPORT.md](SDN_FINAL_REPORT.md) et [les CSV](sdn_audit/). Les 22 WAV d’écoute restent dans `build/listening/sdn_audit/`, qui n’est pas versionné. L’audit initial a été fait avec l’ancien catalogue, avant que le SDN devienne le moteur par défaut des exemples.

## Historique des prompts

The SDN requests were the files `prompt1.txt` to `prompt5.txt` at the repository root.
They are no longer there. The `prompt1.txt` to `prompt3.txt` now at the root are the
later jet-drive impedance requests (release 0.6.0, `docs/jet_drive/05` to `07`), not SDN
work.

| Prompt | Subject | State |
| --- | --- | --- |
| 1 | SDN with all-pass lines | done |
| 2 | Finalised DSP, eight-band gains | done |
| 3 | Integration into every app (plugin, Studio Native, VPO, Python) | done |
| 4 | Research, 24 presets, calibration tool | done |
| 5 | DSP audit, benchmarks and regression checks | done; see [SDN_FINAL_REPORT.md](SDN_FINAL_REPORT.md) |

All of this work was committed in `a7e41a9` and released in 0.4.0 (`cb38837`).

Rules:

- Commit only when the user asks.
- Do not delete or revert uncommitted work.
- Do not commit `prompt*.txt` or `prompt_image/` unless asked.

## Step 4 baseline (Release, Windows, MSVC, historical)

The current results are in "État actuel" above.

The final audit results, including the full rerun of calibration, are in [SDN_FINAL_REPORT.md](SDN_FINAL_REPORT.md).

| Suite | Result |
| --- | --- |
| `build/core` ctest | 13/13 passed (includes `sdn_regression`, `acoustic_integration`, `sdn_calibration_studio`) |
| `build/studio` ctest | 17/17 passed |
| `build/vpo` ctest | 24/24 passed |
| CLAP and VST3 test hosts, release plug-ins, Chester bank | 0 failures each |
| `python python/run_regression.py` | 23 suites passed |
| `compare_native_coefficients.py`, Chester | room differences ≤ 1.4e-12 |
| `sdn_calibrate`, all 24 presets | 0 ordering failures, 0 invalid bands |

## Building and running (pitfalls met)

- `build/core`, `build/studio`, `build/vpo`, `build/release` and `build/hosts` are
  Ninja builds. They need the MSVC environment: run `cmake --build <dir> --config
  Release` after `call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"`.
  - From Git Bash: write a one-line `.bat` that calls vcvars64 and then
    `cmake --build %*`, and run it with `cmd //c`.
- `LNK1104 cannot open file xxx.exe`: a freshly built exe is briefly locked
  (probably antivirus). Wait a few seconds and rebuild; it is not a code error.
- **Calibration tool:**
  - The full run takes about 17 minutes. Its output is buffered until the end.
  - In this environment, a backgrounded Git Bash run returned 127. PowerShell worked:
    `.\build\core\sdn_calibrate.exe --report docs\sdn_calibration_report.json --table sources\windows\VibeOrganPlugins\src\sdn\SdnPresetCalibration.inc`.
  - PowerShell `*>` writes the log in UTF-16.
  - `--only key,...` writes the table from the entries compiled into the tool, plus
    the presets measured. Rebuild `sdn_calibrate` between two partial runs, or
    earlier results are lost.
  - The tool starts every decay calibration from scale 1, so reruns are idempotent.
- After any change to a built-in SDN preset, material, network or analysis:
  1. rerun the full calibration;
  2. rebuild everything, since `SdnPresetCalibration.inc` is compiled into
     `organ_core`;
  3. rerun the tests.

  Never edit the `.inc` by hand. Never change targets to make errors disappear;
  `prompt4.txt` forbids it.
- With nlohmann JSON and MSVC, never write `cond ? double : Json()`: the null is
  converted to double and throws. Wrap both branches in `Json(...)`.
- Running `python/test_zones.py` directly uses the native engine and fails one
  Python-path check. Use `run_regression.py`, which sets the environment.
- Listening and test outputs go in `build/listening/<topic>/` (here
  `build/listening/sdn_calibration/`), never committed.
- Silent installer test installs uninstall the user's real VibeOrgan installs: check
  with the user first.
- **Linux.** Any SDN change also goes into `sources/linux/core/engine` (same file
  layout as `sources/windows/VibeOrganPlugins`). Build and test it in WSL Debian in
  `build/linux-release` (see `sources/linux/README.md`). If the calibration table
  changes, copy the regenerated `SdnPresetCalibration.inc` into the Linux tree too.
  Never edit `sources/windows` for the port.

## Where things are

| What | Where |
| --- | --- |
| Preset keys, names, legacy keys | `sources/windows/VibeOrganPlugins/src/sdn/SdnPresetId.h` |
| Family layouts, treatments, Eyring targets | `sources/windows/VibeOrganPlugins/src/sdn/SdnPresets.cpp` |
| Generated calibration table | `sources/windows/VibeOrganPlugins/src/sdn/SdnPresetCalibration.inc` |
| Offline analysis (ISO 3382, NED, Barron) | `sources/windows/VibeOrganPlugins/src/sdn/SdnRoomMetrics.*` |
| Decay fit, refinement guards | `sources/windows/VibeOrganPlugins/src/sdn/SdnNetwork.cpp` (`prepare`) |
| Calibration tool | `sources/windows/VibeOrganPlugins/tools/sdn_calibration/sdn_calibrate.cpp` |
| Engine use (`sdn_decay` space / room) | `sources/windows/VibeOrganPlugins/src/OrganEngineControls.cpp` (`sdnSettings`, `buildSdn`) |
| Document keys and validation | `src/OrganSchema.h`, `src/RoomCompiler.cpp` (bank trailer `ACOUSTICS engine space decay predelay ...`) |
| Python mirror | `python/vibeverb_dsp.py` (`SDN_SPACES`, `SDN_DECAY`, `sdn_space_diffusion`, `default_sdn_space`), `python/organ_layout.py`, `python/organ_editor.py` |
| Example organs' rooms (product) | `python/generic_organs.py`; documented in `docs/GENERIC_ORGANS.md` |
| Catalogue room / SDN assignment (`bonus/`) | `python/room_assignments.py`, `python/export_organs.py` (`example_sdn_layout`), `python/reassign_rooms.py`, and `python/export_compositions.py` |
| Linux copy of the engine | `sources/linux/core/engine/src/sdn/`, tests and tools alongside |
| Studio Native | `sources/windows/VibeOrganStudio/src/Main.cpp` (`room_options`, `sdn_spaces`), `sources/windows/VibeOrganStudio/ui/editors.tcl` (`lateEngineDialog`) |
| VPO | `sources/windows/VibeOrganVPO/UI/JsonForm.cpp` (`choicesFor`); log in `sources/windows/VibeOrganVPO/PROGRESS.md` |

## Open points (not done, documented as limits)

1. **Coupled volumes.** Done in step 6. The aperture weight follows a statistical design
   rule; it is not fitted to measured double slopes. Church shows a double slope only in
   some bands.
2. **Treble in long spaces.** Church Clear and Neutral run +10 % long at 8 kHz, and
   Large Hall Clear −11 % at 63 Hz. The eight-band line filters cannot make the
   steep contrast.
3. **`space` mode.** Early reflections still come from the document's room, not the
   space.
4. **`room` mode.** One SDN level for every space. In the Le Havre room the halls were
   4.0–4.6 dB below the FDN. That 5 dB test bound was removed in 0.5.0: the level is
   now only printed by `acoustic_integration`.
5. **Not checked yet.**
   - Nothing has been tuned by ear, including the rooms of the ten generic organs.
   - The RT60 actually synthesized for each of presets 14 to 40 has not been measured
     against its target.
   - The Studio Native and VPO dialogs have not been checked by eye at 800 × 600.
