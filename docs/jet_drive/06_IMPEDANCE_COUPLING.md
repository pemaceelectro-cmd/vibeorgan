# Étape 6 : impédance caractéristique dans le couplage jet–résonateur

Suite de `05_RESONATOR_IMPEDANCE.md`. Cette étape concerne les tuyaux à bouche **jet-drive** (`jet_drive = 1`). La boucle d'origine (`jet_drive = 0`) et le modèle des anches ne changent pas.

**État.**
- Le code est compilé sous Windows (MSVC, `build/core`) et sous Linux (g++, `build/linux-release`), sans nouvel avertissement.
- À la demande de l'utilisateur, **aucun test ni aucune mesure n'a été exécuté**. Les chiffres marqués [calculé] viennent des formules, pas du rendu.
- Le § 7 donne la commande qui produit le bilan sonore ; ce bilan reste à faire.
- Le couplage par défaut est resté le couplage existant (« legacy ») pendant cette étape. Depuis l'étape 7, c'est le couplage par impédance (voir `07_GEOMETRY.md`, qui donne aussi les mesures).

## 1. Analyse de l'excitation existante

### 1.1 Nature de la source

La source du jet-drive est une **source de pression dipolaire** (modèle « jet-drive » de Verge et Fabre, repris par Auvray et al. 2016), placée en série dans la fenêtre de la bouche :

```
Δp_src = (ρ δ_d / (W L_m)) · dQ_j/dt,    Q_j = b L_m U_j (1 + tanh((η − y0)/b))
       = ρ δ_d b / W · d/dt[U_j (1 + tanh(…))]
```

- L_m est la largeur de la bouche et W sa hauteur (coupure) ; L_m disparaît de Δp_src.
- Dans le noyau, rapporté à P0 = ρU0²/(2C_d²), cela donne exactement le coefficient existant κ = 2C_d²·δ_d·b/(W·U0) (`jd.source`).
- Ce n'est ni une source de débit ni une excitation sans dimension : la source est une différence de pression de part et d'autre de la fenêtre, et le débit qui en résulte dépend de l'impédance que voit la bouche.

### 1.2 Grandeurs et conversions

Le noyau travaille en unités normalisées. Les conversions sont les suivantes :

| Grandeur physique | Variable du noyau | Conversion |
|---|---|---|
| Pression acoustique p (Pa) | p_n (ondes du guide, `bore`) | p = P0 · p_n |
| Vitesse dans la fenêtre de la bouche V (m/s) | v (`jd.velocity`) | V = U0 · v |
| Débit volumique acoustique signé U (m³/s) | — | U = A_m · V = A_m · U0 · v, avec A_m = W · L_m |
| Vitesse moyenne dans le corps u = U/S (m/s) | — | u = (A_m/S) · U0 · v (`PipeResonator::bodyVelocityRatio` = A_m/S) |
| Vitesse du jet U_j (m/s) | u_j (√ de la pression du pied) | U_j = U0 · u_j |
| Impédance en débit Z (Pa·s/m³) | z_n (pression/P0 par vitesse de bouche/U0) | z_n = Z · A_m · U0 / P0 |

Les trois vitesses sont distinctes :
- **u_j** (vitesse du jet) est fixée par la pression du pied. Elle convecte les perturbations et règle le débit du jet.
- **V** (vitesse acoustique dans la fenêtre) dévie le jet à la lumière : η0/h = V/U_j = v/u_j. C'est la réaction du résonateur sur le jet, déjà présente.
- **u = U/S** (vitesse moyenne dans le corps) est plus petite que V d'un facteur A_m/S (0,33 pour un Principal C4, 0,17 pour un Bourdon C4 [calculé]). Elle n'agit pas sur le jet. Elle n'est donc pas une variable du noyau ; le compilateur la fournit pour l'analyse (`bodyVelocityRatio`).

### 1.3 Jonction de bouche : déjà en impédance caractéristique

La jonction existante applique déjà les relations demandées, avec la convention de signe du moteur. p⁺ est l'onde qui part de la bouche vers le haut du tuyau, p⁻ l'onde qui revient, et U > 0 entre dans le tuyau :

```
p = p⁺ + p⁻
U = (p⁺ − p⁻) / Zc,        Zc = ρc/S
```

En unités du noyau, ces relations deviennent p⁺_n − p⁻_n = z·v, avec z = Zc·A_m·U0/P0 :
- l'aire du corps S entre par Zc ;
- la géométrie de la bouche entre par A_m ;
- la pression nominale entre par U0/P0.

L'étape 5 a vérifié que le coefficient compilé `jd.z` vaut exactement cette expression (test `resonator_impedance_regression`). Zc n'est donc **pas** un multiplicateur de rétroaction ou de sortie : c'est le rapport entre l'onde émise et le débit de la bouche.

### 1.4 Ce qui n'était pas physique dans le couplage existant

- **Rayonnement de la bouche.** Il était compté comme une perte du guide d'ondes, (kr)²/2 par aller-retour, calculée avec le rayon r du **tuyau** et appliquée par le filtre `BoreLoss`. Ce terme est indépendant de la géométrie de la bouche, il ne porte aucune réactance, et il agit sur l'onde au lieu du débit de la bouche.
- **Correction de bouche.** Seule l'inertance de la fenêtre (longueur W) était modélisée. La masse d'air rayonnée devant l'ouverture (correction de rayonnement) était absorbée dans le retard accordé, c'est-à-dire comme une longueur de tuyau indépendante de la fréquence.

## 2. Équations du couplage par impédance

Ce couplage est sélectionné par `JetCoupling::Impedance` (§ 5).

### 2.1 Impédance de rayonnement de l'ouverture de bouche

On modélise la bouche comme un piston non bafflé de même aire A_m. Son rayon équivalent est a = √(A_m/π), et sa correction de rayonnement δ = 0,6133·a. Vue par le débit U, l'impédance est une inertance en parallèle avec une résistance :

```
L = ρ δ / A_m,      R = 4π c L² / ρ = 4π c ρ δ² / A_m²
Z_ray(s) = s L R / (R + s L)
```

- **Basse fréquence** : Re Z_ray = ω²L²/R = ρω²/(4πc), la résistance de rayonnement d'une ouverture non bafflée.
- **Haute fréquence** : Z_ray tend vers R ≈ 1,49·ρc/A_m, comme pour un piston.
- Rapportée à Zc, la résistance basse fréquence vaut (kr)²/4. C'est exactement le terme de bouche que contenait la perte du guide existante (§ 2.3).

En unités du noyau, la multiplication par A_m·U0/P0, avec ρU0/P0 = 2C_d²/U0, donne :

```
L_n = (2C_d²/U0) · δ,        R_n = (2C_d²/U0) · 4π c δ² / A_m
```

### 2.2 Discrétisation et résolution

La transformation bilinéaire est faite au taux interne f_s du tuyau, en tenant compte du suréchantillonnage. On pose K = 2·L_n·f_s :

```
Z_ray(z) = g (1 − z⁻¹) / (1 − a z⁻¹),      g = R_n K / (R_n + K),   a = (K − R_n)/(K + R_n)
p_ray[n] = g (v[n] − v[n−1]) + a p_ray[n−1]
```

Pourquoi la transformation bilinéaire plutôt qu'Euler implicite :
- Euler implicite ajoute à une inertance une résistance numérique L·f_s·ω²/2.
- Ici, cette résistance parasite serait du même ordre que la résistance de rayonnement elle-même : (1 − a)/(2a) ≈ 0,9 pour a = 0,36 [calculé].
- La transformation bilinéaire conserve la passivité, ne crée pas de résistance parasite et donne Z = R exactement à Nyquist.

Équation de quantité de mouvement dans la fenêtre :
- C'est l'équation existante, à laquelle s'ajoute la pression de rayonnement.
- M est l'inertance de la fenêtre (Euler implicite, inchangée) et K_v la perte de vena contracta.

```
M (v[n] − v[n−1]) = Δp_src − K_v v|v| − (z v + 2p⁻) − p_ray[n]
⇒ (z + M + g) v + K_v v|v| = Δp_src − 2p⁻ + (M + g) v[n−1] − a p_ray[n−1]
v = 2·d / (z_t + √(z_t² + 4 K_v |d|)),   z_t = z + M + g,   d = second membre
p⁺ = z v + p⁻   (inchangé)
```

`Pipe::jetFlue` (`dsp/PipeModel.h`) implémente ces équations à l'identique.
- La source Δp_src ne dépend que d'échantillons passés (convection du jet, différence première). La partie instantanée du rayonnement (g) est implicite en v, comme l'inertance.
- Il n'y a donc **pas de boucle algébrique**, et la résolution garde la forme fermée existante.

### 2.3 Pertes du résonateur sans double comptage

La perte par aller-retour du filtre `BoreLoss` jet-drive était :

```
legacy :     exp(−wall·(2√n − 1) − ρ_ray · (kr)²/2),   ρ_ray = 3·2 (ouvert) ou 1·1 (bouché)
impedance :  exp(−wall·(2√n − 1) − (ρ_ray − 1) · (kr)²/2)
```

- Seul le rayonnement théorique de la bouche (facteur 1) passe dans la jonction.
- L'excès calibré de `jet::radiationLoss` reste dans `BoreLoss`. Il représente les arêtes de la bouche, la rugosité et la largeur de l'ouverture, voir 03, § 2.
- Un tuyau ouvert garde ainsi 5 × (kr)²/2 dans le guide, plus le rayonnement de bouche dans la jonction. Un tuyau bouché ne garde que ses pertes de paroi.
- À la fondamentale, la perte passive totale est donc la même au second ordre près. Le test le vérifie (§ 6).
- La différence porte sur la répartition en fréquence et sur la réactance : le rayonnement agit maintenant sur le débit de la bouche, avec la géométrie de la bouche.

**Autres risques de double comptage vérifiés :**
- **Pertes de paroi** (`attenuation` et terme √f) : inchangées, elles ne concernent que le corps.
- **Modèle de vent** : le pied (volume à deux orifices) et la laye ne voient que le débit du jet, pas le débit acoustique. Le rayonnement de bouche n'y entre pas.
- **Sortie rayonnée** (`jd.output`, filtres de rayonnement, correcteurs H2–H8) : inchangée. Le niveau dépend du diamètre par v, sans facteur Zc ajouté.
- **Inertance de la fenêtre** : longueur effective W, inchangée. La correction de rayonnement δ s'y ajoute en série ; c'est une autre masse d'air, à l'extérieur de la fenêtre.

### 2.4 Accord (recalibration de la hauteur)

Le compilateur ajoute l'impédance de rayonnement Z_ray(e^{−jω}) aux deux étapes de l'accord :
- **fonction descriptive** : réflexion de bouche −(z − Y − R + N·G)/(z + Y + R − N·G), où Y contient maintenant M(1 − e) + Z_ray(e) ;
- **équilibrage harmonique** : sur chaque harmonique k, le terme (z + M + Z_ray,k)·X_k.

Le retard du résonateur est ainsi recalculé pour que la note tenue reste juste. La correction de bouche passe d'une longueur fixe à une réactance qui dépend de la fréquence : les modes supérieurs se placent selon la géométrie de la bouche.

Pour estimer la correction de rayonnement de la bouche ramenée au corps, on écrit l'inertance ρδ/A_m comme une longueur de tuyau Δℓ de section S, soit Δℓ = δ·S/A_m [calculé] :

| Tuyau | D | A_m/S | a | δ | Δℓ = δ·S/A_m | z | M | L_n·f_s | g | a (pôle) |
|---|---|---|---|---|---|---|---|---|---|---|
| Principal C4 | 35,4 mm | 0,325 | 10,1 mm | 6,2 mm | 19 mm | 7,04 | 34,9 | 18,8 | 17,4 | 0,07 |
| Bourdon C4 | 67,9 mm | 0,169 | 14,0 mm | 8,6 mm | 51 mm | 3,67 | 34,9 | 26,0 | 20,0 | 0,23 |

Les hypothèses de ce tableau :
- pression 487 Pa, W = 11,5 mm, `mouth_width` 0,25 ;
- fs = 48 kHz ;
- le Bourdon C4 est pris avec la même bouche et le diamètre de la voix d'exemple.

Sans recalibration, ce Δℓ allonge le tuyau effectif. Il faut donc s'attendre à une note nettement plus basse, de plusieurs dizaines de cents pour le Principal et davantage pour le Bourdon [estimation, à mesurer]. C'est l'objet de la variante `ImpedanceFixedPitch`.

## 3. Stabilité

- **Résonateur seul passif.** Z_ray(s) est réelle positive (R > 0, L > 0), et la transformation bilinéaire conserve cette propriété. Le pôle a appartient à ]−1, 1[ : le compilateur le borne à ±0,999 et le lecteur de banque à ±0,999999.
  - La réflexion de bouche −(z − Y)/(z + Y) reste donc de module ≤ 1 quand Re Y ≥ 0.
  - Le test vérifie Re Z_ray(e^{jω}) ≥ 0 sur 511 fréquences de 0 à Nyquist.
- **Guide d'ondes.** Le retard, les pertes et l'interpolation sont inchangés. `BoreLoss` reste un filtre de gain ≤ 1 : il est seulement ajusté sur une cible moins atténuée.
- **Non-linéarités.** La tanh du profil de jet et la perte quadratique de vena contracta ne changent pas, et la résolution reste en forme fermée. Aucune saturation n'est ajoutée.
- **Démarrage et transitoires.** L'impulsion d'arrivée du jet, le bruit d'attaque par le jet et la montée du pied sont inchangés.
  - Le rayonnement est une charge passive en série. Il réduit un peu le gain de boucle aux fréquences hautes, où Z_ray tend vers R.
  - Il ne crée pas de nouveau chemin direct jet → sortie.
- **Relâchement.** L'estimation de la durée de la queue (`Pipe::read`) tient compte de Z_ray dans la réflexion de bouche.

## 4. Performances

Coût par échantillon interne, et seulement pour un tuyau en couplage par impédance :
- 2 additions et 2 multiplications pour z_t et le second membre ;
- 1 multiplication-addition pour mettre à jour p_ray ;
- 2 tests de branche, toujours prévisibles.

Il n'y a aucune division, `pow`, `exp` ou `log` supplémentaire, aucune allocation, aucun verrou et aucun accès fichier. g, a et le reste sont précalculés par le compilateur. Le SIMD n'est pas utilisé. Le modèle des anches n'est pas touché.

## 5. Sélection A/B (temporaire)

- **API** : `organ::setJetCoupling(JetCoupling)` et `organ::jetCoupling()` (`OrganDocument.h`). Le compilateur lit la valeur quand il compile un tuyau, jamais dans le traitement audio.
  - `Legacy` : couplage existant (valeur par défaut à cette étape, plus depuis l'étape 7).
  - `Impedance` : rayonnement de bouche dans la jonction, pertes réparties (§ 2.3), hauteur recalibrée ; le modèle par défaut depuis l'étape 7.
  - `ImpedanceFixedPitch` : le même couplage, avec le retard du couplage legacy (sans recalibration).
- **Variable d'environnement** : `VIBEORGAN_JET_COUPLING=legacy|impedance|impedance-fixed-pitch` fixe la valeur initiale. Elle permet d'écouter un orgue entier dans VPO, dans Studio ou dans le greffon sans changer de document ni d'interface. L'option n'est exposée dans aucune interface ni aucun schéma de document.
- **Banque** : le format reste `ORGAN_NATIVE_7`.
  - Le drapeau jet-drive d'un tuyau vaut 0 ou 1 comme avant, ou 2 pour le couplage par impédance, suivi de deux nombres (g, a) après la capacité du retard.
  - En mode legacy, la banque écrite est identique à celle de l'étape 5.
  - Une version antérieure du moteur refuse une banque compilée avec le drapeau 2 : il ne faut pas l'enregistrer dans un état de greffon distribué tant que le couplage reste expérimental.
- **Retrait** : une fois les mesures faites, il suffira de changer la valeur par défaut, puis de retirer l'énumération.

## 6. Tests ajoutés (non exécutés)

`tests/jet_coupling_test.cpp`, déclaré comme `jet_coupling_regression` dans les deux CMake. Il porte sur un Principal (130, 261 et 1046 Hz) et un Bourdon (65, 261 et 1046 Hz) et vérifie :
- **Enregistrements** :
  - drapeau 1 sans rayonnement en mode legacy, drapeau 2 en mode impédance ;
  - enregistrement lu jusqu'au bout ;
  - même z dans les deux modes ;
  - coefficients identiques à ceux de `compileResonator` ;
  - A_m < S.
- **Passivité** : Re Z_ray ≥ 0 de 0 à Nyquist.
- **Résistance de bouche à la fondamentale** : (kr)²/4·z à 10 % près.
- **Pas de double comptage** : le logarithme de la perte passive par aller-retour à la fondamentale reste entre 0,5 et 1,5 fois celui du couplage legacy.
- **ImpedanceFixedPitch** : le retard est celui du couplage legacy.
- **Diamètres** ×0,5 à ×2 à fondamentale identique, pour les trois couplages :
  - sortie finie et bornée ;
  - queue silencieuse à la fin.
- **Couplage impédance au diamètre nominal** :
  - l'oscillation démarre ;
  - la note est juste à ±5 cents ;
  - le rendu est déterministe.

Les tolérances sont estimées et non vérifiées, puisque rien n'a été exécuté. Le test pourra demander un ajustement au premier passage.

## 7. Comparaison sonore : outil et protocole

`tests/jet_coupling_ab.cpp` produit la cible `jet_coupling_ab`, un outil qui ne fait aucune assertion. Il rend les tuyaux suivants :
- Principal (130, 261 et 1046 Hz) et Bourdon (65, 261 et 1046 Hz) ;
- diamètres ×0,5, 0,71, 1, 1,41 et 2 à fondamentale identique ;
- trois couplages : legacy, impedance (avec recalibration) et impedance-fixed-pitch (sans).

Pour chaque tuyau, l'outil mesure :
- le niveau RMS de la note tenue ;
- la fondamentale (cents) ;
- H1 à H12 sous Nyquist (fenêtre de Hann de 0,5 s) ;
- le centroïde harmonique ;
- les temps d'établissement à −20 dB et −1 dB du niveau tenu ;
- le temps d'arrivée de H1 à H4 à −3 dB de leur niveau tenu ;
- l'écart de hauteur sur 4 fenêtres et l'écart de niveau sur 10 fenêtres entre 1 et 2 s ;
- le temps de relâchement à −40 dB.

```
build/core/jet_coupling_ab.exe build/listening/jet_coupling/ab.csv      (Windows)
build/linux-release/core/jet_coupling_ab build/listening/jet_coupling/ab.csv   (Linux)
ctest --test-dir build/core -C Release -R "jet_coupling|jet_drive|resonator_impedance" --output-on-failure
```

Pour une écoute A/B sur un orgue complet, lancer VPO ou Studio avec `VIBEORGAN_JET_COUPLING=impedance`, puis sans cette variable.

**Bilan des différences sonores mesurées : non disponible.** Les mesures n'ont pas été lancées, conformément à la consigne de cette étape. Les effets attendus ci-dessous sont des hypothèses à confirmer :
- **Hauteur** : juste avec recalibration. Sans recalibration, plus basse, d'autant plus que la bouche est petite devant la section (Δℓ = δ·S/A_m) : bourdons et tailles larges.
- **Harmoniques** : la réactance de rayonnement abaisse un peu plus les modes supérieurs que la fondamentale, et R borne la charge en haute fréquence. On peut s'attendre à des harmoniques supérieurs légèrement plus faibles et à une attaque où les partiels hauts arrivent plus tard. Cet effet doit croître avec le diamètre à bouche proportionnelle.
- **Niveau** : peu changé à la fondamentale, puisque la perte passive y est conservée.
- **Relâchement** : la queue sonne sur les pertes passives. La perte à la fondamentale étant conservée, sa durée devrait rester comparable ; les harmoniques hauts peuvent s'éteindre à un rythme différent, puisque la charge de rayonnement dépend maintenant de la fréquence.

## 8. Fichiers modifiés

Les deux arborescences sont modifiées à l'identique (`sources/windows/VibeOrganPlugins` et `sources/linux/core/engine`) :
- `src/OrganDocument.h` : `JetCoupling`, `setJetCoupling`, `jetCoupling` ; `PipeResonator` reçoit le rayon de bouche, la correction δ, A_m/S et (g, a).
- `src/PipeCompiler.cpp` :
  - `mouthRadiation` ;
  - `jetDrive(…, impedance, …)` ;
  - les pertes `physicalLoss(impedance)` ;
  - l'accord et l'équilibrage harmonique avec Z_ray ;
  - le drapeau 2 de l'enregistrement ;
  - le sélecteur A/B.
- `src/dsp/PipeModel.h` : lecture du drapeau 2, terme de rayonnement dans la jonction, estimation de la queue.
- `tests/jet_coupling_common.h`, `tests/jet_coupling_test.cpp` et `tests/jet_coupling_ab.cpp` (nouveaux), et les deux `CMakeLists.txt`.
