# Avancement — modèle jet-drive des tuyaux à bouche

## État

| Étape | Statut | Date |
|---|---|---|
| 1. Audit et recherche scientifique (`prompt1.txt`) | **terminée** | 13 décembre 2026 |
| 2. Implémentation du jet-drive (`prompt2.txt`) | **terminée** | 13 décembre 2026 |
| 3. Transitoires et compétition des modes (`prompt3.txt`) | **terminée** | 13 décembre 2026 |
| 4. Harmonisation et intégration (`prompt4.txt`) | **terminée** | 13 décembre 2026 |
| 5. Optimisation et validation finale (`prompt5.txt`) | **terminée** | 13 décembre 2026 |

## Après l'étape 5

- **Tremblant** (13 décembre) : le niveau du jet suit le vent (≈ vent^0,7) ; modulation d'amplitude 9,35 dB (`JET_DRIVE_REPORT.md` § 6.4).
- **Styles classique et romantique** (13 décembre) : pression tenue du jet conservée, profils de timbre résolus exactement (§ 6.5).
- **Release 0.4.0** (13 décembre), puis régression Python complète (14 décembre) : 33 suites PASS après mise à jour de `test_tonal_styles.py` et de `docs/CATALOGUE_TUNING.json` (`TEST_RESULTS.md` § 6.1).
- **Release 0.4.1** (14 décembre) : même son que 0.4.0 ; tests et documentation à jour.
- **Niveau des cordes** (14 décembre) : les voix jet stylées gardent le changement de volume perçu de leur style sur l'ancienne boucle (`style_levels.py`, `JET_DRIVE_REPORT.md` § 6.6). Reste : le Quintaton 16 (−6 dB, égalisation des voix dérivées).

## Étape 5 — ce qui a été fait

Rapports :
- [JET_DRIVE_REPORT.md](JET_DRIVE_REPORT.md) : rapport final des cinq étapes ;
- [BENCHMARK_RESULTS.md](BENCHMARK_RESULTS.md) : performances ;
- [TEST_RESULTS.md](TEST_RESULTS.md) : tests et audits.

### Code

1. **Outil de mesure `organ_jet_benchmark`** (`VibeOrganPlugins/tests/benchmark_jet_drive.cpp`) :
   - modes `engine` (matrice fréquence × bloc × polyphonie × scénario, ancienne boucle et jet dans le même binaire), `pipe` (ns par tuyau, compilation, mémoire des retards), `release` (queues) et `memory` ;
   - développement seulement, non installé.
2. **Pas long du pied près de l'équilibre** (`PipeModel.h`, `jetFlue`) :
   - 1 à 8 échantillons internes, pendant le maintien de l'enveloppe et si |Δp| < 2·10⁻⁴ par échantillon ;
   - sinon, intégration à chaque échantillon, identique à l'étape 4 ;
   - gain : noyau −17 %, tick −11 à −13 %.
3. **Tranches de convection entrelacées** (`JetDrive::Slot`) : neutre en temps, plus simple.
4. **Fenêtre de relâchement du jet** :
   - la queue suit la résonance libre jusqu'à −60 dB, bornée à 0,6 s de plus que l'enveloppe, avec 150 ms de fondu ;
   - auparavant, la queue du jet était coupée par la fenêtre de l'ancienne boucle ;
   - une version à 3 s faisait échouer trois tests et a été abandonnée.
5. La sonde de l'API native rapporte la vitesse de jet interpolée.

### Résultats [mesuré]

- **CPU (moteur complet, un fil)** :
  - +13 à +34 % selon la polyphonie, +18 % à 510 tuyaux tenus ;
  - relâchements ×3,3 ;
  - tuyau seul +16 % (×1) et +52 % (×4) ;
  - capacité d'un cœur à 48 kHz : environ 139 → 118 tuyaux.
- **Mémoire** :
  - orgue 47 : +45 % (32,5 → 47,0 Mo) ;
  - retards ×2,5 à ×9 par tuyau ;
  - compilation ×3,8.
- **Optimisation validée** sur 274 tuyaux : niveau 0,000 dB, diapason 0,000 cent, t50 ≤ 1 échantillon.
- **Rejeté** : le pas long du pied partout, qui retardait les attaques jusqu'à 53 ms.
- **Tests** :
  - CTest cœur 14/14, Studio 18/18, VPO 25/25 ;
  - hôtes CLAP et VST3 : 24/24 chacun ;
  - `run_regression.py --gui` : 33 suites ;
  - générateur hors ligne : 6/6 et rendu en ligne de commande.
- **Builds** : CLAP, VST3, Standalone, VPO et Studio Native compilés ; aucun n'importe Python.
- **Audit acoustique** :
  - justesse tenue ≤ 0,11 cent ;
  - réattaques sans clic ;
  - registrations finies jusqu'au tutti (358 tuyaux).
  - Limites relevées :
    - modulation d'amplitude du tremblant 3 fois plus faible : **corrigé** (niveau du jet ∝ vent^0,7, 9,4 dB contre 9,6 dB pour l'ancien modèle ; `JET_DRIVE_REPORT.md` § 6.4) ;
    - style `classical` éloigné de 3 à 10 dB sur H3–H5 : **corrigé**, avec le romantique (pression tenue du jet conservée, profils de timbre résolus exactement ; `JET_DRIVE_REPORT.md` § 6.5) ;
    - cordes −3 dB dans l'orgue.
- **Exemples audio** (non versionnés) : `build/listening/jet-drive-step5/` :
  - `audio/` : 136 paires de tuyaux ;
  - `audio_organ/` : 7 scènes de l'orgue 47 ;
  - `offline/` : rendu du générateur hors ligne.

### Non fait

- écoute ;
- plugins dans un vrai hôte ;
- interfaces ouvertes à la main ;
- installateurs (volontairement : une installation de test silencieuse désinstalle les installations réelles) ;
- mesure multifil ;
- autres plateformes.

Voir `TEST_RESULTS.md` § 7.

### Points pour la suite

Voir `JET_DRIVE_REPORT.md` § 9 et § 10 :
- pente niveau/vent du jet : physique à la place du gain calibré ;
- fenêtre de relâchement des basses ;
- coût (tuyaux entrelacés) ;
- partiels physiques des principaux et des cordes ;
- écoute.

**Retour à l'ancien modèle** : `JET_DRIVE_REPORT.md` § 11.

## Étape 4 — ce qui a été fait

Rapport complet : [04_VOICING.md](04_VOICING.md).

### Modèle et fichiers

1. **Trois champs de caractère** (voix entière, tuyaux à bouche, actifs seulement avec `jet_drive = 1`) :
   - `mouth_width` : largeur de bouche / circonférence, 0,25 par défaut (l'ancienne valeur fixe) ;
   - `speaking_mode` : régime d'harmonisation, 1 à 3 (2 pour la flûte harmonique) ;
   - `cut_up_slope` : baisse du cut-up par octave au-dessus de C4.

   Les autres paramètres demandés existaient (`jet_height`, `cut_up`, `labium_offset`, `jet_convection`, `jet_growth`, `foot_pressure_rise`, `mouth_loss`, `turbulence`). `dischargeCoefficient` et `footPressureRelease` n'ont pas été ajoutés : ils doubleraient `mouth_loss`/`pressure` et `windRelease`.
2. **Accord sur le régime** : l'équilibrage harmonique, le cut-up et la pente sont calculés à f·n (ouvert) ou f·(2n − 1) (bouché).
3. **Filtre de pertes physiques** :
   - repli Butterworth du 2e ordre quand le 1er ordre ne peut pas suivre (flûtes, aigus) ;
   - coupure bornée pour rester continue le long du clavier (le retard sautait de 20 à 29 échantillons entre deux notes de flûte).
4. **Compatibilité** : un champ absent prend sa valeur par défaut. Les fichiers d'avant l'étape 4 se chargent et compilent à l'identique ; l'ancien modèle est identique au bit près.

### Harmonisation des exemples

- Toutes les voix à bouche des exemples passent en jet-drive, avec un caractère par famille (`pipe_character.JET_FAMILIES`) :
  - Principal ;
  - Principal de basse ;
  - Principal en bois ;
  - Flûte ouverte ;
  - Rangs de cornet ;
  - Flûte harmonique octaviante ;
  - Bourdon ;
  - Quintadena ;
  - Soubasse ;
  - Cordes.
- Correcteurs H2–H8 résiduels et niveaux de note réajustés (`jet_drive_trims.py`). Les originaux sont gardés dans `jet_drive_trims.json`.
- Courbe de niveau remesurée.
- Flûte harmonique 4' : retour aux tuyaux ordinaires à partir de sol♯7 réel.
- Inchangés : anches, mixtures, reprises, rapports, registrations, zones, tempéraments, diapason.

### Interfaces

- **Studio (Python)** :
  - sections « 7. Air jet (jet drive, whole voice) » et « 8. Air jet, advanced » ;
  - infobulles pédagogiques en anglais (`ui_common.Tooltip`) ;
  - curseurs entiers pour `jet_drive` et `speaking_mode`.
- **Studio Native** : mêmes sections et infobulles (`editors.tcl`).

### Résultats [mesuré]

- **Validation de toutes les touches jouées** (`jet_drive_voicing.py`) : 90 voix, 4356 couples voix–touche, **0 échec**. Justesse ≤ 0,25 cent. Attaques médianes : 3 à 7 périodes (bouchés), 15 (flûtes), 18 (cordes), 32 (principaux).
- **Catalogue** (`tune_catalogue.py`) : 4141 configurations jet-drive, écart max 1,65 cent, 0 correction.
- **Conservation** :
  - gains de note jouables : médiane 0,00 dB, 98 % entre −2,3 et +0,3 dB ;
  - anches, reprises, registrations, tempéraments, diapason et zones inchangés ;
  - une seule structure de jeu modifiée (Flûte octaviante 4', orgue 47).
- **Correcteurs résiduels** :
  - flûtes et cornets : médiane de 6 à 18 dB, au lieu de 15 à 28 dB ;
  - principaux : environ 19 dB, inchangés ;
  - cordes : 23 à 26 dB.
- **Effets des paramètres** (Principal C4, attaque) :
  - cut-up 0,6 → 0,8 : 96 → 122 ms ;
  - pied 2 → 40 ms : 93 → 155 ms ;
  - largeur de bouche 0,2 → 0,3 : 84 → 130 ms.
- **Tests** :
  - CTest cœur 14/14, Studio 18/18 ;
  - `run_regression.py --gui` : 33 suites passent ;
  - nouveaux : `test_jet_drive_voicing.py`, cas de `character_test`.
- **Exemples audio** : `build/listening/jet-drive-step4/audio/` (avant/après par famille, variantes de paramètres), non versionnés ; écoute à faire.

### Commandes

Voir [04_VOICING.md § 8](04_VOICING.md#8-commandes).

### Points pour l'étape 5

- **Écoute** des exemples (avant/après, variantes) : aucune n'a été faite.
- **Partiels des principaux et des cordes** : ils viennent encore des correcteurs. Pistes physiques : décalage du biseau compatible avec une attaque rapide, freins harmoniques pour les cordes au lieu du jet épais.
- **Styles d'attaque** : `voiced_speech` garde `pressure` × `windSustain`, alors que le jet prend sa pression tenue sur `pressure` (+1,4 à 1,7 dB tenus, compensés par la courbe de niveau).
- **Plages de niveau anormales** (flûte harmonique 4' notes 91–93, haut de la Tierce) : à comprendre.
- **Flûte harmonique** : trou à mi-longueur (pertes sélectives des modes impairs) pour remplacer le choix du régime par le jet seul et la reprise du haut.
- **Référence Python** du jet-drive : toujours absente.
- **Retour à l'ancien modèle** : `JET_ENABLED = False`, puis `jet_drive_trims.py revert` et régénération (04_VOICING.md § 7).

## Étape 3 — ce qui a été fait

Rapport complet : [03_TRANSIENTS.md](03_TRANSIENTS.md). Le modèle à jour est décrit dans [02_JET_MODEL.md](02_JET_MODEL.md).

### Corrections du moteur (jet-drive seulement ; l'ancien modèle reste identique au bit près)

1. **Pertes physiques du résonateur** (`PipeCompiler.cpp`).
   - Paroi en √f × 2 et rayonnement (kr)² × 3 (ouvert) ou × 1 (bouché), en passe-bas du 1er ordre ajusté sur les modes 1 et 3, à la place du Butterworth de la banque.
   - Ce filtre amortissait trop les modes supérieurs (Q₂/Q₁ ≈ 0,3 ; Q₃ ≈ 2 sur le Bourdon).
   - Les facteurs sont une **calibration** [hypothèse] : la théorie seule fait accrocher le mode 4 (Principal) et le mode 5 (Bourdon).
2. **Impulsion d'arrivée du jet** (`PipeModel.h`). La source dérive le débit entrant u·(1 + tanh) au lieu de u·tanh. L'oscillation démarre sans bruit, et le Bourdon parle en 5 périodes.
3. **Chiff par le jet seulement.** Il n'est plus ajouté au son rayonné (double comptage).
4. **Accord par équilibrage harmonique** (`harmonicBalance`). L'erreur passe de −7 à moins de 0,2 cent sur le Bourdon. Coût : +0,75 ms de compilation par tuyau.
5. **Valeurs par défaut** : `jet_height` 0,35 et `jet_convection` 0,5, pour une marge de stabilité positive sur tout le clavier.

### Outils et API

- **ABI 4** : `vo_pipe_render_probe` (sonde : pression du pied, u, retard, déviation, vitesse de bouche) et `vo_pipe_jet_coefficients`. Côté Python : `NativePipe.process_probe` et `jet_coefficients`.
- **Scripts** : `python/jet_drive_transients.py` (analyse d'attaque), `jet_drive_loop.py` (boucle linéarisée, taux de croissance par mode), `jet_drive_explore.py` (balayages), `jet_drive_calibrate.py` (vérification note à note).

### Résultats [mesuré]

- **Justesse** : sous 0,2 cent de MIDI 36 à 96 pour les deux jeux, sans octave ni douzième permanente.
- **Clavier 16–127** :
  - Bourdon : 112 notes conformes sur 112.
  - Principal : conforme de 30 à 110. Sous 30 Hz, il accroche le mode 5 ; au-dessus de 5 kHz, il est muet (§ 7 du rapport).
- **Principal : précurseur H2.**
  - Avec les valeurs par défaut, il n'apparaît qu'à C6.
  - Un réglage trouvé par balayage (`cut_up` 0,55, `jet_height` 0,25, `jet_convection` 0,5, `jet_growth` 0,4) le donne naturellement à C4 : H2 > H1 pendant 28 ms, puis transition vers le fondamental. Il n'apparaît pas aux notes 48 et 72.
- **Bourdon : précurseur H3.** Non obtenu. La cause est mesurée : fondamental très instable, mode 3 inharmonique et amorti, fenêtre favorable trop brève (§ 5 du rapport).
- **Tests** :
  - CTest : 14/14.
  - `jet_drive_test` : justesse < 1 cent.
  - `test_jet_drive.py` : < 1 cent, démarrage sans bruit, sonde.

### Commandes

```
cmake --build build/core --config Release
ctest --test-dir build/core -C Release -R "jet_drive|voice_character"
cd python
python test_jet_drive.py
python jet_drive_transients.py --voice "01 Principal" --note 60 --plot p.png --wav p.wav
python jet_drive_calibrate.py --voice "02 Bourdon" --low 0 --high 127 --out cal.json
python jet_drive_explore.py --out exploration.json
```

### Points pour l'étape 4

- **Basse du Principal.**
  - Attaque lente : 28 périodes à C2.
  - Marge de stabilité faible sous C2 ; plus de gain de jet la réduit encore.
- **Aigu au-delà de 5 kHz** : réglage de voix ou repli sur l'ancien modèle.
- **Précurseurs.** Les réglages H2 ou H3 dépendent de la note. Il faut un réglage note à note : `jetRatio` dans la banque, ou de nouveaux champs par note.
- **Autres voix d'exemple en jet-drive** : 14 notes muettes, 12 hors régime (voix étroites, flûtes, extrêmes).
- **Relâchement.** Les pertes physiques le rendent plus long que l'ancien modèle dans la basse (C2 : 420 ms à −20 dB) ; à valider à l'écoute.
- **Interfaces.** Le panneau Python n'expose pas encore les champs.
- **Référence Python.** Aucune référence Python du jet-drive.

## Étape 2 — ce qui a été fait

Détail des équations, des écarts au modèle et des mesures : [02_JET_MODEL.md](02_JET_MODEL.md).

- **Noyau** : `Pipe::jetFlue` (`PipeModel.h`), choisi par tuyau (`jd.on`). L'ancien `Pipe::flue` est inchangé et reste identique au bit près pour `jet_drive = 0`.
- **Compilateur** : `jetDrive` (`PipeCompiler.cpp`).
  - Il calcule la géométrie SI et les coefficients normalisés.
  - L'accord est analytique : fonction descriptive de la tanh et des pertes quadratiques.
  - Il fixe le retard minimal de convection à 3 échantillons.
- **Format** : `ORGAN_NATIVE_7`, qui ajoute un enregistrement jet-drive par tuyau. Versions 1 à 6 toujours lisibles. Fichiers : `OrganDocument.cpp`, `OrganEngine.cpp`, `host_common.cpp`, `compare_native_coefficients.py`.
- **Schéma** : 9 champs de caractère (`jet_drive` et les 8 paramètres de `paramètres.txt`). Fichiers : `OrganSchema.h`, `OrganDocumentInternal.h`, `bank_io.py`, `native_pipe.py`, `NativeApi.h`, `OrganDocument.h`, libellés dans `editors.tcl`.
- **Tests** :
  - `VibeOrganPlugins/tests/jet_drive_test.cpp` (CTest `jet_drive_regression`, sans banque) ;
  - cas jet-drive dans `character_test.cpp` ;
  - `python/test_jet_drive.py`, ajouté à `run_regression.py`.

### Décisions (étape 2)

1. **Signe de la source.** Le fondamental existe pour τ/T < 0,5, ce qui correspond à θ > 4 de Terrien et al. Mesuré sur prototype.
2. **W suit le réglage existant.** W est déduit de la longueur de jet écrite dans la banque (`jetRatio`) × `cut_up`, pour garder le réglage de l'harmoniste note à note. `pressure` fixe l'échelle physique et le niveau (∝ P0), pas le régime.
3. **Bande d'instabilité du jet** : passe-bas du 1er ordre à U_j/h. Le 2e ordre a été essayé : il ne supprimait pas le régime éolien et dégradait l'accord de 3 à 10 cents.
4. **Inertance de fenêtre** de longueur W [hypothèse]. Elle borne la boucle directe jet–bouche à haute fréquence.
5. **Le chiff existant reste en place**, rendu ∝ U_j et appliqué comme déviation du jet.

### Points ouverts pour l'étape 3

- Attaque lente dans la basse du Principal (≈ 64 périodes à C2).
- Relâchement plus long que l'ancien noyau : Q passif ≈ 60 à C4.
- Régime éolien (octave forte) sous un vent tenu à 0,25 × nominal.
- Voix étroites et flûtes à petit `jetRatio`, muettes avec les valeurs par défaut (étape 4).
- Réaccord : `tune_catalogue` ne connaît pas encore le jet-drive.

## Étape 1 — ce qui a été fait

- Audit du noyau flue natif et de sa référence Python : [01_AUDIT.md](01_AUDIT.md).
- Recherche bibliographique, équations vérifiées sur le texte d'Auvray et al. 2016 et de Terrien et al. 2013 : [ACOUSTIC_REFERENCES.md](ACOUSTIC_REFERENCES.md).
- Architecture proposée : [IMPLEMENTATION_PLAN.md](IMPLEMENTATION_PLAN.md).
- Mesures de référence : [BASELINE_RESULTS.md](BASELINE_RESULTS.md), données `baseline.json`.
- Le moteur DSP n'a pas été modifié ; les anches non plus.

### Fichiers créés

| Fichier | Rôle |
|---|---|
| `docs/jet_drive/*.md` | Rapports de l'étape 1 |
| `docs/jet_drive/baseline.json` | Mesures brutes (30 rendus : 3 voix × 2 styles × 5 notes) |
| `python/jet_drive_baseline.py` | Outil de mesure et de comparaison (`--compare`) |
| `build/listening/jet-drive-baseline/*.wav` | Rendus secs de référence, WAV 48 kHz 24 bits (non versionnés, à régénérer avec l'outil au commit `f26283b`) |
| `build/listening/jet-drive-baseline/pipe_profile.csv` | Profil CPU natif par étage (non versionné) |

Les WAV ne sont pas versionnés (règle du dépôt : les fichiers d'écoute restent dans `build/listening/`). Pour les recréer à l'identique, extraire le commit `f26283b`, reconstruire `build/core` avec `--clean-first`, puis lancer `python python/jet_drive_baseline.py`. Le rendu est déterministe (graine 3).

### Fichiers concernés par les étapes suivantes

- **Noyau** : `VibeOrganPlugins/src/dsp/PipeModel.h` (`Pipe::flue`, `Pipe::read`, `Pipe::reset`), `dsp/DspPrimitives.h` (`Delay::setDelay` pour le retard variable), `dsp/NativeParameters.h`.
- **Compilation et format** : `PipeCompiler.cpp`, `OrganSchema.h`, `OrganDocument.cpp`/`.h`, `OrganDocumentInternal.h`, `NativeApi.cpp`/`.h` (passage à `ORGAN_NATIVE_7`).
- **Python** : `flue_dsp.py` (référence), `flue_tuning.py` (`PARAMS`), `bank_io.py`, `native_pipe.py`, `native_abi.py`, `tests/compare_native_coefficients.py`.
- **Calibration et exemples** : `tune_catalogue.py`, `revoice_flues.py`, `tonal_styles.py`, `export_presets.py`, `export_compositions.py`, `docs/CATALOGUE_TUNING.json`.
- **Interfaces** (étape 4) : `python/character_panel.py` et les éditeurs Python, `VibeOrganStudio/ui/editors.tcl`, l'interface du plugin.
- **Tests** : `python/test_jet_instability.py` (à adapter ou remplacer), `test_catalogue`, `test_zones`, `VibeOrganPlugins/tests/character_test.cpp`, `acoustic_integration_test.cpp`.

## Décisions techniques prises (étape 1)

1. **Garder le résonateur.** La ligne à retard, `BoreLoss`, l'atténuation visco-thermique et la correction d'extrémité restent. Seule la réflexion implicite à la bouche est remplacée par une jonction avec source : p⁺ = Δp − p⁻, v_ac = (Δp − 2p⁻)/Z_c.
2. **Sortir le retard du jet de la boucle accordée.** τ(t) = W/(c·U_j(t)) devient une phase propre, qui dépend de la pression. C'est la condition nécessaire à la compétition des modes (audit, § 3.1–3.2).
3. **Source jet-drive d'Auvray et al. (2016)**, sans la perturbation symétrique (pas de couplage avec un conduit vocal dans un orgue) : tanh du profil de Bickley intégré, dérivée temporelle, pertes de vena contracta résolues en forme fermée.
4. **Les huit paramètres de `paramètres.txt`** (`jetHeight`, `cutUp`, `labiumOffset`, `jetConvection`, `jetGrowth`, `footPressureRise`, `mouthLoss`, `turbulence`) sont les paramètres physiques du jet-drive. Ils seront ajoutés à l'étape 2 et réglés par famille à l'étape 4.
5. **Compatibilité.** Le jet-drive est activé voix par voix ; les voix existantes restent identiques au bit près. Nouvelle version de banque, anciennes versions toujours lisibles.
6. **L'ajout empirique `jetTilt`** (déc. 2026) et le filtre `FundamentalMode` ne seront pas utilisés dans le chemin jet-drive. Ils restent dans l'ancien noyau.

## Informations pour reprendre à l'étape 2

- **Compilation** : Ninja + MSVC. Ninja ne suit pas les en-têtes : après toute modification de `PipeModel.h`, reconstruire avec `--clean-first` (`build/core`, puis `build/studio`). La DLL est `build/core/vibeorgan_native.dll` ; la désigner par `VIBEORGAN_NATIVE_LIBRARY` pour les scripts Python.
- **Tests** :
  - `python python/run_regression.py` (25 suites) ;
  - `ctest --test-dir build/core -C Release --output-on-failure` (13 tests) ;
  - `ctest --test-dir build/studio -C Release --output-on-failure` (17 tests).
  - Tous passent au commit `f26283b`.
- **Régénération des exemples** (depuis `python/`) :
  1. `export_presets.py`
  2. `export_compositions.py`
  3. `pipe_character.py`
  4. si les niveaux changent, `revoice_flues.py table`
  5. `VIBEORGAN_NATIVE=0 python tune_catalogue.py --update`, qui doit donner 0 correction et 0 échec.
- **Comparaison avec la référence** : `python python/jet_drive_baseline.py --compare docs/jet_drive/baseline.json`. Elle donne, par note, l'écart de justesse, l'écart maximal sur H1–H4, l'avance du mode suivant (ancienne et nouvelle) et le rapport CPU.
- **Points à vérifier en premier à l'étape 2** :
  - le signe de Δp_src (l'éq. 15 et l'éq. 17 d'Auvray diffèrent) : le tuyau doit démarrer sur le fondamental à la pression nominale ;
  - la valeur de θ = U_j/(f·W) qui reproduit le `jetRatio` actuel (≈ 0,42, soit θ ≈ 6 avec c = 0,4) ;
  - la stabilité aux extrêmes (MIDI 24 et 108, pression de 0 à 4) et l'absence de régimes éoliens.

## Questions ouvertes

- **Unités des paramètres** : physiques (mm, Pa) ou rapports sans dimension (W/h, y0/b) ? La proposition est d'utiliser des rapports, avec une échelle par diamètre pour l'interface.
- **Correspondance de `pressure`** (0–4, sans unité) avec une pression en Pa, pour U_j. L'alimentation nominale vaut 750 Pa (`WindSupply.nominalPa`).
- **Sons de bouche (edge tones)** : la littérature (Castellengo, Fraunhofer) leur attribue une large part de l'attaque, mais le jet-drive ne les représente pas. À trancher à l'étape 3 : soit la phase du jet suffit, soit un terme propre est nécessaire.
