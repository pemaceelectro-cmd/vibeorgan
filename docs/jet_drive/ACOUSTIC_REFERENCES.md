# Références acoustiques — modèle jet-drive des tuyaux à bouche

Statut des sources :
- **[lu]** : texte consulté et équations recopiées depuis la source.
- **[secondaire]** : citée par une autre source lue, texte original non consulté.
- **[non trouvé]** : texte original inaccessible en ligne (scan sans texte ou accès payant).

## 1. Sources

| Source | Statut | Apport |
|---|---|---|
| N. H. Fletcher, *Transients in the speech of organ flue pipes — a theoretical study*, Acustica 34, 224–233 (1976) | [non trouvé] ; [scan UNSW](https://www.phys.unsw.edu.au/music/people/publications/Fletcher1976.pdf) | Première théorie des transitoires de flue. Castellengo (1999) la présente comme une explication possible du chiff. |
| N. H. Fletcher, *Jet-drive mechanism in organ pipes*, JASA 60, 481 (1976) | [non trouvé] ; [scan UNSW](https://www.phys.unsw.edu.au/music/people/publications/Fletcher1976a.pdf), sans couche texte | Équations du jet-drive (extension d'Elder). |
| A. W. Nolle, T. L. Finch, *Starting transients of flue organ pipes in relation to pressure rise time*, JASA 91, 2190 (1992) | [secondaire] | La bouffée du mode suivant est la plus forte quand la montée de pression dure 1 à 10 périodes. |
| M.-P. Verge, A. Hirschberg, R. Caussé, *Sound production in recorderlike instruments II: a simulation model*, JASA 101(5), 2925–2939 (1997) | [secondaire] | Modèle jet-drive de référence (source de pression à la bouche, pertes par lâcher de tourbillons). |
| M.-P. Verge et al., *Jet formation and jet velocity fluctuations in a flue organ pipe*, JASA 95 (1994) ; *Transient behavior of flue organ pipes*, JASA 91 (1992) | [secondaire] | Formation du jet pendant l'attaque. |
| B. Fabre, J. Gilbert, A. Hirschberg, X. Pelorson, *Aeroacoustics of musical instruments*, Annu. Rev. Fluid Mech. 44, 1–25 (2012) | [secondaire] ; [HAL](https://hal.archives-ouvertes.fr/hal-00686376) | Synthèse : jet-drive, lâcher de tourbillons. |
| R. Auvray, A. Ernoult, S. Terrien, P.-Y. Lagrée, B. Fabre, C. Vergez, *Effect of changing the vocal tract shape on the sound production of the recorder*, Acta Acustica (2016), [arXiv 1601.05545](https://arxiv.org/abs/1601.05545) | [lu] sections 4.1–4.4 et tableau 1 | Équations complètes du jet-drive « tel qu'écrit par Auvray », valeurs numériques. |
| S. Terrien, C. Vergez, B. Fabre, *Flute-like musical instruments: a toy model investigated through numerical continuation*, J. Sound Vib. (2013), [arXiv 1207.7136](https://arxiv.org/abs/1207.7136) | [lu] section 2 | Modèle-jouet à retard, θ = U_j/(W f), régimes éoliens. |
| M. Castellengo, *Flute-like instrument transients: mouth-tone production versus pressure rise time*, ISMA 2004, [PDF](https://www.lam.jussieu.fr/Membres/Castellengo/publications/2004c-Transient_Pressure%20rise%20time-ISMA.pdf) | [lu] | Trois attaques mesurées sur un tuyau de 475 Hz : sons de bouche, seuils. |
| M. Castellengo, *Acoustical analysis of initial transients in flute like instruments*, Acta Acustica 85, 387–400 (1999), [PDF](https://www.lam.jussieu.fr/Membres/Castellengo/publications/1999a1-Flute%20transients%20Analysis.pdf) | [secondaire] (scan) ; résumé déjà repris dans `docs/PIPE_CHARACTER.md` | Sons de bouche de 25 à 40 ms, enquête de Keeler. |
| J. Angster, A. Miklós et al. (Fraunhofer IBP) : *New developments on the understanding of the buildup of organ sounds* (ICA 1989) ; *Effect of voicing steps on the stationary spectrum and attack transient of a flue organ pipe* (1997) ; Paál et al., Exp. Fluids (2006) ; chapitre Springer *Handbook of Systematic Musicology* (2018), [Fraunhofer](https://publica.fraunhofer.de/handle/publica/261582) | [secondaire] (résumés) | Le son de biseau domine l'attaque, le résonateur domine le régime établi. Le voiceur accorde la première composante du son de biseau sur le premier harmonique. |
| P. Rucz, J. Angster, A. Miklós et al., simulations de fonctions de transfert de tuyaux, [ISMA 2010](https://last.hit.bme.hu/download/fulop/Publikaciok/ISMA2010_OrganPipe.pdf) | [secondaire] | D'autres harmoniques peuvent dominer l'attaque ; le fondamental domine le régime établi. |
| A. Ernoult, B. Fabre, *Temporal characterization of experimental recorder attack transients*, JASA (2017), [HAL](https://hal.sorbonne-universite.fr/hal-01468377) | [secondaire] (résumé) | La vitesse de souffle et la durée de mise en souffle contrôlent les partiels supérieurs de l'attaque. Le jet-drive est conçu pour le régime établi et n'est pas spécialement relié aux transitoires. |
| C. Pykett, [The physics of voicing organ flue pipes](https://colinpykett.org.uk/physics-of-voicing-organ-flue-pipes.htm) ; [A second in the life of a Violone](https://www.colinpykett.org.uk/violone.htm) | [lu] (déc. 2026) | Pratique du voicing : hauteur de bouche, dents, sur-souffle au-delà d'une pression critique. |
| V. Välimäki et al., modèle de flûte temps réel (1992) ; classe `Flute` de STK (Cook) | [secondaire] | Modèles temps réel à retard du jet et non-linéarité statique, proches de l'architecture actuelle. Aucun modèle jet-drive complet en temps réel n'a été trouvé. |

## 2. Équations du jet-drive (Auvray et al. 2016, section 4.3) [lu]

Notations : ρ0 = 1,2 kg/m³ ; ⟨u⟩ vitesse du jet au centre (m/s) ; h hauteur de la lumière (m) ; b demi-largeur du profil de Bickley, b = 2h/5 ; W longueur du jet, de la lumière au biseau (hauteur de bouche, m) ; H largeur de la bouche (m) ; y0 décalage du biseau (m).

1. **Admittance du résonateur** (éq. 7–8) : V_ac = Y·ΔP, avec Y = Σ_n jω·Y_n / (ω_n² − ω² + j·ε_n·ω_n·ω).
2. **Pertes non linéaires** (éq. 9) : Δp_los = −½·ρ0·v_ac·|v_ac| / α_vc², avec α_vc = 0,6 (vena contracta). Le signe s'oppose à la vitesse acoustique.
3. **Profil du jet** (éq. 4) : U(y) = ⟨u⟩ / cosh²(y/b) (profil de Bickley).
4. **Perturbation transverse** (éq. 10–11) : η(x, t) = e^{−α_i x}·η0(t − x/c_p), avec η0(t)/h = v_ac(t)/⟨u⟩.
   - −α_i ≈ 0,3/h ; c_p ≈ 0,4·⟨u⟩. Ces valeurs sont des ordres de grandeur, ajustés sur des visualisations (de la Cuadra).
   - L'expression n'est valable que pour quelques h en aval de la lumière, d'où un η0 empirique.
5. **Partage du débit au biseau** (éq. 14, 16) : Q_in − Q_out = H·[∫_{−∞}^{y0} U_W dy − ∫_{y0}^{∞} U_W dy].
6. **Source** (éq. 15, 17) : Δp_src = −(ρ·δd)/(W·H)·d/dt[(Q_in − Q_out)/2]. Sans la perturbation symétrique b′, cela donne :
   - Δp_src(t) = (ρ·δd·⟨u⟩/W)·d/dt[ b·tanh((η(W, t) − y0)/b) ].
   - Le signe change entre l'éq. 15 et l'éq. 17. Il dépend du sens choisi pour η, de l'intérieur vers l'extérieur ; il faudra le vérifier numériquement (sens de rotation de la phase du mode ; voir le plan).
   - Distance dipolaire : δd = 4·√(2hW)/π, un paramètre sensible.
7. **Total** (éq. 18) : Δp = Δp_los + Δp_src.
8. **Valeurs du tableau 1** (flûte à bec) : W = 4 mm, H = 12 mm, h = 1 mm, y0 = 0,1 mm, ⟨u⟩ = 20–30 m/s, 3 modes (ω2 = 2,023 ω1, ω3 = 3,066 ω1 : légèrement inharmoniques).

## 3. Modèle-jouet à retard (Terrien et al. 2013, section 2) [lu]

- z(t) = v(t − τ), p(t) = α·tanh[z(t)], V(ω) = Y(ω)·P(ω) (éq. 1).
- Vitesse de convection c_v ≈ 0,5·U_j (éq. 2) ; retard τ = W/c_v (éq. 3). Auvray et al. donnent 0,4·⟨u⟩.
- Paramètre de régime : θ = U_j/(W·f) (éq. 8). En jeu normal θ > 4 ; les régimes éoliens apparaissent pour θ < 4.
- À fréquence égale, θ est plus faible pour un régime éolien. Le régime standard existe quand τ → 0.
- Ce modèle omet la dérivée temporelle de la source et les pertes non linéaires. Les auteurs ne le présentent pas comme prédictif.

## 4. Unités, signes et domaines de validité

| Grandeur | Unité | Remarque |
|---|---|---|
| U_j = √(2·p_pied/ρ0) | m/s | Bernoulli entre le pied et la lumière, sans perte. Pour 750 Pa (valeur nominale de `WindSupply`), U_j ≈ 35 m/s [calculé]. |
| τ = W/(c_p) avec c_p = 0,4–0,5·U_j | s | Pour W = 4 mm et U_j = 35 m/s : τ ≈ 0,23–0,29 ms [calculé]. |
| e^{α_i W} | — | Avec α_i = 0,3/h et W/h = 4 : gain ≈ 3,3. α_i·h vaut de 0,1 à 0,5 pour un Strouhal ωh/(2π⟨u⟩) de 0 à 1. |
| Δp_src | Pa | Le facteur d/dt donne un gain ∝ ω (+6 dB/octave) : il favorise les modes supérieurs. |
| Δp_los | Pa | Quadratique en v_ac, toujours dissipatif. |

Domaines de validité [lu] :
- théorie linéaire du jet (jet plan infini, profil symétrique) ;
- jet-drive fondé sur une analyse du régime établi, « pas adapté à l'étude des transitoires » selon Auvray et al. ;
- il prédit de nombreux régimes éoliens irréalistes (Auvray et al. section 5.2), qui demandent un garde-fou en synthèse.

## 5. Faits mesurés sur l'attaque réelle

- **Castellengo 2004** [lu], tuyau de 475 Hz, laye à soupape :
  - attaques « lente », « courte » et « impulsive » de 160, 45 et 26 ms ;
  - seuil de parole franchi à 20, 4 et 2 périodes ;
  - l'attaque courte paraît la plus nette, et le fondamental y croît « à peu près en même temps » que les deux premiers sons de bouche ;
  - dans un tuyau réglé, les sons de bouche sont « extrêmement faibles ».
- **Nolle & Finch 1992** [secondaire] : la bouffée du mode suivant est maximale quand la montée de pression dure 1 à 10 périodes.
- **Auvray et al. 2016** [lu] : dans une flûte à bec, la pression monte de zéro à sa valeur finale en 10 ms, 30 ms pour une attaque très douce.
- **Keeler, cité par Castellengo 1999** [secondaire] : transitoires moyens de 25 à 30 périodes pour les flûtes, 50 pour les principaux, plus de 40 pour les gambes.
- **Pratique du voicing** (Pykett, The Diapason) [lu] :
  - un pied ouvert donne une montée rapide et du chiff ;
  - un pied fermé la ralentit ;
  - les dents réduisent le transitoire et agissent comme une bouche plus haute ;
  - au-delà d'une pression critique, le tuyau octavie.

## 6. Ce que la littérature ne fixe pas (hypothèses de travail)

- La part exacte du son de biseau (edge tone) par rapport au mode du tuyau dans l'avance de H2 ou H3. Fraunhofer et Castellengo la jugent dominante dans l'attaque, mais le jet-drive ne la modélise pas.
- La dépendance de α_i et c_p au Strouhal pendant l'attaque, quand ⟨u⟩ varie vite.
- La correspondance entre les grandeurs physiques (W, h, H, y0) et les jeux d'orgue réels. Des ordres de grandeur sont donnés dans le plan ; ils restent à valider.
