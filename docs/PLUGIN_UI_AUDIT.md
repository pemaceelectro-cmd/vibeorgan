# Audit et refonte de l'interface native — VibeOrgan 0.0.1

Base : `VibeOrgan_0.0.1_Maintainable_Python.zip`.
Périmètre : interface iPlug2 commune à VST3, CLAP et standalone. Les DSP, les
éditeurs Python, les banques et les exemples JSON ne sont pas modifiés.

## Constats et corrections

| Constat dans la version de départ | Correction |
|---|---|
| Palette bleue, verte et bois ; curseurs utilisant DEFAULT_STYLE | Palette achromatique unique appliquée à tous les contrôles vectoriels, y compris le redimensionneur |
| Console centrale étroite (368 pixels), textes des jeux tronqués à 14 octets | Console de 584 pixels, colonnes de 224 pixels, troncature UTF-8 à 23 octets |
| Pagination aux bornes encore cliquable | Boutons sans action aux bornes, indication de page et compteur de jeux actifs |
| Direction des accouplements ambiguë | Libellé explicite : clavier source joue division destination (convention Engine::coupled) |
| Petits boutons de tremblant, cartes non interactives traitées comme actions vides | Commandes agrandies, cartes d'information sans action |
| Géométrie des claviers et objets de commande reconstruits à chaque redessin | Géométrie mise en cache par instrument ; actions reconstruites seulement en cas de changement de modèle, page ou commande |
| Lecture atomique répétée pour chaque touche | Deux masques de 64 bits lus par division et un état souris par redessin |
| Panneau principal couvrant également les curseurs | Fond de fenêtre séparé et panneau limité à une région distincte |
| Indicateur d'état audio non invalidé lors de certains changements de fréquence | Invalidation sur changements de fréquence hôte et moteur |
| Interactions souris : bouton droit non filtré | Seul le bouton gauche déclenche une commande ; relâchement avant ouverture de fichier |

Le chevauchement jeux/pagination soupçonné au premier examen n'a pas été confirmé
par les coordonnées de la version de départ (dernière ligne à y=438, pagination
à y=450). La nouvelle disposition conserve une marge et fait l'objet de tests
explicites de non-chevauchement.

## Architecture et maintenance

- `VibeOrganPlugins/ui/ConsoleTheme.h` : palette achromatique et style des curseurs. Les trois
  composantes RVB sont toujours égales. Les fenêtres système, les menus natifs
  et le cadre de l'hôte restent sous le contrôle du système et du DAW.
- `VibeOrganPlugins/ui/ConsoleLayout.h` : géométrie logique 1080 × 680, indépendante du SDK.
- `VibeOrganPlugins/ui/KeyboardLayout.h` : géométrie et détection des notes (inchangées).
- `VibeOrganPlugins/ui/ConsolePanel.cpp` : dessin, cache de géométrie, actions graphiques et
  transmission des commandes à `ConsoleControls`.
- `VibeOrganPlugins/VibeOrgan.cpp` : assemblage de la vue et des deux curseurs automatiques.

Les touches blanches pressées deviennent gris moyen, les noires gris clair.
Une marque contrastée complète le changement de luminosité. L'indicateur
repose sur les mêmes masques MIDI et l'état souris que la version précédente.
Les changements d'instrument et de page libèrent la note souris. Le traitement
MIDI polyphonique, les paramètres d'automation Wet/Gain et la fréquence de
rafraîchissement de 60 FPS sont conservés.

## Validation effectuée

Compilation autonome C++17 de `tests/console_layout_test.cpp` avec GCC, puis
exécution normale et sous AddressSanitizer/UndefinedBehaviorSanitizer :

```
OK: 161 stop pages, 165120 keyboard layouts; all settings and slider bounds valid
```

Les cas couvrent 0 à 64 jeux, une à quatre divisions, avec ou sans pédalier,
toutes les étendues MIDI contiguës, les 16 canaux, les 12 accouplements maximum,
les quatre lignes de tremblant, l'en-tête et les curseurs. Les touches noires
ont la priorité lors des tests de clic. Ce test n'utilise pas iPlug2.

Les méthodes IVStyle utilisées sont documentées dans l'API iPlug2 :
https://iplug2.github.io/docs/struct_i_v_style.html . La documentation du fond
et du redimensionneur est disponible dans la référence IGraphics :
https://iplug2.github.io/docs/class_i_graphics.html .

## Limites / recette à effectuer dans un hôte

Le SDK iPlug2 n'est pas installé dans cet environnement et le téléchargement
réseau a échoué. Les cibles natives ne sont donc pas compilées ni ouvertes ici.
Les tests de géométrie ne valident pas la rasterisation des polices, le routage
réel des événements de souris par iPlug2, la capture en dehors de la fenêtre,
ni les performances de rafraîchissement. Aucun gain CPU n'est chiffré.

À vérifier après compilation Release : ouvrir Harlton puis un orgue à quatre
divisions, parcourir toutes les pages de jeux, tenir un accord MIDI, jouer à la
souris et glisser hors d'une touche, actionner Panic, déplacer les deux curseurs,
changer les accouplements et tremblants, redimensionner la fenêtre, fermer et
rouvrir le plugin. Vérifier également l'automation Wet/Gain depuis le DAW.
