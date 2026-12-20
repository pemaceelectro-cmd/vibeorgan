# Audit final d’Architectural SDN

> **Historical.** This document describes the scattering delay network of versions 0.4.0 to 0.6.6. Coupled
> feedback delay networks replaced it: see [REVERB_IMPLEMENTATION.md](REVERB_IMPLEMENTATION.md).

Les mesures soutiennent le maintien de **Classic FDN par défaut**. Dans l’essai à décroissance et énergie comparables, le meilleur SDN rejoint la densité du FDN à 16 nœuds. Les all-pass améliorent nettement les SDN de même taille. Leur intérêt dépend de l’espace recherché et du budget de rendu. Architectural SDN reste disponible dans le même document et dans les mêmes applications.

## Architecture

Le moteur C++17 partage un moteur tardif entre toutes les zones. La synthèse des tuyaux et des anches fournit les signaux aux zones. Les sources images calculent le direct et les premières réflexions. Le FDN reçoit un bus mono et utilise huit bandes, huit lignes par bande et quatre all-pass d’entrée. Le SDN reçoit jusqu’à 16 bus spatiaux. Chaque arête a deux lignes de propagation réciproques. Après le retard et l’all-pass de ligne, un gain global et jusqu’à sept étages de shelving modélisent l’absorption des surfaces et de l’air. Une matrice de Householder redistribue les ondes à chaque nœud. Les prises stéréo, l’égalisation de sortie et les diffuseurs de sortie se trouvent hors de la boucle récursive.

Le calcul de géométrie, le dessin des filtres, l’allocation et la préparation restent sur le fil de contrôle. Le callback reprend les réglages publiés en début de bloc. Il lisse chaque contribution d’entrée lors d’une commutation FDN/SDN et conserve les queues des deux réseaux. Le moteur interne tourne à 48 kHz. Les fréquences hôte de 44,1 et 96 kHz passent par le convertisseur de sortie. L’outil d’audit sait aussi préparer le SDN seul à la fréquence demandée.

Le format de banque reste en version 6. Les 24 presets et les deux modes de décroissance restent disponibles. La synthèse des tuyaux et des anches, l’accordage et le routage partagent les mêmes chemins avant et après l’audit. [Implémentation](SDN_IMPLEMENTATION.md) · [Méthode acoustique et calibration](SDN_ACOUSTIC_RESEARCH.md)

## Anomalies corrigées

| Observation | Correction |
| --- | --- |
| À gain all-pass élevé, la variation entre connexions pouvait porter le coefficient récursif au-delà de l’unité. | Borner le coefficient effectif à ±0,95 après variation et conserver le même coefficient dans les deux sens. Les presets utilisent des coefficients de base de 0,45 à 0,55. |
| Le compteur de queue SDN était converti en entier signé de 32 bits. Les lignes peu absorbantes peuvent produire des estimations supérieures à cette capacité. | Utiliser un compteur de 64 bits pour la durée et les échantillons restants. |
| Les coordonnées finies d’une géométrie personnalisée pouvaient donner un temps de vol non représentable ou des réserves disproportionnées. Une préparation échouée pouvait laisser des dimensions incompatibles avec les buffers. | Borner les temps de vol à deux secondes et les historiques de propagation à 256 Mio avant allocation. Les appels audio et la lecture d’énergie restent inertes tant que la préparation a échoué. |
| Un NaN ou un Inf injecté par le moniteur pouvait contaminer la mémoire alors que le garde de sortie masquait les symptômes. | Remplacer les entrées non finies et celles dépassant la plage des signaux du moteur par zéro avant le calcul des chemins. Le test compare la réponse suivante échantillon par échantillon à celle d’une entrée nettoyée. |
| La commutation changeait l’injection d’un échantillon à l’autre. En bypass, les bus SDN pouvaient continuer à injecter pendant la queue déjà engagée. | Lisser le partage d’entrée avec la constante de 25 ms du moteur et vider les bus en bypass. Les gains direct, précoce et tardif conservent leur lissage. |
| Le profil préliminaire plaçait l’injection et l’absorption en tête du coût SDN. Les zones muettes étaient encore parcourues après vidage de l’historique. | Mémoriser par source la fin du vidage du tampon et sauter les lectures lorsque toute la rangée contient des zéros. Éviter les prises SDN quand le FDN est établi et que le SDN ne reçoit plus de signal. Garder les filtres à tableaux de coefficients et d’états séparés. Aucun SIMD explicite. |

## Vérifications DSP et temps réel

- La matrice de Householder est symétrique et orthogonale. Les tests comparent la sortie à la matrice dense et vérifient la conservation de l’énergie, y compris dans les états des all-pass lorsque les pertes sont désactivées.
- Les tests vérifient les connexions réciproques, les délais par arête et les temps de vol de l’injection et de la réception. Le retard nominal additionne le retard simple et le retard de l’all-pass. Le premier terme de l’all-pass peut précéder ce retard nominal. Son délai de groupe dépend de la fréquence.
- La réponse des filtres est vérifiée aux centres des octaves, entre les centres, en continu et à Nyquist. Les sections sont vérifiées par leur triangle de stabilité. La limitation de gain du réseau repose sur un maximum calculé sur une grille fréquentielle, complété par des essais de décroissance. L’absorption atmosphérique est comparée aux valeurs de référence documentées.
- Les gains des prises sont normalisés en énergie pour chaque source et chaque oreille. Des signaux identiques sur plusieurs bus s’additionnent de façon cohérente. Il faut donc distinguer le niveau d’un signal soutenu du niveau obtenu sur une impulsion normalisée.
- Les impulsions, le bruit déterministe, le continu et des sinusoïdes à 125 Hz et 7,9 kHz couvrent les régimes transitoires et soutenus. L’essai extrême utilise 16 sources identiques, les coefficients de diffusion proches de leur limite et la géométrie Cathedral Neutral. La chute entre deux fenêtres tardives d’une seconde est de 37,4 dB à 44,1 kHz avec le signe négatif du coefficient et de 4,8 dB à 48 et 96 kHz avec le signe positif. Les signaux restent finis et bornés. Cette décroissance lente hors calibration illustre la sensibilité du délai de groupe aux grands coefficients positifs.
- Le test de continuité compare les sorties échantillon par échantillon sur un grand bloc, des blocs aléatoires et des appels unitaires. Le test de commutation exerce un accord tenu et vérifie la continuité numérique. Une vérification auditive reste à faire.
- Les boucles SDN parcourent des buffers réservés avant rendu. Les pointeurs publiés et la demande de modèle utilisent des atomiques. Le chemin de rendu SDN n’acquiert aucun mutex et ne fait aucune allocation visible dans le code. Le pool optionnel de synthèse peut attendre activement un travail déjà pris par un autre fil. Le benchmark utilise un seul fil de rendu par instance.

## Protocole et reproductibilité

Les résultats utilisent MSVC 14.52 en Release sur un Intel Core i7‑7700HQ. L’orgue de référence est Chester, St Werburgh. Les 32, 64, 128, 256, 512 et 1 024 tuyaux sont comptés par le moteur au moment du rendu. Les couplages sont désactivés et les jeux sont choisis pour atteindre chaque effectif. Pour un effectif donné, le programme applique la même registration à tous les moteurs et toutes les tailles de bloc. Le mode bypass conserve la synthèse, le mixage, le chemin direct et la conversion de sortie.

Le balayage charge les modes FDN, SDN sans all-pass, SDN avec all-pass et bypass. Le SDN intégré emploie Chapel Neutral en mode room. Les CSV mesurent 100 blocs par combinaison après mise en régime, avec moyenne, maximum, p95, p99 et nombre de dépassements de la durée du bloc. Le pourcentage indique le temps mural d’un appel en proportion du budget d’un fil audio. Les interruptions du système y contribuent. La mémoire privée du processus Windows inclut les banques, le runtime et les allocations de l’outil. Le benchmark isolé donne en complément la taille des principaux buffers SDN et couvre 1, 8 et 16 entrées.

Le profil instrumenté échantillonne les étapes internes séparément. La synthèse et l’addition aux zones sont aussi mesurées séparément en scindant une partie des tuiles dans ce build. Les compteurs de ce profil comprennent un coût d’instrumentation. Les temps de bloc proviennent du build de production, où cette instrumentation est désactivée.

```powershell
$organFile = (Get-ChildItem examples/organs -Filter '08*').FullName
cmake --build build/core --config Release --target sdn_audit
./build/core/sdn_audit.exe $organFile build/listening/sdn_audit acoustic
./build/core/sdn_audit.exe $organFile build/sdn-audit network
./build/core/sdn_audit.exe $organFile build/sdn-audit engine
```

Pour isoler une fréquence hôte, ajouter 44100, 48000 ou 96000 après engine. Ajouter ensuite le nombre de tuyaux pour une répétition ciblée. Pour le profil des étapes, configurer un dossier CMake dédié avec ORGAN_SDN_PROFILE=ON, compiler sdn_audit et utiliser le mode profile. Le mode acoustic écrit onze réponses stéréo float32 intercalées à 48 kHz, avec le même gain d’écoute appliqué après appariement de l’énergie.

## Comparaison acoustique

Le FDN provient de la chaîne de monitoring native, avec direct et premières réflexions coupés pour cette mesure. Les graphes SDN comparatifs ont le même volume, la même source et la même paire de micros omnidirectionnels. Ils comportent quatre connexions par nœud. Leur décroissance de référence est le T20 mesuré du FDN, environ 2 s de 63 Hz à 4 kHz et 1,5 s à 8 kHz. Chaque réponse correspond à une impulsion sur le même point d’émission. L’énergie stéréo totale est appariée avant la comparaison des pics. Le C80 décrit ici la réponse tardive isolée par rapport à son propre début détecté.

| Configuration | Début (ms) | Densification (ms) | Pic apparié | Corrélation tardive | C80 (dB) | Écart T20 max |
| --- | --- | --- | --- | --- | --- | --- |
| fdn_allpass | 56,1 | 39 | 0,033 | 0,020 | -0,36 | 0,0 % |
| sdn_6_bare | 79,4 | 464 | 0,202 | 0,145 | -0,46 | 4,5 % |
| sdn_6_allpass | 74,8 | 100 | 0,065 | 0,092 | -2,29 | 4,1 % |
| sdn_8_bare | 64,5 | 327 | 0,178 | 0,157 | -0,25 | 2,4 % |
| sdn_8_allpass | 61,7 | 79 | 0,038 | 0,091 | -2,38 | 5,0 % |
| sdn_10_bare | 62,9 | 288 | 0,125 | 0,184 | -0,26 | 2,6 % |
| sdn_10_allpass | 60,1 | 62 | 0,039 | 0,076 | -2,22 | 1,9 % |
| sdn_12_bare | 57,4 | 139 | 0,115 | 0,182 | -0,79 | 3,6 % |
| sdn_12_allpass | 55,4 | 93 | 0,032 | 0,089 | -3,25 | 3,0 % |
| sdn_16_bare | 57,9 | 168 | 0,123 | 0,161 | -0,04 | 2,2 % |
| sdn_16_allpass | 56,0 | 42 | 0,032 | 0,078 | -2,51 | 2,7 % |

Les all-pass accélèrent la densification sur les cinq graphes comparés et réduisent les pics des réponses appariées. Le FDN reste le moins corrélé sur cette paire. Le SDN 16 nœuds avec all-pass atteint une densité comparable au FDN. Les résultats des 10 et 12 nœuds rappellent que la densification varie avec les positions et les délais, même à géométrie d’ensemble constante. [T20 par octave et métriques complètes](sdn_audit/acoustic.csv)

## Temps, mémoire et budget

Les tableaux condensent le balayage complet à 256 échantillons. Chaque cellule donne la moyenne et le p99 en millisecondes, puis le nombre de blocs au-delà du budget sur 100. Les trois fréquences et les cinq tailles sont disponibles avec les maxima, p95, p99 et budgets dans les données détaillées. Les balayages des trois fréquences se sont déroulés en parallèle, chacun sur un processeur logique distinct, pendant d’autres validations. Les queues de distribution reflètent donc aussi la contention et la fréquence du processeur de cette machine.

### Sortie à 44,1 kHz

| Tuyaux | Bypass | FDN | SDN sans all-pass | SDN avec all-pass |
| --- | --- | --- | --- | --- |
| 32 | 4,91 / 26,54 / 14 | 9,44 / 85,19 / 14 | 5,21 / 18,53 / 16 | 5,48 / 13,73 / 19 |
| 64 | 10,32 / 39,01 / 100 | 12,62 / 36,52 / 100 | 11,29 / 20,15 / 100 | 20,76 / 102,79 / 100 |
| 128 | 19,58 / 68,84 / 100 | 25,70 / 56,53 / 100 | 24,38 / 57,50 / 100 | 28,15 / 77,98 / 100 |
| 256 | 42,03 / 87,31 / 100 | 46,83 / 112,85 / 100 | 46,16 / 122,52 / 100 | 66,20 / 258,19 / 100 |
| 512 | 83,76 / 175,49 / 100 | 86,80 / 181,88 / 100 | 83,53 / 166,15 / 100 | 98,82 / 231,23 / 100 |
| 1024 | 210,75 / 368,79 / 100 | 150,52 / 206,61 / 100 | 205,04 / 450,60 / 100 | 115,10 / 183,16 / 100 |

### Sortie à 48 kHz

| Tuyaux | Bypass | FDN | SDN sans all-pass | SDN avec all-pass |
| --- | --- | --- | --- | --- |
| 32 | 4,10 / 28,47 / 8 | 7,03 / 85,13 / 11 | 4,95 / 35,41 / 7 | 3,94 / 10,77 / 5 |
| 64 | 10,21 / 47,08 / 100 | 14,87 / 61,30 / 100 | 9,63 / 40,28 / 100 | 8,90 / 13,31 / 100 |
| 128 | 19,96 / 68,82 / 100 | 28,42 / 72,85 / 100 | 15,68 / 17,01 / 100 | 43,52 / 137,29 / 100 |
| 256 | 34,48 / 91,08 / 100 | 45,49 / 176,30 / 100 | 27,69 / 43,61 / 100 | 34,77 / 78,67 / 100 |
| 512 | 64,64 / 122,33 / 100 | 82,76 / 163,21 / 100 | 62,43 / 116,57 / 100 | 81,42 / 169,20 / 100 |
| 1024 | 211,50 / 449,00 / 100 | 167,64 / 309,71 / 100 | 175,64 / 282,50 / 100 | 234,19 / 526,66 / 100 |

### Sortie à 96 kHz

| Tuyaux | Bypass | FDN | SDN sans all-pass | SDN avec all-pass |
| --- | --- | --- | --- | --- |
| 32 | 1,93 / 6,43 / 6 | 3,21 / 34,91 / 13 | 2,07 / 2,61 / 1 | 3,28 / 31,67 / 5 |
| 64 | 5,23 / 36,84 / 100 | 7,21 / 101,67 / 100 | 5,63 / 36,10 / 100 | 4,86 / 7,64 / 100 |
| 128 | 8,84 / 32,11 / 100 | 10,96 / 41,31 / 100 | 10,18 / 37,97 / 100 | 8,68 / 11,86 / 100 |
| 256 | 13,22 / 14,02 / 100 | 18,97 / 58,69 / 100 | 17,15 / 46,31 / 100 | 15,52 / 37,45 / 100 |
| 512 | 29,35 / 69,58 / 100 | 34,75 / 63,20 / 100 | 35,54 / 91,85 / 100 | 38,82 / 104,70 / 100 |
| 1024 | 74,59 / 150,00 / 100 | 76,21 / 147,50 / 100 | 77,76 / 149,18 / 100 | 75,63 / 140,44 / 100 |

[Matrice hôte complète, 360 mesures](sdn_audit/engine.csv)

Une répétition ciblée a été effectuée après les trois balayages parallèles, à 48 kHz, 256 échantillons et 32 tuyaux. Le budget était de 5,33 ms. Le FDN a pris 2,95 ms en moyenne (p99 de 3,56 ms), le SDN sans all-pass 2,58 ms (p99 de 3,03 ms) et le SDN avec all-pass 2,77 ms (p99 de 4,11 ms). Aucun des 100 blocs n’a dépassé le budget pour ces trois moteurs. Le bypass a pris 2,38 ms en moyenne. Cette mesure teste un preset SDN intégré différent des cinq graphes de la comparaison acoustique. [Répétition à 32 tuyaux](sdn_audit/engine-spot.csv)

### SDN isolé

Mesure directe à 48 kHz, blocs de 256 échantillons et huit sources alimentées. Les modes ajoutent d’abord les all-pass de ligne puis ceux de sortie. Les chronométrages par différence incluent la variabilité de la machine et la modification des accès mémoire entre modes. Le profil de production instrumenté mesure aussi les all-pass de sortie séparément.

| Nœuds | Lignes | Sans AP (µs) | AP lignes (µs) | Tous AP (µs) | Tous AP (Mio) |
| --- | --- | --- | --- | --- | --- |
| 6 | 24 | 351,3 | 365,7 | 380,6 | 0,74 |
| 8 | 32 | 415,1 | 418,5 | 450,3 | 0,84 |
| 10 | 40 | 797,2 | 596,0 | 647,5 | 0,89 |
| 12 | 48 | 775,3 | 679,2 | 843,8 | 0,95 |
| 16 | 64 | 909,1 | 1566,0 | 1051,2 | 1,03 |

[Matrice SDN isolée complète, 675 mesures](sdn_audit/network.csv)

### Répartition des coûts

Mesures à 48 kHz, blocs de 256. La synthèse et le mixage sont exprimés en nanosecondes par échantillon de tuyau. Le bloc fusionné regroupe aussi les horloges, la gestion d’activité des zones et la préparation des tuiles. Les autres étapes sont en nanosecondes par échantillon de sortie interne. Les contributions SDN sont imbriquées dans l’étape tardive. Les petites différences de mesures restent sensibles au coût du chronomètre.

| Poste | FDN 32 | FDN 1 024 | SDN 32 | SDN 1 024 |
| --- | --- | --- | --- | --- |
| Synthèse par tuyau | 330,0 | 621,3 | 333,1 | 858,2 |
| Addition aux zones par tuyau | 6,7 | 7,9 | 8,5 | 7,7 |
| Synthèse et mixage fusionnés | 14525,0 | 636296,5 | 17992,7 | 1025741,3 |
| Direct et premières réflexions | 1717,2 | 3868,7 | 1010,1 | 1882,8 |
| Réverbération tardive totale | 2209,1 | 2438,4 | 2472,7 | 3489,9 |
| Injection SDN | — | — | 542,0 | 1088,0 |
| Retards et all-pass de ligne | — | — | 515,0 | 534,0 |
| Filtres d’absorption | — | — | 866,0 | 899,0 |
| Diffusion aux nœuds | — | — | 480,0 | 524,0 |
| Réception et égalisation | — | — | 429,0 | 217,0 |
| All-pass de sortie | — | — | 158,0 | 164,0 |

Les boucles de retard, d’absorption et de diffusion ont un nombre d’opérations déterminé par les lignes et les nœuds. Les étapes liées aux sources suivent le nombre de bus actifs et l’état de leurs historiques. Le coût total varie principalement avec les tuyaux actifs. Les petites variations des temps récursifs avec la polyphonie traduisent aussi le partage des caches et la charge de la machine.

[Profil avant optimisation](sdn_audit/profile-before.csv) · [Profil détaillé final](sdn_audit/profile.csv)

## Validation exécutée

| Vérification | Résultat |
| --- | --- |
| CTest cœur Release, banc Le Havre | 13/13, dont les régressions SDN, intégration acoustique, continuité de rendu, caractère des tuyaux et compilation des documents. |
| Studio Native | Application et CLI compilées. 4/4 tests applicatifs, dont les opérations d’édition, les workflows et la calibration. |
| VPO | Applications compilées. Dix tests applicatifs ont réussi au premier passage. Le test MIDI a dépassé son seuil de réveil sous charge (moyenne 4,23 ms), puis a réussi à la relance. |
| Python | 23 suites numériques réussies. 13 tests ciblés et 4 sous-tests réussis avec la DLL finale et l’orgue Le Havre. Ils couvrent la migration native, MIDI Offline et les chemins de maintenance. |
| Python avec interface | La variante avec --gui s’est arrêtée à l’initialisation de Tcl, sur init.tcl. Le contrôle visuel des éditeurs et la lecture sur un périphérique audio réel restent à faire. |
| Cibles iPlug2 | Builds Release CLAP, VST3 et standalone. Test de disposition de la console réussi. |
| Hôtes CLAP et VST3 | 0 échec dans les quatre passages FDN et SDN, avec la banque Chester. Les états se retrouvent octet pour octet et les tailles de bloc 64, 512 et 1 000 donnent la même sortie. L’hôte lit maintenant le moteur inscrit dans la banque. Il conserve son seuil de 60 dB sur la queue et observe le SDN jusqu’à 20 s. Pour Church Warm, la baisse mesurée est de 30,5 dB à 8 s et de 84,0 dB à 20 s. |
| Calibration stricte des 24 presets | 24/24 recalibrés avec le moteur final. Aucun défaut d’ordre, aucune bande invalide. La table générée est identique octet pour octet à la table intégrée. |
| AddressSanitizer | Essai ciblé réussi avec le réseau Cathedral, 16 sources, les trois fréquences, les blocs 1 à 1 024 et la réutilisation après géométrie rejetée. La tentative de suite ASan exhaustive a été arrêtée après l’essai ciblé. |

## Extraits d’écoute

Le dossier local [build/listening/sdn_audit](../build/listening/sdn_audit) contient 22 WAV stéréo à 48 kHz. Les onze impulsions appariées ont reçu un gain commun. Les onze extraits d’orgue utilisent la même phrase de Chester et la même composante directe, avec une convolution par chacune des réponses impulsionnelles. Le FDN est modulé pendant le rendu natif, ce que l’extrait par convolution ne reproduit pas. Les fichiers sont disponibles pour une écoute à l’aveugle. L’audit ne revendique pas de préférence évaluée par écoute.

## Limites et choix de configuration

- Les ouvertures des espaces couplés restent décrites par la topologie. Les doubles pentes des églises et cathédrales restent difficiles à reproduire. En mode space, les réflexions précoces appartiennent encore à la salle du document. En mode room, les grands halls peuvent perdre plusieurs décibels par rapport au FDN.
- La sélectivité des filtres limite les contrastes abrupts entre bandes. Les écarts historiques atteignent environ 10 % à 8 kHz pour Church Clear et Neutral, et 11 % à 63 Hz pour Large Hall Clear.
- Les délais de recalage de la boucle utilisent la traversée nominale. Les all-pass fortement positifs peuvent prolonger la queue des graves. Préférer les réglages calibrés aux limites des contrôles. La durée réservée à la queue est une estimation conservatrice fondée sur le plus faible amortissement de ligne.
- La normalisation des impulsions ne garantit pas la même sonie sur une registration tenue. Les comparaisons portent sur une géométrie, une source et une paire de micros, avec des graphes de même degré. La plus forte densité mesurée à 16 nœuds ne garantit pas un meilleur rendu dans tous les espaces.
- Pour un orgue de chambre ou une petite chapelle, commencer par **Chamber Neutral** ou **Chapel Clear** lorsque l’interaction des parois est recherchée. Les all-pass sont particulièrement utiles dans un petit réseau. Pour un orgue baroque ou classique en église, essayer **Church Clear** et conserver le FDN lorsque la lisibilité ou le budget prime. Pour un orgue romantique, essayer **Church Warm** ou **Concert Hall Warm**, selon le volume. Pour une grande cathédrale, comparer **Cathedral Neutral** et **Cathedral Warm** avec le FDN sur la registration réellement jouée.
