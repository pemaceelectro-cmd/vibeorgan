# VibeOrgan 0.0.1 — Guide de maintenance

## Objet de cette révision

Cette révision part de `VibeOrgan_0.0.1_ScalarOptimized.zip`. Elle facilite la lecture, les corrections et la transmission du code à un développeur humain. Elle ne modifie volontairement ni les modèles physiques, ni les paramètres des presets, ni le format JSON. Le SIMD explicite reste exclu, et les optimisations scalaires, l'approximation rationnelle de tanh et le FDN commun sont conservés.

Les commentaires nouveaux sont en français ; les commentaires historiques anglais restent en place lorsqu'ils apportent une information utile. Les identifiants et API existants restent majoritairement en anglais. Le formateur LLVM (via clangd 17) a été appliqué aux sources C++. Pour Python, les suites sur une ligne et les instructions séparées par des points-virgules ont été développées dans les modules centraux concernés, sous contrôle d'équivalence de l'arbre syntaxique.

## 1. Carte du projet

| Couche | C++ | Python |
| --- | --- | --- |
| Entrée de l'application | `VibeOrgan.cpp`, `VibeOrgan.h` | `vibeorgan_studio.py`, `vibeorgan_midi_offline.py` |
| Interface de la console | `ui/ConsolePanel.*`, `ui/KeyboardLayout.h` | `voice_editor.py`, `stop_editor.py`, `registration_editor.py`, `ui_common.py` |
| Document instrument | `src/OrganDocument.*`, `src/OrganSchema.h` | `organ_model.py`, `organ_layout.py`, `section_stop.py`, `stop_io.py`, `bank_io.py` |
| Préparation DSP | `src/CoefficientDesign.*`, `src/OrganDocument.cpp` | `pipe_geometry.py`, `harmonic_voicing.py`, `fractional_delay.py` |
| Routage et rendu | `src/OrganEngine.*` | `stop_audio.py`, `voice_pool.py`, `vibeorgan_midi_offline.py` |
| Tuyaux à bouche / anche | `src/dsp/PipeModel.h` | `flue_dsp.py`, `organ_reed_numba.py` |
| Primitives numériques | `src/dsp/DspPrimitives.h`, `src/FastTanh.h` | `fractional_delay.py`, `fast_tanh.py` |
| Acoustique | `src/dsp/RoomAcoustics.h` | `vibeverb_dsp.py`, `zone_audio.py` |
| Tremblant | `src/dsp/Tremulant.h` | `offline_kernels.py` et gestion de la modulation dans les moteurs |
| Transport temps réel | `src/ConsoleControls.h`, `src/RealtimeExchange.h` | `audio_controller.py`, `zone_audio.py` |
| Conversion de sortie | `src/OutputRateConverter.h` | Le rendu hors ligne est nominalement à 48 kHz |
| Calibration | Paramètres chargés par le compilateur de document | `flue_tuning.py`, `reed_tuning.py`, `pitch_estimator.py`, `retune_factory.py` |

## 2. Découpage du cœur natif

`OrganEngine.cpp` ne contient plus l'implémentation des filtres, des guides d'ondes, des équations physiques, du réseau FDN ni du tremblant. Depuis la refactorisation suivante, il orchestre uniquement le chargement. Les événements et contrôles sont dans `OrganEngineControls.cpp`, le rendu dans `OrganEngineRender.cpp` et les états privés dans `OrganEngineState.h`. Voir `MAINTAINER_GUIDE.md`. Les types internes sont placés dans `organ::detail` ; ils ne constituent pas une API publique. Leur présence dans des en-têtes privés conserve la visibilité des petites fonctions pour l'optimiseur C++.

```
sources/windows/VibeOrganPlugins/src/
  OrganEngine.h              API publique, propriété du moteur
  OrganEngine.cpp            Chargement de banque et cycle de vie
  OrganEngineState.h         Etat interne privé
  OrganEngineControls.cpp    Routage, polyphonie et contrôles
  OrganEngineRender.cpp      Rendu par tuiles et acoustique
  OrganDocument.cpp          Compilation du graphe JSON (hors audio)
  OrganDocumentValidation.cpp Validation commune
  PipeCompiler.cpp           Préparation des tuyaux
  RoomCompiler.cpp           Préparation acoustique
  OrganSchema.h              Bornes des paramètres JSON
  CoefficientDesign.cpp      Filtres Butterworth et résonants
  OutputRateConverter.h      FIR polyphasé de sortie
  ConsoleControls.h          Commandes et instantanés de touches
  RealtimeExchange.h         Publication et récupération des moteurs
  FastTanh.h                 Non-linéarité rationnelle
  RenderWorkers.h            Pool de threads de rendu (facultatif)
  PitchResampler.h           Horloges source (diapason, tempérament)
  dsp/
    DspMath.h                Constantes et bornage
    NativeBankReader.h       Lecture du flux natif interne
    NativeParameters.h       Indices nommés des coefficients natifs
    DspPrimitives.h          Biquads, délais, enveloppes
    PipeModel.h              Jet Drive et anches
    RoomAcoustics.h          Réflexions et FDN commun
    Tremulant.h              Oscillateur de pression du vent
    WindSupply.h             Régulateur et soufflerie physique (Bellows)
```

### Flux des données

```
.organ.json -> OrganDocument -> coefficients natifs -> Engine::load
                                                      |
MIDI + commandes console -> Engine::updateNote -> tuyaux actifs
                                                      |
                                   mélange par zone et par échantillon
                                                      |
                       Room::earlyTick (direct / premières réflexions)
                                                      |
                               somme des excitations tardives
                                                      |
                                       Room::lateTick (FDN commun)
                                                      |
                                   gain, sortie stéréo, conversion FIR
```

Le flux natif intermédiaire (actuellement `ORGAN_NATIVE_7`, avec l'indicateur de vent 2 quand un réservoir a un soufflet physique ; les versions 1 à 6 se chargent encore) est un détail de mise en œuvre ; ce n'est pas le format éditable. Le format public reste `.organ.json`.

## 3. Conventions des algorithmes DSP

### Unités et états

| Quantité | Unité / convention |
| --- | --- |
| Note MIDI | 0 à 127, index entier |
| Fréquence nominale | Hz |
| Fréquence interne native de calibration | 48 000 Hz |
| Fréquence de synthèse par tuyau | 48 000 × facteur de suréchantillonnage, côté C++ |
| Décalages de délai des banques | millisecondes |
| Délais préparés | échantillons, à la fréquence du traitement concerné |
| Diamètre des tuyaux dans la banque | millimètres |
| Désaccordage | cents |
| Pression et états mécaniques des anches | valeurs normalisées, pas des unités SI calibrées |
| RT60 | secondes, une valeur par bande |
| Gain acoustique | amplitude linéaire en DSP, dB dans certains champs JSON/UI |
| Wet | 0–1 en DSP ; rapport wet/dry en dB dans le plugin |

Les filtres, lignes à retard, enveloppes, états de l'anche, phase du tremblant et curseurs FDN persistent entre les blocs. Les réinitialiser à chaque bloc casserait la continuité et la réponse physique.

### Tuyaux à bouche — `PipeModel.h`, `flue_dsp.py`

Le noyau `flue<Closed>` suit l'ordre d'évaluation de la boucle Jet Drive : bruit d'attaque filtré, addition du retour précédent, délai du jet, saturation centrée, délai du résonateur, filtrage des pertes, rétroaction et sortie. Un tuyau bouché utilise une inversion du retour ; un tuyau ouvert mélange le retour brut et un filtre du mode fondamental. Le filtrage de sortie, les modes de rayonnement et l'harmonisation spectrale ne sont pas interchangeables avec les filtres de la boucle.

`DspPrimitives.h` contient `Delay::tap`, `Delay::write` et `Delay::tick`. Le premier lit sans avancer ; le dernier écrit puis lit. Les coefficients de Lagrange à cinq points sont préparés hors du rendu natif. Une modification de l'ordre des opérations peut modifier la phase du résonateur et donc l'accord.

### Anches — `PipeModel.h`, `organ_reed_numba.py`

`reedTick` met à jour la pression du vent et le retour acoustique, puis intègre l'oscillateur mécanique normalisé. Les sous-pas utilisent Euler semi-implicite : la vitesse est mise à jour avant la position. La pression acoustique est tenue constante pendant ces sous-pas. La force contient un rappel linéaire et cubique, un terme d'entretien de l'oscillation et un contact avec amortissement. Le débit est limité à une ouverture et une différence de pression positives. Un filtre élimine la composante quasi continue avant injection dans le résonateur.

Les protections contre les valeurs non finies et les excursions excessives de l'état font partie du comportement du modèle ; elles ne doivent pas être supprimées pour accélérer une boucle sans validation.

### Paramètres natifs nommés

`NativeParameters.h` donne des noms aux positions fixes des tableaux utilisés par les noyaux. Exemple :

```cpp
// Auparavant : p[13] * ac
// Aujourd'hui : parameters[ReedParam::Coupling] * ac
```

L'ordre binaire/logique des coefficients est conservé. Ne jamais permuter les valeurs de ces indices sans mettre à jour le producteur `OrganDocument.cpp`, le lecteur `Pipe::read` ou `Room::read`, les bornes, la référence Python et les tests. La banque de voix JSON a son propre ordre, défini par `OrganSchema.h` et les paramètres des modèles Python ; le préfixe Jet Drive natif n'est pas directement le tableau JSON.

### VibeVerb — `RoomAcoustics.h`, `vibeverb_dsp.py`, `zone_audio.py`

Chaque zone prépare sa propagation directe et ses premières réflexions. Les trajets sont stockés sous la forme de paires (délai, gain signé), par canal. Le trajet 0 est le direct. `earlyTick` additionne la sortie stéréo et retourne une excitation mono prédélayée et pondérée. Toutes les excitations sont additionnées avant `lateTick`.

Une seule zone native alloue les mémoires du FDN commun (`network=true` pour la première zone). Les autres zones conservent leurs historiques précoces. Depuis 0.3.5, quatre filtres passe-tout de Schroeder en série (113, 79, 197 et 149 échantillons à 44,1 kHz) diffusent l'excitation tardive sommée avant la séparation en bandes ; ils augmentent la densité d'échos des 100 premières ms sans changer l'énergie tardive (voir `SHARED_FDN.md`). La partie tardive possède huit bandes, huit délais par bande et une diffusion par rotations orthogonales. Les gains sont calculés à partir du RT60. Le mélange wet tardif est appliqué une fois, après la sommation des excitations. En Python, `ZoneBus` utilise un `Engine` complet lorsqu'il n'y a qu'une source et des `EarlyZone` plus un `Engine` partagé lorsque plusieurs zones existent.

Le tableau acoustique a 32 positions : indices 0 à 2 réservés, 3 taille, 4 diffusion, 5 prédélai, 6 gain précoce, 7 gain tardif, 8 largeur stéréo, 9 wet, 10 gain de sortie, 11 et 12 gains diffus des micros, 13 à 20 RT60, 21 à 28 gains de bandes, 29 modulation, 30 spin, 31 wander. Les positions C++ sont nommées dans `NativeParameters.h` ; le contrat est commenté dans `make_targets` en Python.

### Polyphonie et optimisation scalaire

`byNote` associe une touche à ses tuyaux possibles ; `active` ne contient que les tuyaux ouverts ou en extinction. La liste est réservée au chargement. Les compteurs de notes MIDI et souris sont distincts. Le masque des touches affichées représente les touches physiques, pas les divisions rendues audibles par les accouplements.

Le rendu par tuiles de 64 échantillons améliore la localité mémoire. Ne pas déplacer la compaction de `active` dans la boucle interne des échantillons. Ne pas réinitialiser un tuyau encore en phase de relâchement lors d'un redéclenchement. La spécialisation C++ des modèles et facteurs de suréchantillonnage est conservée.

## 4. Contraintes des threads et de la mémoire

- **Thread de contrôle / GUI** : charger les fichiers, préparer les coefficients, construire un nouveau moteur, publier un état, gérer les messages d'erreur. Le chargement actuel reste synchrone côté appelant.
- **Thread audio** : seul propriétaire des états DSP vivants ; consommer un moteur publié, appliquer les commandes, traiter les événements MIDI aux frontières de leurs segments et produire les échantillons. Pas d'accès disque, d'allocation de nouveaux tuyaux ou de verrou bloquant dans `ProcessBlock`.
- **Pool de rendu** (`RenderWorkers.h`) : threads créés à la préparation, jamais dans le rendu. Le thread audio participe et réduit les tampons des workers dans un ordre fixe. Un groupe n'est parallélisé qu'à partir de 48 tuyaux et 32 échantillons. VPO utilise par défaut la moitié des processeurs logiques (1 à 4, `render_threads` dans la session) ; les plugins restent sur un thread sauf `VIBEORGAN_RT_THREADS` (2 à 8). Le vent, la salle et le mixage restent sur le thread audio. C'est du temps réel souple : voir `upgrade/REALTIME_THREADING_REPORT.md`.
- **Vent** : les réservoirs avancent une fois par échantillon de l'horloge de sortie (`fillWind`) et alimentent un historique de 1024 échantillons, lu par les horloges source (`fillPitchWind`). Voir `upgrade/WIND_SUPPLY_MODEL.md`.
- **ConsoleControls** : métadonnées fixes et commandes atomiques ; la vue ne modifie pas directement `Engine`. La révision des touches évite les redessins inutiles.
- **RealtimeExchange** : producteur de contrôle sérialisé, consommateur audio unique. `publish` et `reclaim` sont hors audio ; `consume` ne détruit pas les moteurs retirés. Arrêter le consommateur avant destruction de l'échange.
- **Python** : les objets DSP sont détenus par leur moteur ou bus ; les tableaux de paramètres publiés ne sont pas modifiés en place par l'interface. Certains chemins Python allouent lorsqu'une taille de bloc change ; ils ne sont pas équivalents à une garantie temps réel stricte C++.

## 5. Comment modifier une fonctionnalité

| Travail | Point de départ | Vérification minimale |
| --- | --- | --- |
| Modifier le caractère d'un jeu | Banque de voix et outils d'harmonisation | Fréquence, spectre, transitoires, niveau |
| Modifier la non-linéarité | `FastTanh.h`, `fast_tanh.py` | Comparaison des deux approximations, accord et stabilité |
| Modifier la physique d'un tuyau | `PipeModel.h` et modèle Python associé | Rendu individuel sur l'étendue, répétitions, extinction |
| Modifier les paramètres de salle | `organ_layout.py`, `vibeverb_dsp.py`, compilateur natif | Impulsions, superposition, continuité par blocs |
| Modifier le FDN | `RoomAcoustics.h`, `vibeverb_dsp.py` | Stabilité de boucle, RT60, niveau, mémoire, benchmarks ; recalibrer `late_gain` sur les cibles C80 si l'énergie précoce change |
| Modifier l'interface clavier | `KeyboardLayout.h`, `ConsolePanel.cpp`, `ConsoleControls.h` | 16 512 étendues/types, MIDI et souris, Panic |
| Modifier le format JSON | `OrganSchema.h`, `OrganDocument.cpp` et modèles Python | Lecture/écriture des exemples et versions de schéma |
| Modifier le callback | `VibeOrgan.cpp`, `RealtimeExchange.h` | Concurrence, timing MIDI, plusieurs fréquences audio |

## 6. Style de développement

- Identifiants descriptifs pour les paramètres physiques, les états et les unités ; identifiants mathématiques courts acceptables quand leur signification est explicitée.
- Commenter les invariants, la raison d'une formule, l'ordre de calcul, les unités et la propriété des états plutôt que décrire chaque addition ou affectation.
- Quatre espaces, UTF-8 ; règles communes dans `.editorconfig`. La configuration `.clang-format` est utilisable avec clang-format ou l'intégration clangd d'un IDE. Ne pas reformater les fichiers JSON générés juste pour des raisons de style.
- Préserver l'ordre des opérations flottantes dans les boucles de rétroaction tant que la calibration n'est pas réexécutée. Pas de fast-math global ni de SIMD explicite dans cette révision.
- Une modification DSP doit être vérifiable par un test de continuité, un rendu de référence ou un benchmark. Les comparaisons d'accord doivent distinguer un désaccordage intentionnel d'une erreur.

## 7. Tests

Depuis la racine, avec les dépendances Python installées :

```bash
cd python
python test_shared_fdn.py
python test_detune.py
PYTHONPATH=. python tests/test_offline_parallel.py
python -m pytest -q tests/test_fast_tanh.py
```

Pour le C++ complet, avec nlohmann/json installé, mais sans iPlug2 :

```bash
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release
ctest --test-dir build/core -C Release --output-on-failure
```

Si le SDK JSON n'est pas disponible, il est possible de tester le DSP indépendamment à partir d'une banque interne de référence générée par l'outil de développement Python (ce n'est pas une dépendance d'exécution des plugins) :

```bash
PYTHONPATH=python python python/tests/reference_compile_organ.py \
  'examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json' /tmp/reference.bank
g++ -std=c++17 -O3 -Icpp/src -DTILE_TEST_BANK \
  sources/windows/VibeOrganPlugins/src/OrganEngine.cpp sources/windows/VibeOrganPlugins/src/OrganEngineControls.cpp \
  sources/windows/VibeOrganPlugins/src/OrganEngineRender.cpp sources/windows/VibeOrganPlugins/tests/render_tile_test.cpp -pthread -o /tmp/render_tile_test
/tmp/render_tile_test /tmp/reference.bank
```

Voir `MAINTENANCE_VALIDATION.md` pour les résultats réellement obtenus et les limites de cette passe. Les documents historiques ne remplacent pas cette validation.
