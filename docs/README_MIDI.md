# Organ MIDI Offline V5

Français · [English](README_MIDI.en.md)

Python 3.10+ avec Tkinter. Décompresser le dossier complet, puis :

    python -m pip install -r requirements.txt
    python organ_midi_offline.py

Tous les modules DSP restent externes. Le format organ version 6 et le format MIDI project version 2 restent inchangés. Le cache Numba est reconstruit localement ; ne pas déplacer les fichiers Python séparément.

## Correctifs
- Import MIDI avant orgue : le routage est initialisé quand les deux documents existent. Un nouveau MIDI ne réutilise pas les affectations du précédent. Un nouvel orgue réinitialise les affectations et demande confirmation avant suppression des anciennes automatisations.
- Rendu sans mutation de l'orgue source. Validation des références de jeux, divisions, accouplements, tempo, pression et routage au chargement/rendu/sauvegarde.
- Carte de tempo indexée, recherche dichotomique ; ajout d'événements tardifs de signature rythmique et autres messages à la durée.
- Pression du tremblant calculée par échantillon via Numba, phase indépendante des frontières de blocs, évolution analytique lorsque désactivé. Les tuyaux gardent leur pression nominale. Le modèle reste une modulation du paramètre de pression, pas un modèle du réseau pneumatique.
- Wet/dry initialisé avant les premiers échantillons, sans rampe depuis le réglage de l'orgue.
- Quantification et empaquetage PCM24 via Numba ; spool Float64. Annulation atomique de l'export, diagnostics de préécoute silencieuse et de position hors durée. CC121 réinitialise la pédale de sustain.
- Interface : sélection de piste rafraîchie, validation du curseur, tempo courant proposé, colonnes réduites et aide compacte.

## Tests
`python -m unittest discover -s tests -p test_offline.py -v`

Les tests audio utilisent `examples/organs/02 French Symphonic - 1880 - Three manuals.organ.json` ; définir la variable d'environnement ORGAN_TEST_FILE pour tester un autre orgue qui a une Montre 8 au Grand-Orgue et un Basson-Hautbois 8 au Récit. Le test GUI est un script séparé (voir son en-tête). Résultats réels dans TEST_RESULTS.txt.

## Limites
Rendu séquentiel des tuyaux. Le gain de performance global V4/V5 n'a pas été mesuré. Les préécoutes tardives recalculent l'historique pour préserver les états des tuyaux et de VibeVerb. Le spool Float64 consomme 768 000 octets/s. Le premier lancement compile les kernels. Les contrôleurs MIDI autres que CC64, CC120, CC121, CC123 sont conservés mais non interprétés ; CC120/123 relâchent les tuyaux sans coupure instantanée, et leur sémantique MIDI n'est pas intégralement reproduite. La vélocité ne module pas le vent. La limite de fréquence à 20 Hz est inchangée (32 pieds graves exclus). Pas de validation exhaustive de l'interface ou de la sortie audio Windows. Les touches de piano ne sont pas fixes pendant le défilement. Les accouplements restent directs, sans cascade.

### Preview alignment
`Preview from (s)` is a lower bound in playback seconds (after tempo scaling).
Preview 10 s starts at the next routed MIDI note-on, ignoring muted routes and
notes outside the MIDI range after transposition. Held notes alone do not count
as new attacks. Earlier DSP events are still rendered to preserve held notes,
automation and reverberation. No next attack produces an explicit error.
This does not guarantee that the selected registration produces audible pipes.
Full WAV export is unchanged.
