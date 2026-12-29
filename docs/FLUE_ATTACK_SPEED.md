# Vitesse d'attaque des tuyaux à bouche

Les tuyaux à bouche parlent aussi vite que des tuyaux enregistrés note par note, surtout dans les
graves. La 0.7.6 les avait ralentis d'un même nombre de périodes sur tout le clavier : les graves
étaient alors deux à quatre fois trop lents. Un réglage du moteur, `jet_growth_slope`, accélère
maintenant le grave. La note tenue garde son timbre et son niveau.

## 1. Mesures

### Enregistrements

- **Heers**, Sint-Martinus : Montre, Burdon, Gambe et Salicional de 8 pieds,
  [Zenodo 22707773](https://zenodo.org/records/22707773).
- **Ilmenau**, St. Jakobus : Principal 16 et Doppelflöte 8,
  [Zenodo 19497225](https://zenodo.org/records/19497225).
- Jeu de démonstration de GrandOrgue (un orgue).

Les deux jeux de Zenodo (projet MusicSphere, CC BY-NC-SA 4.0) tiennent chaque touche 4 s à des moments
connus. Aucun de ces sons n'est dans le dépôt.

### Temps entre l'appui et le plein niveau (ms, total H1–H12 à 1 dB du niveau tenu)

| Voix, 8 pieds | do2 | do3 | do4 | do5 |
|---|---|---|---|---|
| Principaux enregistrés | 260 | 220 | 130 | |
| Principal classique 0.7.6 | 501 | 219 | 98 | 45 |
| **Principal classique** | **264** | **143** | **80** | **37** |
| Principal romantique 0.7.6 | 634 | 290 | 136 | 62 |
| **Principal romantique** | **356** | **199** | **116** | **53** |
| Bourdons enregistrés | 140 | 125 | 80 | |
| Bourdon classique 0.7.6 | 360 | 174 | 91 | 45 |
| **Bourdon classique** | **157** | **112** | **76** | **38** |
| Gambes enregistrées | 195 | 90 | 75 | |
| Gambe classique 0.7.6 | 735 | 367 | 149 | 55 |
| **Gambe classique** | **186** | **135** | **76** | **38** |
| Gambe romantique 0.7.6 | 871 | 491 | 199 | 85 |
| **Gambe romantique** | **412** | **217** | **117** | **57** |

Les valeurs enregistrées sont des ordres de grandeur : médianes ou moyennes de un à trois orgues,
salle comprise, retard de la mécanique retiré (30 ms à Heers, davantage à Ilmenau). Deux tuyaux
voisins diffèrent souvent du simple au double. Le do2 de la gambe vient d'un seul orgue. La Doppelflöte
d'Ilmenau, en bois, est bien plus lente que les bourdons (plus de 400 ms à do2). Les voix sont mesurées
sans acoustique.

La fondamentale arrive à 6 dB de son niveau en 10 périodes à do2 et 11 à do4 pour le principal
classique (15 et 14 en 0.7.6), en 6 et 8 pour le bourdon classique (11 et 10), en 6 et 11 pour la
gambe classique (20 et 20).

## 2. Moteur : `jet_growth_slope`

La vitesse dépend surtout de `jet_growth`, la croissance des ondes du jet entre la lumière et la
lèvre. L'ouverture du vent (`windAttack`, `foot_pressure_rise`) la change peu. Une seule valeur
pour toute la voix donne le même nombre de périodes partout, donc des graves lents. Sous le do4 :

```
croissance = min(1, jet_growth × (261,6 Hz / f)^jet_growth_slope)
```

À partir du do4, rien ne change. Le champ va de 0 à 1 et vaut 0 par défaut : les fichiers plus anciens
donnent exactement le même son. C'est le dernier champ du schéma (29 au total). **La 0.7.6 et les
versions antérieures refusent les fichiers qui le contiennent.** Code : `jetDrive` dans
`PipeCompiler.cpp` (Windows et Linux), `prepare` dans `python/jet_drive.py`.

## 3. Réglages (`python/pipe_character.py`, `JET_SPEECH`)

| Famille | `jet_growth` (0.7.6 → maintenant) | `jet_growth_slope` | Autres champs |
|---|---|---|---|
| Principaux, octaves, mixtures | 0,33 → 0,38 | 0,18 | `mouth_loss` 1,2 |
| Quinte 2 2/3, 5 1/3 et 10 2/3 | 0,33 → 0,38 | 0 | `mouth_loss` 1,2 |
| Principal de basse | 0,4 → 0,42 | 0,05 | `mouth_loss` 1,2 |
| Flûte ouverte, flûte harmonique (basse) | 0,3 → 0,38 | 0,3 | `mouth_loss` 1,2 |
| Flûte harmonique octaviante | 0,36 → 0,4 | 0 | `mouth_loss` 1,6 |
| Flûte 4, Piccolo, Nazard, Tierce, Larigot | 0,4 | 0,25 | `mouth_loss` 1,6 |
| Bourdon, Gedackt, Rohrflûte | 0,15 → 0,2 | 0,5 | `labium_offset` 0,3 ; `mouth_loss` 1,8 |
| Soubasse, Quintadena | 0,2 → 0,25 | 0,35 | `labium_offset` 0,2 ; `mouth_loss` 1,5 |
| Gambe, Salicional, Dulciana | 0,25 → 0,5 | 0,45 | `cut_up` 0,37 ; `mouth_loss` 0,5 |

- `mouth_loss` règle les partiels élevés sans changer la vitesse. Il est choisi pour que H9–H12
  restent proches de la 0.7.6 vers le do4. Une seule valeur sert à tout le clavier : au do2, ces
  partiels montent d'une dizaine de dB, le grave est donc un peu plus clair.
- **Principaux graves** : quand la croissance dépasse environ 0,5, les plus graves des voix romantiques
  perdent leur fondamentale sur certaines attaques si le vent baisse de 10 %. Leur pente est donc
  faible, et le Principal de basse reste le plus lent (585 ms à do2, soit do1 en hauteur réelle).
- Bouche basse des cordes : à 0,35, une gambe romantique passait à l'octave quand le vent montait de 10 %.
- Petites flûtes : les plus aigus deviennent muets avec un jet plus lent.

## 4. Compensation (`python/attack_speed.py`)

Pour chaque note des sources, l'outil mesure H1–H8 avec le jet de référence (`JET_FAMILIES`) et avec
celui de `JET_SPEECH`. Il reprend la différence dans les correcteurs H2–H8 et dans `outputLevel`,
linéaires et placés après le tuyau. Les partiels à plus de 45 dB sous la fondamentale sont laissés tels
quels. Les tuyaux les plus graves de la Gambe ont un diamètre un peu plus grand (jusqu'à 12 % à do2),
ce qui accélère leur attaque. La Quintadena, dont la bouche diffère de celle du Bourdon, a ses propres
corrections.

## 5. Régénération

Avant tout changement de `JET_SPEECH`, noter le niveau du chiff. Puis, depuis `python/`, avec la
bibliothèque native :

```
python mouth_tone.py --levels niveaux.json     # avant le changement
python attack_speed.py apply
python pipe_character.py
python export_presets.py && python export_compositions.py
python revoice_flues.py table
python export_presets.py && python export_compositions.py
python mouth_tone.py --match niveaux.json
python pipe_character.py
```

`export_presets.py` écrit aussi les 46 orgues de `bonus/`, ce qui prend l'essentiel du temps. Remettre
ensuite les `reedOffset` des Bombardes et des Posaunes et supprimer `bonus/` (voir `AGENTS.md`).

`python attack_speed.py revert` remet les sources d'origine. Le lancer **avant**
`compass_spectrum.py revert` et `jet_drive_trims.py fit`, puis `apply` après eux : ces outils
travaillent avec le jet de référence (`character_for(..., speech=False)`).

## 6. Vérifications

- Note tenue, 90 voix, une note sur onze et tout le bas du clavier : niveau de la fondamentale et partiels
  jusqu'à −35 dB comparés à la 0.7.6. L'écart reste sous 0,6 dB pour la fondamentale et 3,2 dB pour
  les partiels.
- Régime, 90 voix, huit notes de do2 à fa3, dix attaques par note, vent de −10 à +10 % : aucune note ne
  perd sa fondamentale entre −6 et +6 %. À −10 ou +10 %, trois notes le font une fois sur dix (gambe
  de 16 pieds, flûte harmonique octaviante).
- Chiff : niveau médian de chaque voix à 2 dB au plus de la 0.7.6 en général, jusqu'à 7 dB
  plus doux pour quelques flûtes. `mouth_tone.py --check` : aucune note instable. Le Bourdon classique a été
  relevé dans le grave (−36 dB, +2,5 dB/octave) : `--match` ne change pas les pentes.
- Justesse : moins de 0,1 cent en général ; la Quintadena de 16 pieds est 1,3 à 1,9 cent trop basse dans
  l'octave grave (tolérance du projet : 2 cents).
- Accord de do3 avec tous les jeux du grand-orgue de l'orgue 02 : le sol est encore environ 10 dB sous le do
  (12 dB en 0.7.6, 2 dB en 0.7.5).
- Tests : voir `sources/windows/VibeOrganVPO/TEST_REPORT.md`.
