# Spectre note par note, tuyaux à bouche et anches (décembre 2026)

Le timbre de chaque jeu évolue maintenant le long du clavier selon la taille de sa famille.
L'outil est `python/compass_spectrum.py`. Il n'écrit que dans les correcteurs H2–H8 et
`outputLevel` des sources (`factory_presets.json`, `mutation_extensions.json`). Le moteur et le
format des fichiers ne changent pas : les orgues s'ouvrent aussi avec les versions précédentes.

## 1. Avant

Partiels H2 à H8 (dB par rapport à H1), rendu natif sec des sources [mesuré] :

- Les tuyaux ouverts suivaient déjà une pente commune de 1,5 dB par octave
  (`FLUE_COMPASS_VOICING.md`), la même pour un principal, une flûte ou une gambe.
- Les tuyaux bouchés avaient presque le même spectre partout : H3 du Bourdon entre -11 et
  -16 dB de C1 à C7.
- Les anches aussi : H3 de la Trompette entre -1 et -5 dB, H5 du Cromorne entre -3 et -7 dB
  de C1 à C6.
- Toutes les tailles suivent la même loi (diamètre divisé par deux en 16 demi-tons) : le
  diamètre ne distinguait donc pas les familles le long du clavier.

## 2. Sources

**Enregistrements mesurés.** [Jeu de démonstration GrandOrgue](https://github.com/e9925248/grandorgue-demo)
(enregistrements de Lars Palo, GPLv2 ou CC BY-SA 2.5 SE ; aucun son n'est repris ici). Deux notes par
octave (F# et G), partiels lus sur la partie tenue, sans les notes qui sont des copies transposées
d'autres tuyaux. Pente des partiels par rapport à H1, en dB par octave de clavier, et pente de nos voix :

| Jeu | H2 | H3 | H4 | H5 | H6 | H7 | H8 |
|---|---|---|---|---|---|---|---|
| Trompette 8' enregistrée | -0,9 | -4,9 | -6,2 | -8,3 | -9,1 | -12,1 | -14,0 |
| Trompette, 0.7.3 | -0,5 | -0,8 | -0,9 | -1,2 | -1,0 | -3,3 | -3,0 |
| Trompette, maintenant | -2,3 | -4,1 | -5,4 | -6,7 | -7,2 | -10,1 | -10,5 |
| Hautbois 8' enregistré | -1,4 | -4,3 | -5,9 | -9,6 | -9,9 | -11,2 | -12,4 |
| Hautbois, maintenant | -2,3 | -4,2 | -5,7 | -5,7 | -12,8 | -8,8 | -16,3 |
| Gambe 8' enregistrée | -4,2 | -8,3 | -6,3 | -5,7 | -6,2 | -7,1 | -7,5 |
| Gambe, 0.7.3 | -2,0 | -3,1 | -3,0 | -1,7 | -6,8 | -6,8 | -6,8 |
| Gambe, maintenant | -2,5 | -3,9 | -4,0 | -2,9 | -8,1 | -8,2 | -8,3 |
| Flûte harmonique 8' enregistrée | -6,0 | -5,4 | -5,8 | -7,4 | -10,2 | -10,6 | -10,0 |
| Flûte ouverte, 0.7.3 | -3,0 | -3,7 | -6,0 | -2,3 | -7,8 | -3,1 | -8,9 |
| Flûte ouverte, maintenant | -3,7 | -5,0 | -7,6 | -4,2 | -9,9 | -5,4 | -11,3 |
| Montre 8' enregistrée | -4,6 | -1,1 | -3,4 | -5,8 | -5,3 | -6,3 | -8,4 |
| Principal, 0.7.3 et maintenant | -3,0 | -2,7 | -4,3 | -3,5 | -5,8 | -3,5 | -5,7 |
| Bourdon 8' enregistré | 1,7 | -0,2 | -1,4 | 0,0 | -4,1 | -7,3 | -3,2 |
| Bourdon, 0.7.3 et maintenant | 1,5 | -1,0 | 2,7 | -1,1 | 1,2 | 0,0 | -1,1 |

Un seul orgue, un micro dans la salle et deux tuyaux par octave : l'écart entre deux tuyaux voisins
dépasse souvent 5 dB. Seule la pente d'ensemble est fiable, pas la valeur d'une note.

**Spectres publiés.**
- [Hergert et Höper, Envelope Functions for Sound Spectra of Pipe Organ Ranks](https://doi.org/10.1121/2.0001673)
  (35 jeux, une note toutes les quatre) : l'article ne donne les valeurs complètes que pour une
  trompette 8'-4' (tableau 6). Pentes calculées de C2 à C6 : H3 -1,4, H4 -4,3, H6 -8,1, H8 -10,5 dB par octave.
- [Hergert et Haverkamp, Forum Acusticum 2023](https://dael.euracoustics.org/confs/fa2023/data/articles/000327.pdf) :
  vers l'aigu, la pente spectrale évolue en sens opposé pour les flûtes bouchées et pour les
  flûtes ouvertes et principaux.
- [Pykett, The Tonal Structure of Organ Reeds](https://www.colinpykett.org.uk/reedpipetones.htm) :
  au moins 75 partiels sur un trombone de 16' à C2, environ 11 sur une trompette à 370 Hz.
- [Pykett, Pipe Scales and Harmonic Spectra](https://colinpykett.org.uk/effect-of-organ-pipe-scale-on-harmonic-spectra.htm) :
  un tuyau large pour sa longueur émet moins de partiels.

**Tailles publiées**, en demi-tons par rapport à la taille normale, 0 à C4 :

| Jeu | C2 | C3 | C5 | C6 | C7 |
|---|---|---|---|---|---|
| [Pasi](https://www.pasiorgans.com/pdfs/flue.pdf), Praestant 8' | 2,3 | 1,7 | 0,9 | 0,5 | -4,9 |
| Pasi, Salicional 8' | -0,3 | -1,1 | 0,4 | -0,3 | -0,1 |
| Pasi, Gamba 8' | -1,6 | -1,0 | 1,7 | 2,2 | 1,3 |
| Pasi, Rohrflöte 8' | -3,9 | -2,8 | 2,0 | 4,6 | 9,2 |
| Pasi, Gedeckt 8' | -4,8 | -2,3 | 1,7 | 2,8 | 8,2 |
| [Janke](https://www.orgel-info.de/Mensuren.pdf), Rohrflöte 4' | | -4,1 | 2,0 | 4,6 | 9,0 |

[Pykett, Gottfried Silbermann's Fluework](https://colinpykett.org.uk/silfluewk.htm) : principal environ
1,5 demi-ton plus large que la taille normale au premier C.

## 3. Loi

Le changement est nul à C4 réel, où chaque voix garde son timbre. Il dépend de la hauteur
réelle, pas de la touche : un 4' et un 8' de même famille restent cohérents. Il est limité à
18 dB par partiel.

**Tuyaux ouverts.** Un demi-ton de largeur en plus retire 0,375 · log2(k) dB au partiel k. Ce chiffre
vient de la pente existante : 1,5 dB par octave pour les 4 demi-tons que la taille normale
gagne sur la longueur. Écart de taille par famille, en demi-tons (`SCALES`) :

| Famille | C1 | C2 | C3 | C4 | C5 | C6 | C7 |
|---|---|---|---|---|---|---|---|
| Principaux | 1,5 | 1,5 | 0 | 0 | 0 | 0 | 0 |
| Flûtes ouvertes, nasards, tierces | -4 | -4 | -2,5 | 0 | 2 | 4,5 | 6 |
| Cordes | -3 | -3 | -1,5 | 0 | 1,5 | 3 | 3,5 |

- Principaux : dans l'aigu, les tailles publiées se contredisent ; il reste à la taille normale.
- Flûtes : tailles des Rohrflöten, confirmées par le sens de la flûte enregistrée.
- Cordes : compromis entre les tailles (0 à 0,8 demi-ton par octave) et l'enregistrement, qui
  tombe comme s'il y en avait 2,7.

**Tuyaux bouchés.** Pas de changement. Les tailles prévoient un aigu plus pauvre, mais le Bourdon
enregistré garde sa douzième (H3) entre -10 et -23 dB de F#2 à G7, sans pente (sauf F#4 et G4, plus faibles), et les voix 0.7.3 font déjà cela.

**Anches** (`REED_CUTOFF`). Passe-bas du deuxième ordre à fréquence fixe, 1,55 kHz pour toutes les
familles. L'ajustement donne 1,56 kHz sur la trompette (moyenne des deux sources) et 1,50 kHz sur le
hautbois, sans montée supplémentaire dans le grave. Aucune mesure trouvée pour le Cromorne, le Basson
et la Clarinette : ils suivent la même loi.

H9–H16 des anches suivent la moyenne de H7 et H8, comme avant (`REED_LEVELS.md`).

La Voix humaine n'est pas modifiée : son formant change déjà son spectre d'une note à l'autre.

La première version de cette loi (même jour, jamais publiée) assombrissait l'aigu des bourdons,
éclaircissait celui des cordes et fermait les anches environ deux fois trop peu.

## 4. Effet

Changement demandé (dB par rapport à H1) :

| Voix | C2 : H3 / H5 / H8 | C6 : H3 / H5 / H8 |
|---|---|---|
| Principal | -0,9 / -1,3 / -1,7 | 0 / 0 / 0 |
| Flûte ouverte | +2,4 / +3,5 / +4,5 | -2,7 / -3,9 / -5,1 |
| Gambe | +1,8 / +2,6 / +3,4 | -1,8 / -2,6 / -3,4 |
| Bourdon | 0 | 0 |
| Trompette, Cromorne | +1,6 / +4,1 / +7,9 | -9,2 / -14,2 / -17,6 |

`outputLevel` garde le niveau perçu de chaque note. Le correcteur est linéaire et placé après le
tuyau : la justesse et l'attaque du modèle ne dépendent pas de lui.

## 5. Régénération

Depuis `python/`, avec la bibliothèque native :

```
python compass_spectrum.py apply
python export_presets.py && python export_compositions.py
python revoice_flues.py table
python export_presets.py && python export_compositions.py
python generic_organs.py tune
```

`python compass_spectrum.py revert` remet les sources d'origine ; il faut ensuite régénérer.
`apply` repart des originaux gardés dans `compass_spectrum.json`. Lancer `revert` **avant**
`jet_drive_trims.py fit`, `string_voicing.py` ou tout autre outil qui relit les sources, puis `apply` :
sinon le changement serait compté deux fois.

Pour cette livraison, les pièces (`acoustics`) et les corrections de justesse des anches
(`reedOffset`) des orgues d'exemple ont été reprises de la 0.7.3 au lieu d'être recalculées.

## 6. Vérifications

- `generic_organs.py tune` : 4010 tuyaux contrôlés, aucune correction de justesse, aucun échec
  (`docs/GENERIC_TUNING.json`).
- Niveau des anches : une nouvelle mesure de `reed_levels.py` sur les dix orgues bouge de 1 dB au plus
  par rapport à la même mesure sur la 0.7.3. `reed_levels.json` n'a donc pas été refait.
- `generic_organs.py fit-levels` n'a pas été relancé : `outputLevel` garde déjà le niveau perçu.
- La génération des exemples ne dépend plus des derniers bits des valeurs, qui changent d'une machine à
  l'autre : `voice_key` (`flue_level_curve.py`) les arrondit à 12 chiffres significatifs. Les niveaux de
  `flue_loudness.json` sont inchangés, et l'effet est inaudible. Régénération vérifiée sous Windows.
- Le résultat n'a pas été validé à l'écoute.
