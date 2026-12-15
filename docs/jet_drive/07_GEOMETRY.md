# Étape 7 : géométrie, calibration et performances du couplage par impédance

Suite de `05_RESONATOR_IMPEDANCE.md` (Zc des résonateurs) et de `06_IMPEDANCE_COUPLING.md` (rayonnement de la bouche dans la jonction). Cette étape finalise l'intégration.

**Changements de cette étape :**
- Le couplage par impédance devient le modèle des tuyaux à bouche jet-drive.
- Le couplage legacy ne sert plus qu'aux comparaisons A/B (`VIBEORGAN_JET_COUPLING=legacy`).
- Les trois orgues d'exemple sont régénérés avec ce modèle.

Toutes les mesures ci-dessous ont été exécutées. Les fichiers bruts sont dans `build/listening/`, qui n'est pas versionné.

## 1. Équations physiques utilisées

Le noyau travaille en unités normalisées : pression / P0, vitesse / U0, avec U0 = C_d·√(2P0/ρ).
- La source est une source de pression **dipolaire** : Δp_src = κ·d/dt[u_j (1 + tanh((η − y0)/b))] (02, § 3).
- La jonction de bouche suit `p = p⁺ + p⁻` et `U = (p⁺ − p⁻)/Zc`, avec Zc = ρc/S.
- Le débit vaut U = A_m·U0·v, où A_m = W·L_m est l'aire de la bouche. On en tire z = Zc·A_m·U0/P0 (05).

L'équation de quantité de mouvement dans la fenêtre de la bouche, résolue implicitement en forme fermée, est :

```
(z + M + g) v + K v|v| = Δp_src − 2p⁻ + (M + g) v[n−1] − a·p_ray[n−1]
p_ray[n] = g (v[n] − v[n−1]) + a·p_ray[n−1]          p⁺ = z v + p⁻
```

- **Rayonnement de l'ouverture de bouche** : piston non bafflé de même aire A_m. Rayon équivalent a = √(A_m/π), correction δ = 0,6133·a. On l'écrit comme une inertance L = ρδ/A_m en parallèle avec une résistance R = 4πcL²/ρ.
- **Discrétisation** : transformation bilinéaire, qui donne les coefficients g et a (06, § 2).
- **Pertes du guide d'ondes** : elles ne gardent que la part calibrée qui ne relève pas du rayonnement de bouche. Le rayonnement théorique de la bouche, (kr)²/2 par aller-retour, n'est donc compté qu'une fois.
- **Accord** : fonction descriptive puis équilibrage harmonique, avec Z_ray dans la réflexion de bouche.

Il faut distinguer trois vitesses :
- **v**, la vitesse acoustique dans la fenêtre. C'est elle qui dévie le jet : η0/h = v/u_j.
- **u_j**, la vitesse du jet, fixée par la pression du pied.
- **u = U/S = v·A_m/S**, la vitesse moyenne dans le corps du tuyau. Elle n'agit pas sur le jet et sert à l'analyse.

## 2. Différences avec l'ancien modèle

| | Legacy | Impédance |
|---|---|---|
| Rayonnement de la bouche | Perte du guide (kr)²/2, rayon du corps, sans réactance | Impédance R ∥ L de l'ouverture réelle, sur le débit de bouche |
| Correction de bouche | Fenêtre (longueur W) ; le reste est absorbé dans le retard accordé | Fenêtre + masse rayonnée δ, qui dépend de la fréquence ; retard raccourci d'autant |
| Pertes du guide (ouvert) | 3 × 2 × (kr)²/2 | (3 × 2 − 1) × (kr)²/2 |
| Pertes du guide (bouché) | 1 × (kr)²/2 | 0 (pertes de paroi seules) |
| Coût par échantillon | — | +2 additions, +3 multiplications, 2 branches |
| Banque | drapeau jet 1 | drapeau jet 2, suivi de (g, a) |

## 3. Étude des trois familles

**Outil** : `python python/tests/jet_geometry_study.py`. Il écrit `build/listening/jet_geometry/`, et les figures dans `docs/jet_drive/figures/geometry_*.png`.

**Familles** : Gamba (taille étroite, D ≈ 13 mm à C4), Principal (taille moyenne, D ≈ 35 mm) et Open Flute (taille large, D ≈ 65 mm). Ce sont les voix d'usine, mesurées à C2, C4 et C6.

**Diamètres** : boreDiameter × 0,5, 0,65, 0,8, 1, 1,25, 1,5 et 2. Tout le reste est identique, y compris la pression, le délai du jet et les correcteurs harmoniques ramenés à 0 dB pour mesurer le modèle physique seul.

**Série A** : une bouche commune, celle du Principal (`mouth_width` 0,25, `cut_up` 0,7, `jet_height` 0,35, `jet_growth` 0,5).

**Série B** : les proportions de bouche propres à chaque famille :
- gambe : bouche 1/5 de la circonférence, coupure basse 0,5, jet épais 0,85 ;
- flûte : bouche 0,22, coupure haute 0,85 ;
- principal : identique à la série A.

**WAV de démonstration**, avec et sans normalisation du niveau : `build/listening/jet_geometry/<famille>_C4_diameters_<couplage>_{raw,normalised}.wav`, et `<famille>_C4_legacy_vs_impedance.wav`.

### 3.1 Résultats (couplage par impédance)

Chaque cellule donne : centroïde (en rang d'harmonique) / pente spectrale (dB/octave) / niveau RMS (dB) / attaque à −1 dB (en périodes) [mesuré].

**C4 (MIDI 60)**

| | ×0,5 | ×0,65 | ×0,8 | ×1 | ×1,25 | ×1,5 | ×2 |
|---|---|---|---|---|---|---|---|
| Gambe A | muet | muet | 1,08 / −19 / −36,0 / 381 | 1,24 / −27 / −27,8 / 91 | 1,37 / −27 / −26,6 / 52 | 1,43 / −26 / −26,2 / 40 | 1,47 / −26 / −26,0 / 29 |
| Gambe B | muet | 1,10 / −24 / −31,9 / 90 | 1,16 / −26 / −29,0 / 45 | 1,19 / −26 / −27,9 / 30 | 1,21 / −26 / −27,5 / 22 | 1,22 / −25 / −27,3 / 17 | 1,24 / −25 / −27,3 / 13 |
| Principal | 1,46 / −26 / −20,8 / 46 | 1,52 / −25 / −20,6 / 33 | 1,54 / −25 / −20,6 / 24 | 1,59 / −25 / −20,6 / 20 | 1,69 / −23 / −20,6 / 17 | 1,74 / −21 / −20,6 / 16 | 1,79 / −19 / −20,7 / 15 |
| Flûte A | 1,48 / −24 / −21,4 / 19 | 1,64 / −21 / −21,3 / 16 | 1,66 / −22 / −21,5 / 15 | 1,70 / −21 / −21,5 / 13 | 1,63 / −22 / −21,7 / 13 | 1,52 / −23 / −22,0 / 14 | 1,33 / −26 / −23,0 / 20 |
| Flûte B | 1,37 / −27 / −21,8 / 24 | 1,44 / −26 / −21,7 / 20 | 1,48 / −25 / −21,8 / 18 | 1,50 / −25 / −21,9 / 18 | 1,48 / −23 / −22,2 / 18 | 1,43 / −24 / −22,6 / 20 | 1,24 / −26 / −24,7 / 33 |

**C2 (MIDI 36)**

| | ×0,5 | ×0,65 | ×0,8 | ×1 | ×1,25 | ×1,5 | ×2 |
|---|---|---|---|---|---|---|---|
| Gambe B | muet | 1,12 / −24 / −31,0 / 94 | 1,26 / −25 / −26,8 / 50 | 1,34 / −26 / −25,7 / 31 | 1,39 / −24 / −25,2 / 22 | 1,41 / −23 / −25,1 / 17 | 1,41 / −23 / −25,0 / 12 |
| Principal | 1,81 / −20 / −18,7 / 46 | 1,94 / −18 / −18,5 / 29 | 1,97 / −17 / −18,5 / 22 | 1,96 / −17 / −18,5 / 18 | 1,93 / −18 / −18,6 / 14 | 1,90 / −18 / −18,7 / 12 | 1,94 / −18 / −18,8 / 10 |
| Flûte B | 1,82 / −19 / −18,5 / 30 | 1,79 / −19 / −18,5 / 20 | 1,75 / −19 / −18,7 / 18 | 1,76 / −19 / −18,8 / 16 | 1,72 / −20 / −19,0 / 15 | 1,69 / −20 / −19,2 / 15 | 1,60 / −22 / −19,8 / 16 |

**C6 (MIDI 84)**

| | ×0,5 | ×0,65 | ×0,8 | ×1 | ×1,25 | ×1,5 | ×2 |
|---|---|---|---|---|---|---|---|
| Gambe B | muet | 1,09 / −27 / −34,8 / 63 | 1,15 / −27 / −31,3 / 37 | 1,18 / −27 / −30,1 / 26 | 1,21 / −26 / −29,7 / 21 | 1,24 / −27 / −29,5 / 21 | 1,35 / −25 / −29,4 / 18 |
| Principal | 1,38 / −25 / −26,3 / 37 | 1,47 / −24 / −26,0 / 29 | 1,55 / −24 / −25,9 / 24 | 1,65 / −21 / −25,9 / 21 | 1,70 / −21 / −26,0 / 21 | 1,71 / −20 / −26,1 / 21 | 1,60 / −21 / −26,5 / 21 |
| Flûte B | 1,39 / −24 / −28,8 / 26 | 1,43 / −23 / −28,9 / 24 | 1,43 / −22 / −29,1 / 24 | 1,39 / −23 / −29,6 / 26 | 1,27 / −25 / −30,9 / 31 | 1,08 / −29 / −36,3 / 55 | muet |

`results.csv` contient aussi :
- H1 à H16 ;
- les rapports fondamentale/harmoniques et pairs/impairs ;
- le relâchement ;
- la stabilité ;
- les régimes pendant l'attaque.

### 3.2 Tendances et comparaison avec les familles réelles

- **Attaque.** C'est l'effet le plus net et le plus physique. Un tuyau plus large parle plus vite à bouche égale : l'attaque de la gambe passe de 90 périodes (×0,65) à 13 périodes (×2), celle du principal de 46 à 15 périodes. Les tuyaux étroits sont lents à parler, comme les gambes réelles.
- **Seuil de parole.** Le diamètre décide si le tuyau parle :
  - la gambe se tait à ×0,5, et dès ×0,65 avec la bouche du principal ;
  - la flûte large se tait en C6 à ×2.

  C'est le comportement attendu d'une taille hors de sa plage de fonctionnement pour une bouche et une pression données.
- **Brillance.** Le modèle produit une relation **non monotone et faible**. Les résultats ne sont pas forcés ; on observe :
  - le principal s'éclaircit légèrement quand il s'élargit (centroïde de 1,46 à 1,79 en C4) ;
  - la flûte s'assombrit au-delà de ×1 (de 1,50 à 1,24), ce qui est la tendance des flûtes réelles ;
  - la gambe est la plus sombre des trois (centroïde ≈ 1,2, pente −26 dB/oct).

  Le dernier point est **contraire** au caractère réel des gambes, très riches en harmoniques.
- **Bouche seule (A → B).** Pour la gambe, la bouche réaliste fait passer le seuil de parole de ×0,8 à ×0,65 et raccourcit l'attaque d'un facteur 3 à diamètre égal. Pour la flûte, la coupure plus haute assombrit le son (centroïde 1,70 → 1,50 à ×1 en C4) et décale le seuil. La géométrie de la bouche agit plus que le diamètre sur la parole et le timbre.
- **Pairs/impairs.** Les tuyaux larges ont des harmoniques impairs relativement plus forts : pairs/impairs de −12 dB à −19 dB pour le principal de ×1 à ×2. C'est cohérent avec des modes supérieurs mieux amortis, dont la position dépend de la correction de bouche.
- **Rapport fondamentale/harmoniques**, mesuré sur le modèle physique seul : +21 dB pour la gambe, +12 à +17 dB pour le principal et la flûte.
- **Changements de régime.** Aucune octaviation stable dans la plage de parole, et le couplage par impédance supprime deux régimes parasites de l'ancien couplage :
  - la flûte B en C2 à ×0,5 octaviait (régime 2) avec le couplage legacy et ne le fait plus ;
  - la gambe A en C2 à ×1,5 avait une oscillation aiguë parasite (centroïde 6,7) avec le couplage legacy, plus maintenant.

  À ×1,25 en C2 avec la bouche commune, la gambe garde ce régime parasite. C'est une bouche de principal sur une taille de gambe, une combinaison qu'aucun harmoniste n'emploie.

### 3.3 Mécanismes physiques manquants

La gambe sombre s'explique par deux limites :
1. **Hauteur de bouche W.** Le modèle calcule W à partir du temps de transit du jet (`jetRatio`, `cut_up`), pas de la largeur de bouche. Un tuyau étroit garde donc la même hauteur de bouche qu'un tuyau large : la bouche de la gambe C4 est plus haute (11,5 mm) que large (8,3 mm).
   - A_m/S devient grand, z ∝ W/D augmente et la vitesse de bouche diminue.
   - Le jet reste dans sa zone linéaire, ce qui donne un son presque sinusoïdal.
   - Sur un vrai tuyau, la coupure est une fraction de la largeur de bouche (1/4 à 1/5).
2. **Mécanismes absents** : le frein harmonique (barbe, rouleau) des gambes, l'épaisseur réelle de la lumière, la rugosité des lèvres et le rayonnement de l'extrémité ouverte comme seconde source.

Dans les orgues, la brillance des gambes vient donc des correcteurs harmoniques H2 à H8, qui sont un égaliseur de voicing. Ce point est à traiter à une étape ultérieure (§ 6).

Le niveau ne dépend presque pas du diamètre (±1 dB de ×0,65 à ×2), parce que la sortie suit la vitesse de bouche normalisée. Un rayonnement proportionnel au débit réel U = A_m·V donnerait des niveaux qui dépendent de la taille. Il obligerait cependant à réharmoniser tous les niveaux par note : je ne l'ai pas introduit.

## 4. Calibration automatique sur la tessiture MIDI

**Outil** : `python python/tests/jet_calibration_scan.py`. Il écrit `build/listening/jet_calibration/summary.json` et `scan.json`.

**Couverture** : 8 voix d'usine telles qu'harmonisées (Gamba, Salicional, Principal, Octave, Open Flute, Flute 4, Bourdon, Stopped Flute), avec les deux couplages. Toutes les notes MIDI dont la hauteur est dans les limites du moteur (20 Hz à 0,45 × 48 kHz) sont testées, soit 112 à 121 notes par voix.
- La note est tenue au moins 1,5 s et 60 périodes, puis relâchée.
- Une reprise rapide (30 ms de relâchement) est ajoutée.

**Critères :**
- justesse ±1 cent, mesurée au maximum spectral ;
- note muette (< −70 dB) ;
- instabilité : plus de 2 cents ou 1,5 dB sur 1 s tenue ;
- régime différent du fondamental, en distinguant les octaves transitoires qui se stabilisent ;
- NaN, pic > 1 ;
- saut à la reprise : plus de 4 fois le plus grand pas tenu ;
- rupture entre notes voisines : plus de 0,5 rang de centroïde, 6 dB/oct ou 3 dB.

| Voix | Notes | Parlent (legacy → impédance) | Max \|cents\| legacy | Max \|cents\| impédance | Problèmes legacy → impédance |
|---|---|---|---|---|---|
| Gamba | 112 | 112 → 112 | 0,19 | 0,19 | 2 → 1 |
| Salicional | 112 | 112 → 112 | 0,19 | 0,19 | 1 → 1 |
| Principal | 112 | 112 → 112 | 0,53 | **0,10** | 6 → 1 |
| Octave | 121 | 115 → 115 | 1,72 | **0,09** | 20 → 10 |
| Open Flute | 112 | 112 → 110 | 0,55 | 22,3 (notes ≥ 10 kHz) | 1 → 10 |
| Flute 4 | 121 | 115 → 115 | 0,51 | 5,0 (notes ≥ 9 kHz) | 6 → 13 |
| Bourdon | 112 | 105 → 108 | 0,68 | 0,46 | 10 → 7 |
| Stopped Flute | 112 | 112 → 112 | 0,69 | 0,51 | 1 → 1 |

Le maximum de la colonne impédance porte sur toutes les notes qui parlent, extrême aigu compris.

**Lecture :**
- **Justesse.** Avec le couplage par impédance, toutes les notes au-dessous de 9 kHz sont justes à **0,51 cent** près. La correction vient du compilateur : retard accordé par fonction descriptive puis équilibrage harmonique, avec Z_ray. Aucune correction de hauteur n'est faite en sortie.
- **Défauts de l'ancien couplage corrigés :**
  - l'instabilité de l'Octave 4′ dans le grave (MIDI 4 à 8 : jusqu'à 12,9 cents de vibration et une rupture de 8,6 rangs de centroïde) ;
  - trois notes muettes du Bourdon (MIDI 20, 22 et 23) ;
  - les sauts aux reprises de l'Open Flute (MIDI 55) et du Bourdon (MIDI 21 et 49).
- **Notes muettes restantes** :
  - Bourdon MIDI 16 à 19 (20 à 24,5 Hz), muet aussi en legacy ;
  - Octave et Flute 4 au-dessus de 13 kHz, notes dont la périodicité n'est pas mesurable à 3,6 échantillons par période, dans les deux couplages ;
  - Open Flute MIDI 124 et 127, muettes avec le nouveau couplage (§ 4.1).
- **Octaves transitoires.** Gamba : 27 notes (37 en legacy). Salicional : 5 (22 en legacy). Ce sont des attaques qui passent par l'octave puis se stabilisent sur la fondamentale, comme le font les gambes réelles. Elles sont conservées. Aucune octaviation ne persiste en régime tenu dans la plage jouable.
- **Ruptures restantes** :
  - entre MIDI 103 et 115, des écarts de pente de 6 à 8 dB/oct, quand il ne reste que 2 ou 3 harmoniques sous Nyquist (artefact de mesure) ;
  - les sauts de niveau du Bourdon à MIDI 21 et 24 (7 à 8 dB), présents dans les lignes de la voix.

### 4.1 Limite trouvée : flûtes larges au-delà de 9 kHz

L'Open Flute (MIDI 123 à 127, 10 à 12,5 kHz) et la Flute 4 (MIDI 119 et 120) ne parlent plus ou deviennent instables avec le nouveau couplage. Elles parlaient avec l'ancien.
- **Cause.** À ces hauteurs, la masse rayonnée par la bouche (δ ≈ 0,19 mm) ramenée au corps vaut Δℓ = δ·S/A_m ≈ 6 mm. C'est environ 40 % de la demi-longueur d'onde (14,5 mm à 11,8 kHz). La fenêtre et le rayonnement absorbent alors l'essentiel de la pression de la source, et le gain de boucle ne dépasse plus 1.
- **Pourquoi ce n'est pas corrigé.** C'est la conséquence physique de la hauteur de bouche calculée par le temps de transit (§ 3.3). Je ne l'ai pas compensée artificiellement. Le transit de 2 échantillons minimum impose aussi une bouche trop haute dans l'extrême aigu.
- **Impact réel.** Ces fondamentales sont hors de la tessiture d'une flûte d'orgue : la note la plus haute d'une flûte 2′ sur un clavier de 56 notes est à 6,3 kHz. L'accordage de tous les tuyaux des trois orgues le confirme (§ 7) : aucun tuyau jouable n'échoue.

## 5. Performances

**Mesures sur Windows** : MSVC Release, un seul thread de rendu, réverbération contournée. La machine est la même pour toutes les mesures ; les trois modèles sont compilés par le même binaire et mesurés en alternance pour chaque cas (`organ_jet_benchmark engine`). Le scénario combine :
- attaques simultanées ;
- régime tenu ;
- tremblant ;
- variations de pression ;
- reprises rapides ;
- relâchement.

L'orgue utilisé est le French Symphonic à 48 kHz. Fichiers : `build/listening/jet_perf/engine.csv`, `pipe.csv` et `memory.csv`.

Le tableau donne le temps moyen par bloc (µs), l'ancien couplage jet-drive face au nouveau, et le p99 [mesuré].

| Tuyaux | Buffer 64 : legacy / impédance / p99 imp. | 128 | 256 |
|---|---|---|---|
| 1 | 22,7 / 22,7 (−0,3 %) / 38 | 44,8 / 45,6 (+1,8 %) / 81 | 90,8 / 81,6 (−10,2 %) / 168 |
| 32 | 357 / 360 (+1,0 %) / 486 | 710 / 719 (+1,3 %) / 1 196 | 1 444 / 1 439 (−0,4 %) / 2 389 |
| 124 (128 demandés) | 1 335 / 1 322 (−0,9 %) / 2 065 | 2 536 / 2 507 (−1,2 %) / 3 461 | 5 015 / 5 046 (+0,6 %) / 6 852 |
| 256 | 2 624 / 2 586 (−1,4 %) / 3 985 | 5 484 / 5 968 (+8,8 %) / 9 795 | 12 147 / 12 371 (+1,8 %) / 19 985 |
| 510 (512 demandés) | 5 349 / 5 436 (+1,6 %) / 8 720 | 10 778 / 11 159 (+3,5 %) / 17 398 | 21 874 / 21 316 (−2,6 %) / 30 552 |
| Registration complète (313) | 5 226 / 5 327 (+1,9 %) / 9 503 | 11 080 / 11 127 (+0,4 %) / 16 259 | 22 569 / 22 730 (+0,7 %) / 34 540 |

- **Surcoût moyen** sur les 18 cas : **+0,4 %**. Les écarts de −10 % à +9 % d'un cas à l'autre sont du bruit de mesure ; le p99 et le maximum varient dans les deux sens.
- **Tuyau seul** (`organ_jet_benchmark pipe`, 4 voix × 7 notes, meilleur de 3 répétitions) : surcoût médian de **+1,5 %** sur le tick complet et de **+3,3 %** sur le noyau physique seul.
- **Cible de 5 % respectée.**
- **Mémoire** (orgue chargé) : 58,2 Mo contre 58,4 Mo, et une banque plus grande de 1 % (deux nombres par tuyau jet-drive).
- **Budget temps réel.** Le moteur utilise plusieurs threads de rendu en fonctionnement normal. Sur un seul thread, sans réverbération, l'orgue tient environ 124 tuyaux à 64 échantillons ; c'est le cas aussi bien avec l'ancien couplage qu'avec le nouveau.
- **Anches et réverbération.** Elles ne passent pas par le code modifié : les anches gardent une attaque, un dépassement et un relâchement **identiques** (§ 7), et les tests de réverbération SDN passent (§ 8).

## 6. Paramètres de haut niveau et recommandations d'harmonisation

Paramètres existants, à réutiliser, sans en créer qui commanderaient le même phénomène :

| Paramètre proposé | Paramètre existant | Remarque |
|---|---|---|
| Pipe scale | `boreDiameter` (ligne par note) | À présenter comme un écart en demi-tons par rapport à une taille normale (Töpfer : le diamètre est divisé par deux en 16 demi-tons). Pas de nouveau paramètre : une vue de `boreDiameter`. |
| Bore diameter | `boreDiameter` | Le même paramètre : ne pas dédoubler. |
| Mouth width | `mouth_width` (fraction de la circonférence) | Existe. |
| Cut-up | `cut_up` | Aujourd'hui, une échelle du temps de transit. Recommandation : l'exprimer en fraction de la largeur de bouche (W/L_m), la grandeur des harmonistes. Cela corrigerait la gambe sombre (§ 3.3) mais oblige à migrer les voix. |
| Flue thickness | `jet_height` (h/W) | Existe ; c'est le principal réglage de brillance du modèle (jet épais : son plus rond). |
| Wind pressure | `pressure` | Existe. |

**Recommandations pour le modèle actuel :**
- **Gambes et salicionaux.** Garder une taille entre ×0,8 et ×1,25 de la voix d'usine. En dessous, l'attaque dépasse 50 périodes et la note s'éteint vers ×0,65. Pour plus de mordant, réduire `jet_height` (lumière plus fine) avant de toucher aux correcteurs H2 à H8. Les octaves transitoires d'attaque sont naturelles.
- **Principaux.** Le modèle est stable de ×0,5 à ×2. Élargir de ×1,25 à ×1,5 donne une attaque plus rapide et un peu plus d'harmoniques impairs ; rétrécir donne une attaque plus lente, à réserver aux principaux romantiques.
- **Flûtes.** Au-delà de ×1,25, le son s'assombrit et l'aigu perd sa parole : à ×1,5, l'attaque passe à 55 périodes en C6, et à ×2 le tuyau est muet en C6. Une flûte large demande une taille qui se rétrécit vers l'aigu (pente plus forte de `boreDiameter`), comme sur les vrais jeux.
- **Migration.** Le passage de `cut_up` en W/L_m modifierait toutes les voix : il faut le valider d'abord sur les voix d'usine, avant toute modification massive des orgues d'exemple.

## 7. Orgues d'exemple régénérés

Les trois orgues d'exemple ont été régénérés avec le couplage par impédance, selon la chaîne de `docs/GENERIC_ORGANS.md` :
1. export ;
2. ajustement des anches (`reed_levels.py fit --organs ../examples/organs`) ;
3. export ;
4. ajustement des fonds (`generic_organs.py fit-levels`) ;
5. export ;
6. accordage ;
7. test.

Les dispositions, les salles (réverbération SDN), les styles de transitoires et les timbres ne changent pas. Seuls les gains de niveau sont réajustés.

**Accordage** : 2 993 cas de tuyaux mesurés, 73 corrections appliquées, **0 échec, 0 tuyau hors plage** (`docs/GENERIC_TUNING.json`). `test_generic_organs.py` : PASS. La limite du § 4.1 ne touche aucun tuyau jouable.

**Niveaux**, mesurés par le même outil (pondération ISO 226, C3 à C5, relatifs au principal 8 de la division) :
- Le changement de couplage seul, sans réajustement, déplaçait les flûtes bouchées de +0,3 à +0,7 dB et le Quintaton 16 du Positif symphonique de +2,9 dB.
- Après le réajustement, tous les jeux sont à moins de 0,9 dB de leur niveau d'avant.
- Les consignes restent respectées : les anches dominent les fonds. Trompettes 8 : +1 dB (allemand), +4 dB (symphonique), +3,4 à +4 dB (classique). Anches 16 de pédale : +4,9, +7,2 et +7,9 dB.

**Parole** (`python/tests/generic_speech_report.py` : chaque jeu seul, à sec, en C3, C4 et C5 ; attaque jusqu'à −1 dB du niveau tenu ; relâchement jusqu'à −40 dB) :

| Orgue | Attaque des fonds, médiane (étendue), en périodes : legacy → impédance | Dépassement max | Relâchement |
|---|---|---|---|
| Baroque allemand | 7,5 → 8,5 (2–59) | +2,2 dB | 55–358 ms |
| Symphonique français | 19,0 → 21,6 (3–60) | +3,7 dB | 110–415 ms |
| Classique français | 6,5 → 7,8 (3–25) | +2,1 dB | 80–382 ms |

- Le nouveau couplage ralentit les attaques des fonds de 1 à 3 périodes, sans changer le caractère des styles : le baroque et le classique restent rapides avec un léger chiff, et le romantique reste lent et presque sans chiff.
- Les tuyaux continuent de parler un peu au relâchement.
- Les anches sont **identiques** avec les deux couplages : attaque, dépassement et relâchement.

## 8. Tests

**Tests exécutés** (le 15 décembre 2026, version 0.6.0) :

| Portée | Commande | Résultat |
|---|---|---|
| Cœur Windows | `build/core`, reconstruit à neuf, `ctest` | 16/16 réussis, dont `resonator_impedance`, `jet_drive`, `jet_coupling_regression` et `acoustic_integration` |
| Arbre release Windows | `build/release`, reconstruit à neuf, `ctest` | 26/26 réussis |
| VPO Windows | `build/vpo`, `ctest` complet avant le passage en 0.6.0, puis reconstruit à neuf en 0.6.0, `ctest -R vibeorgan_vpo` | 25/26 puis `acoustic_integration` réussi après la correction ; 10/10 tests VPO en 0.6.0, dont `vibeorgan_vpo_ui` |
| Studio Native Windows | `build/studio`, `ctest` | 19/20 réussis ; `acoustic_integration` réussi après la correction ci-dessous, relancé seul |
| Hôtes de greffon | `clap_test_host` et `vst3_test_host`, banque French Symphonic | 24 vérifications chacun, 0 échec ; version 0.6.0 |
| Linux (WSL Debian 13) | `build/linux-release`, `ctest` | 35/35 réussis |
| Python | `python python/run_regression.py` | 26 suites réussies |
| Orgues d'exemple | `python test_generic_organs.py` | PASS (accordage sans échec) |

**Bogue trouvé et corrigé : critère de clic dans `acoustic_integration`**
- **Symptôme.** Le contrôle « switching engines does not click » échouait sur les deux plateformes avec le nouveau couplage. Il passait avec le couplage legacy.
- **Mesure.** Le plus grand pas d'échantillon à la bascule SDN/FDN est de 0,0172. Sans bascule, le même passage atteint déjà 0,0146 : les basses 16′ continuent de s'établir après 0,5 s, et le nouveau couplage rend leur attaque un peu plus lente. Le rapport est de 1,17, sous le seuil de 1,5. Il n'y a donc pas de clic.
- **Cause.** Le critère comparait la bascule aux seuls pas de la première demi-seconde, soit 0,0107.
- **Correction.** Le test rend le même passage sans bascule sur un second moteur et compare aussi à ses pas. Il affiche maintenant les valeurs mesurées.

**Autres observations :**
- **`vibeorgan_vpo_ui` sous Linux.** Il a échoué deux fois quand la compilation Windows chargeait la machine en parallèle. Relancé seul, il passe. C'est un test d'interface sensible au temps, sans rapport avec le moteur.
- **Deux processus `acoustic_integration_test` orphelins** sont restés après un lancement interrompu. Je les ai arrêtés.

**Tests impossibles ou non faits :**
- **Écoute** des orgues régénérés par un harmoniste : les WAV de démonstration sont prêts dans `build/listening/jet_geometry/`, mais l'appréciation reste à faire.
- **Installation test** des installeurs : elle désinstallerait les versions installées de l'utilisateur.
- **Mesure de performance multi-thread** en temps réel dans un hôte DAW : seul le rendu hors ligne mono-thread est mesuré.
- **Comparaison avec des enregistrements de tuyaux réels** de géométrie connue : aucune donnée de référence n'est disponible dans le dépôt.

## 9. Fichiers modifiés

Les fichiers C++ sont identiques dans `sources/windows/VibeOrganPlugins` et `sources/linux/core/engine`.
- **`src/PipeCompiler.cpp`** :
  - couplage par impédance par défaut ;
  - correction d'un pointeur pendant dans `compilePipe` et `compileResonator`, introduit à l'étape 5 : `Voice` gardait une référence vers un document JSON détruit, ce qui provoquait un plantage aléatoire.
- **`src/OrganDocument.h`** : documentation du sélecteur.
- **Tests** :
  - `tests/jet_coupling_test.cpp` : défaut à impédance ;
  - `tests/resonator_impedance_test.cpp` : enregistrement legacy explicite ;
  - `tests/benchmark_jet_drive.cpp` : trois modèles, registration complète, mesures alternées ;
  - `tests/acoustic_integration_test.cpp` : le critère de clic à la bascule de réverbération compare aussi au même passage rendu sans bascule (§ 8).
- **Python** : `python/tests/jet_analysis.py`, `jet_geometry_study.py`, `jet_calibration_scan.py` et `generic_speech_report.py` (nouveaux).
- **Orgues** : `examples/organs/*.organ.json`, `python/generic_levels.json`, `python/reed_levels.json` et `docs/GENERIC_TUNING.json` (régénérés).
- **Documentation** :
  - ce document ;
  - `06_IMPEDANCE_COUPLING.md` (§ 5) ;
  - `docs/GENERIC_ORGANS.md` ;
  - `docs/MAINTAINER_GUIDE.md` ;
  - les figures `docs/jet_drive/figures/geometry_*.png`.
