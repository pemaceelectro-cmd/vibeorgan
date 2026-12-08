# Validation de la révision maintenable

Base : `VibeOrgan_0.0.1_ScalarOptimized.zip`. Version de projet inchangée : 0.0.1.

## Modifications et contrôles statiques

- 35 sources/en-têtes C++ examinés par le formateur LLVM via clangd 17 ; 34 fichiers C++ modifiés ou créés (dont sept nouveaux en-têtes DSP privés).
- 14 fichiers Python modifiés par commentaires et développement de suites compactes. L'AST sans attributs de position est identique à la base pour **tous** les fichiers Python du projet.
- Tous les fichiers du répertoire `examples/` et tous les JSON de `python/` ont été comparés octet par octet à la base : aucune modification.
- Nouvelle configuration de style `.clang-format` et `.editorconfig`. Les sources C++ sont en UTF-8 ; le drapeau MSVC `/utf-8` a été ajouté au cœur et au test d'échange concerné.
- L'API `Engine`, les identifiants des plugins, les formats JSON, les coefficients, les options de calcul et les facteurs de suréchantillonnage sont conservés.

## Comparaison audio native

Deux binaires GCC C++17 `-O3` ont été compilés depuis l'archive de départ et la révision, en utilisant le même programme `VibeOrganPlugins/tests/render_comparison.cpp`. Le programme génère 600 blocs de 257 trames stéréo float32 avec jeux actifs, notes dans plusieurs divisions, tremblants, relâchements, redéclenchement et modification du wet.

La banque de test finale a été préparée par `python/tests/reference_compile_organ.py` à partir de l'exemple courant `02 Le Havre - Sacre Coeur.organ.json` (1 056 tuyaux préparés). Les deux sorties de 1 233 600 octets, soit **154 200 trames / 308 400 échantillons scalaires**, sont strictement identiques (`cmp`).

SHA-256 commun : `2bdab3299b1076ddbbafe7cf8b7a5e0cf44cab043133504dc8c76a7f0a75b585`.

Une comparaison séparée avec une banque native de référence historique a également produit des sorties identiques. Ce résultat porte sur ces séquences, pas sur l'intégralité des instruments et des cas de jeu possibles.

## Tests exécutés

| Test | Résultat |
| --- | --- |
| Compilation C++ du moteur (-Wall -Wextra -Wpedantic) | Réussie |
| Compilation séparée de CoefficientDesign.cpp | Réussie |
| Comparaison audio avant/après | Identité bit à bit |
| Invariance aux découpages de blocs à 44,1 / 48 / 88,2 / 96 / 176,4 / 192 kHz | 6/6 |
| Géométrie des claviers (étendues et types) | 16 512 configurations |
| Surbrillance, coexistence MIDI/souris, routage, notes répétées, Panic | Réussi |
| Échange concurrent (100 000 publications et compte de destructions) | Réussi |
| Tanh C++ : erreur absolue maximale sur grille | 3,38175e-8 |
| Tanh Python (pytest) | 1 test réussi |
| FDN Python : superposition, continuité, extinction | Réussi |
| Désaccordage Python : mesure effective et validation | Réussi |
| Rendu hors ligne à 80 tuyaux, 1 vs 4 workers | Identité bit à bit |

Les tests C++ du DSP ont utilisé une banque native préparée par l'outil de référence, non le parseur JSON C++.

## Limites

- Aucun nouveau benchmark de performances comparatif exhaustif : cette révision est destinée à la lisibilité et à la préservation des algorithmes. Une identité sonore n'est pas une preuve d'identité du temps de calcul.
- Le véritable en-tête nlohmann/json et le SDK iPlug2 ne sont pas installés dans l'environnement de test. La compilation de `OrganDocument.cpp`, les cibles CLAP/VST3/APP, l'interface graphique et l'intégration Windows/MSVC restent à valider.
- Les tests présentés ne constituent pas une validation complète de tous les presets, de tous les périphériques MIDI ou de tous les hôtes.
- La refactorisation est ciblée : les gros modules d'édition et du séquenceur Python n'ont pas été réécrits intégralement. Les commentaires historiques restent utiles, et les noms courts des variables mathématiques restent dans les noyaux lorsqu'ils suivent les équations.
