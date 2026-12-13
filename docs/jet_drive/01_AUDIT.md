# Étape 1 — Audit du moteur des tuyaux à bouche (flue)

Audit du code au commit `f26283b` (13 décembre 2026). Le moteur DSP n'a pas été modifié pendant cette étape.

Conventions :
- **[code]** : constat lu dans le code, avec sa référence.
- **[mesuré]** : résultat d'une mesure de [BASELINE_RESULTS.md](BASELINE_RESULTS.md).
- **[hypothèse]** : interprétation non vérifiée.

## 1. Organisation

| Élément | Fichier | Rôle |
|---|---|---|
| Noyau temps réel | `VibeOrganPlugins/src/dsp/PipeModel.h` (`Pipe::flue<Closed>`, `Pipe::read`, `Pipe::tick`) | Boucle jet + résonateur, enveloppes, sur-échantillonnage, rayonnement |
| Primitives | `VibeOrganPlugins/src/dsp/DspPrimitives.h` | `Biquad` (TDF-II), `Delay` (Lagrange 5 points), `Env` (ADSR linéaire) |
| Indices | `VibeOrganPlugins/src/dsp/NativeParameters.h` | `FlueParam` (17 valeurs), `FlueFilter` (6 biquads) |
| Compilateur | `VibeOrganPlugins/src/PipeCompiler.cpp` (`pipe()`) | Géométrie, retards, filtres, chiff, verrou du fondamental |
| Alimentation en vent | `VibeOrganPlugins/src/dsp/WindSupply.h`, `OrganEngineRender.cpp` | Chute de pression lente selon la charge (`windFactor`) |
| Diapason et tempérament | `VibeOrganPlugins/src/PitchResampler.h`, `OrganEngineControls.cpp` (`setTuning`) | Ré-échantillonnage après synthèse, une horloge par classe de hauteur |
| Référence Python | `python/flue_dsp.py` (`OrganJetDrive`) | Miroir du noyau, utilisé pour la calibration |
| Paramètres, bornes | `python/flue_tuning.py` (`PARAMS`), `OrganSchema.h` | 27 paramètres + géométrie + 7 correcteurs H2–H8 |
| Calibration | `python/tune_catalogue.py`, `python/revoice_flues.py`, `python/retune_factory.py` | Justesse (`lengthOffset`), timbre, niveau |
| Style | `python/tonal_styles.py` (`SPEECH`, `voiced_speech`) | Montée de pression par style (réglages existants) |

## 2. Description du noyau actuel

### 2.1 Boucle (une seule boucle de retard) [code]

Pour chaque échantillon interne (`PipeModel.h`, `flue<Closed>`) :

```
w      = windEnv.tick()                       // enveloppe de pression, 0..1
e      = chiffEnv.tick()                      // enveloppe du bruit d'attaque
breath = LP1(noise) · noiseAttack · e · excitationScale
input  = breath + feedback
d      = jet.tick(input)                      // retard du jet (fixe)
d     += jetTiltGain · (√(w/s) − 1) · jetTilt(d)   // instabilité ajoutée en déc. 2026
j      = HP2( tanh(driveAmt·d + jetBias) − tanh(jetBias) )
y      = bore.tick(j)                         // retard du tuyau
raw    = ±BoreLoss(y) · loopBoost · pressure · windFactor · w · feedbackScale
ouvert : feedback = 0,1·raw + 0,9·Peak_f0(raw) ; source = breath + raw
fermé  : feedback = raw ;                      source = input
sortie = tanh(LP1_rad(HP2_out(source))) · outputLevel
```

- Le jet et le tuyau sont **deux retards en série dans la même boucle**. Le compilateur fixe `bore = période·lengthRatio + (lengthOffset + correction d'extrémité)` et `jet = période·jetRatio + jetOffset` (`PipeCompiler.cpp`, l. 82–84).
- La période de boucle vaut une période du son (tuyau ouvert), ou une demi-période avec inversion de signe (tuyau fermé, `Closed ? -1 : 1`).

### 2.2 Excitation [code]

- Bruit blanc (xorshift) filtré par un passe-bas du premier ordre (`excCutoff`), multiplié par l'enveloppe de chiff et injecté à l'entrée du jet.
- Le chiff est mis en forme à la compilation (`chiffShape` : `chiff_db`, `chiff_periods`, `chiff_spread_db`).
- C'est un bruit large bande. Il ne contient **pas** de sons de bouche (edge tones) à des fréquences propres.

### 2.3 Guide d'ondes et conditions aux limites [code]

- Une ligne à retard unique représente l'aller-retour dans le tuyau.
- Les réflexions sont regroupées en un gain (`loopBoost`, multiplié à la compilation par l'atténuation visco-thermique de Kirchhoff) et un filtre `BoreLoss`.
- Tuyau ouvert : réflexion +1 sur la boucle complète. Tuyau fermé : −1 sur une demi-période, donc harmoniques impairs seulement. Les pairs sont mesurés entre −81 et −93 dB sous H1 [mesuré].
- La correction d'extrémité (0,6 r ou 0,6 (r + r_sortie)) n'agit que sur la longueur. Elle ne dépend pas de la fréquence.

### 2.4 Retards fractionnaires [code]

- `Delay` utilise une interpolation de Lagrange à 5 points sur un tampon en puissance de 2.
- `setDelay` recalcule les 5 coefficients quand le vent change (tremblant, `windPitch`). Sinon les coefficients restent ceux du compilateur.
- Le retard du jet ne varie qu'avec `windFactor` (alimentation, tremblant), jamais avec l'enveloppe d'attaque `w`.

### 2.5 Filtres de pertes [code]

- `BoreLoss` : Butterworth passe-bas d'ordre 2 à `min(lossMaxCutoff, f·lossRatio)`.
- `JetHighpass` : Butterworth passe-haut d'ordre 2 à `max(plancher, f·feedbackHighpassRatio)`.
- Tuyaux ouverts : `FundamentalMode`, un filtre en cloche à f (Q de 1,8 à 4 selon ka et la conicité). Il porte 90 % du retour. Le caractère `fundamental_lock` (flûtes harmoniques) le mélange avec l'identité.

### 2.6 Non-linéarités [code]

- `tanh(driveAmt·d + jetBias) − tanh(jetBias)` : forme du partage du jet sur le biseau. Le décalage `jetBias` joue le rôle de y0/b.
- `tanh` en sortie : saturation douce du rayonnement.
- Il n'y a pas de pertes non linéaires à la bouche (vena contracta, `v|v|`).

### 2.7 Chiff [code]

- Le chiff est l'enveloppe ADSR `chiffEnv` (attaque, décroissance, palier `noiseSustain`, relâchement) qui module le bruit d'entrée.
- Sa durée vaut `chiff_periods` (20 périodes ; 45 pour les bourdons). Son niveau vaut `chiff_db`, et il varie d'un tuyau à l'autre (`chiff_spread_db`).

### 2.8 Modèle de vent [code]

- **Enveloppe d'attaque `windEnv`** : montée linéaire jusqu'à 1 en `clamp(2 périodes, 3–30 ms)·windAttack`, descente linéaire jusqu'au palier `windSustain` en `clamp(3 périodes, 5–60 ms)·windDecay`. Le palier sous la crête crée la surpression du pied.
- `w` ne multiplie que le **gain de boucle**. Il n'agit ni sur la vitesse du jet ni sur son retard.
- **Alimentation `WindSupply`** : régulateur du premier ordre (récupération 0,18 s) qui fait baisser la pression jusqu'à 15 % selon l'ouverture totale. Elle donne `windFactor`, qui agit sur le gain et, si `wind_pitch_cents` ≠ 0, sur le retard du jet (∝ p^-e).
- **Instabilité du jet** (déc. 2026) : pendant la surpression, un passe-haut (tuyau ouvert) ou un passe-bande à 3 f (tuyau fermé) est ajouté au jet avec le poids `K·(retard du jet en périodes)·(√(w/s) − 1)`. C'est un substitut empirique à la vraie dépendance du jet à la vitesse.

### 2.9 Calibration automatique [code]

- **Justesse** : `tune_catalogue.py` mesure chaque jeu de paramètres unique à 48 kHz (référence Python, `VIBEORGAN_NATIVE=0`). La seule correction appliquée est `lengthOffset`, avec une tolérance de 2 cents. Le rapport `docs/CATALOGUE_TUNING.json` est vérifié par `test_catalogue`.
- **Harmonisation des exemples** : `revoice_flues.py` corrige le chiff, la justesse (0,1 cent), le timbre (lissage de H2–H8) et le niveau perçu (ISO 226).
- **Reproductibilité** : `test_zones` régénère les exemples et les compare à 1e-14. Toute modification du noyau qui change la phase de boucle désaccorde donc tous les tuyaux, oblige à recalibrer et à régénérer le catalogue.

### 2.10 Sur-échantillonnage [code]

- Facteur 1 jusqu'à 2 kHz, 4 jusqu'à 7 kHz, 8 jusqu'à 12,5 kHz, 16 au-delà (fréquence ramenée à 48 kHz). Anches : toujours 4.
- Décimation par un Butterworth d'ordre 8 à 0,45·sr, appliqué à chaque sous-échantillon.
- Les retards sont exprimés en échantillons internes. Toutes les notes mesurées (MIDI 36–84, ≤ 1 047 Hz) tournent au facteur 1 [mesuré].

### 2.11 Diapason et tempérament [code]

- Les tuyaux sont compilés en tempérament égal à La 440 Hz.
- `setTuning(a4, temperament)` règle des **bus de ré-échantillonnage** : un seul en tempérament égal, un par classe de hauteur sinon (`PitchResampler.h` : FIR de 64 points, 1 024 phases). Les rapports vont de 392 à 470 Hz, avec quatre tempéraments.
- Conséquence : la physique du jet ne voit jamais le diapason. Les durées d'attaque sont seulement mises à l'échelle du rapport, au plus 7 %.

## 3. Mécanismes qui empêchent une compétition naturelle des modes

Classés par importance supposée. Les deux premiers sont, à notre avis, les causes principales [hypothèse, à vérifier à l'étape 3].

1. **Le retard du jet est fondu dans la longueur de boucle** [code]. Le jet et le tuyau ne forment qu'un retard total, accordé sur la période (calibration de `lengthOffset`).
   - Tous les harmoniques satisfont donc la condition de phase en même temps, et le choix du mode ne se fait que par les gains.
   - Dans un vrai tuyau, le jet ajoute une phase propre, n·ω·τ avec τ = W/c_p, qui diffère pour chaque mode et qui définit le régime. Cette phase ne fait pas partie de la longueur acoustique.
   - Vérifié en déc. 2026 : après réaccord, `jetRatio` n'a aucun effet sur la sélection des modes.
2. **La vitesse du jet ne suit pas la pression** [code]. `w` est un gain. Le retard du jet reste fixe pendant l'attaque, alors que U_j = √(2p/ρ) monte avec la pression du pied.
   - Le nombre de Strouhal réduit θ = U_j/(f·W) reste donc constant pendant l'attaque.
   - Le passage transitoire vers le mode suivant pendant une surpression (sur-souffle, Nolle & Finch 1992) ne peut pas apparaître de lui-même ; d'où l'ajout empirique `jetTilt`.
3. **Le filtre `FundamentalMode` des tuyaux ouverts** [code] retire au retour 90 % de tout ce qui n'est pas le fondamental. Il atténue fortement le gain de boucle de H2 et rend son avance difficile, sauf quand `fundamental_lock` < 1.
4. **Il n'y a pas de dérivée temporelle dans la source** [code]. Dans le jet-drive, la pression source vaut ρ·δd/(W·H)·dQ/dt, soit un gain proportionnel à ω qui favorise les modes élevés. Ici, la sortie du `tanh` est injectée telle quelle, puis passe dans le passe-bas `BoreLoss`.
5. **`BoreLoss` d'ordre 2** [code]. Les pertes d'un tuyau réel croissent en √ω (visco-thermiques) et en ω² (rayonnement). Le Butterworth coupe plus fort au-delà de sa fréquence de coupure. Son déphasage décale aussi les résonances supérieures, ce qui rend la boucle légèrement inharmonique ; seul le fondamental est réaccordé.
6. **Excitation large bande sans sons de bouche** [code]. Les précurseurs réels sont des sons de bouche (edge tone accroché à un mode du tuyau, Castellengo 2004), à des fréquences précises. Ici, c'est le bruit filtré qui lance tous les modes en même temps.
7. **Montée de pression linéaire** [code]. Le pied réel monte à peu près exponentiellement, avec des oscillations de la laye pour une ouverture brusque (Castellengo 2004). Ce point est secondaire pour la compétition [hypothèse].
8. **Pas de pertes non linéaires à la bouche** [code]. Le terme −ρ·v|v|/(2·α_vc²) limite l'amplitude du fondamental en régime établi et influence les seuils de changement de régime (Auvray et al. 2016). Son absence est compensée par le `tanh`.

## 4. Points à préserver

- La justesse calibrée (catalogue, tolérance 2 cents) et la reproductibilité des exemples (`test_zones`).
- Le comportement des anches (hors sujet, non modifié).
- La référence Python (`flue_dsp.py`) et la comparaison des coefficients (`compare_native_coefficients.py`), conformément à `AGENTS.md`.
- Le budget CPU : environ 100 ns par trame native pour un tuyau au facteur 1, dont 50 à 60 ns pour le noyau physique [mesuré, `organ_pipe_profile`].
- Le format de banque : toute nouvelle donnée par tuyau impose une nouvelle version de `ORGAN_NATIVE_n` et la lecture des anciennes.
