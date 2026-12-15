# Navigation des jeux par division

La page Stops de la console native présente maintenant un onglet par division réellement déclarée dans l'instrument : Grand-Orgue, Positif (ou Choir), Récit, Pédale. Les onglets sont ordonnés pour la consultation sans modifier les indices du moteur ni le routage MIDI. Le premier onglet est sélectionné au chargement ; les jeux des autres divisions restent actifs. Tous les claviers restent visibles et jouables sur chaque onglet de jeux.

La classe `ui/DivisionStopPages.h` centralise le regroupement des indices de jeux et la navigation. Les commandes de chaque jeu capturent son indice d'origine. Une division de plus de 16 jeux dispose de sous-pages locales ; changer de division revient à la première sous-page. La palette monochrome est conservée. Les onglets indiquent les nombres de jeux actifs et disponibles.

Validation sous Linux : `g++ -std=c++17 -O2 -Wall -Wextra -Wpedantic sources/windows/VibeOrganPlugins/tests/console_layout_test.cpp -o console_layout_test && ./console_layout_test` : 520 configurations de divisions (0 à 64 jeux, une à quatre divisions, répartis ou concentrés), 161 configurations de pagination et 165120 géométries de clavier réussies. Les dix exemples ont été inspectés : aucun ne dépasse 16 jeux dans une seule division. Le test ne dépend pas d'iPlug2. La compilation et le rendu effectif du plugin iPlug2 ne sont pas vérifiés dans cet environnement.

Aucune modification DSP, MIDI, JSON ou Python.
