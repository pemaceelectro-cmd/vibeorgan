# Ordre physique des claviers

VibeOrgan 0.0.1 — correction de l'interface native (CLAP, VST3, standalone).

## Conventions

Les manuels sont numérotés depuis le bas, le pédalier restant sous eux.
Deux conventions françaises coexistent, sans être universelles :

- Romantique (par défaut), de haut en bas : Récit, Positif, Grand-Orgue, Pédale.
- Classique : Récit, Grand-Orgue, Positif de dos, Pédale.
- Choir britannique : Swell, Great, Choir, Pedal, de haut en bas.

Les divisions absentes sont omises. Les divisions personnalisées restent au-dessus
 des manuels usuels. Les onglets de jeux gardent un ordre de consultation distinct :
Grand-Orgue, Positif/Choir, Récit, autres divisions, Pédale.

Sur la page Stops, lorsque great et positive coexistent, le bouton en pied de
page « Order: Romantic » / « Order: Classical » permet de permuter les manuels.
Cette préférence est locale à la vue ; elle n'est pas enregistrée dans le JSON,
ni inférée à partir du nom de l'instrument. Choisir Classical notamment pour
l'exemple Ahrend à positif dorsal. Les exemples sont des approximations des
instruments réels, pas des reproductions certifiées de toutes leurs consoles.

## Sources consultées

- Tables de registrations françaises : https://www.france-orgue.fr/guide/pdf/tables_de_registrations.pdf
- Catalogue Cavaillé-Coll : https://www.stsulpice.com/CCdatabase/ccorg28.php
- Association des amis de l'orgue de la Rédemption (Merklin) : https://www.aaor.fr/lorgue-joseph-merklin/
- Inventaire de l'orgue Ahrend de Lyon (positif dorsal) : https://inventaire-des-orgues.fr/detail/orgue-lyon-primatiale-saint-jean-baptiste-fr-69123-lyonn-stjbap1-4/
- Spécifications de l'orgue de Chester : https://www.stwerburghchester.co.uk/about-st-werburghs/parish-music/technical-specifications/

## Implémentation

`ConsoleDivisions.h` dissocie l'ordre physique et l'ordre des onglets.
Seuls les indices de présentation sont triés : le routage MIDI, les indices des
jeux, les accouplements, les étendues et les positions acoustiques sont conservés.
Le changement de convention libère la touche virtuelle éventuellement tenue et
reconstruit la géométrie, sans interrompre les notes MIDI externes.
`ConsoleLayout.h` réserve un rectangle pour le sélecteur (736 × 520).
Le Studio Python présente un seul clavier de prévisualisation avec sélection de
la division : il n'a pas d'empilement de manuels à corriger.

## Validation

Compilation indépendante d'iPlug2 :
`c++ -std=c++17 -O2 -Wall -Wextra -Wpedantic sources/windows/VibeOrganPlugins/tests/console_layout_test.cpp -o console_layout_test`
Puis `./console_layout_test`.
Les 64 combinaisons/ordres de déclaration sont testées dans les deux conventions,
ainsi que le Choir, le routage des touches, les 161 pages, les 165120 géométries
et les 520 configurations de division. Aucun SDK iPlug2 disponible : rendu et
compilation de la vue native à confirmer sous Windows. Aucun changement DSP,
Python ou JSON.
