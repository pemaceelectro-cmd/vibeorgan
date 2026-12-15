# Interface native compacte — VibeOrgan 0.0.1

Base : archive Division Pages. La révision précédente utilisait 1080 × 680 coordonnées logiques ; à l'échelle 100 %, elle dépassait un écran 800 × 600. Une réduction proportionnelle seule aurait diminué la taille des caractères et des zones cliquables.

## Disposition

- Taille de référence : 736 × 520 (marges théoriques à 100 % : 64 px horizontalement, 80 px verticalement sur 800 × 600, avant cadre et barres de l'hôte). Le redimensionnement proportionnel iPlug2 est conservé.
- Bandeau : nom, navigation, ouverture, Panic, nom complet de l'instrument et état audio, dans des rectangles disjoints.
- Claviers : manuels de 602 px de large, étiquettes à gauche, pédalier centré sous les manuels. Ordre indépendant du routage MIDI. Jusqu'à quatre divisions ; surbrillance et jeu à la souris conservés.
- Jeux : onglets par division au-dessus d'une grille 4 × 4, avec repère ON/OFF et compteur actif/total. Pagination locale si plus de 16 jeux. Libellés mesurés dans la police utilisée, tronqués sur une frontière UTF-8 lorsque nécessaire ; le survol affiche le nom dans le pied de page. Cache de libellés par commande, sans reconstruction sur chaque note MIDI.
- Autres pages : routage 4 × 4, accouplements 2 × 6, tremblants sur quatre lignes. Curseurs séparés du panneau et de la poignée de redimensionnement.
- Palette strictement achromatique conservée, aucun changement DSP ni format de données.

## Reproduction du test de disposition (sans SDK)

Depuis `sources/windows/VibeOrganPlugins/` :

```sh
c++ -std=c++17 -O2 -Wall -Wextra -pedantic tests/console_layout_test.cpp -o console_layout_test
./console_layout_test
c++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer tests/console_layout_test.cpp -o console_layout_sanitized
./console_layout_sanitized
```

Les deux exécutions ont réussi : 161 pages de jeux, 165 120 géométries de clavier, 520 configurations de divisions ; vérification des limites des panneaux, de la séparation des rectangles de contrôles, des étiquettes de clavier, des pages de réglages et de la poignée de redimensionnement. Aucun diagnostic sanitizer.

## Validation restant nécessaire

Le SDK iPlug2 et l'en-tête nlohmann/json ne sont pas présents localement. Pas de compilation ni exécution de la nouvelle interface native sous Windows, ni mesure réelle de la taille extérieure de la fenêtre dans un hôte. Les coordonnées logiques sont validées, mais la taille effective dépend du facteur DPI, des décorations, des barres de l'hôte et de l'espace de travail disponible. Tester à 800 × 600, échelle système 100 %, puis à DPI plus élevé ; vérifier l'ouverture, les onglets, les noms longs, les curseurs, le redimensionnement, le jeu MIDI et souris. Sur grand écran agrandir avec la poignée si l'hôte l'autorise. API de mesure de texte et survol vérifiée dans la documentation iPlug2 (https://iplug2.github.io/docs/class_i_graphics.html).
