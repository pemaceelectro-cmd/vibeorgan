# Transitoires d'attaque : le chiff du jet

Le bruit d'attaque ajouté (`chiff_db`, [CHIFF_VOICING.md](CHIFF_VOICING.md)) est un souffle filtré. Un vrai tuyau à bouche fait autre chose : pendant ses premières périodes, le jet siffle sur la lèvre supérieure, à une fréquence plus haute que la note, puis le tuyau prend le dessus. Les acousticiens appellent ce sifflement « son de bouche » (*mouth tone*). Le modèle de jet (`jet_drive`) peut maintenant le produire lui-même.

## Ce que disent les sources

| Point | Valeurs | Source |
| --- | --- | --- |
| Fréquence du son de bouche | tuyau de 513 Hz : 2170, 2710 et 3250 Hz (4,2, 5,3 et 6,3 fois la note) ; viole de Serassi : environ 3500 Hz (7,2 fois) ; bourdon 8' : entre les harmoniques 7 et 8 ; flûte à cheminée : juste sous le 5e | [Castellengo 1999](https://www.lam.jussieu.fr/Membres/Castellengo/publications/1999a1-Flute%20transients%20Analysis.pdf) |
| Durée du transitoire | environ 20 périodes sur le tuyau de 513 Hz (40 ms) ; en moyenne 25 à 30 périodes pour les flûtes, 50 pour les diapasons, plus de 40 pour les cordes (Keeler 1972, cité) | même article |
| Effet de la soupape | tuyau de 475 Hz : transitoire de 160, 45 ou 26 ms selon la vitesse d'ouverture ; seuil de parole après 20, 4 ou 2 périodes | [Castellengo 2004](https://www.lam.jussieu.fr/Membres/Castellengo/publications/2004c-Transient_Pressure%20rise%20time-ISMA.pdf) |
| Durée selon la hauteur | les équations du tuyau gardent la même forme si le temps est compté à l'échelle du tuyau ; la durée se compte donc en périodes | [Fletcher 1976](https://www.phys.unsw.edu.au/music/people/publications/Fletcher1976.pdf) |
| Graves | attaque d'environ 45 périodes, soit 1 s, pour un Violone à 43,7 Hz | [Pykett, Violone](https://colinpykett.org.uk/violone.htm) |
| Dents (*nicking*) | elles réduisent le transitoire ; pratique courante seulement à partir du XIXe siècle ; 5 à 6 dents par cm pour un Open Diapason, 12 pour un Salicional, 15 pour une Viole d'orchestre | [Pykett, voicing](https://colinpykett.org.uk/physics-of-voicing-organ-flue-pipes.htm) |

D'où les deux choix de l'harmonisation : la durée est un nombre de périodes, et les voix romantiques, dentelées, n'ont presque pas de son de bouche.

## Le modèle

Le jet traverse la bouche en un temps `crossing`. Sa déviation à la lèvre partage le débit entre l'intérieur et l'extérieur du tuyau. Ce partage repousse le jet à la sortie de la lumière : c'est la boucle d'un son de biseau (*edge tone*).

À chaque échantillon interne, tant que la durée n'est pas écoulée :

```text
split = tanh(déviation à la lèvre)
tone  = fenêtre * min(u, 1) * limite * tanh(gain / limite * passe_haut(split))
eta   = v / u + tone + turbulence      (déviation à la sortie de la lumière)
```

- Le passe-haut (Butterworth d'ordre 2) est accordé sur un cycle par traversée. Il laisse la fondamentale au tuyau.
- `gain` donne un gain de boucle de 1,5 à la fréquence où la boucle se referme : le jet siffle seul. Le facteur 1,5 est un choix d'harmonisation, pas une mesure.
- `limite` fixe l'amplitude. Sans elle, le niveau passait de presque rien à trop fort pour une très petite variation du gain.
- Dans la 0.7.5, la fenêtre vaut 1 pendant la première moitié de la durée, puis descend jusqu'à 0. Après, la branche ne s'exécute plus : la note tenue, son accord et son coût de calcul restent ceux d'avant.

La fréquence du sifflement n'est pas imposée. Elle vient du jet, surtout vers 5 fois la note.

### Un sifflement irrégulier

Avec la boucle seule (0.7.5), presque toute l'énergie du sifflement tenait dans une fréquence, et deux attaques de la même note se ressemblaient : le chiff sonnait électronique. Trois irrégularités s'ajoutent, sans nouveau champ de voix :

| Origine | Effet | Valeur |
| --- | --- | --- |
| turbulence du jet | la phase et la force de la boucle errent (bruit lent, 0,2 cycle par traversée), plus un souffle à large bande | 1,2 rad, 80 %, 80 % (efficaces) |
| défaut fixe de chaque bouche | phase de la boucle, donc hauteur du sifflement ; niveau ; durée | ±0,9 rad ; ±5 dB ; ±0,42 octave |
| chaque attaque | niveau et phase | ±2,25 dB ; ±0,3 rad |

- Le sifflement monte puis s'efface en douceur, chaque fois sur la moitié de sa durée, et cette durée vaut 1,4 fois `mouth_tone_periods`. Il se mêle ainsi à la note au lieu de la précéder. Avec la fenêtre de la 0.7.5, environ 80 % de son énergie arrivait avant la note (Principal, Bourdon et Flûte ouverte `[Classical]`). Le fondu l'adoucit d'environ 5 dB, un choix d'écoute : ne pas relancer `--match` sur des niveaux mesurés avant lui. Cinq voix `[Romantic]` (Open Flute, HarmonicFlute, HarmonicFlute Overblown, Nazard, Subbass) ont perdu 6 à 8 dB de plus, pour rester nettement sous les voix `[Classical]`.
- Les tuyaux bouchés reçoivent la moitié de la turbulence et de la variation d'une attaque à l'autre.
- Le défaut fixe est tiré du demi-ton et du diamètre du tuyau : l'éditeur de voix et l'orgue jouent donc le même tuyau.
- Le tirage a sa propre source de bruit, copiée à l'attaque : le bruit de la note tenue ne change pas.
- La banque compilée écrit les indicateurs 5 et 6. Les banques de la 0.7.5 (3 et 4) gardent le sifflement régulier.
- Les valeurs sont un choix d'écoute, entre deux essais. Repère, sur un orgue enregistré (jeu de démonstration de GrandOrgue) : la raie la plus forte contient 72 % de l'énergie du sifflement pour la Montre et 91 % pour le Bourdon, mais sa hauteur va de 3,9 à 7,2 fois la note d'un tuyau à l'autre.

## Les réglages d'une voix

| Champ | Plage | Défaut | Rôle |
| --- | --- | --- | --- |
| `mouth_tone_periods` | 0 à 100 | 0 (désactivé) | durée en périodes de la note |
| `mouth_tone_db` | −80 à 20 dB | −20 | force au do4 (261,6 Hz) |
| `mouth_tone_slope` | −24 à 24 dB/octave | 0 | variation de la force par octave au-dessus du do4 |
| `mouth_tone_bass` | 0 à 60 dB | 0 | force ajoutée dans le grave (voir plus bas) |

Ces champs n'agissent que si `jet_drive` vaut 1. À 0 période, la banque compilée est identique à celle d'une voix sans ces champs. La force est une commande : le niveau entendu dépend du tuyau, et doit être mesuré.

20 périodes durent 306 ms au do2 (65 Hz), 76 ms au do4 et 19 ms au do6 (1,4 fois plus avec le sifflement irrégulier).

## Les voix des exemples

`python/mouth_tone.py` mesure chaque voix à bouche des exemples et choisit sa force et sa pente. Le niveau visé est la crête du sifflement par rapport à la fondamentale tenue. Seule compte la puissance que l'attaque sans sifflement n'a pas au même moment : une simple différence des deux signaux compterait aussi le décalage de phase des partiels. Cibles :

| Style | Niveau visé | Durée |
| --- | --- | --- |
| `[Classical]` | −20 dB | 20 périodes |
| sans style | −24 dB | 20 périodes |
| `[Romantic]` | −34 dB | 14 périodes |

Ces cibles sont des choix d'écoute, à valider à l'oreille. L'ajustement est refusé si, sur une note jouable de 24 à 108, à la pression nominale ou à ±6 %, le niveau tenu bouge de plus de 0,3 dB ou si la fondamentale parle plus tard de plus de 10 % et 1,5 ms (depuis : 30 % et 4 ms, en médiane de six attaques, et trois fois cette limite au plus). Une voix pour laquelle aucun réglage ne convient n'a pas de son de bouche.

Niveau mesuré du sifflement dans la 0.7.5, médiane sur les notes (force au do4, pente) :

| Voix | `[Classical]` | `[Romantic]` |
| --- | --- | --- |
| Principal | −21 dB (−50 dB, +10,5 dB/octave) | −36 dB (−71 dB, +15,0 dB/octave) |
| Octave | −19 dB (−55 dB, +12,5 dB/octave) | −36 dB (−73 dB, +15,0 dB/octave) |
| Principal Bass | −20 dB (−43 dB, +8,0 dB/octave) | −34 dB (−64 dB, +15,0 dB/octave) |
| Bourdon | −23 dB (−35 dB, +8,0 dB/octave) | −36 dB (−35 dB, +8,0 dB/octave) |
| Subbass | −24 dB (−33 dB, +5,5 dB/octave) | −41 dB (−26 dB, +6,0 dB/octave) |
| Open Flute | −22 dB (−32 dB, +5,0 dB/octave) | −34 dB (−34 dB, +2,5 dB/octave) |
| Flute 4 | −23 dB (−33 dB, +6,5 dB/octave) | −39 dB (−35 dB, +4,5 dB/octave) |
| Gambe | −21 dB (−78 dB, +15,0 dB/octave) | aucun |
| Salicional | −24 dB (−58 dB, +6,5 dB/octave) | aucun |
| Quintadena16 | −28 dB (−25 dB, +8,0 dB/octave) | −42 dB (−31 dB, +8,5 dB/octave) |

Sans son de bouche : `Chamber Dulciana [Romantic]`, `Gambe`, `Gambe [Romantic]`, `Gambe4 [Romantic]`, `Gross Quint 10 2/3`, `Gross Quint 10 2/3 [Romantic]`, `Quint 5 1/3 [Romantic]`, `Salicional`, `Salicional [Romantic]`. Le jet des cordes romantiques est trop près d'un autre régime ; leurs dents serrées le suppriment de toute façon.

### Un chiff plus discret dans l'aigu

Ces deux tableaux décrivent la 0.7.5, où le sifflement garde à peu près la même force sur tout le clavier. Depuis, `mouth_tone.py --soften` le conserve jusqu'au do4 et le fait baisser d'environ 5 dB par octave au-dessus. Sur un Principal 8 enregistré (Friesach, un seul orgue), il baisse de 4 à 5 dB par octave. Cinq voix ont été choisies à l'écoute (`HEARD`), les autres suivent la même règle.

| Voix (niveau médian, avant → après) | octave du do4 | octave du do5 | octave du do6 |
| --- | --- | --- | --- |
| Principal `[Classical]` | −21 → −24 dB | −18 → −26 dB | −20 → −31 dB |
| Bourdon `[Classical]` | −26 → −29 dB | −20 → −28 dB | −17 → −29 dB |
| Open Flute `[Classical]` | −21 → −23 dB | −21 → −25 dB | −26 → −33 dB |
| Gambe `[Classical]` | −21 → −26 dB | −17 → −30 dB | −23 → −40 dB |
| Principal `[Romantic]` | −39 → −40 dB | −32 → −41 dB | −54 → −55 dB |

Une seule pente sert à tout le clavier : le sifflement de l'octave la plus grave monte donc de 2 à 7 dB sur ces voix. Depuis, `mouth_tone_bass` règle le grave à part.

### Niveaux actuels

Niveau mesuré avec le sifflement irrégulier et fondu, plus doux que les cibles ci-dessus (médiane sur les notes ; force au do4, pente) :

| Voix | `[Classical]` | `[Romantic]` |
| --- | --- | --- |
| Principal | −29 dB (−46 dB, +6,0 dB/octave) | −42 dB (−63 dB, +9,0 dB/octave) |
| Octave | −25 dB (−47 dB, +9,0 dB/octave) | −41 dB (−60 dB, +7,5 dB/octave) |
| Principal Bass | −29 dB (−40 dB, +5,5 dB/octave) | −37 dB (−53 dB, +6,0 dB/octave) |
| Bourdon | −28 dB (−36 dB, +2,5 dB/octave) | −38 dB (−40 dB, +1,5 dB/octave) |
| Subbass | −41 dB (−38 dB, +3,5 dB/octave) | −50 dB (−48 dB, +5,5 dB/octave) |
| Open Flute | −34 dB (−31 dB, +2,5 dB/octave) | −45 dB (−46 dB, +2,5 dB/octave) |
| Flute 4 | −38 dB (−33 dB, +1,5 dB/octave) | −43 dB (−43 dB, +4,0 dB/octave) |
| Gambe | −34 dB (−66 dB, +9,0 dB/octave) | aucun |
| Salicional | −29 dB (−44 dB, +6,5 dB/octave) | aucun |
| Quintadena16 | −36 dB (−29 dB, +5,5 dB/octave) | −42 dB (−35 dB, +5,0 dB/octave) |

D'une note à l'autre, l'écart est grand : environ −40 à −15 dB pour le Principal `[Classical]`.

Commandes, depuis `python/` :

```text
python mouth_tone.py            # mesure et ajuste, écrit mouth_tone.json
python mouth_tone.py --soften D # chiff plus discret dans l'aigu, à partir des exemples du dossier D
python mouth_tone.py --levels F # niveaux de chaque voix avec le moteur actuel, dans le fichier F
python mouth_tone.py --match F  # après un changement du moteur, retrouve les niveaux de F
python mouth_tone.py --bass     # force ajoutée dans le grave (--only MOTIF : certaines voix)
python mouth_tone.py --check    # contrôle toutes les notes de la table
python pipe_character.py        # copie la table dans les exemples
```

Avant un changement du modèle de jet ou des valeurs de `JET_FAMILIES`, lancer `--levels F` ; après, `--match F`, `pipe_character.py`, puis `--check`. `--match` ne change pas `mouth_tone_periods`. Lancé sans option, `mouth_tone.py` refait l'ajustement de la 0.7.5 et efface les choix d'écoute faits depuis.

## Un chiff plus fort dans le grave

Une seule pente sert à tout le clavier. Pour adoucir l'aigu, elle affaiblissait aussi le sifflement de 6 à 9 dB par octave vers le grave. Comparée à des tuyaux enregistrés, la 0.7.7 avait trop peu de chiff sous le do4.

Mesure : puissance entre les partiels à l'attaque, de 3,4 à 20 fois la note (9 kHz au plus), pondérée A, par rapport à la note tenue. Les enregistrements ([Heers](https://zenodo.org/records/22707773), [Ilmenau](https://zenodo.org/records/19497225) et la démonstration de GrandOrgue) contiennent la salle et un peu de bruit de touche et de soupape. Une acoustique d'église a été ajoutée à nos voix `[Classical]` :

| Jeu | octave du do2, enregistré | 0.7.7 | octave du do3, enregistré | 0.7.7 |
| --- | --- | --- | --- | --- |
| Principal | −12 à −28 dB | −39 dB | −17 à −42 dB | −42 dB |
| Bourdon | −6 à −18 dB | −22 dB | −21 à −32 dB | −34 dB |
| Gambe et salicional | −8 à −26 dB | −47 dB | −17 à −31 dB | −49 dB |

Deux champs s'ajoutent (nombre de champs : 31) :

- `mouth_tone_bass` renforce le sifflement : tout le renfort jusqu'au do3, un tiers au do4, rien à partir du do5 (hauteur réelle du tuyau). `python/mouth_tone.py --bass` le choisit pour chaque voix.
- `chiff_bass` renforce le souffle d'attaque de tant de dB par octave sous le do4. Le souffle de la note tenue ne change pas. Valeurs dans `pipe_character.py` : 3 dB par octave, 1,5 pour les bourdons, 6 pour les cordes, 9 pour `Principal [Romantic]`.

Cibles de `--bass`, au do2 puis du do3 au do4 : −18 et −21 dB pour les tuyaux ouverts, −14 et −22 dB pour les bouchés, −20 dB pour les cordes ; 4 dB de moins sans style, 8 dB de moins en `[Romantic]`. Le renfort baisse tant qu'une note perd son régime ou parle trop tard, à la pression nominale, à ±6 % ou à ±10 %. Les voix sans son de bouche en reçoivent un, inaudible au-dessus du do4.

Même mesure, sans salle, de la 0.7.7 aux voix actuelles (médiane) :

| Voix | octave du do2 | octave du do3 | `mouth_tone_bass` |
| --- | --- | --- | --- |
| Principal `[Classical]` | −37 → −19 dB | −36 → −21 dB | +24 dB |
| Principal `[Romantic]` | −39 → −34 dB | −41 → −40 dB | +0 dB |
| Octave `[Classical]` | −40 → −23 dB | −29 → −26 dB | +18 dB |
| Octave `[Romantic]` | −45 → −32 dB | −38 → −36 dB | +19 dB |
| Principal Bass `[Classical]` | −36 → −25 dB | −37 → −20 dB | +16 dB |
| Principal Bass `[Romantic]` | −38 → −38 dB | −38 → −37 dB | +3 dB |
| Bourdon `[Classical]` | −22 → −18 dB | −35 → −31 dB | +6 dB |
| Bourdon `[Romantic]` | −18 → −18 dB | −31 → −31 dB | +0 dB |
| Subbass `[Classical]` | −22 → −13 dB | −33 → −20 dB | +24 dB |
| Subbass `[Romantic]` | −29 → −24 dB | −34 → −32 dB | +10 dB |
| Open Flute `[Classical]` | −28 → −23 dB | −30 → −23 dB | +13 dB |
| Open Flute `[Romantic]` | −27 → −23 dB | −32 → −29 dB | +4 dB |
| HarmonicFlute `[Classical]` | −30 → −23 dB | −33 → −23 dB | +17 dB |
| HarmonicFlute `[Romantic]` | −25 → −22 dB | −31 → −28 dB | +3 dB |
| Gambe `[Classical]` | −44 → −32 dB | −43 → −36 dB | +43 dB |
| Gambe `[Romantic]` | −46 → −38 dB | −48 → −48 dB | +30 dB |
| Salicional `[Classical]` | −32 → −24 dB | −32 → −23 dB | +20 dB |
| Salicional `[Romantic]` | −37 → −31 dB | −42 → −34 dB | +36 dB |

- Les voix romantiques graves changent peu : leur jet est proche d'un autre régime. Un sifflement plus fort leur ferait perdre la fondamentale.
- Les gambes restent sous les enregistrements pour la même raison.
- Contrôle des notes 36 à 59 de toutes les voix à bouche, 5 attaques à 4 pressions : 1 attaque sur environ 10 500 perd sa fondamentale à −6 % de vent, une vingtaine à −10 %, 7 à +10 %.

## Limites

- Les documents qui contiennent `mouth_tone_bass` ou `chiff_bass` ne s'ouvrent pas dans les versions 0.7.7 et antérieures.
- Ceux qui contiennent les autres champs du sifflement ne s'ouvrent pas dans les versions 0.7.4 et antérieures. La 0.7.5 les ouvre, mais joue son sifflement régulier.
- Le sifflement varie d'une attaque à l'autre et d'une note à l'autre, comme dans un vrai tuyau, mais les écarts entre tuyaux voisins restent plus petits que sur les enregistrements.
- L'extrême aigu siffle moins que la cible, et rien du tout quand la fréquence dépasserait la plage du calcul.
- La vitesse d'ouverture de la soupape ne change pas le sifflement : la touche n'a pas de vélocité dans le moteur.
