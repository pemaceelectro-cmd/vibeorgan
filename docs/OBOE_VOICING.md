# Timbre du hautbois (décembre 2026)

La voix d'usine « Hautbois » sert au Hautbois, au Basson-Hautbois, à l'Oboe et à l'Orchestral Oboe
des orgues d'exemple. Son spectre donne maintenant tous les harmoniques, pairs compris. L'outil est
`python/oboe_voicing.py`. Il n'écrit que dans les correcteurs H2–H8 et `outputLevel` ; le moteur et
le format des fichiers ne changent pas.

## 1. Défaut corrigé

Partiels par rapport à H1 (dB) à C4, rendu natif sec de la voix romantique [mesuré] :

| | H2 | H3 | H4 | H5 | H6 | H7 | H8 |
|---|---|---|---|---|---|---|---|
| 0.7.4 | -15 | -1 | -10 | -5 | -20 | -26 | -39 |
| Maintenant | 0 | 4 | 0 | -3 | -8 | -13 | -19 |

Les harmoniques pairs étaient trop faibles : c'est le son creux d'un tuyau cylindrique bouché
(Cromorne, Clarinette). Le hautbois a un tuyau conique étroit à pavillon, qui donne toute la série.

## 2. Sources

- [Jeu de démonstration GrandOrgue](https://github.com/e9925248/grandorgue-demo) (enregistrements de
  Lars Palo ; analyse seulement, aucun son repris) : sur dix tuyaux de hautbois, de F#2 à G6, H2 est
  entre -4 et +8 dB. De F#3 à G4, H3 est entre -1 et +11 dB.
- [Pykett, The Tonal Structure of Organ Reeds](https://colinpykett.org.uk/reedpipetones.htm) : tuyaux
  coniques étroits, parfois à pavillon ; environ 9 harmoniques à F#3 pour un hautbois de récit de 1858,
  environ 18 pour un Orchestral Oboe.
- [Dictionnaire Orgue en France](https://www.orgue-en-france.org/wp-content/uploads/2017/02/Dictionnaire-OEF.pdf) :
  « tuyaux étroits, coniques à pavillon ».

Le profil est un choix éditorial guidé par ces mesures. Un seul orgue enregistré, un micro dans la
salle : la valeur d'un partiel n'est pas fiable à quelques dB près. Pierre a choisi ce timbre à
l'écoute (extrait B) le 22 décembre 2026.

## 3. Réglage

- `character_profiles.PROFILES['Hautbois']` donne H2 à H8 à C4 réel pour la voix de base :
  -1, 2, -1, -4, -8, -12, -16 dB. Les styles classique et romantique s'y ajoutent
  (`tonal_styles.py`).
- La loi des anches de `COMPASS_SPECTRUM.md` (1,55 kHz) s'applique ensuite le long du clavier.
- Niveau perçu de chaque note inchangé, à 0,01 dB près sur la voix de base (C1 à C8).
- Justesse et paramètres de l'anche inchangés : le correcteur est linéaire et placé après le tuyau.
- L'attaque dans le grave et le médium est un peu plus lente à l'oreille, car les harmoniques, qui
  s'établissent après le fondamental, comptent davantage (G2 : environ 200 ms au lieu de 170 pour
  atteindre 90 % du niveau, C4 : 100 au lieu de 70).

Limites : le correcteur H8 atteint sa borne (36 dB) sous C4 ; H8 y reste jusqu'à 3 dB sous la cible.
L'anche du modèle reste presque sinusoïdale ; l'enrichir est une piste non retenue ici.

## 4. Régénération

Depuis `python/`, avec la bibliothèque native :

```
python oboe_voicing.py
python export_presets.py
```

Les valeurs visées sont absolues : relancer l'outil redonne la même voix, à 0,001 dB près environ. Il
met à jour `compass_spectrum.json`, donc `compass_spectrum.py apply` et `revert` restent utilisables.
`export_presets.py` remet aussi à zéro les corrections de justesse (`reedOffset`) des Bombardes et
Posaunes des orgues d'exemple : pour cette modification, elles ont été reprises de la 0.7.4.
