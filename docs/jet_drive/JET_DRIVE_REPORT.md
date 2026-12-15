# Modèle jet-drive des tuyaux à bouche — rapport final

Ce rapport clôt les cinq étapes du travail (`prompt1.txt` à `prompt5.txt`). Il résume le modèle livré, ses équations et ses sources, les approximations numériques, les paramètres d'harmonisation, les résultats acoustiques, les performances avant et après, et les limites.

Les détails sont dans les rapports d'étape :
- `01_AUDIT.md`, `BASELINE_RESULTS.md` : état initial et mesures de référence ;
- `02_JET_MODEL.md` : modèle et équations ;
- `03_TRANSIENTS.md` : transitoires et compétition de modes ;
- `04_VOICING.md` : harmonisation des familles ;
- `BENCHMARK_RESULTS.md`, `TEST_RESULTS.md` : mesures de l'étape 5.

> Statut des affirmations :
> - **[mesuré]** : mesure faite sur ce dépôt, outil cité ;
> - **[calculé]** : déduit d'une formule ;
> - **[lu]** / **[secondaire]** : source consultée directement ou citée par une autre (voir `ACOUSTIC_REFERENCES.md`) ;
> - **[hypothèse]** : choix de modélisation non validé par une mesure.
>
> Machine de mesure : Intel64 Family 6 Model 158, Windows 10, MSVC (Visual Studio 18), Release `/O2`, sans `/arch` (SSE2) ni `/fp:fast`.

## 1. Architecture finale

### 1.1 Où se trouve le modèle

| Élément | Fichier | Rôle |
|---|---|---|
| Noyau temps réel | `VibeOrganPlugins/src/dsp/PipeModel.h`, `Pipe::jetFlue<Closed>` | un échantillon interne du tuyau : pied, jet, biseau, bouche, résonateur |
| Ancienne boucle | même fichier, `Pipe::flue<Closed>` | conservée telle quelle ; choisie par tuyau |
| Compilation hors ligne | `VibeOrganPlugins/src/PipeCompiler.cpp`, `jetDrive()`, `harmonicBalance()` | coefficients du jet, pertes physiques du résonateur, accord par équilibrage harmonique |
| Format | `OrganSchema.h`, `OrganDocument*.{h,cpp}` | 24 champs de caractère de voix ; banque native version 7 (enregistrement jet après le caractère de chaque tuyau) |
| Harmonisation | `python/pipe_character.py`, `jet_drive_trims.py`, `harmonic_flute.py` | caractère par famille, correcteurs résiduels, flûte octaviante |
| Éditeurs | `python/character_panel.py`, `VibeOrganStudio/ui/editors.tcl` | sections « Air jet » avec infobulles |
| Outils d'analyse | `python/jet_drive_transients.py`, `jet_drive_loop.py`, `jet_drive_voicing.py`, `jet_drive_baseline.py` ; `VibeOrganPlugins/tests/benchmark_jet_drive.cpp` | transitoires, analyse linéaire, validation clavier, mesures de référence, benchmark |

### 1.2 Sélection et compatibilité

- Le champ de voix `character.jet_drive` (0 ou 1) choisit le modèle **par voix**. Absent, il vaut 0 : un fichier antérieur se charge et sonne exactement comme avant [mesuré : `character_test`, `test_jet_drive_voicing.py`].
- Toutes les voix à bouche des exemples (50 orgues) utilisent le jet-drive depuis l'étape 4. Les anches ne sont pas touchées.
- Le moteur, le mélange, la spatialisation, la salle, le tremblant, le vent et le diapason sont communs aux deux modèles. Seul le cœur du tuyau change : `synthesize<Factor, Reed, Closed>` appelle `jetFlue` ou `flue`. Le suréchantillonnage, le décimateur, le rayonnement et les correcteurs H2–H8 restent ceux d'avant.

### 1.3 Chaîne d'un tuyau jet-drive

```
enveloppe de vent ─┐
réservoir, tremblant, dérive (windFactor) ─► pied (2 orifices, ODE) ─► u = √p
                                                     │
               bruit d'attaque (chiff) ∝ u ──────────┤
                                                     ▼
 η0 = v/max(u, 0,05) + turbulence ─► convection intégrale Φ = ∫u/τ0 ─► A·e^{…}, passe-bas U_j/h
                                                     ▼
                                  biseau : Q_in = u·(1 + tanh((η − y0)/b + souffle))
                                                     ▼
                       source Δp = κ·dQ_in/dt ─► jonction de bouche (inertance, pertes v|v|)
                                                     ▲                    │
                  pertes physiques (paroi √f, rayonnement (kr)²) ◄─ retard du résonateur
                                                     ▼
            rayonnement : tanh(passe-bas(passe-haut(v))) ─► décimateur ─► rayonnement, correcteurs H2–H8
```

## 2. Équations physiques

Unités normalisées : pression / pression de pied nominale P0, vitesse / vitesse nominale du jet U0. Détail et justification dans `02_JET_MODEL.md` § 3.

1. **Pied** (deux orifices de Bernoulli, Rosenbrock linéairement implicite) :
   - dp/dt = K_f·[ s(p_c − p)/√ρ_t − q(p) ], avec s(x) = x/√(|x|+ε), q(p) = p/√(p+ε), ε = 1e-4 ;
   - p_c = (1 + ρ_t)·g·windFactor, g étant l'enveloppe de vent sur son niveau tenu ; ρ_t = 0,5 [hypothèse] ;
   - K_f = 2ρ_t / ((1+ρ_t)·`foot_pressure_rise`).
2. **Jet** : u = √p (Bernoulli). U_j = C_d·√(2ΔP/ρ0) en unités physiques.
3. **Convection** : Φ(t) = ∫ u/τ0 dt ; la perturbation lue au biseau est celle émise quand Φ valait Φ(t) − 1 (interpolation de Lagrange d'ordre 3). C'est ∫ c_p·U_j dt = W, exact quand la vitesse varie pendant l'attaque.
4. **Amplification** : (η − y0)/b = A·[η0/h]_retardé − y0/b, A = (5/2)·e^{α_i W} = 2,5·e^{jet_growth/jet_height} ; bande du jet : passe-bas d'ordre 1 à ω_c = u·U0/h (kb ≈ 1).
5. **Source (jet-drive)** : Δp_src = κ·d/dt[ u·(1 + tanh((η − y0)/b + souffle)) ], κ = 2C_d²·δ_d·b/(W·U0), δ_d = (4/π)·√(2hW) (Auvray et al. 2016, éq. 15–17).
6. **Bouche** : M·dv/dt = Δp_src − K·v|v| − p_bouche ; p_bouche = z·v + 2p⁻ ; z = 2C_d²·c0·W/(U0·D)·(largeur relative) ; M = 2C_d²·W/U0 ; K = C_d²·`mouth_loss`. Résolution implicite en forme close : v = 2a/(z_t + √(z_t² + 4K|a|)).
7. **Résonateur** : guide d'ondes existant, réflexion −1 (ouvert) ou +1 (bouché), pertes physiques de paroi (∝ √f) et de rayonnement (∝ (kr)²), filtre d'ordre 1 ou Butterworth d'ordre 2 ajusté sur les modes 1 et 3, rendu continu le long du clavier à l'étape 4.
8. **Accord** : retard du résonateur calculé à la compilation par fonction descriptive (gain de boucle unité au régime parlé, pertes de bouche comprises), puis affiné par équilibrage harmonique (6 harmoniques, Newton amorti).

## 3. Références scientifiques

Liste complète, avec le statut de lecture de chaque source, dans `ACOUSTIC_REFERENCES.md`. Principales :
- R. Auvray, A. Ernoult, S. Terrien, P.-Y. Lagrée, B. Fabre, C. Vergez, *Effect of changing the vocal tract shape on the sound production of the recorder*, Acta Acustica (2016) [lu] — équations du jet-drive et valeurs numériques ;
- S. Terrien, C. Vergez, B. Fabre, *Flute-like musical instruments: a toy model investigated through numerical continuation*, J. Sound Vib. (2013) [lu] — modèle à retard, paramètre θ = U_j/(W·f) ;
- M. Castellengo, ISMA 2004 [lu] et Acta Acustica 85 (1999) [secondaire] — attaques mesurées, sons de bouche ;
- N. H. Fletcher (1976) ; Verge, Hirschberg, Caussé (1997) ; Fabre et al. (2012) ; Nolle & Finch (1992) [secondaire] ;
- J. Angster, A. Miklós et al. (Fraunhofer IBP) ; P. Rucz et al. (2010) [secondaire] — rôle du son de biseau dans l'attaque ;
- C. Pykett, *The physics of voicing organ flue pipes* [lu] — pratique de l'harmonisation.

## 4. Approximations numériques

| Approximation | Où | Effet, mesuré ou borné |
|---|---|---|
| Euler linéairement implicite (Rosenbrock) du pied | `jetFlue` | stable pour toute constante de temps ; p ≥ 0 |
| **Pied à pas long près de l'équilibre** (étape 5) | `jetFlue`, `JetDrive::footStep` | pas de 1 à 8 échantillons internes (1/16 de la constante de temps du pied) seulement pendant le maintien de l'enveloppe et si la pression varie de moins de 2·10⁻⁴ par échantillon ; vitesse interpolée linéairement. Attaques, relâchements, réattaques : intégration à chaque échantillon, identique au bit près à l'étape 4. Écart mesuré sur 274 tuyaux : 0,000 dB, 0,000 cent, t50 ≤ 1 échantillon (§ 8.3) |
| Interpolation de Lagrange d'ordre 3 du retard de convection | `jetFlue` | fraction continue, sans saut ; tampon suivi jusqu'à u = 1/8 |
| Différence première pour d/dt (source) | `jetFlue` | gain ∝ ω exact au premier ordre ; la bande du jet limite le haut du spectre |
| Bouche en forme close (Euler implicite) | `jetFlue` | pas de boucle algébrique |
| tanh rationnelle (`fastTanh`, fraction de Lambert à 13 termes) | `FastTanh.h` | partagée avec l'ancien modèle ; une variante sans branchement a été mesurée sans gain (§ 7.2) |
| Pertes du résonateur en filtre d'ordre 1–2 | `PipeCompiler.cpp` | ajustées sur les modes 1 et 3 [hypothèse calibrée, 03 § 2] |
| Fonction descriptive + équilibrage harmonique | `PipeCompiler.cpp` | justesse ≤ 0,25 cent sur 4356 couples voix–touche, ≤ 1,65 cent sur 4141 configurations du catalogue [mesuré, étape 4] |
| Suréchantillonnage ×4/×8/×16 au-dessus de 2 kHz | existant | inchangé |

## 5. Paramètres d'harmonisation

Treize champs de voix pilotent le jet (tableau complet, plages et sources dans `04_VOICING.md` § 1.2) : `jet_drive`, `jet_height`, `cut_up`, `cut_up_slope`, `mouth_width`, `labium_offset`, `jet_convection`, `jet_growth`, `foot_pressure_rise`, `mouth_loss`, `turbulence`, `speaking_mode`, et depuis 0.4.3 `node_hole` (trou à mi-longueur des flûtes harmoniques, 0 à 0,5 ; `../FLUE_COMPASS_VOICING.md`).

Valeurs par famille (`04_VOICING.md` § 3.1, mises à jour en 0.4.3 : `../FLUE_COMPASS_VOICING.md`) :

| Famille | Valeurs différentes des défauts |
|---|---|
| Principal | défauts : largeur 1/4, cut-up 0,7, h/W 0,35, y0/h 0,1 ; `jet_growth` 0,5 (0,3 avant 0.4.3) |
| Principal de basse | `jet_growth` 0,5 (0,4 avant 0.4.3) |
| Principal en bois | cut-up 0,75 ; `jet_growth` 0,5 |
| Flûte ouverte | largeur 0,22 ; cut-up 0,85 ; pente 0,1 ; `jet_growth` 0,45 |
| Rangs de cornet | comme la flûte, pente 0,15 |
| Flûte harmonique octaviante | comme la flûte ouverte, `speaking_mode` 2, `node_hole` 0,5 (avant 0.4.3 : cut-up 0,7, `jet_growth` 0,3, sans trou) |
| Bourdon, Soubasse | largeur 0,28 ; cut-up 0,85 |
| Quintadena | largeur 0,2 ; cut-up 0,55 |
| Cordes | largeur 0,2 ; cut-up 0,5 ; h/W 0,85 ; `jet_growth` 0,5 |

Les correcteurs H2–H8 des banques ont été remplacés par des correcteurs **résiduels** (référence − sortie brute du jet), pour garder le timbre tenu et le niveau perçu de l'harmonisation d'origine (`04_VOICING.md` § 4). Leur taille mesure ce que le modèle ne donne pas encore : environ 19 dB pour les partiels pairs des principaux, 23 à 26 dB pour les cordes, peu pour les flûtes et cornets.

## 6. Résultats acoustiques

Toutes les valeurs sont **[mesuré]**. Détail : `TEST_RESULTS.md` § 4.

### 6.1 Attaques et compétition des modes

Figures avant/après (enveloppes H1 à H4, ancienne boucle de HEAD contre jet-drive final) :

| Tuyau | Figure |
|---|---|
| Principal 8, C2 | [figures/attack_principal_36.png](figures/attack_principal_36.png) |
| Principal 8, C4 | [figures/attack_principal_60.png](figures/attack_principal_60.png) |
| Principal 8, C6 | [figures/attack_principal_84.png](figures/attack_principal_84.png) |
| Bourdon 8, C3 | [figures/attack_bourdon_48.png](figures/attack_bourdon_48.png) |
| Bourdon 8, C5 | [figures/attack_bourdon_72.png](figures/attack_bourdon_72.png) |
| Gambe 8, C4 | [figures/attack_gamba_60.png](figures/attack_gamba_60.png) |
| Flûte ouverte 8, C4 | [figures/attack_open_flute_60.png](figures/attack_open_flute_60.png) |

Valeurs chiffrées : [figures/attack_summary.txt](figures/attack_summary.txt).

| Tuyau | t50 de H1, avant → après | Mode suivant |
|---|---|---|
| Principal C2 | 193 → 431 ms (12,6 → 28,2 T) | H2 reste derrière |
| Principal C4 | 28 → 106 ms (7,3 → 27,7 T) | l'octave ne précède plus (+7,1 dB → −8,7 dB au plus) |
| Principal C6 | 5,6 → 25 ms (5,8 → 26,3 T) | H2 précède de 4,9 T, +12,5 dB à 6 ms, puis s'éteint |
| Bourdon C3 / C5 | 24 → 42 ms / 5,0 → 12,5 ms | H3 derrière, sans accrochage |
| Gambe C4 | 70 → 76 ms | H2/H1 au plus +20 → +3,1 dB |
| Flûte ouverte C4 | 65 → 36 ms | — |

- **Plus proche des valeurs publiées.** Les attaques des principaux passent de 6 à 13 périodes à 26 à 28. La littérature [secondaire] donne environ 50 périodes pour les principaux, 25 à 30 pour les flûtes et plus de 40 pour les gambes. Les bouchés (5 à 7 T) restent plus rapides.
- **Croissance précoce des partiels supérieurs.** Elle vient de la seule dynamique du jet : `jetFlue` n'a ni précurseur, ni `jetTilt`, ni `FundamentalMode`. Le jet encore lent de la montée du pied a un retard de convection plus long, qui favorise le mode 2. Ce mode croît plus vite pendant la phase linéaire, puis la saturation du jet par le fondamental l'éteint (`TEST_RESULTS.md` § 4.4). Les précurseurs exagérés de l'ancien modèle disparaissent (Gambe C4 : H2 +20 dB pendant 36 ms).

### 6.2 Régime tenu

- **Timbre, style d'origine.**
  - H1 à ±0,7 dB, H2–H5 relatifs à ±0,9 dB de l'étape 1 (Principal, Gambe) ;
  - Bourdon : H3/H5 à ±0,2 dB ;
  - le Bourdon gagne des harmoniques pairs à −37 à −63 dB re H1.
- **Justesse.**
  - Tenue : ≤ 0,11 cent ;
  - tempéraments : 0,07 à 0,15 cent hors des deux notes les plus graves. À MIDI 36 et 40, l'écart de −1,4 et −0,3 cent est mesuré pendant l'attaque ; tenu, il vaut +0,06 cent.
- **Vent ±5 %.**
  - Hauteur : ±2,0 cents (Principal) et ±4,8 cents (Bourdon), comme avant ;
  - niveau : ±0,34 à ±0,40 dB, contre ±0,26 à ±0,44 dB avant (§ 6.4).
- **Tremblant.**
  - Modulation de fréquence : 50,6 cents crête à crête (53,9 avant) ;
  - modulation d'amplitude : 9,4 dB (9,6 avant), après correction (§ 6.4).

### 6.4 Niveau et vent : correction du tremblant

**Constat [mesuré].** Le jet seul suit à peine le vent. Mesuré sur 6 familles × 3 notes, vent tenu de 0,7 à 1,3, l'amplitude tenue varie comme :
- jet seul : p^0,1 à p^0,35 ;
- ancienne boucle : p^0,7 à p^0,9 pour les principaux, bourdons, soubasses et nasards, et davantage pour la flûte et la gambe.

Conséquence : avec un tremblant de profondeur 0,5 (vent ±50 %), la modulation d'amplitude tombait à 3,0 dB crête à crête, contre 9,6 dB.

[hypothèse] Le niveau est régulé par la saturation du jet (tanh du profil) et par les pertes de bouche, qui fixent l'amplitude presque indépendamment de la vitesse du jet. Le terme de Bernoulli seul donnerait p^0,5.

**Correction.** Le niveau rayonné d'un tuyau jet-drive est multiplié par vent^0,7 (`Pipe::JetWindLevel`).
- Le vent est l'écart instantané de vent du tuyau : tremblant, réservoir, dérive lente, sensibilité de la voix.
- Le calcul utilise un développement du second ordre, mis en cache tant que le vent ne change pas (écart ≤ 0,1 dB pour ±50 %).
- Au vent nominal, le gain vaut exactement 1.

[hypothèse calibrée] L'exposant 0,7 rend au jet la pente de l'ancienne boucle, sur laquelle les profondeurs de tremblant des exemples ont été réglées. Il n'a pas été mesuré sur de vrais tuyaux.

**Résultat [mesuré].**
- Exposant total : 0,6 à 1,1 selon le tuyau ;
- tremblant : modulation d'amplitude 9,35 dB (boucle 9,55 dB), modulation de fréquence 50,6 cents (inchangée) ;
- vent ±5 % : ±0,38 dB au Principal, ±0,36 dB au Bourdon ;
- sans tremblant (274 tuyaux) : niveau ±0,005 dB, diapason 0,000 cent, crête ±0,03 dB, t50 ≤ 0,27 ms. Ce reste vient de la dérive lente (`wander_depth`, 0,3 à 0,6 %) des voix.

Le test `jet_drive_regression` vérifie que l'exposant reste entre 0,5 et 1,5.

**Coût [mesuré]** (moteur, 48 kHz, 128 et 510 tuyaux, blocs de 64 et 256, scénarios tenu, tremblant et pression) : aucun surcoût mesurable. Le jet est entre −3 et −15 % par rapport à la matrice précédente, et la boucle, inchangée, entre +3 et −13 % : c'est la dispersion d'une passe à l'autre (`engine_trem.csv`). Le gain n'est recalculé que lorsque le vent change, pour une multiplication par échantillon de sortie.

### 6.3 Relâchements, réattaques, registrations

- **Relâchements.**
  - La queue est la résonance libre du tuyau : 2 à 5 fois plus longue qu'avant (−60 dB en 380 ms au Principal C4, contre 69 ms).
  - Elle est bornée à 0,6 s de plus que l'enveloppe, puis un fondu de 150 ms la termine.
- **Réattaques rapides** (25 ms de silence) : sorties finies, aucun clic. L'énergie au-dessus de 8 kHz après la reprise vaut −80,3 dB, contre −79,3 dB tenu. Le maximum tombe 38 ms après la reprise, dans le transitoire.
- **Registrations** (fonds 8', plein-jeu, tutti de 47 jeux et 358 tuyaux) : finies, sans écrêtage, dérive de niveau ≤ 1,7 dB sur 3 s.
- **Niveaux dans l'orgue 47.**
  - Par jeu : −0,3 à −0,6 dB pour les fonds ; −1,8 dB pour la Doublette ; −2,7 à −3,0 dB pour les cordes (corrigé, § 6.6).
  - Mélanges : +1,0 dB en moyenne, avec ±2 dB d'un accord à l'autre [hypothèse : relations de phase entre rangs].

### 6.5 Styles classique et romantique : correction

**Constat [mesuré]** (voix stylées comparées à la voix de base, Principal, Bourdon, Gambe, Flûte ouverte, C2 à C6) :
- Timbre tenu :
  - classique : H1 +0,6 à +1,5 dB, H2–H5 jusqu'à 11 dB d'écart ;
  - romantique : H1 −0,3 à −0,6 dB, jusqu'à 7 dB.
- Cause : `voiced_speech` (`tonal_styles.py`) donne au style sa surpression d'attaque en changeant `windSustain`, puis multiplie `pressure` par 0,85/`windSustain` pour garder `pressure` × `windSustain`.
  - Pour l'ancienne boucle, c'est bien la pression tenue.
  - Le jet, lui, prend sa pression tenue sur `pressure` seul : le style classique le soufflait 42 % plus fort, le romantique 10 % moins fort.
- Deuxième défaut, dans les fichiers d'exemple : les profils de timbre des styles (`PROFILES`, en dB par partiel) étaient ajoutés aux correcteurs H2–H8. Sur les principaux et les gambes, dont les correcteurs résiduels sont forts, les sections en cloche se recouvrent, et la réponse obtenue dépassait le profil de 1,5 à 2,8 dB.

**Corrections** :
- `voiced_speech(bank, style, jet)` : pour une voix jet-drive, `pressure` reste inchangé. Seuls `windSustain`, `windDecay` et `windAttack` changent, donc la surpression et la vitesse de montée. `tonal_styles.uses_jet` détermine le modèle de la voix, y compris avant que `pipe_character.py` pose le caractère.
- `pipe_character.offset_trims` : les correcteurs stylés sont résolus, note par note, pour que la réponse compilée à H2–H8 soit celle de la voix de base plus le profil du style. C'est la même méthode que `compensated_trims` pour le formant.

Les exemples, la table de niveaux (`flue_loudness.json`) et les courbes de niveau des jeux ont été régénérés. Les jeux de base ne bougent que de 0,01 dB au plus. Les jeux stylés reprennent leur niveau par la courbe : jusqu'à 2,4 dB (classique) et 0,65 dB (romantique) sur les gains de note.

**Résultat [mesuré]** (`build/listening/jet-drive-step5/style_profile.py`, fichiers d'exemple stylés comparés aux voix de base, 5 familles × 2 styles × 3 notes) :
- **Profil de timbre** : écart au profil ≤ 0,4 dB sur H2–H8 pour les principaux, bourdons, flûtes et nasards. Exceptions : jusqu'à 1,0 dB sur la gambe, et 1,8 dB sur un partiel faible de la gambe romantique en C5. Le H8 du nasard en C5 est atténué par le fondu près de Nyquist, comme pour toute voix.
- **Correctif de pression seul** (`voiced_speech`, sans les profils) : H1 0,0 dB, H2–H5 ≤ 0,1 dB d'écart au timbre de base.
- **Attaque** (t50 de H1, base → classique → romantique) : Principal C4 106 → 79 → 127 ms ; Bourdon C4 23 → 16 → 32 ms ; Flûte ouverte C4 36 → 23 → 56 ms ; Gambe C4 76 → 59 → 99 ms.
  - Le classique parle plus vite, avec une surpression franche (pied ouvert) ;
  - le romantique parle plus lentement (pied fermé, dents).
- **Contraste mesuré par la régression** (`test_tonal_styles.py`, la4, classique − romantique) : Principal H5 +11,8 dB (profil +10), Bourdon H3 +6,0 dB (+6), Flûte ouverte H3 +5,8 dB (+6), Gambe H4 −5,7 dB (−6). Les voix jet y sont rendues par le moteur natif avec leur caractère : la référence Python n'a que l'ancienne boucle, qui lit `pressure` × `windSustain` et inversait le contraste.
- **Accord** : `tune_catalogue.py --update` a mesuré les configurations stylées nouvelles, 0 correction et 0 échec ; `docs/CATALOGUE_TUNING.json` est à jour.
- **Niveau de la voix** : classique −1,0 à −2,1 dB, romantique −2,2 à +1,0 dB. C'est la marge voulue par `styled_voice` (`level_db` et la réserve des profils positifs), puis la courbe de niveau des jeux corrige l'ensemble.

### 6.6 Niveau des cordes dans les orgues : correction

**Constat [mesuré]** (volume perçu tuyau par tuyau, pondération de `revoice_flues.py`, voix actuelles comparées à celles d'avant le jet, commit `f26283b`) :
- les voix de base gardent leur niveau à 0,13 dB près : `jet_drive_trims.py` règle leur `outputLevel` pour cela ;
- les voix stylées non : cordes romantiques −0,4 à −1,5 dB, cordes classiques jusqu'à +0,6 dB, principaux classiques −0,2 à −0,7 dB ;
- 42 des 50 orgues d'exemple sont stylés (23 classiques, 19 romantiques) : leurs cordes paraissaient plus faibles. Dans l'orgue 47 (romantique), Salicional −1,1 dB, Violoncelle −1,25 dB, Dulciane 4 −1,6 dB.

**Cause.** Le niveau d'une voix stylée est « niveau du style − 0,35 × la plus forte correction positive ». Le changement de timbre du style change aussi le volume perçu. Sur l'ancienne boucle, les profils, simplement ajoutés aux correcteurs, dépassaient leur cible (§ 6.5) : les cordes romantiques, éclaircies davantage, sonnaient plus fort, et les orgues ont été équilibrés ainsi. Depuis que les profils sont appliqués exactement, ce surplus de volume a disparu, sans compensation.

**Correction** (`python/style_levels.py`, `style_levels.json`) :
- **référence**, mesurée une fois sur les exemples de l'ancienne boucle (`f26283b`) : le changement de volume perçu du style (voix stylée − voix de base), par voix et par note (tous les 3 demi-tons, de do1 à do8). Cela couvre 62 voix à bouche stylées, dont les voix dérivées du catalogue (Gambe4, Gambe16, Quintadena…), reconstruites depuis leur voix parente comme le fait `catalogue_voicing.extend_voices` ;
- **ajustement** : le même changement est mesuré sur les voix jet stylées actuelles, sans correction. Le gain qui restitue la référence est stocké par note, borné à ±3 dB. Les mesures ratées du grave extrême (changement > 6 dB, ou point à plus de 1,5 dB de la médiane de ses voisins) sont écartées puis interpolées ;
- `tonal_styles.styled_voice` applique ce gain à l'`outputLevel` des voix jet-drive.

Corrections obtenues (médianes) : Gambe romantique +1,0 dB, Salicional romantique +0,5 dB, Gambe16 +1,1 dB, Gambe4 +0,9 dB, cordes classiques −0,2 à −0,4 dB. Les autres familles restent sous ±0,35 dB, sauf la Quintadena (±0,8 dB). Plus forte correction : 3,0 dB.

**Résultat [mesuré]** (après régénération des exemples, de la table de niveaux et du rapport d'accord) :
- **voix stylées**, comparées à l'ancienne boucle : Gambe, Salicional, Principal, Bourdon et Flûte ouverte, classiques et romantiques, à 0,13 dB près ;
- **cordes de l'orgue 47, tuyau par tuyau** : Salicional, Unda Maris, Voix céleste et Dulciane 4 à 0,1 dB près ;
- **orgue complet** (moteur, salle contournée, chaque jeu seul, moyenne de trois accords de six notes) :
  - orgue 47 : Salicional +0,2 dB, Violoncelle +0,6, Viole de gambe −0,1, Viole d'amour +0,7, Dulciane 4 −0,05, Unda Maris +0,8 ;
  - orgue 38 (classique) : Dulciane 8 −0,6 dB ;
  - les fonds de ces deux orgues sont à −0,7 à +0,4 dB ;
- **Voix céleste** : −1,2 à −1,4 dB en accord, mais 0 à +0,5 dB note par note, comme la Viole de gambe, qui utilise la même voix. L'écart en accord vient des harmoniques communs aux notes de l'accord, dont la somme dépend des phases (§ 6.3, mélanges) ;
- **accord** : `tune_catalogue.py --update`, 0 correction, 0 échec.

**Hors champ.** Le Quintaton 16 de l'orgue 47 est à −6 dB dans l'orgue. Ce n'est pas un effet du style : sa voix dérivée (Quintadena16) reçoit une égalisation forte (+11 dB sur H3), ajoutée à des correcteurs résiduels déjà grands. C'est le défaut corrigé pour les styles au § 6.5, et il n'est pas traité ici.

## 7. Performances

Détail : `BENCHMARK_RESULTS.md`. Mesures sur un seul fil, Release, orgue 47.

### 7.1 Coût avant/après

| Grandeur | Ancienne boucle | Jet-drive |
|---|---|---|
| Moteur, régime tenu, 510 tuyaux, 48 kHz | 150 ns / tuyau / échantillon | 177 ns (+18 %) |
| Moteur, surcoût moyen selon la polyphonie (16 à 510 tuyaux, 3 fréquences) | — | +13 à +34 % |
| Tuyaux tenus sur un cœur (48 kHz, blocs de 256) | ≈ 139 | ≈ 118 |
| Tuyau seul ×1 : tick complet / noyau | 141 / 56 ns | 164 / 105 ns |
| Tuyau seul ×4 (aigus) | 343 ns | 522 ns |
| Relâchement, 510 tuyaux | 3,8 ms / bloc | 12,5 ms / bloc |
| Compilation de l'orgue 47 | 0,66 s | 2,48 s |

### 7.2 Optimisations

- **Profil.** Le noyau est limité par la latence de ses récurrences. Le pied en représente 21 %, le tanh de la déflexion 12 %, les filtres de sortie 6 %. Bruits, recherche de l'indice et interpolation : ≈ 0.
- **Gardées :**
  - tranches de convection entrelacées (phase et déviation dans une même structure) : neutre en temps, résultat identique ;
  - **pas long du pied près de l'équilibre** : noyau −17 %, tick −11 % (×1) et −13 % (×4/×8) ; dans le moteur, −5 à −21 % à 510 tuyaux. Son identique (§ 8.3).
- **Essayées sans gain, annulées :**
  - pied réécrit avec 3 divisions au lieu de 5 ;
  - `fastTanh` sans branchement.
- **Rejetée :** pas long du pied appliqué partout.
  - Gain : −15 % sur le noyau.
  - Effet : attaques retardées de 3,4 ms en moyenne, jusqu'à 53 ms dans le grave, crête −3,8 dB.
  - Cause : la loi d'orifice √p est raide près de p = 0, bien plus vite que la constante de temps nominale du pied.
- **Exclues par le cahier des charges :** SIMD explicite, arrêt du jet après l'attaque, oscillateur simplifié.
- **Non tentée :** entrelacer plusieurs tuyaux pour masquer la latence (§ 10).

### 7.3 Mémoire

- **Par tuyau.** Retards de 1,2 à 72 Kio, contre 0,5 à 8 Kio (×2,5 à ×9 selon la note). L'objet `Pipe` est inchangé (1816 octets).
- **Orgue 47 chargé.** 32,5 → 47,0 Mo (+45 %). Orgue 41 : 32,8 → 44,0 Mo.
- **Banque compilée.** +6 %.

## 8. Validation

### 8.1 Tests

Détail : `TEST_RESULTS.md` § 1.

| Suite | Résultat |
|---|---|
| CTest cœur | 14/14 |
| CTest Studio Native | 18/18 |
| CTest VPO | 25/25 |
| Hôtes de test CLAP et VST3 | 24 contrôles chacun, 0 échec |
| `run_regression.py --gui` (applications Python, éditeurs, MIDI Offline) | 33 suites |
| Tests du générateur hors ligne, ligne de commande | 6/6, rendu WAV correct |
| Builds CLAP, VST3, Standalone, VPO, Studio Native | sans erreur ; aucune dépendance à Python (`dumpbin`) |

### 8.2 Audit temps réel

Le chemin du jet :
- n'alloue pas, ne verrouille pas, ne fait pas d'E/S ;
- protège les dénormaux (FTZ/DAZ) ;
- remet à zéro un tuyau dont la sortie n'est pas finie ;
- masque ses indices.

Ses coûts ponctuels sont bornés :
- effacement des tranches ≤ 32 Kio à une attaque depuis le silence ;
- relâchement borné à 0,6 s + 150 ms.

Le pas long du pied ne s'applique jamais pendant une attaque : une attaque coûte ce qu'elle coûtait à l'étape 4. La gigue (p99,9 / moyenne) est la même que celle de la boucle.

**Limite :** sur un seul fil, la polyphonie tenue passe d'environ 139 à 118 tuyaux à 48 kHz.

### 8.3 Validation de l'optimisation

Les 274 tuyaux jet des voix d'exemple ont été rendus avec la version de l'étape 4 puis avec la version finale (même graine). Écarts maximaux :
- niveau : 0,000 dB ;
- diapason : 0,000 cent ;
- t50 : 0,021 ms (1 échantillon) ;
- crête : 0,002 dB ;
- forme d'onde : différence à −58 dB en médiane, −41 dB au pire.

Les transitoires, la stabilité, la justesse et le timbre sont conservés.

### 8.4 Ancien modèle

Les changements de l'étape 5 se trouvent tous dans le chemin jet-drive :
- `jetFlue` ;
- `JetDrive` ;
- la fenêtre de relâchement sous `jd.on`.

L'ancienne boucle (`flue`) n'est pas modifiée [lecture du code]. Les tests qui la couvrent passent.

## 9. Limites connues

1. **Niveau et vent** : la pente niveau/vent du jet vient d'un gain de sortie calibré sur l'ancienne boucle (vent^0,7, § 6.4), pas de la physique du jet seul. Ce gain a corrigé le tremblant (9,4 dB de modulation d'amplitude, contre 3,0 dB avant correction).
2. **Relâchement borné** : la résonance libre des basses (2,5 s à C2) est coupée par un fondu après 0,6 s. Une fenêtre de 3 s faisait échouer trois tests (voix bloquées, silence attendu en fin de queue).
3. **Attaques des basses des principaux** : 431 ms à C2. Les accélérer réduit la marge de stabilité du fondamental sur le mode 4 (étape 3).
4. **Partiels des principaux et des cordes** : ils viennent encore des correcteurs résiduels (≈ 19 dB et 23 à 26 dB), pas du jet seul. Le niveau des cordes dans l'orgue est corrigé (§ 6.6).
5. **Styles `classical` et `romantic` — corrigé** (§ 6.5). Le timbre tenu des voix stylées s'écartait de 3 à 11 dB, parce que `voiced_speech` changeait la pression tenue du jet. Les profils de style étaient aussi exagérés jusqu'à 1,4 fois sur les correcteurs forts.
6. **Pression tenue** : pour l'ancienne boucle, elle vaut `pressure` × `windSustain` ; pour le jet, elle vaut `pressure`, et la surpression d'attaque vient de 1/`windSustain`. Les deux sens coexistent : `voiced_speech` traite chacun selon le modèle de la voix.
7. **Flûte harmonique** : le régime est choisi par le jet et une reprise vers les tuyaux ordinaires dans le haut, sans trou de mi-longueur.
8. **Coût** : +13 à +34 % de CPU, +45 % de mémoire, compilation ×3,8.
9. **Pas de référence Python** du jet-drive : une seule implémentation, en C++.
10. **Aucune écoute** n'a été faite. Les fichiers avant/après sont prêts.

## 10. Améliorations futures

- **Coût** : traiter plusieurs tuyaux de même facteur de suréchantillonnage en lots entrelacés (sans SIMD explicite), pour masquer la latence des récurrences du pied, de la bouche et des filtres. C'est la seule piste de gain important identifiée par le profil.
- **Niveau et vent** : remplacer le gain calibré (§ 6.4) par la physique. Comprendre pourquoi les pertes de bouche fixent l'amplitude, puis comparer à des mesures de niveau en fonction de la pression sur de vrais tuyaux.
- **Relâchement** : fenêtre plus longue pour les basses, à condition d'adapter les tests de « voix bloquée » à une queue légitime. Une autre voie est de laisser la salle porter la fin de la queue.
- **Timbre physique** :
  - décalage du biseau compatible avec une attaque rapide, pour les partiels pairs des principaux ;
  - freins harmoniques pour les cordes ;
  - trou de mi-longueur pour la flûte harmonique.

  Le but est de réduire les correcteurs résiduels.
- **Voix dérivées du catalogue** : résoudre leur égalisation (`catalogue_voicing.DERIVED`) sur la réponse compilée, comme les profils de style (`offset_trims`) ; le Quintaton 16 perd 6 dB dans l'orgue 47 (§ 6.6).
- **Styles** : réunir les deux sens de la pression tenue (boucle : `pressure` × `windSustain` ; jet : `pressure`) dans un seul champ, pour que l'ancienne boucle et le jet lisent la même voix de la même façon.
- **Multifil** : remesurer la répartition des workers avec le jet.
- **Écoute** comparative avant/après, et réglages qui en découlent.

## 11. Retour à l'ancien modèle

Le modèle d'origine reste dans le code (`Pipe::flue`) et se choisit voix par voix (`jet_drive = 0`).

- **Pour une voix** : mettre `jet_drive` à 0 dans l'éditeur (section « 7. Air jet »). Cette voix reprend l'ancienne boucle, mais garde ses correcteurs résiduels ; pour retrouver aussi son timbre d'origine, utiliser la procédure suivante.
- **Pour tous les exemples** (`04_VOICING.md` § 7) :
  1. `python/pipe_character.py` : `JET_ENABLED = False` ;
  2. `cd python && python jet_drive_trims.py revert` : correcteurs et niveaux d'origine, gardés dans `jet_drive_trims.json` ;
  3. régénérer les exemples (`export_presets.py`, `export_compositions.py`, `pipe_character.py`, `revoice_flues.py table`, ces trois scripts une seconde fois, puis `tune_catalogue.py --update`).
- **Pour les mesures comparatives** : `organ_jet_benchmark` force `jet_drive` à 0 ou 1 en mémoire, sans toucher aux fichiers.

Les fichiers d'orgue antérieurs au jet-drive se chargent et sonnent comme avant. Les champs absents prennent leur valeur par défaut, et `jet_drive` vaut 0 par défaut.

## 12. Fichiers modifiés à l'étape 5

| Fichier | Changement |
|---|---|
| `VibeOrganPlugins/src/dsp/PipeModel.h` | pas long du pied près de l'équilibre ; tranches de convection entrelacées (`JetDrive::Slot`) ; fenêtre de relâchement du jet (−60 dB, ≤ 0,6 s, fondu de 150 ms) |
| `VibeOrganPlugins/src/dsp/PipeModel.h` (après la validation) | niveau rayonné du jet ∝ vent^0,7 (`JetWindLevel`) : correction du tremblant (§ 6.4) |
| `VibeOrganPlugins/tests/jet_drive_test.cpp` | contrôle de la pente niveau/vent |
| `VibeOrganPlugins/src/NativeApi.cpp` | la sonde rapporte la vitesse de jet interpolée |
| `VibeOrganPlugins/tests/benchmark_jet_drive.cpp`, `CMakeLists.txt` | outil de mesure `organ_jet_benchmark` (modes `engine`, `pipe`, `release`, `memory`) |
| `docs/jet_drive/JET_DRIVE_REPORT.md`, `BENCHMARK_RESULTS.md`, `TEST_RESULTS.md`, `final.json`, `figures/` | rapports et mesures de l'étape 5 |
