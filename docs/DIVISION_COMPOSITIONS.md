# Compositions de claviers indépendantes

VibeOrgan 0.0.1 — à partir de Compact UI.

## Utilisation
Dans Studio, espace Instrument, choisir **Divisions / acoustics…**, onglet
**Source zones & listener**. Sélectionner la composition puis **Set divisions…**
et **Apply layout**. Le Grand-Orgue peut être seul ou associé à n'importe quel
sous-ensemble de Récit, Positif et Pédale. Les paires de sources conservées ne
changent pas de coordonnées ni de gain. Les nouvelles paires emploient les
positions de caisse standard. Les divisions personnalisées restent possibles
avec Add pair. Retirer une division exige de retirer ou réaffecter ses jeux
avant de valider ; aucun jeu n'est supprimé automatiquement.

Dans le plugin, ouvrir un fichier .organ.json : les onglets, claviers et
accouplements sont déterminés par les divisions présentes. Aucun pédalier
n'est affiché s'il n'existe pas. L'ordre graphique est indépendant des indices
MIDI. Voir `CONSOLE_MANUAL_ORDER.md` pour le choix classique/romantique.
Les affectations par défaut natives : great, autres manuels par identifiant,
puis pedal ; canaux restants muets. Le routage reste modifiable dans Routing.

Huit démonstrations dans examples/organs/compositions, générées avec
python/export_compositions.py. Elles reprennent deux jeux par division de
l'exemple de Sézanne, avec un jeu actif par division. Ce ne sont pas des
reconstitutions historiques. Elles reprennent la salle de l'exemple source ;
python/update_example_rooms.py règle ensuite leur gain tardif sur la cible
C80 de cette salle, car leurs boîtiers diffèrent. Les dix exemples historiques
restent inchangés.

## Architecture
- python/organ_layout.py : compositions et création des paires C/C#.
- python/organ_editor.py : choix de la composition dans Tkinter.
- sources/windows/VibeOrganPlugins/ui/ConsoleDivisions.h : classement visuel des divisions et identification
  du pédalier ; partagé avec DivisionStopPages.h et ConsolePanel.cpp.
- Le modèle persistant version 6 et les algorithmes DSP restent inchangés.

## Validation
- python/test_compositions.py : 8 compositions, 20 prévisualisations audio
  indépendantes, validation des zones, étendues, accouplements, JSON.
- sources/windows/VibeOrganPlugins/tests/console_layout_test.cpp : 64 combinaisons/ordres de déclaration,
  161 pages, 165120 géométries de clavier, 520 cas de division.
- python/test_instrument_placement.py --gui : 10 orgues existants, 62 trajets
  acoustiques, test Tkinter sous Xvfb.
- Test Tkinter des huit choix et validation de GO + Positif sans pédalier.
- Suppression d'une division contenant des jeux : rejet sans mutation du modèle.
- Le SDK iPlug2 et nlohmann/json sont absents de l'environnement de test :
  compilation complète du chargeur JSON et de l'interface native non effectuée.
