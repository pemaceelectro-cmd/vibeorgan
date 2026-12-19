# Étape 2 — Modèle jet-drive implémenté

Ce document décrit les équations effectivement implémentées dans le noyau natif, leurs différences avec le modèle scientifique ([ACOUSTIC_REFERENCES.md](ACOUSTIC_REFERENCES.md)), et les mesures faites à la fin de l'étape 2. Les résultats sont marqués **[mesuré]**, les choix non vérifiés **[hypothèse]**.

> **Mis à jour à l'étape 3** ([03_TRANSIENTS.md](03_TRANSIENTS.md)). Les équations ci-dessous sont celles du code actuel :
> - pertes physiques du résonateur ;
> - impulsion d'arrivée du jet dans la source ;
> - chiff entendu à travers le jet seulement ;
> - accord par équilibrage harmonique ;
> - nouvelles valeurs par défaut de `jet_height` et `jet_convection`.
>
> Les mesures de la section 5 restent celles de l'étape 2, avant ces corrections.

## 1. Sélection et compatibilité

- Le jet-drive est choisi **voix par voix** par le champ de caractère `jet_drive` (0 ou 1). À 0, l'ancien noyau `Pipe::flue` est utilisé ; il est identique au bit près [mesuré : `jet_drive_test`, `test_jet_drive.py`, `voice_character_regression`].
- Les huit paramètres de `paramètres.txt` sont des champs de caractère, valables pour toute la voix. Ils n'agissent que si `jet_drive = 1` ; leurs valeurs par défaut sont donc des valeurs physiques et non des contournements.

| Champ | Grandeur | Défaut | Plage |
|---|---|---|---|
| `jet_height` | h / W (épaisseur du jet rapportée à la hauteur de bouche) | 0,35 (0,25 à l'étape 2 ; voir 03, § 3) | 0,05–1 |
| `cut_up` | W, en multiple de la longueur de jet écrite dans la banque (`jetRatio`/f + `jetOffset`) | 0,7 | 0,2–3 |
| `labium_offset` | y0 / h | 0,1 (Auvray, tableau 1) | −1 à 1 |
| `jet_convection` | c_p / U_j | 0,5 (0,4 à l'étape 2 ; voir 03, § 3) | 0,2–0,7 |
| `jet_growth` | α_i·h | 0,3 | 0,05–1 |
| `foot_pressure_rise` | constante de temps du pied (ms) | 4 | 0,2–200 |
| `mouth_loss` | 1/α_vc² | 2,8 (α_vc = 0,6) | 0–10 |
| `turbulence` | turbulence du jet | 0,1 | 0–1 |

- **Format** : la banque native passe à `ORGAN_NATIVE_7`. Chaque tuyau ajoute, après sa ligne de caractère, un enregistrement jet-drive : `0`, ou `1` suivi de 13 coefficients. Les versions 1 à 6 se lisent toujours : les états de plug-in enregistrent la banque compilée.
- **API à un tuyau** : `vo_pipe_open_character` accepte 21 valeurs, ou 8, 9, 11 et 12 comme avant.
- **Interfaces** :
  - Studio natif affiche les nouveaux champs dans la liste générique du caractère ; seuls leurs libellés ont été ajoutés dans `editors.tcl`.
  - Le panneau Python ne les montre pas encore (étape 4).
- **Référence Python** : à ce stade, `flue_dsp.py` ignorait `jet_drive` et aucun exemple n'activait le jet-drive. Depuis, `jet_drive.py` porte désormais le jet-drive en Python (`VIBEORGAN_NATIVE=0` et édition autonome), comparé au natif échantillon par échantillon par `test_python_synthesis.py`.
- **Tuyaux à anche** : aucun changement.

## 2. Unités

- Le compilateur (`PipeCompiler.cpp`, `jetDrive`) calcule la géométrie en unités SI.
- Le noyau travaille en unités normalisées :
  - les pressions sont rapportées à la pression nominale du pied P0 ;
  - les vitesses sont rapportées à la vitesse nominale du jet U0.

| Grandeur | Expression | Exemple Principal C4 [calculé] |
|---|---|---|
| P0 | 750 Pa × `pressure` (750 Pa : `WindSupply` nominal) | 487 Pa |
| U0 | C_d·√(2·P0/ρ), C_d = 0,9, ρ = 1,2 kg/m³ | 25,7 m/s |
| W | 0,4·U0·`cut_up`·(`jetRatio`/f + `jetOffset`) | 11,5 mm |
| τ0 | W / (`jet_convection`·U0), au moins 3 échantillons internes | 1,12 ms (0,29 période) |
| h, b, y0 | `jet_height`·W ; 2h/5 ; `labium_offset`·h | 2,9 mm ; 1,15 mm ; 0,29 mm |
| D, largeur de bouche | 2 × rayon du compilateur ; πD/4 | 35,4 mm ; 27,8 mm |

Le paramètre `pressure` fixe l'échelle physique (W, h) et le niveau rayonné ∝ P0. Il ne modifie pas le régime : θ reste celui de la voix, puisque W suit U0, comme le règle un harmoniste.

## 3. Équations implémentées (`Pipe::jetFlue`, `PipeModel.h`)

Chaque échantillon interne, au suréchantillonnage existant (×1, 4, 8 ou 16) :

1. **Pression dans le pied.**
   - La pression de laye derrière la soupape vaut p_c = (1 + ρ_t)·g·windFactor, où :
     - g est l'enveloppe de vent existante divisée par son niveau tenu (`windSustain`). On garde ainsi la soupape, la surpression et le relâchement des styles d'attaque, sans les dupliquer.
     - windFactor regroupe le réservoir, le tremblant et la dérive.
     - ρ_t = 0,5 est la perte du trou de pied, (A_jet/A_pied)². C'est une **[hypothèse]**.
   - Le pied est un volume rempli par l'orifice du pied et vidé par la lumière, deux orifices de Bernoulli :

     ```
     dp/dt = K_f·[ s(p_c − p)/√ρ_t − q(p) ]    s(x) = x/√(|x|+ε),  q(p) = p/√(p+ε),  ε = 1e-4
     K_f = 2ρ_t / ((1+ρ_t)·foot_pressure_rise)
     ```

     K_f donne exactement la constante de temps `foot_pressure_rise` en petit signal, et p = 1 à l'équilibre.
   - L'intégration est un Euler linéairement implicite (Rosenbrock), stable pour toute constante de temps.
   - p ≥ 0. L'état est conservé lors d'une réattaque : seul un tuyau silencieux est remis à zéro.
2. **Vitesse du jet** (Bernoulli) : u = √p, donc U_j = C_d·√(2ΔP/ρ) en unités physiques. À pression nulle, u = 0.
3. **Propagation.**
   - Le jet porte une phase de convection Φ(t) = ∫ u/τ0 dt, comptée en traversées de bouche.
   - La perturbation qui atteint le biseau est celle émise au temps t_e tel que Φ(t) − Φ(t_e) = 1, ce qui revient à ∫_{t_e}^{t} c_p·U_j dt = W.
   - Cette formulation **intégrale** est exacte quand la vitesse varie pendant l'attaque. La formule τ = W/(γ·U_j(t)) ne l'est pas : elle est infinie à pression nulle.
   - L'indice d'émission avance de façon monotone. La lecture est une interpolation de Lagrange d'ordre 3, avec une fraction continue, donc sans saut de retard.
   - **Mémoire** : tampon circulaire de 2 × N doubles, avec N ≥ 8·τ0 (puissance de deux) ; la perturbation est donc suivie jusqu'à u = 1/8. Au-delà, l'indice est borné.
   - **Pression nulle** : Φ n'avance plus et la source est nulle (∝ u).
4. **Perturbation et amplification.**
   - La déviation à la lumière vaut η0/h = v_ac/max(u, 0,05), plus la turbulence `turbulence`·0,05·min(u, 1)·bruit.
   - Au biseau, elle vaut (η − y0)/b = A·[η0/h]_retardé − y0/b, avec A = (5/2)·e^{α_i W} = 2,5·e^{jet_growth/jet_height}.
   - La bande d'instabilité du jet est représentée par un passe-bas du 1er ordre à ω_c = u·U0/h, soit kb ≈ 1.
5. **Source et biseau.**
   - Le débit qui entre dans le tuyau est Q_in ∝ u·(1 + tanh((η − y0)/b + souffle)).
   - Δp_src = κ·d/dt[u·(1 + tanh(…))], avec κ = 2C_d²·δ_d·b/(W·U0) et δ_d = (4/π)·√(2hW). En régime tenu (u constant), c'est κ·u·d tanh/dt, comme à l'étape 2.
   - Le terme (1 + tanh)·du/dt est l'impulsion du jet qui arrive (ou disparaît). Il a été ajouté à l'étape 3 : c'est lui qui amorce l'oscillation sans bruit.
   - La dérivée est une différence première.
   - Le bruit d'attaque existant (chiff) est ∝ u et dévie le jet. Depuis l'étape 3, il n'est plus ajouté au son rayonné : on l'entend par le jet et le résonateur, sans double comptage.
6. **Jonction de bouche et résonateur.** (Couplage legacy, par défaut. Le couplage expérimental par impédance de l'étape 6 ajoute le rayonnement de la bouche dans cette jonction : voir `06_IMPEDANCE_COUPLING.md`.)
   - Avec p⁻ l'onde de retour (−1 pour une extrémité ouverte, +1 pour une calotte) × atténuation × `BoreLoss`. Le guide d'ondes est celui de l'ancien résonateur. Depuis l'étape 3, `BoreLoss` d'un tuyau jet-drive n'est plus le Butterworth écrit dans la banque mais des pertes physiques (paroi ∝ √f, rayonnement ∝ (kr)²) : voir 03, § 2 :

     ```
     M·dv/dt = Δp_src − K·v|v| − p_bouche,    p_bouche = z·v + 2p⁻,    p⁺ = z·v + p⁻
     z = 2C_d²·c0·W/(U0·D)        (aire du tuyau / aire de la bouche = D/W)
     M = 2C_d²·W/U0               (inertance de la fenêtre, longueur effective W) [hypothèse]
     K = C_d²·mouth_loss
     ```

   - En Euler implicite : v = 2a/(z_t + √(z_t² + 4K|a|)), avec a = Δp_src − 2p⁻ + M·f_s·v_prec et z_t = z + M·f_s.
   - Cette forme rationalisée évite la perte de précision. Il n'y a pas de boucle algébrique : la source ne dépend que d'échantillons passés.
7. **Rayonnement** : y = tanh(passe-bas(passe-haut(A·v·P0/500 Pa)))·`outputLevel`, avec les filtres existants. Viennent ensuite le rayonnement, les correcteurs H2–H8 et le décimateur, inchangés.

### Accord analytique

- Le retard du résonateur est calculé au chargement pour que la phase de boucle soit nulle à f. La boucle comprend :
  - le retard ;
  - `BoreLoss` et la réflexion d'extrémité ;
  - la réflexion de bouche −(z − Y − R + N·G)/(z + Y + R − N·G), où :
    - Y est l'inertance discrétisée ;
    - G est le jet linéaire (différence, passe-bas, retard de convection) ;
    - N est le gain du fondamental de la tanh autour de y0 (fonction descriptive, 256 points) ;
    - R = 8K·V/(3π) est la résistance équivalente des pertes quadratiques.
- L'amplitude V est la plus petite qui donne un gain de boucle égal à 1, ce qui correspond au régime tenu.
- Sans le terme R, l'erreur était de −9 à −17 cents ; avec R, elle tombe à ±1,3 cent [mesuré].
- **Étape 3 : équilibrage harmonique** (`harmonicBalance`).
  - Le retard est ensuite affiné sur 6 harmoniques et la moyenne, échantillonnés 64 fois par période. Les inconnues sont X0…X6 et D, résolues par Newton amorti en partant de la fonction descriptive.
  - La fonction descriptive ignore l'effet des harmoniques sur la perte quadratique de bouche : jusqu'à −7 cents sur le Bourdon.
  - Avec l'équilibrage, l'erreur reste sous 0,2 cent de MIDI 36 à 96 [mesuré, 03, § 7].
  - En cas d'échec de Newton, on garde la fonction descriptive.
  - Coût : environ +0,75 ms de compilation par tuyau jet-drive [mesuré].
- `lengthRatio` et `lengthOffset` ne servent pas en jet-drive. Le réaccord par `tune_catalogue` est prévu à l'étape 3 ou 4.

## 4. Différences avec le modèle scientifique

| Point | Auvray et al. 2016 | Implémentation | Raison |
|---|---|---|---|
| Résonateur | Somme modale ajustée sur la mesure | Guide d'ondes existant. Pertes physiques : paroi × 2 (√f) et rayonnement × 3 (ouvert) ou × 1 (bouché), en passe-bas du 1er ordre ajusté sur les modes 1 et 3 [hypothèse calibrée, 03, § 2] | Conserver le guide d'ondes, l'accord et le suréchantillonnage ; le Butterworth de la banque amortissait trop les modes supérieurs (Q₂/Q₁ ≈ 0,3) |
| Signe de la source | Éq. 15 et 17 de signes opposés | Signe tel que le fondamental existe pour τ/T < 0,5, soit θ > 4 [mesuré, prototype] | Cohérent avec Terrien et al. (θ > 4 en jeu normal) |
| Retard du jet | W/c_p constant | Intégrale de convection à vitesse variable | Attaque et pression nulle |
| Bande du jet | α_i constant | Passe-bas à U_j/h | Sans lui, oscillation parasite vers 13 kHz : la boucle directe jet → bouche a un gain ∝ ω [mesuré, prototype] |
| Inertance de bouche | Incluse dans l'admittance mesurée | Longueur effective W [hypothèse] ; le reste de la correction de bouche est dans le retard accordé | Borne la boucle directe à haute fréquence ; la formule à bride (≈ 0,9·√(aire de la bouche)) dépassait le quart d'onde des bourdons aigus |
| W | Mesuré | Déduit de la longueur de jet écrite × `cut_up` | Garder le réglage note à note de l'harmoniste |
| Pied | Pression imposée | Volume à deux orifices | Montée et réattaques physiques |
| Bruit | Absent | Turbulence dans η, chiff ∝ U_j (par le jet seulement) | Souffle ; l'amorçage vient de l'impulsion d'arrivée du jet |

## 5. Mesures de l'étape 2 (avant les corrections de l'étape 3)

Voix d'exemple `01 Principal` et `02 Bourdon`, caractère d'origine plus `jet_drive = 1`, rendu sec natif à 48 kHz. Toutes ces valeurs sont **[mesuré]**.

### Démarrage, justesse, niveau

| Voix | MIDI | Niveau (dB, ancien) | Justesse (cents) | t50 de H1 (périodes, ancien) |
|---|---|---|---|---|
| Principal | 36 | −12,3 (−13,9) | +0,6 | 64 (12,6) |
| Principal | 48 | −13,0 (−14,2) | +1,0 | 45 (9,4) |
| Principal | 60 | −19,0 (−19,6) | +1,1 | 31 (7,3) |
| Principal | 72 | −21,0 (−23,3) | +0,6 | 33 (9,6) |
| Principal | 84 | −25,5 (−25,7) | +1,0 | 27 (5,8) |
| Bourdon | 36 | −17,6 (−16,3) | −0,2 | 16 (5,6) |
| Bourdon | 48 | −17,9 (−16,7) | −0,1 | 13 (3,1) |
| Bourdon | 60 | −22,4 (−21,5) | −0,1 | 8 (2,6) |
| Bourdon | 72 | −26,8 (−25,9) | +0,1 | 11 (2,6) |
| Bourdon | 84 | −29,5 (−28,5) | +0,4 | 8 (2,6) |

- Sur MIDI 36–108, la justesse est de ±1,3 cent, sauf C1 et F♯1 du Principal (−2,3 et −3,3 cents), qui ne sont pas encore établis à 1,5 s.
- **Spectre tenu** :
  - Principal C4 : H2 −9, H3 −18, H4 −25 dB ;
  - Bourdon C4 : H2 −40, H3 −17 dB. Les harmoniques pairs sont faibles, comme il se doit pour un tuyau fermé.
- L'attaque est 3 à 6 fois plus lente que celle de l'ancien noyau. Elle se situe dans la plage de Keeler (25–50 périodes) mais est lente dans la basse du Principal (≈ 1 s à C2). C'est à traiter à l'étape 3.

### Robustesse

- **Vent nul** : silence (< −70 dB), aucune valeur non finie.
- **Vent de 0,1 à 4 × nominal, paliers aléatoires 0–3 toutes les 10 ms, tremblant ±15 %, réattaques toutes les 120 ms** : sortie finie et bornée.
- **Hauteur et pression** : la hauteur monte avec la pression :
  - +14 cents à 1,5 × pour le Principal C4 ;
  - +44 cents pour le Bourdon C4.
- **Paramètre `pressure`** de 0,01 à 4 : sortie finie.
- **Toutes les voix d'exemple** (MIDI 12–127, `jet_drive = 1`) :
  - 0 échec de compilation, 0 sortie non finie ;
  - 11 notes muettes à 0,5 s : Gambe, Salicional, flûtes graves, etc. Leur `jetRatio`, réglé pour l'ancien noyau, donne une géométrie absurde ; par exemple, la Gambe a W > D. Leur harmonisation est prévue à l'étape 4.

### Relâchement

- Le son décroît avec le Q passif du résonateur conservé, puisque le jet ne coupe plus le gain de boucle comme le faisait l'enveloppe `w` de l'ancien noyau.
- Temps pour −20 dB : Principal C2 / C4 / C6 = 422 / 170 / 28 ms, contre 111 / 28 / 23 ms pour l'ancien noyau. Bourdon : 216 / 52 / 28 ms.
- La remontée de H2 au relâchement est de +1,6 à +3,2 dB.
- Le Q effectif est d'environ 60 à C4. Un Q réaliste se situe vers 30–40 [à confirmer], d'où des pertes de résonateur probablement trop faibles dans la basse.

### Coût

- Via ctypes, en blocs de 256 échantillons :
  - facteur 1 : 200–210 ns par échantillon de sortie, contre 150–165 ns pour l'ancien noyau, soit environ +45 ns ;
  - facteur 4 : 640–650 ns, contre 350–370 ns.
- Le surcoût du cœur physique est d'environ +45 % au facteur 1 : quatre racines, trois divisions, une interpolation cubique.
- L'optimisation est prévue à l'étape 5.

## 6. Limites connues

- **Régimes éoliens** :
  - Sous un vent faible et tenu (≈ 0,25 × nominal), le Principal C4 bascule à l'octave avec un niveau élevé. Le passage à τ/T ≈ 0,6 favorise H2.
  - Auvray et al. (§ 5.2) signalent ces régimes irréalistes dans le jet-drive. Un passe-bas du 2e ordre ne les supprimait pas et dégradait l'accord : il a été abandonné.
  - Point à traiter à l'étape 3.
- **Attaque lente** dans la basse du Principal, et **relâchement long** : voir plus haut.
- **Voix étroites** (Gambe, Salicional) et flûtes à `jetRatio` très faible : elles demandent leurs propres `cut_up`, `jet_height` et `jet_growth` (étape 4).
- **Référence Python** du noyau : absente à cette étape. Depuis, `jet_drive.py` porte désormais le jet-drive en Python (`VIBEORGAN_NATIVE=0` et édition autonome), comparé au natif échantillon par échantillon par `test_python_synthesis.py`.
