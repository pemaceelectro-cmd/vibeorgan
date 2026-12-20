# Presets d’églises SDN de France, d’Allemagne et d’Espagne

> **Historical.** This document describes the scattering delay network of versions 0.4.0 to 0.6.6. Coupled
> feedback delay networks replaced it: see [REVERB_IMPLEMENTATION.md](REVERB_IMPLEMENTATION.md).

Les fichiers 24 à 40 dans [examples/presets/reverb](../examples/presets/reverb) s’appliquent à l’orgue ouvert. Dans Studio Native, utiliser **Load room preset** dans **Organ and acoustics**. Dans Studio Python, choisir un preset dans l’éditeur d’acoustique. Tous activent **Architectural SDN** en mode de décroissance **salle**.

## France

| Preset | Référence acoustique |
| --- | --- |
| 24 Le Thoronet | Courbe publiée, lue approximativement de 63 Hz à 4 kHz |
| 25 Silvacane | Même campagne |
| 26 Sénanque | Même campagne |
| 27 Notre-Dame de Paris 1987 | Mesures par éclatement de ballons, T20 de 125 Hz à 4 kHz |
| 28 Saint-Germain-des-Prés | T20 mesuré de 250 Hz à 4 kHz |
| 29 Saint-Eustache de Paris | Temps global mesuré de 6,2 s |
| 30 Sainte-Cécile d’Albi | Temps global publié de 6,2 s pour les réponses impulsionnelles |

Les trois abbatiales combinent la figure 3 de la campagne acoustique, les volumes publiés dans l’étude sur Beaulieu et les longueurs totales et portées de transept du tableau archéologique sur Mazan. [Campagne acoustique](https://www.arauacustica.com/files/publicaciones_relacionados/pdf_esp_249.pdf#page=27) · [Volumes](https://cris.unibo.it/retrieve/b02337a2-44d2-4e5b-acf8-ae3147d9353c/acoustics-03-00018.pdf#page=13) · [Dimensions](https://archeodunum.ch/rapports/07_Mazan-Abbaye_2014.pdf.pdf#page=35)

Les cibles de Notre-Dame proviennent de la série 1987 du tableau 3.1. Saint-Germain-des-Prés emploie la série T20 de la campagne décrite par Postma. Pour Saint-Eustache et Albi, le temps global sert de repère de réglage dans les médiums. [Notre-Dame, données de 1987](https://escholarship.org/content/qt10v1x47m/qt10v1x47m.pdf#page=198) · [Saint-Germain-des-Prés et géométrie parisienne](https://www.academia.edu/114191570/Serious_auralizations_Auralisations_s%C3%A9rieuses_) · [Mesure de Saint-Eustache](https://acris.aalto.fi/ws/portalfiles/portal/63240868/3189_1.pdf#page=8) · [Dimensions de Saint-Eustache](https://www.saint-eustache.org/histoire-et-patrimoine/patrimoine-artistique/) · [Réponse impulsionnelle d’Albi](https://sites.google.com/view/impulse-response-files/cathedrals) · [Dimensions d’Albi](https://www.albi-tourisme.fr/decouvrir-albi/patrimoine-unesco/la-cathedrale-sainte-cecile/)

## Allemagne

| Preset | Temps de référence (s) | Volume publié (m³) |
| --- | ---: | ---: |
| 31 Dom zu Speyer | 8,7 | 200 000 |
| 32 Johanneskirche Stuttgart | 3,1 | 9 800 |
| 33 Pauluskirche Stuttgart | 3,0 | 4 800 |
| 34 Diakonissenkirche Stuttgart | 1,7 | 2 720 |
| 35 Schlosskapelle Solitude | 1,6 | 1 320 |
| 36 St. Aposteln Köln | 8,0 | 25 000 |
| 37 Maria Laach | 5,3 | 13 500 |

Les cinq premiers profils sont reconstitués à partir du temps moyen et du rapport de graves de la publication CFA/DAGA 2004. La largeur de la Diakonissenkirche est déduite des trois autres paramètres géométriques publiés. Les deux derniers profils suivent approximativement les courbes sans public de la figure 5 de DAS/DAGA 2025 à partir de 500 Hz, avec approximation dans les graves et à 8 kHz. Les temps de référence des deux dernières lignes sont les T30 moyens publiés de 500 Hz à 2 kHz. [CFA/DAGA 2004](https://pub.dega-akustik.de/DAGA_1999-2008/data/articles/001761.pdf) · [DAS/DAGA 2025](https://pub.dega-akustik.de/DAS-DAGA_2025/files/upload/paper/5.pdf)

## Espagne

| Preset | T30 médium mesuré (s) | Volume publié (m³) |
| --- | ---: | ---: |
| 38 Cathédrale de Murcie | 4,32 | 50 000 |
| 39 Cathédrale de Tolède | 6,12 | 125 000 |
| 40 Cathédrale de Cadix | 8,96 | 70 000 |

Les trois cathédrales ont été choisies pour couvrir les trois groupes de décroissance de l’étude. Le spectre de décroissance est reconstruit autour de chaque temps médium mesuré. [Reverberation perception in Spanish cathedrals, Inter-Noise 2019, tableau 1](https://www.sea-acustica.es/INTERNOISE_2019/Fchrs/Proceedings/1870.pdf)

## Passage au SDN

Les courbes reconstruites utilisent la moyenne des cibles à 500 Hz et 1 kHz comme ancre, avec un rapport de graves mesuré quand il est disponible et une réduction progressive dans l’aigu. Pour les relevés par bande, les octaves manquantes sont estimées. Les cibles sont indépendantes des durées effectivement obtenues dans le rendu.

Les géométries utilisent une boîte équivalente et les graphes Chapel, Church ou Cathedral existants. La longueur de boîte est bornée à 80 m. Quand le volume est connu, la hauteur est ajustée pour le préserver. À Spire, la largeur équivalente est également augmentée pour respecter la hauteur maximale de 35 m. Les zones de l’orgue et les microphones correspondent à des positions de simulation. Le placement du chœur espagnol, les matériaux par surface et les chapelles latérales de chaque édifice restent approximatifs.
