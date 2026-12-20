# Dix presets SDN du Portugal

> **Historical.** This document describes the scattering delay network of versions 0.4.0 to 0.6.6. Coupled
> feedback delay networks replaced it: see [REVERB_IMPLEMENTATION.md](REVERB_IMPLEMENTATION.md).

Les fichiers 14 à 23 dans [examples/presets/reverb](../examples/presets/reverb) s'appliquent à l'orgue ouvert. Dans Studio Native, utiliser **Charger un preset de salle** dans **Orgue et acoustique**. Dans Studio Python, choisir un preset **SDN Portugal** dans l'éditeur d'acoustique. Les fichiers utilisent le catalogue SDN existant et sélectionnent le mode de décroissance **salle**.

Les largeurs, longueurs et volumes proviennent du tableau 1 de l'étude de Carvalho et al. Les six cibles de décroissance de 125 Hz à 4 kHz viennent du tableau 2, qui rassemble les mesures dans les églises vides. Les valeurs à 63 Hz et à 8 kHz sont estimées, respectivement égales au temps à 125 Hz et à 70 % du temps à 4 kHz. [Acoustics of Portuguese Romanesque churches, ICA 2019](https://pub.dega-akustik.de/ICA2019/data/articles/000249.pdf)

| Preset | Volume (m³) | RT mesuré à 500 Hz (s) | RT mesuré à 1 kHz (s) | Graphe |
| --- | ---: | ---: | ---: | --- |
| 14 Airães | 1 249 | 2,54 | 2,49 | Church Neutral |
| 15 Cête | 1 515 | 3,21 | 2,97 | Chapel Neutral |
| 16 Escamarão | 724 | 2,51 | 2,48 | Chapel Neutral |
| 17 Ferreira | 2 957 | 3,49 | 2,97 | Chapel Neutral |
| 18 Gondar | 786 | 1,76 | 2,37 | Chapel Neutral |
| 19 Isidoro | 574 | 2,23 | 2,09 | Chapel Neutral |
| 20 Paço de Sousa | 6 028 | 2,95 | 3,13 | Church Neutral |
| 21 Telões | 1 390 | 2,65 | 2,56 | Chapel Neutral |
| 22 Travanca | 2 801 | 2,74 | 2,90 | Church Neutral |
| 23 Vila Verde | 399 | 1,51 | 1,76 | Chapel Neutral |

L'éditeur travaille avec une boîte de salle. Sa hauteur équivalente est le volume mesuré divisé par la largeur et la longueur, pour conserver le volume à l'arrondi près. Le moteur adapte à cette boîte un graphe Chapel ou Church. Le graphe Church sert aux trois églises à trois nefs du lot. Les micros, l'absorption des surfaces utilisée pour les premières réflexions et le niveau humide sont des réglages de simulation. Les temps de décroissance sont des cibles de synthèse. [Airães](https://www.rotadoromanico.com/en/Monuments/church-of-saint-mary-of-airaes/) · [Paço de Sousa](https://www.rotadoromanico.com/media/documents/18._Mosteiro_de_Paco_de_Sousa.pdf) · [Travanca](https://www.rotadoromanico.com/media/documents/Monastery_Travanca.pdf)
