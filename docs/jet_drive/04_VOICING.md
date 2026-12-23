# Étape 4 — Harmonisation des familles et intégration

> Statut des affirmations :
> - **[mesuré]** : rendu natif sec à 48 kHz, scripts cités ;
> - **[calculé]** : déduit d'une formule ;
> - **[pratique]** : règle de facture d'orgue, ordre de grandeur courant chez les harmonistes, non mesuré ici ;
> - **[hypothèse]** : choix de modélisation non validé par une mesure.

## 0. Résumé

- Toutes les voix à bouche des exemples (50 orgues, 4356 couples voix–touche joués) parlent désormais avec le jet-drive (`jet_drive = 1`), avec un caractère **par famille**.
- Trois champs de caractère ont été ajoutés : `mouth_width`, `speaking_mode`, `cut_up_slope`. Les autres paramètres demandés existaient déjà ou sont redondants (§ 1).
- Les correcteurs H2–H8 des banques, réglés pour l'ancienne boucle presque sinusoïdale, sont remplacés par des **correcteurs résiduels** (§ 4) : le timbre établi et le niveau perçu de chaque note restent ceux de l'harmonisation d'origine ; l'attaque, la compétition des modes et la réponse au vent viennent du modèle physique.
- Le moteur a reçu une correction (filtre de pertes continu le long du clavier, § 3.3). L'ancien modèle reste identique au bit près.
- Retour à l'ancien modèle : § 7.

## 1. Paramètres physiques

### 1.1 Correspondance avec la liste demandée

| Paramètre demandé | Champ | Décision |
|---|---|---|
| jetHeight | `jet_height` (h/W) | existant |
| cutUp | `cut_up` (W, en multiple de la longueur de jet harmonisée de la banque) | existant ; complété par `cut_up_slope` |
| mouthWidth | **`mouth_width`** (largeur de bouche / circonférence) | **ajouté** ; la valeur fixe d'avant (πD/4) devient la valeur par défaut 0,25 |
| labiumOffset | `labium_offset` (y0/h) | existant |
| jetConvection | `jet_convection` (c_p/U_j) | existant |
| jetGrowth | `jet_growth` (α_i·h) | existant |
| dischargeCoefficient | — | **non ajouté** (redondant, voir ci-dessous) |
| footPressureRise | `foot_pressure_rise` (ms) | existant |
| footPressureRelease | — | **non ajouté** (redondant, voir ci-dessous) |
| mouthLoss | `mouth_loss` (1/α_vc²) | existant |
| turbulence | `turbulence` | existant |
| (régime de parole) | **`speaking_mode`** (1, 2 ou 3) | **ajouté** pour la flûte harmonique |
| (évolution sur le clavier) | **`cut_up_slope`** (par octave au-dessus de C4) | **ajouté** |

**Coefficient de décharge.** Il en existe deux dans le modèle :
- à la lumière, C_d = 0,9 fixe (02, § 2). Il ne fait que relier la pression du pied à U0 ; or W suit U0 (θ conservé), donc changer C_d revient à changer `pressure`, déjà réglable par note ;
- à la bouche, α_vc, qui intervient seulement par `mouth_loss` = 1/α_vc². Un champ `discharge_coefficient` doublerait `mouth_loss`.

**Relâchement du pied.** La pression de laye suit l'enveloppe de vent existante de la voix (soupape, `windRelease`, styles d'attaque), puis remplit le pied avec la constante `foot_pressure_rise` dans les deux sens (02, § 3.1). Un temps de relâchement séparé doublerait `windRelease`.

### 1.2 Unités, valeurs par défaut et plages

| Champ | Unité | Défaut | Plage (schéma) | Plage réaliste | Source |
|---|---|---|---|---|---|
| `jet_drive` | 0/1 | 0 | 0–1 entier | — | — |
| `mouth_width` | fraction de la circonférence | 0,25 | 0,1–0,4 | 1/5 (cordes) à 2/7 (bois bouchés) | [pratique] : bouche au quart pour les principaux, 2/9 pour les flûtes, 1/5 et moins pour les cordes |
| `cut_up` | × longueur de jet harmonisée | 0,7 | 0,2–3 | 0,5–0,9 dans les familles | 02, § 2 ; [pratique] : cordes coupées bas, flûtes haut |
| `cut_up_slope` | exposant par octave au-dessus de C4 | 0 | −0,5–0,5 | 0–0,15 | [pratique] : aigus coupés plus bas ; valeurs de familles réglées par mesure (§ 3) |
| `jet_height` | h/W | 0,35 | 0,05–1 | 0,15–0,5 ; 0,85 pour les cordes (§ 3.2) | Auvray et al. 2016 (W/h = 4) ; [hypothèse] pour les cordes |
| `speaking_mode` | numéro du mode | 1 | 1–3 entier | 1 ; 2 pour la flûte harmonique | — |
| `labium_offset` | y0/h | 0,1 | −1–1 | 0–0,3 | Auvray et al. 2016, tableau 1 |
| `jet_convection` | c_p/U_j | 0,5 | 0,2–0,7 | 0,3–0,6 | Terrien 2013 (0,5), Auvray 2016 (0,4) |
| `jet_growth` | α_i·h | 0,3 | 0,05–1 | 0,3–0,5 | Auvray 2016 (0,3/h) ; ACOUSTIC_REFERENCES § 4 |
| `foot_pressure_rise` | ms | 4 | 0,2–200 | 2–40 | [pratique] : pied ouvert rapide, pied fermé lent |
| `mouth_loss` | 1/α_vc² | 2,8 | 0–10 | 1–3 | α_vc = 0,6 (Auvray 2016) |
| `turbulence` | sans unité | 0,1 | 0–1 | 0–0,3 | [hypothèse] |

Tous ces champs sont **voix entière**. Les champs absents prennent la valeur par défaut, donc un fichier d'avant l'étape 4 se charge et sonne exactement comme avant [mesuré : `character_test`, `test_jet_drive_voicing.py`].

### 1.3 Nouveaux champs : définition

- **`mouth_width`** remplace le quart de circonférence fixe de l'étape 2. Il agit sur :
  - l'impédance de bouche z ∝ largeur·W/D (02, § 3.6), donc le couplage jet–tuyau ;
  - le débit rayonné (`output` ∝ largeur).

  Une bouche plus étroite couple plus fort : l'attaque est plus rapide [mesuré, § 5.3].
- **`speaking_mode`** : mode sur lequel le tuyau est harmonisé. La fréquence de la note reste celle du tuyau ; le compilateur accorde l'équilibrage harmonique, le cut-up et la pente sur le régime fr = f·n (ouvert) ou f·(2n − 1) (bouché). Seule la flûte harmonique octaviante utilise 2.
- **`cut_up_slope`** : au-dessus de C4, cut_up × (fr / 261,6 Hz)^(−pente). À 0,1, le cut-up perd 7 % par octave. Sous C4, rien ne change : l'appliquer aussi dans la basse déstabilisait le mode 4 de la basse du Principal [mesuré, essais de l'étape 4].

### 1.4 Évolution le long du clavier

Elle est portée par :
- la banque, note par note : diamètre (donc z, largeur de bouche ∝ D, rayonnement), longueur de jet harmonisée (`jetRatio`/f, donc θ), pression, niveau ;
- les pertes physiques du résonateur, en √f (paroi) et (kr)² (rayonnement) ;
- `cut_up_slope` dans l'aigu.

Les rapports de famille (`mouth_width`, `cut_up`, `jet_height`…) sont constants : ce sont des proportions de bouche, que les harmonistes gardent sur toute l'étendue d'un jeu [pratique].

## 2. Méthode

1. Banc de validation `python/jet_drive_voicing.py` : toutes les voix à bouche des 50 orgues d'exemple, dédoublonnées par contenu (90 voix), sur **chaque touche jouée** (étendue de la division, reprises de mixtures, gain de note > 0), soit 4356 couples. Par note : démarrage, justesse du régime (pente de phase sur 300 ms), estimation de hauteur indépendante (pas d'octave, de douzième ni d'autre régime), H2 et H3 au-dessus de H1 de plus de 6 dB, ondulation < 1 dB, réattaque après 25 ms de coupure, relâchement à −20 dB.
2. Balayages note à note (`build/listening/jet-drive-step4/probe.py`, `margin.py` : taux de croissance linéaire des modes avec `jet_drive_loop.py`).
3. Réglage des familles dans `python/pipe_character.py` (`JET_FAMILIES`), puis réajustement des correcteurs résiduels et régénération des exemples (§ 8).

## 3. Familles

### 3.1 Valeurs retenues

Valeurs de l'étape 4. Depuis 0.4.3, les principaux ont `jet_growth` 0,5 et les flûtes harmoniques la bouche de la flûte ouverte avec `node_hole` 0,5 : voir `../FLUE_COMPASS_VOICING.md` et `JET_DRIVE_REPORT.md` § 5. Après la 0.7.5, l'attaque est ralentie par famille (`pipe_character.JET_SPEECH`), et ces valeurs remplacent celles du tableau : voir `../FLUE_ATTACK_SPEED.md`.

Seules les valeurs différentes des défauts physiques sont écrites dans les fichiers.

| Famille (`pipe_character.py`) | Registres | Valeurs |
|---|---|---|
| Principal | Principal, Octave, Super Octave, Twelfth, Principal 2/3–1/3, Dutch Prestant, Gemshorn 2… | défauts : largeur 1/4, cut-up 0,7, h/W 0,35, y0/h 0,1 |
| Principal de basse | Principal Bass, Quint 5 1/3, Gross Quint 10 2/3 | `jet_growth` 0,4 |
| Principal en bois | Chamber Wood Principal, Chamber Wood Diapason | cut-up 0,75 |
| Flûte ouverte | Open Flute, Flute 4, Piccolo, HarmonicFlute (basse), Spitzflute 4 | largeur 0,22 ; cut-up 0,85 ; pente 0,1 ; `jet_growth` 0,45 |
| Rangs de cornet | Nazard, Larigot, Tierce, Tierce 4/5 | comme la flûte, pente 0,15 |
| Flûte harmonique octaviante | HarmonicFlute(4) Overblown | largeur 0,22 ; cut-up 0,7 ; pente 0,1 ; `jet_growth` 0,3 ; `speaking_mode` 2 ; `jetRatio`/2 par note |
| Bourdon | Bourdon, Gedackt, Rohrflute, Holpijp, Stopped Flute 4 | largeur 0,28 ; cut-up 0,85 |
| Quintadena | Quintadena 8 et 16 | largeur 0,2 ; cut-up 0,55 |
| Soubasse | Subbass | largeur 0,28 ; cut-up 0,85 |
| Cordes | Gambe 16/8/4, Salicional, Dulciana | largeur 0,2 ; cut-up 0,5 ; h/W 0,85 ; `jet_growth` 0,5 |

Les jeux d'anches ne sont pas touchés.

### 3.2 Justification des compromis

- **Principal.** Les défauts de l'étape 3 donnent un régime stable sur tout le clavier joué.
  - Un décalage y0 = 0,2·h renforce H2 d'environ 5 dB brut, mais ralentit l'attaque d'environ 1,7 fois (Principal romantique, C2 : 0,70 s ; C3 : 0,31 s) [mesuré]. Il n'a pas été retenu : les correcteurs résiduels donnent le reste des partiels pairs.
  - Les grandes basses (Principal Bass, quintes de 5 1/3 et 10 2/3) parlaient jusqu'à 0,9 s à 49 Hz. Avec `jet_growth` 0,4 (dans la plage mesurée 0,3–0,5), elles parlent sous 0,7 s [mesuré].
- **Flûtes.**
  - Bouche plus large (2/9) et coupée plus haut : son plus fondamental, attaque plus douce.
  - `jet_growth` 0,45 : sans lui, le haut de la Tierce romantique (au-dessus de 8,8 kHz) restait muet ; à 0,5, une note de Nazard décrochait [mesuré, 1060 notes de flûtes].
- **Rangs de cornet.** Leur aigu atteint 10 kHz. Avec une pente de 0,15 au lieu de 0,1, puis le filtre de pertes corrigé (§ 3.3), toutes les notes de la Tierce romantique parlent juste jusqu'à la note 96 ; avec la seule pente, la dernière note gardait 2,4 dB d'ondulation [mesuré].
- **Flûte harmonique.**
  - Le tuyau double longueur doit parler son octave. Le modèle ne simule pas le trou à mi-longueur : c'est le jet seul qui choisit le régime, avec un jet de la durée de celui d'un tuyau ordinaire de même hauteur réelle (`jetRatio`/2) et un cut-up plus bas (0,7, comme le vent plus fort des aigus harmoniques). Avec `jet_growth` 0,45, ces tuyaux retombent sur leur fondamental : ils gardent 0,3.
  - Au-dessus de 3,1 kHz réels, aucun réglage essayé ne tient l'octave (`jetRatio` × 0,5–1, `jet_growth`, largeur, pente) [mesuré]. Comme dans les plus petits tuyaux des flûtes harmoniques réelles [pratique], la voix redevient ordinaire à partir de sol♯7 réel (`harmonic_flute.JET_TOP_SOUNDING`). Seule la flûte harmonique 4' l'atteint dans les étendues d'exemple : une reprise de plus, notes 92–96 [mesuré, test_harmonic_flute].
- **Bourdons.** Bouche large (0,28) et cut-up haut : son doux, partiels impairs. Le H3 de certains bourdons classiques dépassait H1 + 6 dB à cause des anciens correcteurs ; les correcteurs résiduels l'ont corrigé.
- **Cordes.**
  - Bouche étroite et cut-up bas : couplage fort, tendance à octavier.
  - Un jet épais relativement au cut-up (h/W 0,85) filtre les modes supérieurs, peu amortis dans un tuyau étroit : c'est le rôle des freins harmoniques des vraies cordes [hypothèse sur l'analogie].
  - À h/W = 0,7, la basse du Salicional accroche son 6ᵉ mode à C♯1 et la Gambe 16' met une seconde à parler ; à 1,0, une note de Gambe décroche. 0,85 passe sur toutes les notes testées de 4 cordes, de 24 à 95 [mesuré].
  - Contrepartie : le timbre brut est presque sinusoïdal (H2 ≈ −21 dB, H3 ≈ −31 dB à C4) ; le mordant vient encore des correcteurs (§ 4).
  - Décembre 2026 : perte de bouche 0,3 et convection 0,4 pour les cordes, correcteurs prolongés jusqu'à H8 (`docs/STRING_VOICING.md`).

### 3.3 Correction du moteur : filtre de pertes continu

Le filtre de pertes physiques (étape 3) est un passe-bas du 1er ordre, ou un Butterworth du 2e ordre là où la pente des pertes est plus forte, ajusté sur les modes 1 et 3. Près de la pente maximale du Butterworth, la coupure tendait vers zéro et le gain plafonnait à 1 : le fondamental était trop amorti et retardé, et le retard du résonateur sautait d'une note à l'autre. Exemple : flûte harmonique 4', notes 88 à 94, retard de 40,2 puis 36,6, 33,1, 29,3, 25,0, 20,6, puis **28,8** échantillons [mesuré].

Désormais, la coupure ne descend jamais sous celle qui garde exactement la perte du fondamental avec un gain de 1 (`PipeCompiler.cpp`). Le filtre varie continûment le long du clavier (retard 48,5 → 25,3 échantillons des notes 86 à 96, sans saut), et le haut de la Tierce, muet avant, parle [mesuré]. L'ancien modèle n'est pas concerné.

## 4. Correcteurs résiduels et niveaux

- Les banques portent des correcteurs H2–H8 (égaliseur linéaire après le tuyau), réglés pour l'ancienne boucle presque sinusoïdale : +20 dB sur H2 d'un Principal, +30 dB sur les partiels de la Gambe. Appliqués au jet-drive, qui fait ses propres partiels, ils les compteraient deux fois.
- `python/jet_drive_trims.py fit` les remplace, dans les sources (`factory_presets.json`, `mutation_extensions.json`), note par note :
  1. référence : ancienne boucle, correcteurs et niveau d'origine ;
  2. brut : jet-drive de la famille, sans correcteur ;
  3. correcteurs = référence − brut, pour chaque partiel de la référence au-dessus de −40 dB (sinon 0), bornés à ±36 dB ;
  4. `outputLevel` réajusté pour garder le niveau perçu de la note (pondération de `revoice_flues`).
- Les originaux sont stockés dans `python/jet_drive_trims.json` ; `fit` repart toujours d'eux, et `revert` les restaure.
- La courbe de niveau des générateurs (`flue_level_curve`, `flue_loudness.json`) est ensuite remesurée avec le jet-drive.

Taille des correcteurs (maximum sur H2–H8 par note, médiane sur les notes de chaque source) [mesuré, rapport `build/listening/jet-drive-step4/trims_report.json`] :

| Source | Avant (originaux) | Résiduels (médiane) | Résiduels (max) |
|---|---|---|---|
| Principal | 19,9 dB | 19,0 dB | 27,5 dB |
| Bourdon | 3,7 dB | 4,2 dB | 36,0 dB |
| Octave | 19,1 dB | 19,1 dB | 32,8 dB |
| Open Flute | 20,8 dB | 18,2 dB | 20,1 dB |
| Subbass | 7,2 dB | 5,1 dB | 36,0 dB |
| Super Octave | 18,9 dB | 19,3 dB | 30,5 dB |
| Principal Bass | 19,7 dB | 14,7 dB | 19,7 dB |
| Gedackt | 9,7 dB | 12,5 dB | 30,3 dB |
| Flute 4 | 23,9 dB | 11,3 dB | 16,5 dB |
| Nazard | 17,1 dB | 9,6 dB | 12,6 dB |
| Salicional | 24,9 dB | 22,6 dB | 36,0 dB |
| Gambe | 27,6 dB | 25,6 dB | 36,0 dB |
| Tierce | 14,8 dB | 6,1 dB | 12,6 dB |
| Twelfth | 16,4 dB | 18,6 dB | 31,0 dB |
| Piccolo | 27,8 dB | 18,4 dB | 22,0 dB |
| Larigot | 16,9 dB | 6,1 dB | 14,9 dB |
| Principal 1 1/3 | 17,2 dB | 19,6 dB | 26,5 dB |
| Principal 1 | 17,4 dB | 20,2 dB | 28,6 dB |
| Quint 5 1/3 | 25,1 dB | 36,0 dB | 36,0 dB |

(Quint 5 1/3 : trois lignes d'extension grave, notes 9 à 11, hors des étendues jouées. Les maxima de 36 dB du Bourdon et de la Soubasse sont aussi hors étendue, sous la note 29.)

Lecture :
- flûtes, cornets et basses : le modèle donne l'essentiel du timbre ;
- principaux : environ 19 dB de correction restent, comme avant (les partiels pairs) ;
- cordes : 23 à 26 dB, le jet épais ne donne pas leur richesse.

Ce que le modèle physique ne donne pas encore se mesure donc par famille. Après ajustement, le spectre tenu suit la référence à moins de 1 dB jusqu'à H5. Sur H6–H7 des cordes, là où la borne de 36 dB est atteinte (20 notes de la Gambe), l'écart va jusqu'à 22 dB.

## 5. Validation

### 5.1 Toutes les touches jouées

`python/jet_drive_voicing.py --every 1`, examples régénérés, 90 voix, **4356 couples voix–touche : 0 échec** [mesuré, `build/listening/jet-drive-step4/final2.json`].

Évolution du nombre d'échecs pendant l'harmonisation (une touche sur deux jusqu'à v3, puis toutes) [mesuré] :

| État | Notes testées | Échecs |
|---|---|---|
| Défauts physiques pour toutes les familles | 2196 | 444 |
| Premières familles | 2196 | 243 |
| Cordes à jet épais | 2196 | 79 |
| `cut_up_slope`, repli Butterworth | 2196 | 77 |
| Exemples régénérés (trims résiduels, flûtes octaviantes) | 4356 | 12 |
| Filtre continu, `jet_growth` des flûtes, cornets, cordes h/W 0,85, reprise du haut | 4356 | **0** |

Par famille, sur toutes les touches jouées [mesuré] :

| Famille | Notes | Justesse max. (cents) | Attaque médiane (périodes) | Attaque médiane, octave grave (ms) | Attaque médiane, octave aiguë (ms) |
|---|---|---|---|---|---|
| Principal | 1362 | 0,10 | 32 | 81 | 10 |
| Principal de basse | 243 | 0,08 | 19 | 366 | 23 |
| Principal en bois | 108 | 0,04 | 17 | 120 | 14 |
| Flûte ouverte | 635 | 0,11 | 15 | 74 | 8 |
| Rangs de cornet | 430 | 0,16 | 14 | 30 | 5 |
| Flûte harmonique octaviante | 143 | 0,09 | 35 | 198 | 20 |
| Bourdon | 602 | 0,14 | 7 | 67 | 7 |
| Quintadena | 160 | 0,25 | 3 | 67 | 7 |
| Soubasse | 173 | 0,14 | 6 | 126 | 14 |
| Cordes | 500 | 0,12 | 18 | 197 | 13 |

Lecture :
- Les attaques ne sont pas uniformes : de 3 à 7 périodes pour les bouchés, 15 pour les flûtes, 18 pour les cordes et 32 pour les principaux.
- L'ordre suit celui de Keeler cité par Castellengo, flûtes < principaux (ACOUSTIC_REFERENCES § 5), mais les valeurs absolues sont plus courtes que ses 25–50 périodes : le critère mesuré ici est la moitié de l'amplitude tenue.
- Les cordes parlent plus vite que dans la littérature (plus de 40 périodes) : c'est le prix de leur stabilité (§ 3.2).
- Le relâchement atteint −20 dB pour toutes les notes, et la réattaque après 25 ms de coupure est sous max(80 ms, 4000/f).

Justesse de tout le catalogue (`tune_catalogue.py`, mesure native du régime parlé pour les voix jet-drive) : 4141 configurations jet-drive, écart max 1,65 cent, 99e centile 0,56 cent, 0 correction, 0 échec [mesuré, `docs/CATALOGUE_TUNING.json`].

Exemples audio [non versionnés] : `build/listening/jet-drive-step4/audio/`, une note grave, une médiane et une aiguë par famille, en version avant (HEAD, ancienne boucle) et après, gain de note compris (130 paires, index dans `index.txt`). Écart de niveau RMS tenu après − avant : médiane −0,25 dB, 10e et 90e centiles −1,9 et +1,9 dB, extrêmes −5,9 dB (Quintadena 16') et +5,9 dB (Quint 5 1/3) [mesuré]. Le niveau perçu, pondéré par les partiels, est celui que la courbe de niveau égalise ; le RMS brut peut donc s'en écarter. L'écoute reste à faire.

### 5.2 Fichiers, sérialisation et compatibilité

- `character_test` (C++) :
  - les nouveaux champs à leur valeur par défaut compilent exactement comme des champs absents ;
  - chaque nouveau champ change le tuyau ;
  - `speaking_mode` non entier ou hors plage, `mouth_width` 0,5 et `cut_up_slope` 0,6 sont refusés.
- `test_jet_drive_voicing.py` :
  - aller-retour voix, jeu et orgue ;
  - ancien fichier sans les champs ;
  - valeurs refusées ;
  - équivalence défauts/absents pour les deux modèles ;
  - caractère de famille de toutes les voix d'exemple.
- Studio natif : `EditorSmoke.tcl` passe avec les nouvelles sections.

### 5.3 Effets des paramètres

`test_jet_drive_voicing.py::test_coherence`, Principal C4, temps pour atteindre la moitié de l'amplitude tenue [mesuré] :

| Changement | Attaque (ms) |
|---|---|
| `cut_up` 0,6 → 0,8 | 96 → 122 |
| `foot_pressure_rise` 2 → 40 ms | 93 → 155 |
| `mouth_width` 0,2 → 0,3 | 84 → 130 |
| `speaking_mode` 2, `jetRatio`/2 (flûte, C4) | parle l'octave du tuyau, à moins de 1 cent |

Dans les mesures précédentes [mesuré] :
- `labium_offset` 0,1 → 0,3 : H2 brut −25 → −16 dB (Principal C4), −21 → −13 dB (Gambe) ;
- `jet_height` 0,7 → 0,85 : attaque de la Gambe C1 de 1159 à 928 ms ;
- `jet_growth` 0,3 → 0,45 : le haut de la Tierce parle.

Variantes à écouter : `build/listening/jet-drive-step4/audio/param_Principal_C4_*.wav`.

### 5.4 Ce qui est conservé

Comparaison des 50 orgues avant et après (`build/listening/jet-drive-step4/scope.py`) [mesuré] :
- changent seulement : les valeurs des voix à bouche (correcteurs H2–H8, `outputLevel`, `jetRatio` des flûtes octaviantes), leur caractère, et les gains de note (`note_gains`) remesurés par la courbe de niveau ;
- inchangés : voix d'anches, reprises des mixtures, rapports de fréquence, registrations, zones de réverbération, tempéraments, diapason, notes muettes ;
- exception : une reprise ajoutée en haut des flûtes harmoniques 4' (§ 3.2).

Gains de note sur les touches jouables : 114 098 valeurs, médiane 0,00 dB, 1er et 99e centiles −2,3 et +0,3 dB, extrêmes −4,4 et +1,0 dB [mesuré]. Les écarts plus grands (jusqu'à 23 dB) ne touchent que des notes hors étendue, où les tuyaux ne parlent jamais.

## 6. Limites

1. **Timbre des cordes et des principaux** : il vient encore en grande partie des correcteurs (§ 4). Le jet épais des cordes stabilise mais filtre ; le décalage du biseau, qui donnerait les partiels pairs des principaux, ralentit l'attaque.
2. **Flûte harmonique** :
   - l'octave est choisie par le jet seul, sans trou à mi-longueur ;
   - elle ne tient pas au-dessus de 3,1 kHz réels, d'où la reprise vers les tuyaux ordinaires (§ 3.2) ;
   - l'attaque est lente dans la basse de la partie octaviante (198 ms).
3. **Plage de niveau anormale** : la flûte harmonique 4' ordinaire sort 20 à 27 dB plus fort sur les notes 91–93 (3,1–3,5 kHz) que ses voisines, avec la bonne hauteur ; l'aigu de la Tierce romantique fait de même au-dessus de 8,8 kHz. Les correcteurs et la courbe de niveau ramènent le niveau perçu à celui d'origine. La cause (probablement un régime de grande amplitude) n'a pas été étudiée.
4. **Styles d'attaque** (`tonal_styles.voiced_speech`) : ils gardent le produit `pressure` × `windSustain`, alors que le jet prend sa pression tenue sur `pressure`. Le niveau tenu d'une voix stylée est donc 1,4 à 1,7 dB plus fort [mesuré, Principal et Stopped Flute]. La courbe de niveau, mesurée voix par voix, le compense ; θ ne change pas (W suit U0). Le test `test_jet_instability.py` vérifie désormais explicitement l'ancienne boucle.
5. **Référence Python** : absente à cette étape. Depuis, `jet_drive.py` porte désormais le jet-drive en Python (`VIBEORGAN_NATIVE=0` et édition autonome), comparé au natif échantillon par échantillon par `test_python_synthesis.py`.
6. **Écoute** : aucune comparaison d'écoute avec de vrais orgues n'a été faite. Les valeurs de famille sont fixées par la stabilité mesurée et les ordres de grandeur de la littérature et de la facture, pas par l'oreille.
7. **Valeurs de facture** [pratique] : les largeurs de bouche et cut-up par famille sont des ordres de grandeur d'harmonistes, non des relevés d'instruments nommés.

## 7. Retour à l'ancien modèle

1. `python/pipe_character.py` : `JET_ENABLED = False`.
2. `cd python && python jet_drive_trims.py revert` (correcteurs et niveaux d'origine).
3. Régénérer (§ 8). La flûte harmonique retrouve sa reprise unique (la reprise du haut n'existe qu'avec le jet-drive).

Voix par voix, `jet_drive = 0` (case « Jet drive model » de l'éditeur) revient à l'ancienne boucle ; les champs du jet sont alors ignorés.

## 8. Commandes

```
cd python
export VIBEORGAN_NATIVE_LIBRARY=<build>/vibeorgan_native.dll
python jet_drive_trims.py fit --workers 8 --report trims_report.json
python pipe_character.py
python export_presets.py && python export_compositions.py
python pipe_character.py
python revoice_flues.py table --workers 8
python export_presets.py && python export_compositions.py
python pipe_character.py          # doit annoncer 0 voix modifiée
python jet_drive_voicing.py --every 1 --workers 8 --out voicing.json
python tune_catalogue.py --update   # justesse du catalogue (docs/CATALOGUE_TUNING.json)
python test_jet_drive_voicing.py
```

## 9. Fichiers

| Fichier | Rôle |
|---|---|
| `VibeOrganPlugins/src/OrganSchema.h`, `OrganDocumentInternal.h`, `PipeCompiler.cpp` | champs `mouth_width`, `speaking_mode`, `cut_up_slope` ; accord sur le régime ; filtre de pertes continu |
| `python/bank_io.py`, `native_pipe.py` | bornes et ordre des champs |
| `python/pipe_character.py` | familles (`JET_FAMILIES`, `JET_ENABLED`) |
| `python/harmonic_flute.py`, `export_organs.py` | jet des tuyaux octaviants, reprise du haut |
| `python/jet_drive_trims.py`, `jet_drive_trims.json` | correcteurs résiduels, originaux |
| `python/jet_drive_voicing.py` | banc de validation |
| `python/tune_catalogue.py` | justesse des voix jet-drive mesurée sur le tuyau natif (pente de phase du régime), sans correction |
| `python/test_jet_drive.py`, `test_jet_instability.py` | rendus de l'ancienne boucle rendus explicites (`jet_drive = 0`) |
| `python/flue_level_curve.py`, `revoice_flues.py` | courbe de niveau mesurée avec le caractère jet |
| `python/character_panel.py`, `ui_common.py` (`Tooltip`) ; `VibeOrganStudio/ui/editors.tcl` | sections « Air jet » et « Air jet, advanced », infobulles |
| `python/test_jet_drive_voicing.py`, `VibeOrganPlugins/tests/character_test.cpp`, `test_harmonic_flute.py` | tests |
| `build/listening/jet-drive-step4/` (non versionné) | balayages, rapports, exemples audio |
