# Cordes plus brillantes et célestes (décembre 2026)

Ce document décrit l'harmonisation des jeux de cordes (Gambe 16/8/4, Salicional, Dulciana) et
l'accord des célestes. Le format des fichiers ne change pas : aucun champ nouveau, les valeurs
restent dans les bornes de `bank_io.CHARACTER_BOUNDS`. Le moteur C++ n'est pas modifié. Les
orgues produits ici s'ouvrent donc aussi avec les versions 0.6.x.

## 1. Diagnostic

Les gambes étaient trop sombres (`docs/jet_drive/07_GEOMETRY.md`, § 3.3). Mesure sur la voix
d'exemple `14 Gamba`, telle que livrée, en C4 (partiels en dB sous H1) :

| | H2 | H3 | H4 | H5 | H6 | H7 | H8 | H9 | H10 | H11 | H12 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| avant | -3 | -4 | -8 | -16 | -24 | -55 | -65 | -71 | -74 | -86 | -97 |
| après | -3 | -4 | -8 | -16 | -23 | -28 | -34 | -53 | -53 | -65 | -62 |

- Le jet brut était presque sinusoïdal : la perte non linéaire de la bouche (`mouth_loss`
  2,8 par défaut) limitait l'amplitude avant que le jet ne sature.
- Les correcteurs H2–H8 relevaient H2 à H6 jusqu'à 36 dB. Au-delà de H6, il ne restait rien :
  le profil de la famille (`character_profiles.py`) demande -19 dB à H7 et -24 dB à H8.

## 2. Caractère des cordes (`pipe_character._JET_STRING`)

- `mouth_loss` 0,3 : perte de bouche (vena contracta) réduite. Le frein harmonique des vraies
  cordes stabilise l'écoulement à la bouche étroite. Il n'est pas modélisé : cette valeur
  éditoriale en tient lieu [hypothèse].
- `jet_convection` 0,4 : convection plus lente, dans la plage mesurée 0,3–0,5.
- Effet sur le jet brut, sans correcteur, en C4 : H8 passe de -64 à -43 dB, H12 de -96 à -70 dB.
  Le régime est stable sur toutes les lignes, des notes MIDI 19 à 120, pour la Gambe et le
  Salicional : fondamental dominant, aucun sous-régime [mesuré].
- Essais écartés [mesuré] :
  - jet plus fin (`jet_height` 0,3 à 0,6) : régimes parasites (6ᵉ mode) dans la basse ;
  - `cut_up` 0,6 combiné à la convection 0,4 : accrochage sur H4 de C1 à C3 ;
  - `jet_growth` 0,8 à 1 : plus riche, mais l'attaque devient deux fois plus rapide, trop
    franche pour une gambe ;
  - filtre de pertes du résonateur ajusté sur H1 et H8 au lieu de H1 et H3 (modification du
    moteur) : +3 à +6 dB seulement sur H8–H12, et un régime parasite sur H6 en C1. Il n'a pas
    été retenu.

## 3. Correcteurs (`python/string_voicing.py`)

Pour chaque note des sources Gambe et Salicional de `factory_presets.json` :

1. Référence : la ligne livrée, avec le caractère stocké dans la source.
2. Brut : la même ligne sans correcteur, avec le nouveau caractère.
3. Cible : les partiels H2–H8 de la référence. À partir de H7, un partiel qui tombe plus vite
   que le profil de la famille est remonté au partiel précédent, plus le pas du profil
   (Gambe : -6 puis -5 dB ; Salicional : -6 puis -4 dB).
4. Correcteurs = cible - brut, bornés à ±36 dB. Deux passes corrigent l'erreur mesurée.
   `outputLevel` garde le niveau perçu de la référence.

Résultat : H2–H6 à moins de 0,1 dB de la référence (médiane). Les correcteurs maximaux passent
de 28 à 20 dB (médiane). Le niveau perçu et l'attaque sont conservés : Gambe C4, 127 ms au lieu
de 125 ms. La basse parle un peu plus lentement : Gambe C2, 689 ms au lieu de 627 ms ;
Salicional C2, 369 ms au lieu de 285 ms.

L'outil doit être lancé **avant** `pipe_character.py`, qui écrit le nouveau caractère dans les
sources. Une seconde exécution ne change les correcteurs que de 0,13 dB au plus.

## 4. Célestes (`python/celeste_tuning.py`)

Un désaccord fixe de +5 cents doublait le battement à chaque octave : 0,4 Hz en C3, 6 Hz en C7.
Les célestes réelles sont accordées note à note, avec un battement presque régulier entre 0,5
et 5 Hz, plus lent dans la basse
([Pykett](https://colinpykett.org.uk/undulating-stops-in-the-pipe-organ.htm)). Nouveau
battement :
- 2 Hz en C4 ;
- en dessous de C4, il suit (f / C4)^0,75 : 1,2 Hz en C3 ;
- au-dessus, il suit (f / C4)^0,25 : 2,8 Hz en C6.

L'Unda maris (`Unda:` dans les dispositions) est accordée **basse** et bat 0,6 fois moins
vite. Le Voix céleste, la Vox coelestis, la Vox angelica et le Fiffaro restent accordés hauts.

Le format garde un seul désaccord par tuyau et par section. Le rang céleste a donc une section
tous les trois demi-tons, de C3 à C8. Un désaccord s'applique à toute la section : le battement
y varie de 12 % au plus. Les valeurs vont de +15,4 cents en C3 à +1,6 cent en C8 (Unda maris :
-9,3 à -1,0 cent). `export_organs.model_stop` et le Salicional Celeste II de
`export_presets.py` utilisent ces sections.

## 5. Reproductibilité entre plateformes

`tonal_styles.styled_voice` arrondit maintenant les correcteurs des voix stylées à 0,001 dB (`round_styled`). La
résolution itérative différait sur les derniers bits entre Windows et Linux. La table de sonie
(`flue_loudness.json`) est indexée par les valeurs exactes : une voix stylée régénérée sous
Linux n'y était donc plus trouvée. `test_tonal_styles` et `test_generic_organs` passent
maintenant aussi sous Linux.
Un premier arrondi à 1e-6 dB ne suffisait pas sous Windows. Les niveaux (`outputLevel`) sont
identiques sur les deux plateformes et ne sont pas arrondis.

Conséquence : toutes les voix stylées changent de moins de 0,0005 dB, et leurs entrées de
`flue_loudness.json` ont été remesurées.

## 6. Commandes

Depuis `python/`, avec la bibliothèque native compilée :

```
python string_voicing.py --workers 4      # avant pipe_character.py
python pipe_character.py
python export_presets.py                  # voix, jeux, styles, orgues génériques (+ bonus/)
python revoice_flues.py table --workers 4
python export_presets.py
python pipe_character.py                  # doit annoncer 0 voix modifiée
python generic_organs.py fit-levels
python generic_organs.py
python generic_organs.py tune
python export_compositions.py             # lit bonus/organs
python run_regression.py
```

Ici, `bonus/` n'était pas disponible :
- les orgues du catalogue n'ont pas été régénérés ;
- dans les compositions 04, 06, 07 et 08, seule la voix Gambe du jeu « Viole de gambe 8 » a
  été remplacée par la nouvelle voix d'exemple. Le jeu a ensuite suivi la courbe de niveau.

`export_compositions.py` donnera le même résultat une fois `bonus/organs` régénéré.

## 7. Limites

- Le chemin Python de référence (`VIBEORGAN_NATIVE=0`, `flue_dsp.OrganJetDrive`) n'a pas de
  jet-drive. Il rend les cordes avec l'ancienne boucle et leurs correcteurs résiduels. Elles y
  sont plus sombres qu'avant, environ 4 dB plus faibles, et H5 tombe à -40 dB. L'édition
  autonome Python/Numba utilise ce chemin. `test_character.py` vérifie maintenant la signature
  des cordes sur le jet natif.
- Au-delà de H8, le spectre vient du modèle physique seul. Il reste une marche d'environ 15 dB
  entre H8 et H9 en C4.
- Le frein harmonique et la hauteur de bouche liée à sa largeur (`07_GEOMETRY.md`, § 6) ne
  sont toujours pas modélisés.
- Les valeurs sont éditoriales. Elles n'ont pas été comparées à des enregistrements de tuyaux
  réels, et elles n'ont pas été validées à l'écoute par un harmoniste.

## 8. Tests (18 décembre 2026, copie du commit 27565a4 compilée sous Linux, g++/Ninja)

- `python run_regression.py` : 26 suites réussies.
- `ctest --test-dir build/core` : 16/16.
- `generic_organs.py tune` : 4 010 tuyaux mesurés, 124 corrections, 0 échec, 0 tuyau hors plage.
- `generic_organs.py fit-levels` : jeux de cordes à moins de 0,3 dB de leur gain précédent.
- Non testés : plug-ins, VPO, Studio Native, Windows.
