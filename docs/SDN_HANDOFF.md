# SDN work: handoff notes (2026-12-12)

This page is for an agent (Codex or Claude) taking over the SDN work. Read it first,
then `docs/SDN_IMPLEMENTATION.md` (architecture, "Step 4") and
`docs/SDN_ACOUSTIC_RESEARCH.md` (sources, conventions, calibration results).

## Étape 6 : volumes couplés, SDN seul (2026-12-12)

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

## Reprise après l’audit

La branche de travail est toujours basée sur `f2b7e30` (0.3.7). Les modifications et nouveaux fichiers sont dans le working tree. Préserver ce travail déjà présent. Les prompts et le SVG sont les références de la demande.

### Catalogue de salles et orgues d’exemple

- `examples/presets/reverb/` contient 40 fichiers. Les 13 premiers sont les références historiques. Les fichiers 14 à 23 couvrent dix églises portugaises, 24 à 30 sept françaises, 31 à 37 sept allemandes, et 38 à 40 les trois espagnoles (Murcie, Tolède et Cadix). Le dépôt ne contenait aucun preset espagnol identifié avant cette sélection, donc aucun ancien preset n’a été supprimé.
- Ces fichiers sont des presets de **salle** chargeables dans l’éditeur d’acoustique de Studio. Le sélecteur **Architectural SDN** conserve ses 24 espaces intégrés. Les nouveaux fichiers sélectionnent un graphe existant et utilisent `sdn_decay: "room"` pour les dimensions et les cibles RT60 du document. Les mesures, approximations et octaves estimées sont détaillées dans [SDN_PORTUGUESE_CHURCHES.md](SDN_PORTUGUESE_CHURCHES.md) et [SDN_EUROPEAN_CHURCHES.md](SDN_EUROPEAN_CHURCHES.md).
- Les 50 orgues de catalogue et les huit démos de composition démarrent en SDN. Le moteur conserve Classic FDN comme valeur de repli quand le document omet `late_engine`. Pour les exemples, Chamber sert aux instruments en petite salle, Chapel aux églises compactes à tribune, à charpente ou à nef unique, Church aux paroisses et abbatiales plus grandes, et Cathedral aux cathédrales. La variante Clear, Neutral ou Warm suit le style. La géométrie et les RT60 déjà associés aux édifices sont conservés, sauf pour l’orgue de chœur de Notre-Dame de Paris, qui utilise la salle documentée d’après les mesures de 1987. Les démos utilisent la salle de Sézanne et gardent leurs gains tardifs propres.
- Pour régénérer les données, `python/export_organs.py` et `python/reassign_rooms.py` appellent tous deux `example_sdn_layout`. `python/export_compositions.py` lit la salle de l’orgue 07 de Sézanne. Les fichiers actuels ont été mis à jour en limitant les modifications à l’acoustique. Les zones Do et Do♯ conservent leurs positions relatives, y compris à Paris, où elles ont été redimensionnées avec la boîte.
- Le schéma `prompt_image/schéma sdn.svg` illustre une église à 12 nœuds. Le graphe Church du moteur est le plus proche, avec 13 nœuds. Les notes MIDI paires vont dans la zone `_c`, les impaires dans `_cs`, et les positions de l’orgue fixent la latéralité. Une zone alimente les deux microphones par le réseau. Le champ précoce est calculé par sources images.

### Dernières vérifications et piège de build

- Après l’activation du SDN dans les exemples, `ctest --test-dir build/core -C Release --output-on-failure -j 2` a réussi **13/13**. Les trois suites Python ciblées (`test_native_migration.py`, `test_offline.py`, `test_maintenance_refactor.py`) ont réussi **13 tests et 4 sous-tests**, et `python/test_compositions.py` a réussi. Le chargement, le rendu et le relâchement des **58** exemples ont été vérifiés avec la DLL native.
- Les **27 nouveaux presets de salle** ont été validés par Studio Native et essayés avec le moteur SDN sur l’orgue du Havre. Cette validation ne mesure pas l’écart entre les cibles RT60 et la réponse effectivement synthétisée pour chaque église. L’écoute comparative reste à faire.
- Une compilation incrémentale MSVC/Ninja avait conservé des objets antérieurs à une modification de la disposition mémoire de `SdnNetwork`. Symptômes observés lors de l’activation par défaut du SDN : violation mémoire à la fermeture de l’export MIDI et échecs de `sdn_calibration_studio` et `acoustic_integration`. Une compilation neuve puis la reconstruction du build habituel ont rétabli ces tests. `sources/windows/VibeOrganPlugins/CMakeLists.txt` déclare maintenant les dépendances explicites de ces objets au type SDN et celles de `SdnPresets.cpp` à la table générée. En cas de retour du symptôme, comparer l’âge des objets et refaire un build propre.
- `acoustic_integration_test.cpp` impose une room FDN pour ses mesures de référence, car son orgue de test sélectionne maintenant SDN. Il teste séparément le repli FDN quand la clé manque et impose les modes room et space dans leurs comparaisons respectives.
- Pour les mesures de l’audit initial, voir [SDN_FINAL_REPORT.md](SDN_FINAL_REPORT.md) et [les CSV](sdn_audit/). Les 22 WAV d’écoute restent dans `build/listening/sdn_audit/` si le dossier build est transmis. L’audit initial contient des mesures faites avant le changement de moteur par défaut des exemples.

## Historique des prompts

The user's requests are the files `prompt1.txt` to `prompt5.txt` at the repository
root.

| Prompt | Subject | State |
| --- | --- | --- |
| 1 | SDN with all-pass lines | done |
| 2 | Finalised DSP, eight-band gains | done |
| 3 | Integration into every app (plugin, Studio Native, VPO, Python) | done |
| 4 | Research, 24 presets, calibration tool | done |
| 5 | DSP audit, benchmarks and regression checks | done; see [SDN_FINAL_REPORT.md](SDN_FINAL_REPORT.md) |

**Nothing is committed.** All work since `f2b7e30` (release 0.3.7) is in the working
tree:

- new, untracked:
  - `sources/windows/VibeOrganPlugins/src/sdn/`, `sources/windows/VibeOrganPlugins/tools/sdn_calibration/`;
  - the tests `sdn_test.cpp`, `acoustic_integration_test.cpp`,
    `benchmark_late_reverb.cpp`;
  - the docs `SDN_*.md` and `sdn_calibration_report.json`;
- modified: engine, schema, RoomCompiler, plugin UI, Studio Native, VPO, Python and
  the example organs and room documents;
- step 6 adds `sources/windows/VibeOrganPlugins/src/sdn/SdnCoupling.*` (untracked, like the rest of
  `src/sdn/`).

Rules:

- Commit only when the user asks.
- Do not delete or revert uncommitted work.
- Do not commit `prompt*.txt` or `prompt_image/` unless asked.

## Step 4 baseline (Release, Windows, MSVC)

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
| Example room / SDN assignment | `python/room_assignments.py`, `python/export_organs.py` (`example_sdn_layout`), `python/reassign_rooms.py`, and `python/export_compositions.py` |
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
4. **`room` mode.** One SDN level for every space; the halls are 4.0–4.6 dB below the
   FDN (test bound 5 dB).
5. **Not checked yet.**
   - Nothing has been tuned by ear.
   - The Studio Native and VPO dialogs have not been checked by eye at 800 × 600.
