# Vitesse d'attaque des tuyaux à bouche

Les tuyaux à bouche parlaient plus vite que de vrais tuyaux. Leur attaque est ralentie, un peu
pour les principaux et les flûtes, davantage pour les bourdons et les gambes. La note tenue garde
son timbre et son niveau. Le moteur ne change pas : seuls des réglages de voix changent.

## 1. Mesures

Temps mis par la fondamentale pour arriver à 6 dB de son niveau tenu, en périodes, depuis le début
du son (H1 à H4 à 26 dB sous le niveau tenu). Médianes, voix sans acoustique. L'orgue enregistré est
le jeu de démonstration de GrandOrgue ; ses valeurs contiennent l'acoustique du lieu.

| Voix | 0.7.5 | Maintenant | Orgue enregistré |
|---|---|---|---|
| Principal classique | 8 | 14 | 12 (Montre) |
| Flûte harmonique romantique | 7 | 12 | 15 |
| Bourdon classique | 4 | 11 | 22 |
| Gambe classique | 13 | 20 | 27 |
| Gambe romantique | 10 | 15 | 27 |

Les voix de l'essai choisi à l'écoute avaient presque les mêmes temps ; `mouth_loss` a été ajouté ensuite.

## 2. Réglages (`python/pipe_character.py`, `JET_SPEECH`)

La vitesse dépend surtout de `jet_growth`, la croissance des ondes du jet entre la lumière et la
lèvre. L'ouverture du vent (`windAttack`, `foot_pressure_rise`) la change peu.

| Famille | `jet_growth` | Autres champs |
|---|---|---|
| Principaux, octaves, quintes, mixtures | 0,5 → 0,33 | `mouth_loss` 1 |
| Principal de basse | 0,5 → 0,4 | `mouth_loss` 1,6 |
| Flûte ouverte, flûte harmonique (basse) | 0,45 → 0,3 | `mouth_loss` 0,9 |
| Flûte harmonique octaviante | 0,45 → 0,36 | `mouth_loss` 1,6 |
| Flûte 4, Piccolo, Nazard, Tierce, Larigot | 0,45 → 0,4 | `mouth_loss` 1,6 |
| Bourdon, Gedackt, Rohrflûte | 0,3 → 0,15 | `labium_offset` 0,3 ; `mouth_loss` 1 |
| Soubasse, Quintadena | 0,3 → 0,2 | `labium_offset` 0,2 ; `mouth_loss` 1,5 |
| Gambe, Salicional, Dulciana | 0,5 → 0,25 | `cut_up` 0,5 → 0,37 ; `mouth_loss` 0,05 |

- `mouth_loss` plus faible : un jet plus lent attaque moins fort la bouche et perd ses partiels
  élevés (15 à 20 dB sur H9–H12 d'un principal). Ce réglage les rend sans changer la vitesse.
- Bouche plus basse des cordes : l'octave parle avec la fondamentale ou avant elle sur une partie des
  notes. À 0,35, une gambe romantique passe à l'octave quand le vent monte de 10 %.
- Petites flûtes : les plus aigus deviennent muets avec un jet plus lent.
- Grands tuyaux de pédale : ralentis moins, car leurs périodes sont longues.

## 3. Compensation (`python/attack_speed.py`)

Pour chaque note des sources, l'outil mesure H1–H8 avec l'ancien et le nouveau jet. Il reprend la
différence dans les correcteurs H2–H8 et dans `outputLevel`, linéaires et placés après le tuyau.
Les partiels à plus de 45 dB sous la fondamentale sont laissés tels quels. Les tuyaux les plus graves
de la Gambe ont un diamètre un peu plus grand (jusqu'à 12 % à do2), ce qui accélère leur attaque. La
Quintadena, dont la bouche diffère de celle du Bourdon, a ses propres corrections.

## 4. Régénération

Depuis `python/`, avec la bibliothèque native :

```
python attack_speed.py apply
python pipe_character.py
python export_presets.py && python export_compositions.py
python revoice_flues.py table
python export_presets.py && python export_compositions.py
python mouth_tone.py --keep <dossier examples de la 0.7.5>
python pipe_character.py
python mouth_tone.py --soften <copie du dossier examples ainsi obtenu>
python pipe_character.py
```

Les deux dernières étapes rendent le chiff plus discret dans l'aigu. Elles donnent l'état du commit
39168de. Le chiff irrégulier, puis fondu, a changé les forces ensuite : `python/mouth_tone.json`
contient le résultat final. Si la vitesse d'attaque change encore, ne pas repartir de la 0.7.5 pour le
chiff : utiliser `mouth_tone.py --levels` avant le changement et `--match` après
(`ATTACK_TRANSIENTS.md`).

Remettre ensuite les `reedOffset` des Bombardes et des Posaunes (voir `AGENTS.md`).

`python attack_speed.py revert` remet les sources d'origine. Le lancer **avant**
`compass_spectrum.py revert` et `jet_drive_trims.py fit`, puis `apply` après eux : ces outils
travaillent avec le jet rapide (`character_for(..., speech=False)`).

## 5. Vérifications

- Note tenue, 90 voix, une note sur six : niveau perçu à moins de 1 dB et justesse à moins de
  0,6 cent de la 0.7.5. H1–H8 à moins de 0,3 dB en médiane, sauf la flûte harmonique octaviante
  (2 dB), et les partiels à plus de 40 dB sous la fondamentale (quelques dB).
- Vent à ±6 %, toutes les notes de do2 à do7 : aucune ne change de régime. Avec la 0.7.5, quelques
  notes de Rohrflûte, de Gedackt, de Flûte 4 et de Bourdon le faisaient.
- Avant l'étape `--soften`, le chiff du jet garde un niveau proche de la 0.7.5 (5 dB au plus en
  général, 8 dB au plus).
  `mouth_tone.py --check` : aucune note instable. Sa tolérance sur le retard de la fondamentale passe
  de 10 % à 25 %, puis à 30 % et 4 ms avec le chiff irrégulier, et il commence à do2, première note des claviers.
- Tests Python : 27 suites sur 27.
- La vitesse se rapproche de celle d'avant la 0.4.3, que les principaux avaient quittée parce qu'ils
  parlaient trop lentement (`FLUE_COMPASS_VOICING.md`).
