# Étape 3 — Transitoires et compétition de modes

Ce document rend compte de l'étape 3 (`prompt3.txt`) :
- les outils d'analyse et de calibration ;
- les corrections du moteur ;
- les mesures sur Principal 8' et Bourdon 8' ;
- la réévaluation du chiff ;
- la vérification sur tout le clavier.

Les valeurs marquées **[mesuré]** viennent des outils décrits au § 1 (rendu sec natif, 48 kHz, voix d'exemple `01 Principal` et `02 Bourdon` avec `jet_drive = 1`). Les choix non vérifiés expérimentalement sont marqués **[hypothèse]**.

## 0. Résumé

| Question | Réponse |
|---|---|
| H2 peut-il croître vite au début du Principal, puis céder naturellement au fondamental ? | **Oui, avec un réglage particulier**, sans aucun forçage [mesuré]. Réglage : `cut_up` 0,55, `jet_height` 0,25, `jet_convection` 0,5, `jet_growth` 0,4. À C4, H2 dépasse H1 pendant 28 ms (jusqu'à +5 dB), puis le fondamental s'établit en 86 ms. Les notes voisines 48 et 72 ne le font pas. Avec les valeurs par défaut, H2 reste derrière H1 : le mode 2 est stable au nominal (−2,1 dB/période). |
| H3 peut-il précéder sur le Bourdon ? | **Non** dans les réglages testés [mesuré]. La cause est physique et mesurée (§ 5) : l'avance linéaire du mode 3 n'existe que pour u ≈ 0,5–0,6, elle reste petite (≈ +1 dB/période) et le fondamental croît aussi pendant ce temps. |
| Le moteur était-il en cause ? | **Oui, sur trois points corrigés** (§ 2) : des pertes de résonateur non physiques (Q₂/Q₁ ≈ 0,3, Q₃ ≈ 2 sur le Bourdon), l'impulsion d'arrivée du jet absente de la source, et le chiff compté deux fois. S'y ajoute un accord imprécis pour le Bourdon (−7 cents), corrigé par équilibrage harmonique. |
| Justesse | Sous 0,2 cent de MIDI 36 à 96 pour les deux jeux, sans octave ni douzième permanente. Sur 16–127, le Bourdon est conforme partout ; le Principal de 30 à 110 [mesuré, § 7]. |

## 1. Outils

| Outil | Rôle |
|---|---|
| `vo_pipe_render_probe`, `vo_pipe_jet_coefficients` (ABI 4, `NativeApi.h`), `NativePipe.process_probe` / `jet_coefficients` | Sonde du noyau, par échantillon de sortie : pression du pied p/P0, vitesse du jet u = U_j/U0, retard de convection (ms), déviation au biseau (η − y0)/b et vitesse de bouche. Elle donne aussi les coefficients compilés d'un tuyau. Le rendu est identique au bit près à `vo_pipe_render` [mesuré, `test_jet_drive.py`]. |
| `python/jet_drive_transients.py` | Analyse d'une attaque (ci-dessous). Produit un résumé, un JSON, des courbes et un WAV 24 bits. |
| `python/jet_drive_loop.py` | Boucle linéarisée du noyau (gain et phase, racines et taux de croissance par mode) à partir des coefficients compilés. |
| `python/jet_drive_explore.py` | Balayages automatiques, un paramètre à la fois, sur trois notes de chaque jeu. |
| `python/jet_drive_calibrate.py` | Vérification note à note sur l'étendue demandée (0–127) : démarrage, justesse, régime, stabilité, réattaque, relâchement. |

### Méthode d'analyse des transitoires

- **Partiels.** Démodulation complexe à k·f, puis deux filtres rectangulaires d'une période.
  - La résolution temporelle est d'environ une période. Les instants sont centrés, à ± une demi-période près.
  - La demi-largeur à −6 dB est d'environ f/2 : un partiel voisin (écart f) est rejeté.
  - C'est le compromis temps-fréquence le plus fin qui sépare encore les harmoniques. Une TFCT plus longue étalerait l'attaque ; une plus courte mélangerait H1 et H2.
- **Fréquence instantanée** : dérivée de la phase du partiel démodulé, comparée à k·f.
- **Modes du résonateur et harmoniques.** L'analyse linéaire donne les résonances passives (racines de la boucle à u = 0), qui ne sont pas harmoniques : le mode 3 du Bourdon C4 est à 3,13·f [mesuré]. Pendant l'attaque, un partiel qui croît à sa propre fréquence (mode) se distingue ainsi d'un harmonique forcé par le fondamental (k·f exact).
- **Indicateurs mesurés.**
  - **Taux de croissance initial** (dB/période) : pente du partiel entre max(−30 dB, bruit + 6 dB) et −6 dB sous son niveau tenu.
  - **Avance du mode suivant** : écart, en périodes, entre les instants où H1 et Hk atteignent −20 dB sous H1 tenu. Le seuil est fixe pour qu'un Hk tenu faible ne compte pas son bruit comme un départ.
  - **Dominance** : durée où Hk > H1 alors que Hk est un son (au-dessus de −20 dB sous H1 tenu ; le chiff atteint environ −23 dB dans la bande de H2).
  - **Établissement du fondamental** : dernier instant où H1 sort de ± 1 dB de son niveau tenu.
- **Croissance linéaire le long de l'attaque.**
  - Pour chaque mode, la racine la moins amortie de 1 − L(s) dans la bande du mode (± la moitié de l'espacement des modes, plusieurs points de départ) est suivie en fonction de u. On l'évalue ensuite le long du u mesuré.
  - C'est une approximation **quasi statique** [hypothèse] : valable quand u varie lentement à l'échelle d'une période, ce qui n'est pas le cas pendant la première milliseconde.
  - L'analyse linéaire prédit correctement le régime simulé. Taux de croissance de H1 : 1,6 prédit contre 1,4–1,5 dB/période mesuré au Principal C4. Accrochage sur le mode 4 du Principal et le mode 5 du Bourdon avec des pertes trop faibles (§ 2) [mesuré].

Exemple : `python jet_drive_transients.py --voice "01 Principal" --note 60 --set cut_up=0.55 --plot out.png --wav out.wav`.

## 2. Corrections du moteur

### 2.1 Pertes du résonateur

**Constat [mesuré].**
- Le jet-drive de l'étape 2 réutilisait le filtre de pertes de l'ancien modèle : un Butterworth d'ordre 2 à `lossRatio`·f, réglé pour le timbre et non pour la physique.
- Q passifs du Principal C4 : 83, 26, 13, 10 (modes 1 à 4).
- Q passifs du Bourdon C4 : 14 et 2 (modes 1 et 3).
- Dans un tuyau réel, les modes supérieurs ont des Q du même ordre que le fondamental. Avec ce filtre, H2 et H3 ne pouvaient jamais croître : le mode 2 du Principal était à −4,5 dB/période au nominal, le mode 3 du Bourdon à −50 dB/période.
- Sa phase (passe-bas à 2,6·f) rendait de plus les modes très inharmoniques.

**Correction** (`PipeCompiler.cpp`, `pipe()`). Pour un tuyau jet-drive, `BoreLoss` devient la perte physique par aller-retour :

```
|H(nf)| = exp(−δ_paroi·(c_paroi·√n − 1) − c_ray·N_ext·(k_n r)²/2)
```

- δ_paroi est la perte visco-thermique théorique à f, déjà dans `attenuation`.
- N_ext est le nombre d'extrémités rayonnantes : 2 pour un tuyau ouvert (bouche et sommet), 1 pour un bouché (bouche).
- La réalisation est un passe-bas bilinéaire du premier ordre ajusté exactement sur les modes 1 et 3. Sa phase est presque un retard pur, donc les modes restent presque harmoniques : le mode 2 du Principal C4 est à 2,03·f, le mode 3 du Bourdon C4 à 3,13·f [mesuré].
- L'ancien modèle et les tuyaux jet-drive gardent le même guide d'ondes et le même accord ; seul le filtre change.

**Calibration [hypothèse calibrée].** Avec c_paroi = c_ray = 1, c'est-à-dire la théorie à paroi lisse et extrémité nue, les mesures sont les suivantes :
- Q du Principal C4 : 120, 120, 103 ;
- le Principal accroche le **mode 4** au nominal, et le Bourdon le **mode 5** [mesuré, simulation et analyse linéaire].

Valeurs retenues :
- c_paroi = 2 ;
- c_ray = 3 pour un tuyau ouvert, 1 pour un bouché.

Ce sont les plus petites pertes qui gardent le fondamental devant le mode 4 au Principal C4. Les raisons physiques invoquées sont les arêtes de la bouche, la rugosité et le rayonnement d'une large fenêtre ; elles ne sont pas vérifiées une à une.

| Q passifs [mesuré] | Mode 1 | 2 | 3 | 4 |
|---|---|---|---|---|
| Principal C2 / C4 / C6 | 88 / 51 / 23 | 77 / 38 / 15 | 63 / 31 / 13 | 53 / 27 / 12 |
| Bourdon C2 / C4 / C6 (modes 1, 3, 5, 7) | 114 / 50 / 16 | 55 / 22 / 8 | 37 / 17 / — | 30 / 15 / 7 |

### 2.2 Impulsion d'arrivée du jet

- Le débit qui entre dans le tuyau est Q_in ∝ U_j·(1 + tanh((η − y0)/b)) (Verge, Fabre). La source de l'étape 2 n'en prenait que U_j·d tanh/dt.
- Le terme (1 + tanh)·dU_j/dt manquait : c'est l'impulsion de pression du jet qui arrive au biseau.
- En régime tenu, il est nul : l'accord n'est pas modifié. Pendant l'attaque, il excite le résonateur de façon déterministe.
- Effets [mesuré] :
  - l'oscillation démarre sans aucun bruit (chiff et turbulence à 0, Principal et Bourdon C4) ;
  - le Bourdon parle en 5 périodes au lieu de 8 à 15 ;
  - à C2, avec une montée de pied lente (16 ms), le Bourdon ne s'accroche plus sur un mode supérieur.
- Au relâchement, la disparition du jet donne l'impulsion inverse.

### 2.3 Chiff sans double comptage

- **Constat.** À l'étape 2, le bruit d'attaque existant (chiff) déviait le jet **et** était ajouté au son rayonné. Le premier chemin est physique : la turbulence du jet est filtrée par le jet et le résonateur. Le second compte le même bruit une deuxième fois.
- Mesure au Principal C4, 40 premières ms, avec l'ajout direct : le bruit hors harmoniques n'est que 4,7 dB sous les partiels ; il masque les transitoires tonals.
- **Correction** : en jet-drive, le chiff n'agit plus que par le jet.
- **Effets [mesuré]** :
  - Principal C4 : bruit/partiels passe de −4,7 à −7,4 dB pendant les 40 premières ms ;
  - Bourdon C4 : −24,5 dB ;
  - sans chiff : −11,3 et −37,4 dB.
- **Turbulence du jet** : jusqu'à 0,3, son effet sur l'attaque est faible (t50 du Principal C4 : 89 à 113 ms selon la graine). À 1, elle crée un H2 bruité jusqu'à +16 dB au-dessus de H1. La valeur par défaut 0,1 est conservée.
- Le bruit n'est plus nécessaire au démarrage ; il module seulement l'attaque, de ± 10 % selon la graine (Principal C4).

### 2.4 Accord par équilibrage harmonique

- La fonction descriptive de l'étape 2 ne voit que le fondamental. Sur le Bourdon, H3 (−18 dB) modifie la composante fondamentale de la perte quadratique de bouche K·v|v| : de −4 à −7 cents [mesuré]. Avec `mouth_loss` = 0, l'erreur tombe à −0,5 cent.
- `harmonicBalance` (`PipeCompiler.cpp`) résout le régime tenu du noyau :
  - 6 harmoniques et la moyenne de la vitesse de bouche, plus le retard D ;
  - non-linéarités échantillonnées 64 fois par période ;
  - Newton amorti, en partant de la fonction descriptive.
- Le nombre d'harmoniques est convergé : 6, 10 et 16 harmoniques donnent le même D à 0,01 cent près [mesuré, prototype].
- Si Newton échoue, ou s'éloigne de plus de 5 % de la période, on garde la fonction descriptive.
- Coût : 1,5 ms au lieu de 0,76 ms de compilation par tuyau [mesuré, Principal]. Rien ne change dans le fil audio.

### 2.5 Valeurs par défaut

- `jet_height` passe de 0,25 à 0,35 et `jet_convection` de 0,4 à 0,5, soit τ/T = 0,235 au nominal.
- Avec les pertes du § 2.1 et les anciennes valeurs, la marge de croissance du fondamental sur le mode le plus rapide était négative sous C3 (Principal) et à C2 (Bourdon).
- Avec les nouvelles, elle est positive sur tout le clavier [mesuré, analyse linéaire] :

| Marge (dB/période) à u = 1 | 36 | 48 | 60 | 72 | 84 | 96 |
|---|---|---|---|---|---|---|
| Principal | +0,8 | +1,3 | +2,0 | +3,5 | +6,0 | +6,7 |
| Bourdon | +1,5 | +2,7 | +5,3 | +10,1 | +19,0 | +25,7 |

- Les valeurs de l'étape 2 restent dans la plage des champs. Aucun exemple n'active encore le jet-drive.

## 3. Gain de boucle et taux de croissance

Croissance linéaire (dB par période du fondamental) des modes en fonction de la vitesse du jet u = U_j/U0, avec les valeurs par défaut [mesuré, `jet_drive_loop.py`] :

| Principal C4, u = | 0,2 | 0,4 | 0,5 | 0,6 | 0,8 | 1,0 | 1,2 |
|---|---|---|---|---|---|---|---|
| mode 1 | +0,7 | −2,5 | −0,9 | +0,2 | +1,2 | **+1,6** | +1,7 |
| mode 2 | −1,7 | **+0,8** | **+0,5** | −3,2 | −4,9 | −2,1 | −0,3 |
| mode 3 | −6,1 | −2,7 | −3,8 | +0,2 | −1,2 | −9,1 | −7,0 |
| mode 4 | −3,4 | −4,9 | −1,7 | −9,4 | −0,9 | −0,4 | −7,4 |

| Bourdon C4, u = | 0,2 | 0,4 | 0,5 | 0,6 | 0,8 | 1,0 | 1,2 |
|---|---|---|---|---|---|---|---|
| mode 1 | +1,9 | +1,0 | +3,3 | +4,6 | +6,0 | **+6,6** | +6,7 |
| mode 3 | −1,8 | −1,8 | **+4,5** | +3,5 | −18,8 | −7,8 | −3,1 |
| mode 5 | −5,6 | −8,7 | −2,2 | −16,5 | −2,3 | +1,3 | −14,0 |

Lecture :
- **Une fenêtre où le mode supérieur croît plus vite.**
  - Pendant la montée de pression, vers u ≈ 0,4–0,5 (Principal) ou 0,5 (Bourdon), le mode supérieur croît plus vite que le fondamental. Le retard de convection, plus long à basse vitesse (τ ∝ 1/u), y place la phase du jet sur la branche hydrodynamique favorable au mode supérieur.
  - Avec la montée de pied par défaut (4 ms), ce passage dure moins d'une période à C4 : le mode supérieur gagne moins de 2 dB.
- **Pas d'octave par surpression.** Le mode 2 du Principal ne devient instable qu'au-delà de u ≈ 1,3. Une surpression de soupape (`windSustain` 0,6, pic du pied mesuré à u = 1,22) ne suffit donc pas pour une octave « par surpression ».
- **Ce qui permet un précurseur.** Un précurseur suivi d'une transition naturelle exige que le mode supérieur soit lui aussi instable au nominal, mais moins que le fondamental. Partant d'un niveau initial plus élevé (impulsion et chiff), il peut alors dominer quelques périodes, puis la saturation du jet par le fondamental l'éteint.

## 4. Principal 8' : H2

### Valeurs par défaut

| MIDI | H1 t50 | Établissement | Avance de H2 | H2/H1 max (attaque) | Croissance H1 / H2 |
|---|---|---|---|---|---|
| 36 | 430 ms (28 T) | 609 ms | −12,3 T | −3,8 dB | 1,13 / 0,73 dB/T |
| 48 | 191 ms (25 T) | 269 ms | −11,1 T | −5,3 dB | 1,29 / 0,94 |
| 60 | 106 ms (28 T) | 140 ms | −10,5 T | −5,4 dB | 1,48 / 0,48 |
| 72 | 44 ms (23 T) | 60 ms | −9,9 T | −8,5 dB | 1,63 / 0,74 |
| 84 | 25 ms (27 T) | 34 ms | **+5,1 T** | **+13,6 dB (6 ms)** | 1,60 / 2,00 |

**[mesuré]** À l'étape 2, t50 allait de 27 à 64 périodes. H2 ne précède qu'à C6, où il croît plus vite que H1 (2,0 contre 1,6 dB/T) et domine pendant 6 ms.

### Réglage précurseur

Réglage : `cut_up` 0,55, `jet_height` 0,25, `jet_convection` 0,5, `labium_offset` 0,1, `jet_growth` 0,4. Il a été trouvé par balayage linéaire de 216 combinaisons, avec trois critères au nominal :
- mode 2 instable ;
- fondamental plus rapide de 0,3 dB/période ;
- tous les autres modes en retrait de 0,5 dB/période.

Il a ensuite été vérifié en simulation.

| MIDI | H1 t50 | Établissement | Avance de H2 | H2 > H1 pendant | H2/H1 max |
|---|---|---|---|---|---|
| 48 | 120 ms (16 T) | 172 ms | −9,4 T | 0 ms | −4,6 dB |
| 60 | 63 ms (16 T) | 86 ms | **+2,3 T** | **28 ms** | **+5,2 dB** |
| 72 | 27 ms (14 T) | 37 ms | −7,5 T | 0 ms | −9,0 dB |

**[mesuré]** À C4, H2 croît plus vite (2,2 contre 2,1 dB/T mesurés) et domine pendant 28 ms. Le fondamental, plus instable au nominal, le dépasse ensuite ; H2 revient à son niveau tenu (−6,5 dB) sans accrochage. Le phénomène n'apparaît pas sur toutes les notes : c'est attendu, puisqu'il dépend du rapport des taux de croissance. Il n'est pas forcé.

Vérification de ce réglage sur 36–96 : voir § 7.

Courbes :
- `build/listening/jet-drive-step3/plots/principal_60_precursor.png` ;
- `principal_{48,60,72}_before_after.png` (étape 2 contre étape 3).

## 5. Bourdon 8' : H3

| MIDI | H1 t50 | Établissement | Avance de H3 | H3/H1 max (attaque) | H3 tenu |
|---|---|---|---|---|---|
| 36 | 77 ms (5,0 T) | 122 ms | −8,1 T | −19,2 dB | −19,2 dB |
| 48 | 35 ms (4,6 T) | 55 ms | −7,5 T | −19,4 dB | −19,4 dB |
| 60 | 19 ms (4,9 T) | 28 ms | −5,6 T | −17,9 dB | −18,1 dB |
| 72 | 9,5 ms (5,0 T) | 14 ms | −5,3 T | −17,8 dB | −17,8 dB |
| 84 | 6,3 ms (6,6 T) | 8 ms | −7,6 T | −18,3 dB | −18,3 dB |

**[mesuré]** H3 ne précède dans aucun des cas suivants :
- valeurs par défaut ;
- montée du pied de 8 à 64 ms (C2, C3, C4) ;
- les trois meilleurs réglages du balayage linéaire (mode 3 instable au nominal, jusqu'à +5,6 dB/T contre +6,4 pour H1).

H3 reste au moins 3 périodes derrière H1, sans accrochage.

**Cause [mesuré, analyse linéaire et sonde].**
1. Le fondamental du Bourdon est très instable : de +5 à +7 dB/période au nominal. Il croît aussi pendant la fenêtre favorable au mode 3 (u ≈ 0,5–0,6 : +4,5 contre +3,3 dB/T). L'avance du mode 3 n'est que d'environ 1 dB/période, pendant moins d'une période avec la montée par défaut.
2. Le mode 3 est inharmonique (3,13·f) et amorti (Q 22 à C4). Au nominal, il est à −7,8 dB/T.
3. L'impulsion d'arrivée du jet est filtrée par la montée du pied ; elle donne au fondamental un niveau initial plus élevé qu'au mode 3.

**Ce qui pourrait le produire [hypothèse, non mesuré].**
- Une montée de pression plus lente, limitée à la plage u ≈ 0,5–0,6.
- Ou un Bourdon plus étroit, avec un mode 3 moins amorti (Rohrflöte, Gedackt étroit).

Ce serait un réglage de voix (étape 4), non une correction du moteur. Rien n'a été forcé pour l'obtenir.

## 6. Exploration paramétrique

`jet_drive_explore.py` fait varier un paramètre à la fois autour des valeurs par défaut, aux MIDI 48, 60 et 72 de chaque jeu. Les plages sont physiques :

| Paramètre | Valeurs | Justification |
|---|---|---|
| montée de pression du pied | 1, 2, 4, 8, 16, 32 ms | pieds de petits à grands tuyaux, soupape lente |
| surpression (1/`windSustain`) | 1 à 2 | soupapes réelles, styles d'attaque |
| vent nominal | 0,85 ; 1 ; 1,15 | réglage du réservoir |
| hauteur de bouche (`cut_up`) | 0,5 à 1,2 | coupes basses à hautes |
| épaisseur du jet h/W | 0,15 à 0,5 | W/h de 2 à 7 |
| position du biseau y0/h | −0,5 à 0,5 | réglage du biseau |
| croissance du jet α_i·h | 0,15 à 0,5 | de la Cuadra, Verge |
| vitesse de convection c_p/U_j | 0,3 à 0,6 | 0,3–0,6 dans la littérature |
| pertes du résonateur | `lossRatio` × 0,7 à 2,5 | sans effet en jet-drive depuis le § 2.1 |
| pertes de bouche 1/α_vc² | 0 à 5 | vena contracta |
| turbulence | 0 à 1 | — |

Résultats bruts : `build/listening/jet-drive-step3/data/exploration.json` (non versionné).

**Synthèse [mesuré]** : 330 cas = 2 jeux × 11 paramètres × 3 à 6 valeurs × MIDI 48, 60, 72.
- « Avance » : la plus grande avance de Hk sur H1 parmi les trois notes.
- « Dom. » : la plus longue durée où Hk > H1.
- t50 : moyenne des trois notes, en périodes.

| Paramètre | Principal (H2) | Bourdon (H3) |
|---|---|---|
| Montée du pied 1 → 32 ms | t50 de 21 à 38 T ; H2 toujours derrière (−10 T) | t50 de 3 à 11 T ; H3 toujours derrière (−5 à −8 T) ; aucun accrochage, même à C2 avec 32 ms |
| Surpression (`windSustain` 1 → 0,5) | t50 de 26 à 23 T ; pas d'octave (le mode 2 est stable jusqu'à u ≈ 1,3, § 3) | sans effet notable |
| Vent nominal × 0,85 / 1,15 | régime conservé ; justesse −6,5 / +5,3 cents à C4 (sensibilité physique au vent, l'accord est fait au nominal) | régime conservé ; −17 / +15 cents |
| `cut_up` 0,5 | **H2 en avance de 6,6 T, domine jusqu'à 90 ms**, puis fondamental | — |
| `cut_up` 0,6–0,85 | transition naturelle, H2 derrière | pas d'avance |
| `cut_up` ≥ 1 | **accrochage** : octave + 1/2 (≈ 1960 cents) à 48 et 60, régime instable à 1,2 | accrochage à 48 pour 1,2 |
| h/W 0,15 → 0,5 | t50 de 28 à 19 T ; pas d'avance | sans effet sur H3 |
| y0/h ± 0,25 | H2 tenu > H1 (+2 dB) à 48 et 60 : timbre à octave forte, hauteur juste | sans effet notable |
| y0/h ± 0,5 | H2 domine 30 à 90 ms, mais le fondamental met plus de 200 T à s'établir (attaque très lente) | attaque lente (21 T à +0,5) |
| α_i·h 0,15 → 0,5 | t50 de 46 à 12 T ; avance de H2 de −22 à −6 T | t50 de 8 à 3 T ; avance de H3 jusqu'à −2,5 T |
| c_p/U_j 0,3–0,35 | **accrochage** sur un régime aigu (≈ 1960 cents) | accrochage à 60 pour 0,3 |
| c_p/U_j 0,4–0,6 | transition naturelle | transition naturelle |
| `lossRatio` × 0,7–2,5 | aucun effet : en jet-drive, les pertes sont physiques (§ 2.1) | aucun effet |
| `mouth_loss` 0 → 5 | avance de H2 de −9 à −11 T | avance de H3 de −3,3 à −5,3 T |
| turbulence 1 | H2 bruité domine 25 ms (bruit, pas un mode) | sans effet |

**Lecture.**
- Sur le Principal, le précurseur d'octave apparaît sans forçage dans une bande étroite : `cut_up` bas (0,5–0,55), ou gain de jet plus fort avec un jet plus mince (§ 4).
- Au-delà, deux voies mènent à un accrochage permanent : une coupe haute ou une convection lente.
- La surpression de soupape et la turbulence ne le produisent pas.
- Sur le Bourdon, aucun paramètre seul ne fait précéder H3 ; seuls `jet_growth` et `mouth_loss` réduisent son retard.

## 7. Calibration sur le clavier

`python jet_drive_calibrate.py --voice "01 Principal" --low 0 --high 127 --out …`, pour chaque note dont f est comprise entre 20 Hz et 0,45·f_e.

- **Accord** : la fréquence tenue est la pente de phase du partiel démodulé à f sur 300 ms ; l'objectif est moins de 1 cent.
- **Régime** : niveaux tenus de H2 et H3, plus une estimation indépendante de la hauteur sous 5 kHz pour détecter tout autre régime.
- **Stabilité** : variation crête à crête de H1 sur 300 ms, moins de 1 dB.
- **Réattaque** : 25 ms de silence après 1 s de note.
- **Relâchement** : H1 descend de 20 dB.

L'accord, le tempérament et le rééchantillonnage restent en dehors du tuyau (`PitchResampler`), comme avant.

**Valeurs par défaut [mesuré]** — `data/calibration_{principal,bourdon}.json` :

| Jeu | Notes testées | Conformes | Accord (notes conformes) | Octave / douzième / autre régime |
|---|---|---|---|---|
| Principal | 16–127 (112) | 87 ; **toutes de 30 à 110** | max 0,13 cent de 36 à 96, < 1 cent de 30 à 110 | voir ci-dessous |
| Bourdon | 16–127 (112) | **112** | max 0,16 cent | aucun |

- **Stabilité** : variation de H1 inférieure à 0,09 dB de 36 à 96, pour les deux jeux.
- **Réattaque après 25 ms** : H1 revient à −3 dB en 2 à 13 ms.
- **Relâchement à −20 dB, à C2 / C4 / C6 / C7** :
  - Principal : 420 / 120 / 29 / 25 ms ;
  - Bourdon : 404 / 75 / 30 / 29 ms.

**Échecs du Principal hors de l'étendue d'un 8' (C2–C7)** [mesuré] :
- **MIDI 16–24 (20–33 Hz).**
  - Le régime alterne entre le fondamental modulé (1 à 4 dB) et le mode 5 (+2789 cents).
  - La marge linéaire sur le mode 5 est de +0,1 à +0,4 dB/T. Elle est trop faible pour que l'attaque reste sur le fondamental, et aucune valeur de `jetRatio` entre 0,5 et 2 × ne l'améliore [mesuré, `margin`].
- **MIDI 26–29 (37–44 Hz).** Le fondamental est juste (< 0,2 cent), mais H3 tenu dépasse H1 de 0,5 à 1,2 dB. C'est un timbre très riche en douzième, pas un accrochage.
- **MIDI 111–122 (5–9,4 kHz).** Le niveau tombe de −40 à −72 dB : le tuyau ne s'entretient plus.
  - Les pertes calibrées (rayonnement × 3, (kr)² grand) dépassent le gain du jet : croissance linéaire du fondamental de +0,2 dB/T à 5,3 kHz, −0,3 dB/T à 5,9 kHz.
  - Changer `jetRatio` n'y peut rien.
  - Un 8' réel s'arrête à C7 (2,1 kHz). Ces notes ne servent qu'avec des accouplements à l'octave.
  - Dans l'étape 4, il faudra un réglage de voix (`jet_growth`, pertes) ou le repli de ces notes sur l'ancien modèle.

**Réglages précurseurs, MIDI 36–96** :
- Principal (§ 4) : 60 notes conformes sur 61. MIDI 37 s'accroche sur le mode 6.
- Bourdon (`cut_up` 0,85, `jet_height` 0,35, `jet_convection` 0,4, `jet_growth` 0,4) : 59 sur 61. MIDI 66 et 68 s'accrochent sur un régime aigu.

Ces réglages sont des points d'exploration, pas des valeurs par défaut. Pour les retenir, il faudrait un réglage note à note (étape 4).

## 8. Fichiers

**Moteur**
- `PipeCompiler.cpp` : pertes physiques du résonateur, `harmonicBalance`.
- `PipeModel.h` : source Q_in, chiff par le jet seulement, états de la sonde.
- `OrganSchema.h`, `OrganDocumentInternal.h`, `native_pipe.py` : valeurs par défaut de `jet_height` et `jet_convection`.

**API**
- `NativeApi.cpp/.h` : `vo_pipe_render_probe` et `vo_pipe_jet_coefficients`, ABI 4.
- `native_abi.py` : ABI 4.
- `native_pipe.py` : `process_probe`, `jet_coefficients`.

**Outils**
- `python/jet_drive_transients.py`, `jet_drive_loop.py`, `jet_drive_explore.py`, `jet_drive_calibrate.py`.

**Tests**
- `jet_drive_test.cpp` : justesse < 1 cent, nouvelles valeurs par défaut.
- `test_jet_drive.py` : < 1 cent, démarrage sans bruit, sonde.

**Écoute (non versionnés, WAV mono 48 kHz 24 bits, secs)** — dans `build/listening/jet-drive-step3/` :
- `before/` : jet-drive de l'étape 2 et ancien modèle, MIDI 36, 48, 60, 72 et 84 ;
- `after/` : étape 3, valeurs par défaut et réglage précurseur, mêmes notes ;
- `plots/` : courbes comparatives ;
- `data/` : JSON des balayages et de la calibration, DLL de l'étape 2.

## 9. Limites et hypothèses

- **Pertes calibrées.** Les facteurs de pertes (× 2 paroi, × 3 rayonnement ouvert) sont calibrés et non dérivés. Ils fixent les Q passifs et la marge de stabilité.
- **Analyse linéaire.** Elle est quasi statique ; pendant la première milliseconde, seule la simulation fait foi.
- **Attaque des basses.** Elle reste lente au Principal : 28 périodes à C2 (430 ms). Accélérer en augmentant le gain du jet réduit la marge de stabilité du fondamental sur le mode 4 (`jet_growth` 0,4 : +0,3 dB/T à C2). C'est un compromis de voix (étape 4).
- **Relâchement.**
  - Il dépend maintenant des pertes physiques. Mesures pour −20 dB à C2/C4/C6 [mesuré, § 7] :
    - Principal : 420 / 120 / 29 ms (étape 2 : 422 / 170 / 28 ms ; ancien modèle : 111 / 28 / 23 ms) ;
    - Bourdon : 404 / 75 / 30 ms.
  - Dans la basse, ces durées restent longues par rapport à l'ancien modèle ; c'est à évaluer à l'écoute.
  - La salle s'ajoute à ces durées sèches.
- **Autres voix d'exemple en jet-drive** (2338 tuyaux compilés, sans échec ni valeur non finie) :
  - 14 notes muettes, dans des voix étroites et des flûtes aiguës ;
  - 12 notes hors régime, surtout sous 30 Hz et dans la Gambe ;
  - leur réglage relève de l'étape 4.
- **Référence Python** : absente à cette étape. Depuis, `jet_drive.py` porte désormais le jet-drive en Python (`VIBEORGAN_NATIVE=0` et édition autonome), comparé au natif échantillon par échantillon par `test_python_synthesis.py`.
