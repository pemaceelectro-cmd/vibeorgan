# Approximation rationnelle de tanh — VibeOrgan 0.0.1

Les fonctions Python/Numba et C++ utilisent les mêmes coefficients issus de la fraction continue de Lambert, évaluée sous forme rationnelle par Horner : 6 termes pour |x| <= 1, 13 termes au-delà, saturation à ±1. La branche courte évite un polynôme long aux faibles amplitudes. Pas de fast-math global. Le biais statique du jet est calculé avec la même fonction que le signal dynamique. La recherche de presets utilise aussi cette approximation (son estimation de pente locale conserve la formule 1-tanh², approximative ici).

## Mesures
- 400 001 points de -20 à +20 : erreur absolue maximale 3,38175e-8, tests C++ et Numba réussis, monotonie sur cette grille, symétrie et bornes vérifiées. NaN propagé et zéro signé conservé.
- 95 tuyaux (notes MIDI multiples de 12, banque précalculée Le Havre, synthèse directe sans réverbération, 48 kHz) : fréquences mesurables 95/95 ; écart maximal avant/après 3,17e-9 cent ; variation maximale de niveau RMS 2,35e-9 dB. Ces écarts sont sous la précision utile de la mesure et ne constituent pas une garantie pour toutes les banques.
- Python : test_detune.check() réussi (deux tuyaux à bouche désaccordés et une anche), test_fast_tanh.py réussi.
- Benchmark moteur C++ : six secondes avec notes successives, premier jeu et VibeVerb ; trois mesures alternées avant (0,433492 ; 0,398400 ; 0,448190 s) et après (0,421573 ; 0,404624 ; 0,400061 s). Médianes 0,433492 et 0,404624 s ; différence indicative, dispersion importante. Aucun gain universel garanti.

## Limites
Base : arbre de travail de la dernière étude d'accord, incluant le convertisseur de sortie FIR 48 kHz expérimental. La validation exhaustive de ce convertisseur et des banques n'est pas terminée. Aucun réaccordage des JSON dans cette passe. Les tests C++ utilisent le moteur avec une banque déjà préparée : nlohmann/json et iPlug2 ne sont pas disponibles ici. Les binaires Windows et les wrappers n'ont pas été compilés. Pas de test audio sur carte son.
