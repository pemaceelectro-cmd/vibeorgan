# Voix humaine : anche plus riche, formant de voyelle et attaque (décembre 2026)

Cette révision touche la Voix humaine 8 (neutre, Classique et Romantique). Le format des fichiers
ne change pas : seules des valeurs changent (paramètres par note et `character`). Le moteur C++
n'est pas modifié.

## 1. Diagnostic

Mesures sur le moteur natif, Voix humaine d'usine avec son `character` (commit 861e9ff) :

- L'anche ne produisait presque qu'une sinusoïde. Sans les correcteurs, H4 était à -38 dB et
  H9 à -50 dB à toutes les hauteurs. Les correcteurs H2-H8 compensaient avec +10 à +23 dB, ce qui
  laissait une marche de 16 à 33 dB entre H8 et H9.
- Le formant (`formant_hz`) ne peut renforcer que des partiels qui existent. Dans la basse, au do 36,
  H9 à H24 restaient en moyenne à -48 dB.
- L'attaque n'était pas sèche mais lente. Dans la basse, le son atteignait 10 % de son niveau
  après 140 à 170 ms et 90 % après 190 à 250 ms.

## 2. Modifications

**Anche (`vox_humana_profile.resonator_controls`).** `aeroGain` 0,49 → 1,5, `contactDamping`
0,22 → 3, `directMix` 0,85 → 1. L'anche bat plus franchement et la fermeture est amortie, ce qui
donne une pente régulière d'environ -6 dB par octave, sans les trous de H4 et H11. Mesure sans
correcteurs au do 48 : H4 -38 → -25 dB, H12 -60 → -39 dB. `reedOffset` est réaccordé note par note
par `revoice_vox_humana.py`, comme avant.

**Formant de voyelle (`vox_humana_profile.spectral_targets`).** La cible des correcteurs H2-H8
ajoute un premier formant F1 = 520 × (f / 139)^0,15 Hz, borné entre 400 et 750 Hz (+6 dB), sous le
formant de rayonnement existant (F2, 1,8 kHz à f = 139 Hz). Le creux de la cible ne bouge pas
(0,43 F2) et sépare maintenant les deux formants, comme F1 et F2 d'une voyelle « o ». Dans
l'extrême basse, F1 tombe au-dessus de H8 et n'est pas atteint. Un premier essai, F1 vers 650 Hz
avec le creux entre F1 et F2, remontait H4 de 10 dB au la 57 : le formant principal ne dépassait
plus H4 que de 5 dB, et `test_vox_humana` échouait.

**Attaque (`windAttack`).** 0,052 → 0,040 s pour la voix d'usine et les styles. Avec l'anche
plus vive, le son commence tout de suite et atteint 90 % en 70 à 120 ms, avec un léger dépassement
(+20 % dans la basse) qui ressemble à une attaque d'anche. Avant, la basse mettait 140 à 170 ms
à atteindre 10 % de son niveau. Une valeur plus courte (0,030 ou 0,032 s) faisait échouer
l'accord d'une note aiguë (83 ou 104) à la calibration. Les orgues génériques gardent leur
`windAttack` de 0,012 s (`generic_organs.SPEECH_FIXES`) : la nouvelle anche y atteint 90 % en
25 à 35 ms, et reste accordée à moins de 3 cents sur quatre graines.

**Tremblant.** `wind_sensitivity` reste à 0,6. Le vent de la voix d'usine suit un peu plus vite la
pression : à 5 Hz, le tremblant y agit environ 1,2 fois plus qu'avant. Rien ne change dans les
orgues génériques.

**Chaîne de calibration (`revoice_vox_humana.py`).** Le script retire maintenant le `character`
de la voix d'usine. `pipe_character.py` le remet et recalcule les correcteurs pour que la réponse
H2-H8 reste celle de l'ajustement. Sans cela, relancer `revoice_vox_humana.py` sur une voix qui a
déjà son formant laissait des correcteurs non compensés.

## 3. Mesures avant → après (moteur natif, voix d'usine neutre)

Niveaux relatifs à H1. « H2-H8 » et « H9-H24 » sont des moyennes en énergie.

| MIDI | H2-H8 | H9-H24 | Marche H8 → H9 | Attaque 10 % | Attaque 90 % |
| --- | --- | --- | --- | --- | --- |
| 36 | -19 → -18 dB | -48 → -40 dB | 16 → 7 dB | 166 → 2 ms | 254 → 67 ms |
| 48 | -20 → -18 dB | -44 → -38 dB | 20 → 7 dB | 136 → 3 ms | 191 → 89 ms |
| 60 | -15 → -13 dB | -44 → -36 dB | 21 → 9 dB | 93 → 4 ms | 123 → 104 ms |
| 72 | -11 → -9 dB | -50 → -45 dB | 33 → 22 dB | 59 → 18 ms | 126 → 119 ms |
| 84 | -10 → -7 dB | -53 → -48 dB | 24 → 13 dB | 43 → 14 ms | 132 → 118 ms |

Le niveau RMS est renormalisé par `revoice_vox_humana.py` (écart de 0,06 dB au plus). Toutes les
notes jouables restent accordées à moins de 1,4 cent. Un rendu natif de chaque note avec six graines,
dont trois avec un tremblant de ±8 % à 5 Hz, ne montre aucun saut de régime.

## 4. Commandes

Depuis `python/`, avec la bibliothèque native compilée :

```
python revoice_vox_humana.py
python pipe_character.py
python export_presets.py
python pipe_character.py                  # doit annoncer 0 voix modifiée
python test_vox_humana.py --report
python run_regression.py
```

## 5. Limites

- Dans l'aigu (MIDI 72 et plus), il reste une marche de 13 à 22 dB entre H8 et H9 : les
  correcteurs y relèvent encore fortement H4-H8.
- F1 n'est réalisé qu'avec les correcteurs H2-H8. Un second formant dans `character` serait plus
  précis, mais demanderait de modifier le moteur.
- Les valeurs sont éditoriales. Elles n'ont pas été comparées à des enregistrements de Voix
  humaines réelles ni validées à l'écoute par un harmoniste.
