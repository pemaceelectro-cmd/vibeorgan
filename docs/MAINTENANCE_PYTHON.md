# Maintenance Python — révision après SofterChiff

Document historique. Pour le découpage actuel, voir [MAINTAINER_GUIDE.md](MAINTAINER_GUIDE.md).

Cette passe complète le guide `MAINTENANCE.md`. Les sources C++ et tous les 159 fichiers JSON de l'archive de départ sont inchangés octet pour octet. Le FDN commun, l'approximation rationnelle, les optimisations scalaires, l'accord et la réduction du chiff sont conservés.

## Organisation

- `vibeorgan_midi_offline.py` : CLI et façade publique du séquenceur. Les imports historiques de `MidiScore`, `OfflineEngine`, `Organ`, `render`, `export_wav`, `gui` restent utilisables.
- `midi_score.py` : lecture MIDI, tempo, événements, validation et sérialisation des projets. Les temps d'édition sont exprimés en ticks.
- `midi_render.py` : moteur hors ligne, calcul des segments entre événements, mixage et WAV PCM 24 bits. La fréquence reste 48 kHz, avec blocs MIDI de 1024 trames.
- `midi_editor_ui.py` : widgets du séquenceur ; `piano_roll.py` : édition des notes et automations. Aucun état de filtre ou de tuyau n'est stocké dans les widgets.
- `calibration_worker.py` : fonction de calibration indépendante de Tkinter. Le worker reçoit les paramètres, une copie de banque, une file de messages et un Event d'annulation. Le thread graphique applique le résultat.
- `audio_controller.py` : propriétaire du flux audio partagé par les trois éditeurs Studio.

## Conventions de maintenance

1. Une instruction par ligne. Éviter les suites `if`, `try` et `for` sur une ligne ainsi que les points-virgules de séparation.
2. Commenter les invariants, unités, raisons des choix DSP et propriété des états plutôt que la syntaxe évidente.
3. Garder les calculs numériques dans les modules DSP. Ne pas importer Tkinter dans les modules de synthèse.
4. Ne jamais accéder aux widgets depuis un callback PortAudio ou un worker. Publier des messages/instantanés et les consommer sur le thread principal.
5. Conserver les états des filtres, délais, enveloppes, et réverbérations entre blocs. Toute modification DSP nécessite des tests de continuité, d'accord et de performance.
6. Préserver les schémas JSON, sauf décision explicite et documentée de migration.

## Validation de cette passe

- 26 fichiers Python ont subi uniquement une expansion des instructions compactes, avec vérification d'identité de l'AST. `voice_editor.py` a aussi été remis en forme et modifié pour isoler le worker.
- Le séquenceur a été extrait en trois modules distincts, sans changement intentionnel des algorithmes ni du bloc de rendu.
- 13 tests pytest : conversion du tempo, démarrage de prévisualisation, projets, routage, anches accouplées, export WAV et annulation, calibration et messages du worker.
- Tests graphiques `gui_smoke.py` et `test_bridge.py` : réussis sous Xvfb 800×600. Le test de géométrie suppose cette résolution ; il échoue avec le grand écran virtuel par défaut.
- Aucune validation sur périphérique audio réel ni reproduction du plantage XCB de l'utilisateur. L'isolation du worker réduit le couplage aux objets Tk mais ne constitue pas un correctif confirmé du plantage.
- Aucun nouveau benchmark DSP ni build natif iPlug2. Les sources C++ n'ont pas changé.

Commandes depuis `python/` (Linux) :

```sh
export ORGAN_TEST_FILE='../examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json'
python -m pytest -q tests/test_preview_start.py tests/test_offline.py tests/test_calibration_worker.py
xvfb-run -a -s '-screen 0 800x600x24' python tests/gui_smoke.py
xvfb-run -a -s '-screen 0 800x600x24' python tests/test_bridge.py
```
