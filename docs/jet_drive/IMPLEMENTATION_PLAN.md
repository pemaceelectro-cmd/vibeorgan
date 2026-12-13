# Plan d'implémentation — jet-drive simplifié pour les tuyaux à bouche

Ce document est une proposition. Rien n'est implémenté à l'étape 1. Les choix marqués **[hypothèse]** seront vérifiés aux étapes 2 et 3.

## 1. Objectif

Faire naître la compétition des modes de la physique du jet, au lieu de l'ajout empirique `jetTilt` :
- H2 qui monte avant le fondamental dans certains tuyaux ouverts ;
- H3 qui monte avant le fondamental dans certains tuyaux fermés ;
- un retour naturel au régime établi ;
- une attaque qui dépend de la pression et de l'harmonisation (hauteur de bouche, lumière, décalage du biseau, montée de pression).

## 2. Principe : séparer le jet du résonateur

Aujourd'hui le retard du jet est additionné au retard du tuyau dans une boucle accordée sur la période, ce qui supprime toute sélection de mode par la phase ([01_AUDIT.md](01_AUDIT.md), § 3). La proposition :
- conserve le **résonateur** existant : ligne à retard, `BoreLoss`, réflexion à l'extrémité, atténuation visco-thermique, correction d'extrémité ;
- remplace la réflexion implicite à la bouche par une **jonction de bouche** où agit la source du jet-drive.

### 2.1 Ondes à la bouche

Notations (pression normalisée par la pression nominale du pied, vitesse par la vitesse nominale du jet) :
- p⁻(n) : onde qui revient de l'extrémité, après l'aller-retour dans le tuyau. Elle vaut `∓BoreLoss(bore.tick(p⁺))`, avec −1 pour une extrémité ouverte et +1 pour une extrémité fermée (calotte, bourdon).
- p⁺(n) : onde qui repart de la bouche vers l'extrémité.
- Z_c = ρc/S, l'impédance caractéristique (S d'après `boreDiameter`).

À la bouche, la fenêtre impose une différence de pression Δp entre l'intérieur du tuyau et l'extérieur, dont la pression acoustique est prise nulle (rayonnement de la bouche négligé dans la jonction, conservé dans le filtre de sortie) :

```
p_bouche = p⁺ + p⁻ = Δp
v_ac     = (p⁺ − p⁻) / Z_c = (Δp − 2·p⁻) / Z_c
```

- Sans source (Δp = 0), on retrouve p⁺ = −p⁻, la réflexion −1 de l'extrémité ouverte que la boucle actuelle intègre implicitement : boucle +1 pour un tuyau ouvert, −1 pour un tuyau fermé. Le résonateur reste donc identique.
- La vitesse acoustique à la bouche se déduit de l'onde retour et de la source, sans modèle modal [hypothèse : bouche courte devant la longueur d'onde, rayonnement de bouche négligé dans la jonction].

### 2.2 Source du jet (Auvray et al. 2016, éq. 9–17, sans perturbation symétrique)

```
P(t)   = pression du pied (nouveau modèle de montée, § 2.3) × windFactor
U_j(t) = √P(t)                                    (normalisé ; Bernoulli)
τ(t)   = W / (c·U_j(t))       c = jetConvection ≈ 0,4–0,5
η(t)   = h · e^{α W} · v_ac(t − τ(t)) / U_j(t)   α = jetGrowth / h ≈ 0,3/h
Δp_src = K_s · U_j(t) · d/dt[ b·tanh((η − y0)/b) ]   b = 2h/5, K_s ∝ ρ·δd/W
Δp_los = −K_l · v_ac·|v_ac|                       K_l ∝ ρ/(2·α_vc²)
Δp     = Δp_src + Δp_los
```

- **Retard du jet variable** : `Delay` existant, lecture fractionnaire (Lagrange 5 points). Les coefficients ne sont recalculés que lorsque U_j change, c'est-à-dire pendant l'attaque, le relâchement et le tremblant. τ est borné : U_j ≥ 0,05 en vitesse normalisée.
- **Dérivée** : différence première, ou dérivée bilinéaire suivie d'un passe-bas [hypothèse, étape 2]. Elle apporte le gain ∝ ω qui favorise les modes supérieurs.
- **Terme quadratique** : v_ac dépend de Δp_los(v_ac), ce qui forme une boucle algébrique. La forme fermée suivante la résout sans itération :

  ```
  a = Δp_src − 2p⁻
  v = sgn(a)·(√(Z_c² + 4K_l|a|) − Z_c)/(2K_l)
  ```

  Δp_src ne dépend que de valeurs retardées (τ ≥ 1 échantillon), donc il n'y a pas d'autre boucle algébrique.
- **Turbulence et chiff** : du bruit est ajouté à η (turbulence du jet, ∝ U_j) et à la pression d'entrée (chiff existant, conservé).
- **Garde-fous** :
  - plancher sur U_j ;
  - passe-bas sur la perturbation du jet (α_i décroît au-delà d'un Strouhal ≈ 1) pour éviter les régimes éoliens à haute fréquence [hypothèse] ;
  - le test de finitude existant (`reset` sur NaN) est conservé.

### 2.3 Pression dans le pied

Un modèle de montée remplace `windEnv` pour le jet-drive : ordre 1, ou ordre 2 amorti pour représenter la surpression.
- Constante de temps : `footPressureRise`.
- Surpression : dérivée de `windSustain`/`windDecay` pour garder la compatibilité des styles.
- `windFactor` (alimentation, tremblant) multiplie P.

La vitesse U_j = √P agit à la fois sur le retard τ, l'amplitude du jet et le gain de la source : la sélection des modes dépend de la pression.

### 2.4 Pourquoi la compétition des modes devrait apparaître [hypothèse]

- La phase de boucle du mode n contient n·ω1·τ. Avec θ = U_j/(f·W) et c ≈ 0,4, on a τ/T = 1/(c·θ). Le `jetRatio` actuel de 0,42 correspond à θ ≈ 6, cohérent avec θ > 4 en jeu normal (Terrien et al.).
- Pendant une surpression, U_j monte, τ diminue et la condition de phase de H2 (ou H3) se rapproche de son optimum : le tuyau tend vers le régime supérieur, puis revient quand la pression retombe. C'est le mécanisme du sur-souffle décrit par Pykett et par Nolle & Finch.
- Le terme d/dt donne aux modes supérieurs un gain plus fort. Leur bande passante plus large (ω_n/Q_n) les fait aussi monter plus vite en temps absolu.
- Le filtre `FundamentalMode` disparaît du chemin jet-drive : la sélection du mode vient de la phase du jet. `fundamental_lock` devient sans objet pour ces voix.

## 3. Paramètres

Les huit paramètres de `paramètres.txt` correspondent exactement aux grandeurs du modèle :

| Paramètre | Grandeur | Plage envisagée [hypothèse] | Effet attendu |
|---|---|---|---|
| `jetHeight` | h, hauteur de la lumière (rapportée au diamètre ou en mm) | 0,2–1,5 mm | Jet épais : gain plus faible, plus de souffle |
| `cutUp` | W, hauteur de bouche (rapport W/h, ou W/diamètre) | W/h 2–12 | Fixe θ, donc le régime ; bouche haute = son plus fondamental, attaque plus lente |
| `labiumOffset` | y0/b | −1 à 1 | Asymétrie : harmoniques pairs, vitesse de démarrage |
| `jetConvection` | c = c_p/U_j | 0,3–0,6 | Phase du jet |
| `jetGrowth` | α_i·h | 0,1–0,5 | Gain du jet |
| `footPressureRise` | constante de temps de la montée dans le pied | 1–100 ms | Pied ouvert ou fermé : précurseurs |
| `mouthLoss` | 1/α_vc² (pertes de la vena contracta) | 0–3 | Limite l'amplitude, seuils de changement de régime |
| `turbulence` | niveau du bruit du jet | 0–1 | Souffle entretenu |

- Les paramètres existants `pressure`, `lengthRatio`, `lengthOffset`, `boreDiameter`, `boreTaper`, `lossRatio`, `lossMaxCutoff`, `radiationCutoff`, `outputHighpass`, `outputLevel`, les correcteurs H2–H8 et le chiff gardent leur rôle.
- `jetRatio`, `jetOffset`, `driveAmt`, `jetBias`, `loopBoost` et `feedbackScale` n'interviennent plus dans le chemin jet-drive. Ils restent pour l'ancien modèle.
- La largeur de bouche H s'élimine du rapport Δp_src/Q quand Q ∝ H. Elle n'est utile que pour le niveau rayonné.

## 4. Compatibilité

- **Sélection par voix** : une nouvelle valeur active le jet-drive, par exemple un champ de caractère `jet_drive` (0/1) ou une ligne de paramètres étendue. Les voix existantes gardent l'ancien noyau, au bit près.
- **Banque** : ajout des huit paramètres par tuyau, donc `ORGAN_NATIVE_7`. Les versions 1 à 6 restent lisibles. Fichiers : `OrganDocument.cpp`, `OrganSchema.h`, `PipeCompiler.cpp`, `PipeModel.h`, `NativeApi`, `bank_io.py`, `native_pipe.py`, `compare_native_coefficients.py`.
- **Référence Python** : nouvelle classe à côté d'`OrganJetDrive` dans `flue_dsp.py` (exigence d'`AGENTS.md`), comparée au natif à un niveau de tolérance défini.
- **Justesse** : la phase de la jonction change. Il faudra un réaccord de `lengthOffset` pour chaque voix jet-drive et un nouveau rapport `CATALOGUE_TUNING.json` pour ces voix.
- **Anches** : aucun changement.

## 5. Coût

- Ajouts par échantillon interne : un `sqrt` pour U_j (constant en régime établi), le recalcul des coefficients de Lagrange (seulement quand U_j varie), une lecture fractionnaire, un `tanh`, une dérivée, une racine pour le terme quadratique et un tirage de bruit. On retire un biquad (`FundamentalMode`) et le `jetTilt`.
- Estimation [hypothèse] : +20 à +40 ns par trame native au facteur 1, sur 95 à 105 ns aujourd'hui (`organ_pipe_profile`, [BASELINE_RESULTS.md](BASELINE_RESULTS.md)).
- Mémoire : un tampon de vitesse pour le retard du jet, de la taille du tampon du jet actuel. Pas de hausse notable, puisque le retard du jet actuel disparaît.

## 6. Étapes suivantes (prompt2 à prompt5)

1. **Étape 2 — implémentation**
   - Prototype Python (référence), puis noyau C++ derrière la sélection par voix.
   - Pression du pied, vitesse du jet, propagation, interaction avec le biseau, couplage au résonateur.
   - Vérifications : signe de la source (sens de démarrage), stabilité, justesse d'un Principal 8'.
2. **Étape 3 — transitoires et compétition des modes**
   - Outil d'analyse : enveloppes par harmonique (déjà dans `jet_drive_baseline.py`).
   - Balayages de θ, h, y0, montée de pression ; tuyaux ouverts et fermés ; chiff et turbulence.
3. **Étape 4 — harmonisation**
   - Valeurs physiques par famille (principaux, flûtes, bourdons, gambes) d'après la littérature et l'écoute.
   - Fichiers, préréglages, interface, réaccord.
4. **Étape 5 — optimisation et validation finale**
   - Benchmarks (`organ_pipe_profile`, `jet_drive_baseline.py --compare`), profilage, audit temps réel, audit acoustique, intégration.

## 7. Critères de réussite proposés

- En régime établi : écart de justesse ≤ 2 cents après réaccord (tolérance du catalogue), stabilité ≤ 0,1 cent (écart-type), pas de régime éolien sur MIDI 24–108.
- Attaque d'un tuyau ouvert en style classique : avance de H2 de 1 à 5 périodes dans le médium, crête de H2 ≤ +4 dB au-dessus de son niveau tenu (Castellengo 2004, et l'écoute du 13 décembre 2026).
- Tuyaux fermés : avance de H3 possible dans la basse et le médium, sans régime bloqué sur la douzième.
- CPU : ≤ +40 % par tuyau au facteur 1.
