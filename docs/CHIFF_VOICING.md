# Harmonisation du chiff — VibeOrgan 0.0.1

## Sources et intention
Le chiff est un transitoire de mise en oscillation des tuyaux à bouche, distinct du souffle entretenu. La facture d'orgue le règle notamment par les dents du biseau, la géométrie de la bouche et la lumière. Les flûtes bouchées peuvent garder une attaque articulée; il ne faut pas imposer un chiff systématiquement marqué aux jeux classiques, ni supprimer toute articulation des jeux romantiques.

Sources consultées :
- Organ Historical Society, Pipes and Timbres : https://organhistoricalsociety.org/OrganHistory/works/works03.htm
- Charles B. Fisk, Pipe Flueways : https://cbfisk.com/writing/pipe-flueways/
- Colin Pykett, The Physical Modelling of Organ Flue Pipes : https://colinpykett.org.uk/complete-physical-modelling.htm
- Aspects of Sound Structure in Historic Organs of Europe : https://doi.org/10.1007/978-3-031-57892-2_13

## Intervention
Dans les deux moteurs, le bruit injecté dans le jet est proportionnel à `noiseAttack * envelope * excitationScale`. L'enveloppe atteint un maximum de 1 et son palier est `noiseSustain`. Pour diminuer l'amplitude maximale de l'excitation transitoire de moitié tout en conservant exactement le coefficient de souffle au palier, les banques fournies sont modifiées comme suit :

- `noiseAttack *= 0.5`
- `noiseSustain *= 2`

La réduction de 6,02 dB porte sur le coefficient d'excitation de pointe, pas sur le niveau acoustique total de la note ni sur le niveau perceptif du chiff. La rétroaction non linéaire peut changer le transitoire. Les autres paramètres sont conservés, notamment durées, fréquences, filtres, géométrie, harmoniques et anches. Les différences d'harmonisation préexistantes entre familles et styles sont maintenues; il ne s'agit pas d'une nouvelle mesure des orgues historiques.

Le catalogue et le générateur de nouvelles banques sont adaptés. Les valeurs d'initialisation manuelle du modèle et les fichiers utilisateur externes ne sont pas modifiés. Le format JSON reste inchangé; aucune modification des algorithmes DSP ni des presets purement acoustiques.

## Révisions 0.3.1 à 0.3.7

La réduction décrite ci-dessus rendait le chiff à peine audible : le bruit d'attaque se situait vers −30 dB sous le son tenu pour les principaux, et −32 à −36 dB pour les flûtes et les bourdons. Depuis la 0.3.1, le champ `chiff_db` du caractère de voix le relève sans toucher aux lignes de paramètres. Le compilateur multiplie `noiseAttack` et divise `noiseSustain` d'autant, si bien que le souffle entretenu ne change pas. Les premières valeurs d'usine étaient de +6 dB pour les principaux, les mixtures et les flûtes ouvertes, +4 dB pour la soubasse et +2 dB pour les gambes. Les bourdons ont reçu +5 dB en 0.3.1, puis +12 dB en 0.3.2, car leur chiff restait trop discret à l'écoute. Après écoute, la 0.3.3 a baissé toutes ces valeurs de 3 dB : +3 dB pour les principaux, les mixtures et les flûtes ouvertes, +9 dB pour les bourdons, +1 dB pour la soubasse et −1 dB pour les gambes. Le bruit d'attaque médian du Principal est désormais d'environ −27 dB sous le son tenu, contre −24 dB avant la 0.3.3. En 0.3.7, les valeurs ont été placées 2 dB sous celles de la 0.3.3, avec un minimum de +1 dB : +1 dB pour les principaux, les mixtures, les flûtes ouvertes et la soubasse, +7 dB pour les bourdons ; les gambes ont ensuite été placées à +0,5 dB ; ces niveaux n'ont pas été remesurés. Toujours en 0.3.7, une étude documentaire a ajouté trois réglages : le chiff dure 20 périodes de la note (45 pour les bourdons, 30 ms au moins et jamais plus de 100 ms), avec une crête relevée pour garder le niveau mesuré ; chaque tuyau reçoit un supplément fixe de 0 à 2 dB pour que le chiff varie d'un tuyau à l'autre ; les voix de style classique, peu ou pas niées, ont 1 dB de plus. Mesures et limites : [PIPE_CHARACTER.md](PIPE_CHARACTER.md).

## Chiff selon le style

Le bruit d'attaque ajouté est abaissé selon le style :
- voix `[Classical]` : `chiff_db` baissé de 6 dB ;
- voix `[Romantic]` : `chiff_db` baissé de 12 dB, si bien que le chiff est presque absent ;
- voix sans style : inchangées.

Le transitoire où l'octave (tuyau ouvert) ou la douzième (tuyau bouché) s'installe avant le fondamental vient maintenant du modèle lui-même. Pendant la surpression du pied qui suit l'ouverture de la soupape, le jet plus rapide amplifie davantage les fréquences hautes. Le voicing par style n'utilise que des réglages existants :
- voix `[Classical]` : surpression marquée et montée rapide (pied ouvert) ; l'octave précède de 2 à 3 périodes dans le médium, à peine plus forte que son niveau tenu (Castellengo, ISMA 2004 : précurseurs brefs et faibles, fondamental presque simultané) ;
- voix `[Romantic]` : presque pas de surpression et montée lente (pied fermé, dents).

Dans les tuyaux bouchés, le jet répond à la douzième avec sa propre phase. La douzième ne passe devant que dans quelques notes de basse, brièvement. Dans le médium et l'aigu, elle s'installe dans la même période que la fondamentale, car les bouchés du modèle parlent en 1 à 3 périodes.

Détails et mesures : [PIPE_CHARACTER.md](PIPE_CHARACTER.md), section « Attack transient ».

## Le sifflement du jet

Le bruit d'attaque décrit ici est un souffle ajouté. Le son de bouche, produit par le jet lui-même, est décrit dans [ATTACK_TRANSIENTS.md](ATTACK_TRANSIENTS.md). `chiff_bass` le renforce sous le do4 (même document). Les valeurs de `chiff_db` n'ont pas changé.

## Validation
188 fichiers JSON ou .organ modifiés (187 exemples et la banque usine), 636 banques de tuyaux à bouche, 81 408 lignes de paramètres, y compris les copies incorporées dans les jeux et orgues. Le produit `noiseAttack * noiseSustain` est identique sur chaque ligne. Les 26 presets usine ont été validés par le chargeur Python. Comparaison de synthèse Python à 48 kHz, MIDI 69, graine 42, une seconde de mise en régime puis une seconde mesurée : 18/18 jeux à bouche, variation fréquentielle maximale 0,005158 cent. La totalité des notes n'a pas été resynthétisée, ni la compilation iPlug2 effectuée. L'écoute réelle et le délai d'établissement de chaque tuyau restent à vérifier.
