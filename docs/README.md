# Fonctionnement de VibeOrgan

Français · [English](README.en.md)

Pour la maintenance du code actuel, voir le [guide des modules](MAINTAINER_GUIDE.md). Les techniques utilisées et leurs sources sont dans [REFERENCES.md](../REFERENCES.md) (en anglais).

VibeOrgan synthétise un orgue à tuyaux à partir de modèles physiques. Un même instrument peut être édité dans Studio, joué en temps réel dans une application native ou utilisé pour rendre une partition MIDI en WAV.

> **Brevet américain.** La réverbération tardive de VibeOrgan est un réseau de délais à diffusion (SDN), breveté aux États-Unis (US 8,908,875 B2, jusqu’en 2032 environ selon Google Patents). Aux États-Unis, utiliser, diffuser ou développer VibeOrgan peut nécessiter une licence des titulaires du brevet. Aucun conseil en brevets n’a vérifié si VibeOrgan entre dans le champ des revendications. Détails : [US patent on the SDN](SDN_IMPLEMENTATION.md#us-patent-on-the-sdn) (en anglais) ; autres brevets : [PATENTS.md](../PATENTS.md) (en anglais).

## Téléchargement

Installeurs Windows x64 : **[VibeOrgan 0.6.6](https://github.com/pemaceelectro-cmd/vibeorgan/releases/tag/v0.6.6)** (plugins et application autonome 0.6.6, Studio 0.6.6, VPO 0.6.6, avec `SHA256SUMS.txt`). La [dernière version](https://github.com/pemaceelectro-cmd/vibeorgan/releases/latest) et [toutes les versions](https://github.com/pemaceelectro-cmd/vibeorgan/releases) sont sur GitHub.

## Applications et démarrage

Depuis la racine du dépôt, installez les dépendances Python avec Tkinter disponible, puis lancez l’application voulue.

```powershell
python -m pip install -r python/requirements.txt
cmake -S sources/windows/VibeOrganPlugins -B build/core -DORGAN_BUILD_APPS=OFF -DCMAKE_BUILD_TYPE=Release
cmake --build build/core --config Release --target vibeorgan_native
python python/vibeorgan_studio.py
python python/vibeorgan_midi_offline.py
```

| Application | Usage | Point d’entrée |
|---|---|---|
| **VibeOrgan Studio** | Construire des voix, les assembler en jeux, puis organiser les claviers, la registration et la salle. | [vibeorgan_studio.py](../python/vibeorgan_studio.py) |
| **MIDI Offline** | Ouvrir une partition MIDI, affecter ses pistes et canaux aux divisions, préécouter et exporter en WAV. | [vibeorgan_midi_offline.py](../python/vibeorgan_midi_offline.py) |
| **CLAP, VST3 et standalone** | Charger un instrument et jouer depuis un clavier MIDI, un hôte audio ou la console intégrée. | [VibeOrgan.cpp](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) |
| **VibeOrgan Studio Native** | Version C++ de Studio (interface Tcl/Tk, audio PortAudio). | [sources/windows/VibeOrganStudio/README.md](../sources/windows/VibeOrganStudio/README.md) |
| **VibeOrgan VPO** | Console d’orgue virtuel pour Windows et Linux : claviers, pédalier, jeux, accouplements, combinaisons, MIDI Learn, enregistrement WAV du mixage final (**Ctrl+R**) ; rendu réparti sur plusieurs cœurs ; pilotes audio MME, DirectSound, WASAPI, WDM-KS et ASIO sous Windows, ALSA et JACK sous Linux (PulseAudio par son greffon ALSA). | [sources/windows/VibeOrganVPO/README.md](../sources/windows/VibeOrganVPO/README.md) |

Les instructions de compilation Windows et les dépendances iPlug2 figurent dans le [README principal](../README.md).

## Documents de travail

- **Instrument `.organ.json`** (schéma 6). Il contient la registration, les étendues MIDI, les accouplements, les paramètres des tuyaux et l’acoustique. Les banques de voix sont embarquées. Le même fichier s’ouvre dans Studio, MIDI Offline, les plugins, le standalone, Studio Native et VPO.
- **Voix et jeux.** Une voix fournit les paramètres d’un modèle de tuyau, note par note. Elle peut aussi porter un caractère commun à toutes ses notes : formant de la Voix humaine, fluctuation lente du vent, réponse au trémolo, hauteur qui suit le vent et niveau du chiff. Voir [Caractère des tuyaux](PIPE_CHARACTER.md) (en anglais). Le vent peut venir d’une soufflerie physique : un réservoir à soufflet par division, avec porte-vent et laye, que les dix orgues d’exemple activent depuis 0.6.5. Le grand accord fait fléchir le vent puis le soufflet rebondit ; chaque réservoir garde une seule pression, même quand un autre diapason ou tempérament fait tourner plusieurs horloges ([WIND_SUPPLY_MODEL.md](upgrade/WIND_SUPPLY_MODEL.md), en anglais). Le niveau des anches et l’harmonisation des tuyaux à bouche le long du clavier, dont le trou à mi-longueur des flûtes harmoniques, sont décrits dans [REED_LEVELS.md](REED_LEVELS.md) et [FLUE_COMPASS_VOICING.md](FLUE_COMPASS_VOICING.md) (en anglais). Un jeu possède des sections qui commencent à des notes définies. Chaque section indique les tuyaux actifs, leurs gains et leurs désaccordages. Une mixture peut ainsi changer de rangs au fil du clavier.
- **Projet `.midi.json`**. Il conserve la partition éditée, une copie de l’orgue, les affectations piste/canal et les réglages du rendu.

Le bouton **MIDI Offline…** de Studio transmet une copie de l’orgue courant, y compris les modifications déjà appliquées à l’orgue et encore non enregistrées sur disque. Les brouillons ouverts dans les éditeurs de voix ou de jeux doivent d’abord être appliqués dans Studio.

[Modèle de l’orgue](../python/organ_model.py) · [Sections de jeux](../python/section_stop.py) · [Projets MIDI](../python/midi_score.py) · [Transfert Studio](../python/offline_bridge.py)

## Trajet d’une note

```text
Note MIDI ou touche de la console
  → division jouée et divisions accouplées
  → jeux tirés et sections correspondant à la note
  → synthèse des tuyaux à bouche ou à anche
  → mélange des tuyaux par zone acoustique
  → son direct et premières réflexions par zone
  → réverbération tardive partagée, puis sortie stéréo
```

Le routage tient compte des étendues des divisions. Une note peut faire parler plusieurs tuyaux, avec une hauteur relative et un gain propres à chacun. Les filtres, délais et enveloppes gardent leur état entre les blocs de rendu. La réverbération tardive est un réseau de délais à diffusion (SDN, *scattering delay network*) partagé par toutes les zones : des nœuds placés sur les surfaces de la salle, reliés par des lignes à retard avec filtres d’absorption et passe-tout, et des volumes couplés par leurs ouvertures ([SDN_IMPLEMENTATION.md](SDN_IMPLEMENTATION.md), en anglais).

**Brevet américain.** Le SDN est protégé aux États-Unis par le brevet US 8,908,875 B2 (De Sena, Cvetković, Hacıhabiboğlu). Selon Google Patents, il est en vigueur jusqu’au 2032-11-28 environ et n’a pas d’équivalent hors des États-Unis. Les revendications, la comparaison avec le SDN de VibeOrgan et les conséquences pour la diffusion sont dans [US patent on the SDN](SDN_IMPLEMENTATION.md#us-patent-on-the-sdn). Avant toute utilisation commerciale aux États-Unis, il faut demander l’avis d’un conseil en brevets.

### Préécoute et rendu Python

Studio utilise [StopAudio](../python/stop_audio.py) pour préparer et préécouter les tuyaux. MIDI Offline convertit les ticks de la partition en secondes à partir de la carte de tempo, puis rend des blocs dont les limites suivent les événements. Ce parcours prend en charge le sustain MIDI, les changements de registration et la queue de réverbération. Le fichier WAV est produit à 48 kHz.

[Chronologie MIDI](../python/midi_score.py) · [Rendu et export WAV](../python/midi_render.py) · [Bus acoustique](../python/zone_audio.py)

### Rendu natif en temps réel

À l’ouverture d’un instrument, `OrganDocument.cpp` lit le JSON et prépare les coefficients en mémoire hors du thread audio. Le callback adopte le moteur préparé en début de bloc. Il applique les commandes de la console et découpe le rendu aux positions des événements MIDI fournis par l’hôte. Le moteur tourne à 48 kHz et convertit la sortie vers la fréquence hôte prise en charge. Les trois applications natives utilisent ce moteur C++ sans lancer Python. L’état sauvegardé par un hôte passe par la sérialisation du plugin.

[Chargement natif](../sources/windows/VibeOrganPlugins/src/OrganDocument.cpp) · [Moteur](../sources/windows/VibeOrganPlugins/src/OrganEngine.cpp) · [Échange entre threads](../sources/windows/VibeOrganPlugins/src/RealtimeExchange.h) · [Conversion de sortie](../sources/windows/VibeOrganPlugins/src/OutputRateConverter.h)

## Carte du code

| Pour suivre… | Commencer dans… | Puis lire… |
|---|---|---|
| Une action dans Studio | [`StudioApp`](../python/vibeorgan_studio.py), qui installe les éditeurs et le contrôleur audio | [`organ_editor.py`](../python/organ_editor.py), [`registration_editor.py`](../python/registration_editor.py), [`stop_editor.py`](../python/stop_editor.py) ou [`voice_editor.py`](../python/voice_editor.py), selon l'objet modifié |
| La préécoute d'un jeu ou d'une registration | [`StopAudio.prepare` et `publish_registration`](../python/stop_audio.py), qui préparent les tuyaux à jouer | [`StopAudio.callback`](../python/stop_audio.py) pour les blocs audio et [`ZoneBus`](../python/zone_audio.py) pour la spatialisation |
| L'export d'une partition | [`MidiScore`](../python/midi_score.py) pour les événements, le tempo et la sauvegarde du projet | [`midi_render.render`](../python/midi_render.py) pour la chronologie, puis `OfflineEngine` pour les notes, la registration et le rendu des blocs |
| L'ouverture d'un instrument natif | [`VibeOrgan::LoadBank`](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) | [`organ::compileDocument`](../sources/windows/VibeOrganPlugins/src/OrganDocument.cpp) pour la lecture et la préparation des coefficients, puis [`Engine::load`](../sources/windows/VibeOrganPlugins/src/OrganEngine.cpp) pour l'initialisation du moteur |
| Une commande de la console native | [`ConsolePanel`](../sources/windows/VibeOrganPlugins/ui/ConsolePanel.cpp) pour l'affichage et les interactions | [`ConsoleControls.h`](../sources/windows/VibeOrganPlugins/src/ConsoleControls.h) pour l'état des commandes, puis [`ProcessBlock`](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) où cet état est appliqué au moteur |

### Suivre une note dans le code

1. En Python, `Organ.sounding_divisions` détermine quelles divisions peuvent parler pour la note et le clavier joués. Les accouplements sont directs et chaque division doit couvrir la note. `Organ.stops_for_key` retient ensuite les jeux actifs dont le niveau est positif. [Routage et registration](../python/organ_model.py)
2. Le jeu sélectionne la section correspondant à la note. Cette section détermine les rangs à faire parler. Les paramètres du rang et de sa voix alimentent le modèle du tuyau. [Sections et jeux](../python/section_stop.py)
3. Le rendu maintient l'état de chaque tuyau pendant l'attaque, la tenue et le relâchement. Les modèles Python se trouvent dans [`flue_dsp.py`](../python/flue_dsp.py) pour les tuyaux à bouche et [`organ_reed_numba.py`](../python/organ_reed_numba.py) pour les anches. Le code DSP natif correspondant se trouve dans [`PipeModel.h`](../sources/windows/VibeOrganPlugins/src/dsp/PipeModel.h).
4. Les signaux se regroupent par zone avant le rendu du son direct, des premières réflexions et de la réverbération tardive. Pour suivre cette étape, lire [`NativeZoneBus`](../python/native_monitor.py) pour le chemin natif Python (et [`ZoneBus.render`](../python/zone_audio.py) pour le moteur de référence) et [`Engine::renderInternal`](../sources/windows/VibeOrganPlugins/src/OrganEngineRender.cpp) avec [`RoomAcoustics.h`](../sources/windows/VibeOrganPlugins/src/dsp/RoomAcoustics.h) en C++.

Dans le plugin, `ProcessMidiMsg` met en file les événements MIDI. `ProcessBlock` les applique à leur position dans le bloc, en rendant les échantillons entre deux événements. Une touche de la console vise directement une division par l'intermédiaire du moteur. La préparation d'un instrument se fait avant sa publication au thread audio. Toute modification du callback doit préserver l'absence de lecture disque, d'allocation, de journalisation et de verrou bloquant dans ce chemin. [Intégration iPlug2](../sources/windows/VibeOrganPlugins/VibeOrgan.cpp) · [Interface du moteur](../sources/windows/VibeOrganPlugins/src/OrganEngine.h) · [Échange entre threads](../sources/windows/VibeOrganPlugins/src/RealtimeExchange.h)

### Où intervenir et quoi vérifier

| Changement | Points à vérifier dans le code | Régression ciblée |
|---|---|---|
| Format de l'instrument | `Organ.encode` et `Organ.decode` côté Python, `compileDocument` et [`OrganSchema.h`](../sources/windows/VibeOrganPlugins/src/OrganSchema.h) côté natif | [`test_organ_model.py`](../python/test_organ_model.py) et chargement d'un fichier existant dans les tests natifs |
| Étendues ou accouplements | `Organ.sounding_divisions` côté Python et `OrganEngineControls.cpp` côté natif | [`test_couplers.py`](../python/test_couplers.py) et [`console_test.cpp`](../sources/windows/VibeOrganPlugins/tests/console_test.cpp) |
| Modèles de tuyaux, filtres ou accord | DSP Python, `PipeModel.h` et [`CoefficientDesign.cpp`](../sources/windows/VibeOrganPlugins/src/CoefficientDesign.cpp) | [Comparaison des coefficients](../python/tests/compare_native_coefficients.py) et [test de l'accord natif](../sources/windows/VibeOrganPlugins/tests/tuning_engine_test.cpp) |
| Caractère des tuyaux (formant, vent, trémolo, chiff) | `pipeCharacter` dans [`OrganDocumentInternal.h`](../sources/windows/VibeOrganPlugins/src/OrganDocumentInternal.h), [`PipeCompiler.cpp`](../sources/windows/VibeOrganPlugins/src/PipeCompiler.cpp), `PipeModel.h` ; valeurs d'usine dans [`pipe_character.py`](../python/pipe_character.py) | CTest `voice_character_regression` et [`test_pipe_character.py`](../python/test_pipe_character.py) |
| Import, routage ou export MIDI | `midi_score.py` pour les événements et les affectations, `midi_render.py` pour le rendu | Depuis `python/`, lancer `python -m pytest -q tests/test_offline.py` |

La comparaison des coefficients couvre la préparation des paramètres et la réponse des filtres. Pour vérifier le comportement du rendu, utiliser aussi les régressions audio de l'implémentation concernée. [Préparation native des coefficients](NATIVE_COEFFICIENT_PORT.md)

## Exemples et validation

`examples/organs/` contient dix orgues d’exemple génériques (baroque d’Allemagne centrale et du Nord, classique, romantique, symphonique et néoclassique français, romantique allemand, italien, ibérique, romantique anglais ; [GENERIC_ORGANS.md](GENERIC_ORGANS.md)) et, dans le sous-dossier `compositions`, 8 modèles de composition. L’ancien catalogue de 50 orgues ne fait plus partie de VibeOrgan. L’harmonisation, les reprises de mixtures et les salles peuvent comporter des choix de simulation. Le réglage de référence des exemples est A440 en tempérament égal. Le diapason et le tempérament sont réglables dans les applications et ne sont pas des champs du document instrument.

Orgues d’exemple : [recherches, niveaux et attaques](GENERIC_ORGANS.md) · [compositions](../examples/README.md) · [génération](../python/generic_organs.py)

Depuis la racine, `python python/run_regression.py` lance les régressions Python et `python python/test_generic_organs.py` vérifie les dix orgues d’exemple. Pour le C++, le README principal décrit la configuration du cœur sans iPlug2 et la commande CTest. Une modification du format ou des modèles physiques concerne les deux implémentations. Le guide de maintenance détaille les unités, les contraintes du thread audio et les contrôles par couche.

[Guide de maintenance](MAINTENANCE.md) · [Configuration des tests natifs](../README.md#core-regression-without-iplug2)

## Archives

Les documents [Studio V31](README_STUDIO.md), [MIDI Offline V5](README_MIDI.md) et [audit d’intégration](AUDIT_INTEGRATION.md) décrivent les versions antérieures et leur fusion.
