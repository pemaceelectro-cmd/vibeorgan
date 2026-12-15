# Étape 5 — Impédance caractéristique du résonateur (préparation)

Cette étape prépare l'introduction explicite de l'impédance acoustique caractéristique du résonateur des tuyaux à bouche. Elle comprend l'audit du moteur, le calcul hors temps réel de Zc et Yc pour chaque tuyau, et les tests. **Le son ne change pas** : rien de ce qui est calculé ici n'entre dans la banque compilée ni dans la boucle acoustique. La section 5 propose la méthode d'intégration de Zc pour l'étape suivante.

Les changements sont faits à l'identique dans `sources/windows/VibeOrganPlugins` et dans sa copie `sources/linux/core/engine`.

## 1. Audit du moteur

### 1.1 Deux modèles de tuyau à bouche

Le champ de caractère `jet_drive` choisit le modèle voix par voix :

- **Boucle d'origine** (`jet_drive = 0`) : `Pipe::flue` dans `dsp/PipeModel.h`. Elle reste identique au bit près pour toutes les voix qui ne l'activent pas.
- **Jet-drive** (`jet_drive = 1`) : `Pipe::jetFlue`. Le compilateur la prépare dans `PipeCompiler.cpp` (`jetDrive`, `harmonicBalance`). Les équations sont décrites dans [02_JET_MODEL.md](02_JET_MODEL.md) et [03_TRANSIENTS.md](03_TRANSIENTS.md).

Les anches (`Pipe::reedTick`) ont leur propre modèle. Cette étape n'y touche pas.

### 1.2 Représentation des ondes

- Le résonateur est un **guide d'onde numérique à une seule ligne** (`Pipe::bore`, `Delay`). La ligne contient l'aller-retour complet : longueur du tuyau, correction d'extrémité et `lengthOffset`. Le retard fractionnaire passe par une interpolation de Lagrange à cinq points, et la taille de la ligne est une puissance de deux.
- La ligne transporte **une seule onde progressive**. La réflexion à l'extrémité est repliée dans un signe :
  - jet-drive : `incoming = (Closed ? 1 : -1) * returning` ;
  - boucle d'origine : `(Closed ? -1 : 1)` sur le retour.
- Les pertes sont groupées en un point de la boucle :
  - le filtre `FlueFilter::BoreLoss`, un biquad ;
  - l'atténuation des parois `exp(-min(0,7 ; 2 L α))`.
- Il n'y a **ni propagation conique ni changement de section** le long du tuyau.

### 1.3 Unités des signaux internes

- **Boucle d'origine** : les signaux sont sans dimension. Le jet est `tanh(drive · d + bias)`. Le gain de boucle vaut `LoopBoost · Pressure · windFactor · enveloppe · FeedbackScale`, et l'atténuation des parois est intégrée dans `LoopBoost` dès la compilation. Aucune grandeur n'est une pression ou un débit physique.
- **Jet-drive** : les unités sont normalisées.
  - La pression est rapportée à la pression nominale du pied, `P0 = 750 Pa × pressure`.
  - La vitesse est rapportée à la vitesse nominale du jet, `U0 = cd · √(2 P0 / ρ)`.
  - La ligne `bore` contient l'onde de pression `p⁺ / P0`.
  - `jd.velocity` est la vitesse de bouche `v / U0`.
  - La déflexion du jet est exprimée en unités de `h` ou de `b`.
  - Le compilateur calcule la géométrie en unités SI : `ρ = 1,2 kg/m³`, `c0 = 343 m/s`, `cd = 0,9`.

### 1.4 Jet d'air

- **Boucle d'origine** :
  - une ligne de retard `jet` (`jetRatio` périodes plus `jetOffset`) ;
  - une saturation `tanh` avec `Drive` et `JetBias`, puis un passe-haut ;
  - l'inclinaison `jetTilt` pendant la surpression de l'attaque ;
  - `windPitch`, qui raccourcit le retard du jet quand la pression monte.
- **Jet-drive** :
  - **Pied** : il est modélisé comme deux orifices (trou du pied et lumière) intégrés en Euler implicite linéarisé, avec un pas long à l'équilibre.
  - **Vitesse** : elle suit Bernoulli, `u = √(p_pied)`.
  - **Convection** : un accumulateur de phase avec interpolation de Lagrange d'ordre 3.
  - **Croissance** : `amp = 2,5 · e^(α_i h / (h/W))`.
  - **Bande** : un passe-bas à `U_j / h`.
  - **Partage du débit** : un profil de Bickley intégré, `u (1 + tanh)`.
  - **Source** : la dérivée du débit entrant, `jd.source · Δ(entering)`.

### 1.5 Couplage jet–résonateur

- **Boucle d'origine** : le couplage est additif. Le retour du résonateur s'ajoute à l'entrée du jet (`feedback`). Le jet saturé alimente directement la ligne `bore`. Pour un tuyau ouvert, `FundamentalMode` favorise le premier mode dans la rétroaction.
- **Jet-drive** : le couplage est une **jonction d'impédance à la bouche**.
  - Les relations sont `p⁺ + p⁻ = p_bouche` et `v = (p⁺ − p⁻) / z`.
  - S'y ajoutent l'inertance de la fenêtre (`jd.mass`) et la perte quadratique de la vena contracta (`jd.loss`), résolues en forme fermée.
  - L'onde réinjectée est `bore.write(z · v + incoming)`.

### 1.6 Effets actuels de `boreDiameter` et `boreTaper`

`boreDiameter` est en mm. Le rayon à la bouche vaut `r = max(0,15 mm ; D/2)`, et le rayon au sommet `outlet = r · boreTaper`. Les deux interviennent aux endroits suivants (`PipeCompiler.cpp`, `pipe`) :

| Effet | Formule |
|---|---|
| Correction d'extrémité (retard du résonateur) | `0,6 (r + outlet)` ouvert, `0,6 r` bouché, `0,6 outlet` anche |
| Pertes de paroi | `α ∝ √f · moyenne(1/r)` ; pour un profil linéaire, `moyenne(1/r) = ln t / (r (t − 1))` |
| Atténuation de la boucle | `exp(−min(0,7 ; 2 L α))` |
| Facteur Q de `FundamentalMode` | `ka = π f D / c` et `ln t` |
| Modes de rayonnement | `ka` à la sortie (`outlet`) ; les modes des anches s'étirent avec la conicité |
| Modèle de vent | ouverture `π r²` (charge sur l'alimentation) |
| Jet-drive | `z ∝ 1/d`, aire de bouche `largeur · π d · W`, perte de rayonnement `(k r)²` dans `BoreLoss` |

Dans la boucle d'origine, le diamètre ne règle donc que des retards, des pertes et des filtres. Il n'y figure aucune impédance.

### 1.7 Normalisation et saturation

- **Saturations** : `fastTanh` sur le jet (boucle d'origine), sur le profil du jet (jet-drive) et sur la sortie rayonnée.
- **Niveaux** :
  - les poids des modes de rayonnement sont normalisés par `inverseNorm` ;
  - le niveau du jet-drive vaut `j.output = amp · P0 / 500 Pa · 4 · largeur` ;
  - `levelGain = vent^0,7` (`JetWindLevel`) donne la pente de niveau du trémolo.
- **Protections** : un état non fini remet le tuyau à zéro, et les anches ont des bornes sur `x` et `v`.

### 1.8 Interactions avec le vent

- Chaque division a son alimentation (`WindSupply`), dont la pression est calculée une fois par trame d'horloge. `windFor` lui applique la sensibilité et la dérive (wander) de la voix.
- **Boucle d'origine** : le vent multiplie le gain de rétroaction et règle le retard du jet (`windPitch`).
- **Jet-drive** : le vent fixe la pression de la layette (`chest`), qui remplit le pied. Bernoulli donne ensuite la vitesse du jet, et `levelGain` ajuste le niveau.
- **Modèle de vent** : l'ouverture `π r² × 0,035` donne la consommation de chaque tuyau.

### 1.9 Impédances déjà présentes

- **Jet-drive, coefficient `z`** : il vaut `z = 2 cd² c0 · 4 · largeur · W / (U0 d)` (`jetDrive`). Avec `Zc = ρc / (π d²/4)`, `A_bouche = largeur · π d · W` et `P0 = ρ U0² / (2 cd²)` :

  ```
  Zc · A_bouche · U0 / P0 = (ρc / (π d²/4)) · (largeur π d W) · U0 · 2 cd² / (ρ U0²)
                          = 2 cd² c · 4 · largeur · W / (U0 d) = z
  ```

  **`z` est donc déjà l'impédance caractéristique du résonateur à la bouche**, exprimée dans les unités normalisées du noyau (pression / P0, vitesse de bouche / U0). Le test `resonator_impedance_test` vérifie cette égalité sur la banque compilée, à 10⁻⁹ près.
- **Inertance** de la fenêtre : `jd.mass`.
- **Résistance équivalente** de la vena contracta : `8 K V / (3π)`. Elle n'est utilisée que pour l'accord.
- **Impédance d'entrée** : aucune impédance d'entrée dépendant de la fréquence n'est calculée explicitement. La réflexion de bouche `(z − Y − R + N G) / (z + Y + R − N G)` n'apparaît que dans l'accord du compilateur et dans l'estimation de la résonance libre après relâchement (`Pipe::read`).

## 2. Ce qui est ajouté

| Fichier | Contenu |
|---|---|
| `src/ResonatorImpedance.h` (nouveau) | Constantes `air::density` (1,2 kg/m³) et `air::soundSpeed` (343 m/s). Structure `ResonatorImpedance` : rayons, sections, ρ, c, `zc`/`yc` à la bouche, `outletZc`/`outletYc` au sommet, `meanZc`/`meanYc`. Fonction `resonatorImpedance(r, outlet, closed)` |
| `src/PipeCompiler.cpp` | Les constantes `jet::rho` et `jet::c0` reprennent `air::density` et `air::soundSpeed` (valeurs inchangées). Fonctions `boreShape`, `oversampling`, `resonator`, `usesJetDrive`, `jetMouth` et `mouthArea`, extraites des calculs existants dans le même ordre d'opérations. `JetDrive` garde, côté compilateur, `resonator`, `mouthArea`, `p0` et `u0` |
| `src/OrganDocument.h` | `PipeResonator` et `compileResonator(...)`, qui prennent les arguments de `compilePipe` et donnent l'impédance que prépare le compilateur, avec pour le jet-drive l'aire de bouche et `Zc · A · U0 / P0` |
| `tests/resonator_impedance_test.cpp` (nouveau) | Test CTest `resonator_impedance_regression` (section 4) |

Règles respectées :

- tous les calculs, divisions comprises, se font à la compilation des paramètres ;
- aucun calcul géométrique n'est ajouté par échantillon, et `PipeModel.h` n'est pas modifié ;
- les calculs existants gardent leur précision (mêmes opérations, dans le même ordre) ;
- le modèle des anches n'est pas modifié : `compileResonator` donne un résultat invalide pour une anche ;
- les formats `.voice.json`, `.stop.json`, `.organ.json` et la banque `ORGAN_NATIVE_7` ne changent pas, et l'API C (`NativeApi`) et Python non plus.

**Interface compilateur–moteur** : l'impédance n'est pas encore écrite dans la banque. Le moteur n'en a pas besoin tant que le son ne change pas, et l'écrire changerait les octets de la banque. La section 5 décrit l'évolution prévue.

## 3. Tuyaux coniques : approximation locale

Le modèle ne propage pas d'onde sphérique : la ligne `bore` est cylindrique. Pour un tuyau conique (`boreTaper ≠ 1`), on distingue :

- **à la bouche** (embouchure) : `Zc = ρc / (π r²)`. C'est l'impédance que rencontrent le jet et le débit de bouche ;
- **au sommet** : `Zc_sortie = ρc / (π (r t)²)` ;
- **moyenne sur la longueur** : avec le rayon linéaire `r(x) = r + (r t − r) x/L`, la moyenne de `1/S(x)` vaut exactement `1 / (π r · r t)`. D'où `meanZc = ρc / (π r · r t) = √(Zc · Zc_sortie)`, la moyenne géométrique des deux extrémités. C'est l'impédance d'un cylindre équivalent pour la masse acoustique de la colonne. Elle vaut `Zc` pour un cylindre.

Cette moyenne est une **approximation locale**. Elle ignore la dépendance en fréquence d'un cône (inertance de l'onde sphérique sous `kr ≈ 1`) et la réflexion répartie le long du tuyau.

L'impédance caractéristique est une propriété de la section. Elle ne dépend ni de la fréquence, ni de la longueur, ni du bouchon. L'**impédance d'entrée** du résonateur est d'une autre nature, par exemple `Z_in = j Zc tan(kL′)` pour un tuyau ouvert idéal et `−j Zc cot(kL′)` pour un tuyau bouché. Elle n'est pas calculée ici.

## 4. Validation

`resonator_impedance_regression`, enregistré dans les deux CMake (Windows et Linux) avec l'orgue de test `ORGAN_TEST_BANK`, vérifie les points suivants :

- doubler le diamètre divise Zc par quatre et multiplie Yc par quatre ; le diviser par deux fait l'inverse. Les diamètres testés vont de 0,6 à 600 mm, au-dessus du plancher de 0,3 mm. La valeur absolue est contrôlée : `Zc = 1,2 · 343 / (π r²)` ;
- les coefficients restent finis, positifs et réciproques (`Zc · Yc = 1`) sur toute la plage du schéma :
  - `boreDiameter` de 0,1 à 1200 mm, `boreTaper` de 0,05 à 20 ;
  - tuyaux ouverts et bouchés, à 32,7 Hz, 261,6 Hz et 4186 Hz, avec et sans jet-drive ;
  - un rayon nul, négatif ou non fini donne un résultat invalide ;
- les tuyaux ouverts et bouchés sont bien initialisés :
  - `closed` est correct ;
  - le rayon vaut `D/2` ;
  - Zc ne dépend pas du bouchon ;
  - un cylindre n'a qu'une seule impédance ;
  - une conicité de 2 double le rayon de sortie et divise `Zc_sortie` par quatre ;
  - `meanZc` est la moyenne géométrique des deux extrémités ;
- pour les tuyaux jet-drive, le coefficient `z` lu dans la banque par `Pipe::read` est égal à `Zc · A · U0 / P0` ;
- l'enregistrement compilé d'un tuyau n'a aucun champ nouveau : `Pipe::read` le consomme entièrement ;
- l'orgue de test se compile toujours et le moteur le charge. Les bancs de versions 1 à 6 restent couverts par `organ_core_regression` et `organ_upgrade_regression`.

**Rendu audio inchangé** : il est garanti par construction. Les fonctions extraites refont les mêmes opérations dans le même ordre, et aucune donnée nouvelle n'entre dans la banque. Pour le vérifier au bit près, comparer avec une construction de la révision précédente : `python python/tests/compare_native_refactor.py --before <ancienne construction> --after <nouvelle>`. Ce script compare les SHA-256 des banques compilées et des rendus de tuyau, d'orgue et de salle.

**État** : à la demande de l'utilisateur, **aucun test n'a été exécuté**. Le code a seulement été compilé : sous Linux (g++ 14, `build/linux-release`, toutes les cibles) sans erreur ni avertissement, et sous Windows (MSVC, `build/core` : `organ_core`, `vibeorgan_native`, `resonator_impedance_test`, `jet_drive_test`, `organ_compile_test`) sans erreur. Il reste à lancer `ctest` dans les deux arbres et `compare_native_refactor.py`.

## 5. Intégrer Zc dans la boucle acoustique : méthode recommandée pour l'étape suivante

1. **Passer par la jonction du jet-drive.** Le jet-drive est déjà une jonction d'impédance dont `z` est l'impédance caractéristique normalisée. La première étape remplace la formule géométrique de `z` par `z = Zc · A_bouche · U0 / P0`, calculée à partir de `ResonatorImpedance`. C'est une identité : le son ne change pas, aux erreurs d'arrondi près (environ 10⁻¹⁵ en relatif). Le comportement ne change qu'ensuite, quand Zc devient une donnée propre (diamètre réel, profil, cône).
2. **Garder les unités normalisées dans le noyau.** Pression / P0 et débit / (U0 · A_bouche) : les ondes de la ligne `bore` restent sans dimension, et les saturations, les niveaux et les tests d'accord gardent leur échelle. Zc n'entre que par le rapport `z`, calculé à la compilation. Un passage du noyau en unités SI (Pa, m³/s) changerait les ordres de grandeur, de 10⁵ à 10⁸ Pa·s/m³, et la précision des sommes, sans apporter de physique nouvelle.
3. **Cône** : en premier lieu, une jonction de diffusion entre deux sections, à la bouche et au sommet. Le coefficient de réflexion est `R = (Zc₂ − Zc₁) / (Zc₂ + Zc₁)` au point de jonction, et la ligne `bore` est coupée en deux. Le coût est d'une multiplication par échantillon et la précision est réglée à la compilation. Un guide d'onde conique complet (onde sphérique avec son filtre du premier ordre au sommet tronqué, Välimäki / Scavone) ne viendrait qu'ensuite, si la jonction ne suffit pas. Il faudrait alors revoir l'accord par équilibrage harmonique.
4. **Banque** : écrire l'impédance dans un enregistrement nouveau, au format `ORGAN_NATIVE_8`, placé après l'enregistrement jet-drive. Il contiendrait `zc`, `outletZc` normalisés et l'aire de bouche. `Pipe::read` continuerait à lire les versions 1 à 7 sans cet enregistrement. Il faut mettre à jour en même temps :
   - `OrganDocument.cpp`, qui écrit la banque, et `OrganEngine.cpp`, qui la lit ;
   - `tools/plugin_hosts/host_common.cpp` ;
   - `python/tests/compare_native_coefficients.py` ;
   - si l'analyse Python en a besoin, `vo_pipe_jet_coefficients` (ABI C).
5. **Boucle d'origine** : ne pas y introduire Zc. Elle n'a pas de jonction d'impédance : son couplage est additif et sans unités. Elle reste le chemin compatible, identique au bit près pour `jet_drive = 0`. Une voix qui veut une impédance physique passe au jet-drive.
6. **Validation de l'étape suivante** : `compare_native_refactor.py`, qui doit rester identique au bit près pour `jet_drive = 0`, puis `jet_drive_test`, `voice_character_regression`, les balayages d'accord (`tune_catalogue.py`, `jet_drive_voicing.py`) et `organ_jet_benchmark` pour le coût.

> Suite : l'étape 6 ajoute à la jonction de bouche l'impédance de rayonnement de l'ouverture, en option A/B ; voir `06_IMPEDANCE_COUPLING.md`.
