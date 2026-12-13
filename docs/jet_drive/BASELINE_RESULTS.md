# Étape 1 — Référence avant modification

Toutes les valeurs de ce document sont **mesurées**, sauf la mémoire des retards, qui est **calculée** d'après la formule du compilateur. Les interprétations sont marquées **[hypothèse]**.

## Conditions

- Code au commit `f26283b`, bibliothèque native `build/core/vibeorgan_native.dll` (Release, MSVC, Ninja).
- Processeur : Intel64 Family 6 Model 158 ; Python 3.14.
- Outil : `python/jet_drive_baseline.py`. Données brutes : `docs/jet_drive/baseline.json`.
- Comparaison future : `python jet_drive_baseline.py --compare docs/jet_drive/baseline.json`.
- Voix d'exemple : `01 Principal`, `02 Bourdon`, `14 Gamba` (8'). Chacune est mesurée telle quelle (`base`) et avec la montée de pression du style classique (`classical`, `tonal_styles.voiced_speech`).
- Rendu natif d'un tuyau seul (`NativePipe`), 48 kHz, graine 3, caractère de la voix compris (chiff, dérive lente, sensibilité au vent). Note tenue 2 s, puis 0,5 s de relâchement, sans salle.
- Fichiers audio secs, WAV 48 kHz 24 bits mono : `build/listening/jet-drive-baseline/<Jeu>_<style>_<MIDI>.wav` (30 fichiers, 11 Mo, non versionnés).
- Le profil CPU par étage est dans `pipe_profile.csv`, dans le même dossier.

Méthodes :
- **Niveaux** : FFT (fenêtre de Hann) sur 1,5–1,9 s ; crête dans ±0,25 f autour de chaque harmonique. H1 en dBFS, les autres en dB relatifs à H1.
- **Attaque** : démodulation complexe à k·f, deux moyennes glissantes d'une période. Instants où l'enveloppe atteint 10, 50 et 90 % de son niveau tenu (médiane sur 1,5–1,9 s).
  - L'**avance** est t50(H1) − t50(mode suivant) : H2 pour un tuyau ouvert, H3 pour un tuyau fermé. Positive, le mode suivant arrive en premier.
  - La **crête** est le maximum de l'enveloppe sur les 300 premières ms, rapporté au niveau tenu.
- **Diapason** : estimateur de `pitch_estimator.py` sur des trames de 100 ms (pas de 50 ms), en cents par rapport à la fréquence nominale (La 440 Hz, tempérament égal). Régime établi : 1,0–1,9 s. Début : 50–200 ms.
- **CPU** :
  - (a) `organ_pipe_profile` (`VibeOrganPlugins/tests/profile_pipe.cpp`) : ns par trame native, par étage, 24 000 trames, sans caractère ;
  - (b) `NativePipe` par blocs de 256 via ctypes, meilleur de 3 essais sur 5 s, surcoût Python compris.
- **Mémoire** : tampons des deux retards (`bore`, `jet`), en `double`, taille en puissance de 2, calculée selon `PipeCompiler.cpp`.

## Synthèse

- **Diapason** : en régime établi, les 30 notes sont entre −0,18 et +0,00 cent. L'écart-type, qui comprend la dérive lente voulue (`wander_depth`), est au plus de 0,10 cent.
  - En début de note (50–200 ms) : Principal C2 à +2,4 cents (+3,6 en style classique), Gambe C2 à +0,8 cent (+2,0), Bourdon C2 à +1,2 cent (+1,1). Les autres notes restent entre −0,4 et +0,3 cent.
- **Attaque, tuyaux ouverts** : H2 n'arrive en premier que dans le médium et l'aigu.
  - Principal : +1,4 à +5,8 périodes de MIDI 60 à 84 ; −0,2 à −0,9 période en MIDI 36 et 48.
  - Gambe : +10 à +17 périodes en MIDI 72 et 84, et dès MIDI 60 en style classique ; −1,3 à −1,8 période plus bas.
- **Attaque, tuyaux fermés** : H3 n'arrive jamais en premier de façon nette (−0,5 à +0,3 période), quel que soit le style. Le Bourdon parle en 2 à 6 périodes (t50 de H1) ; les tuyaux réels en demandent 10 à 50 (Keeler).
- **Durée d'attaque (t50 de H1)** :
  - Principal : 6 à 13 périodes ;
  - Gambe : 13 à 28 périodes ;
  - Bourdon : 2 à 6 périodes, bien plus court que dans la littérature.
- **Crêtes (Principal)** : H3 dépasse son niveau tenu de +4 à +7 dB, et de +12 dB en MIDI 84 classique. H2 reste entre +1,4 et +3,8 dB, sauf en MIDI 84 classique (+9,2 dB).
- **CPU** (natif, facteur 1) : 95 à 104 ns par trame complète, dont 50 à 61 ns pour le noyau physique et 35 à 43 ns pour le rayonnement et les correcteurs.
  - Facteur 4 (MIDI 108) : 277 à 310 ns ; facteur 8 (MIDI 120) : 519 à 561 ns.
  - Via ctypes par blocs de 256 : 150 à 161 ns par échantillon.
- **Mémoire** : 0,5 à 8 Kio de retards par tuyau pour MIDI 36–84 (deux tampons de 32 à 512 doubles).

[hypothèse] Pour ces trois voix, les plus grands écarts à la littérature sont l'attaque trop courte des bourdons et l'absence d'avance de H3. Le jet-drive vise les deux.

## Niveaux des harmoniques (régime établi)

| Jeu | Style | MIDI | f (Hz) | H1 (dBFS) | H2 | H3 | H4 | H5 | H6 | H7 | H8 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| Principal 8 | base | 36 | 65.4 | -11.8 | -8.8 | -16.3 | -21.4 | -22.7 | -29.1 | -32.3 | -52.6 |
| Principal 8 | base | 48 | 130.8 | -12.6 | -8.2 | -14.1 | -20.4 | -22.6 | -28.7 | -31.9 | -36.2 |
| Principal 8 | base | 60 | 261.6 | -18.0 | -8.0 | -14.5 | -21.4 | -22.3 | -29.0 | -33.3 | -36.0 |
| Principal 8 | base | 72 | 523.3 | -21.4 | -10.1 | -15.9 | -22.2 | -25.1 | -31.7 | -34.4 | -55.4 |
| Principal 8 | base | 84 | 1046.5 | -24.2 | -9.1 | -16.4 | -22.9 | -24.7 | -33.5 | -39.5 | -58.0 |
| Principal 8 | classical | 36 | 65.4 | -11.8 | -8.8 | -16.3 | -21.4 | -22.7 | -29.0 | -32.3 | -52.6 |
| Principal 8 | classical | 48 | 130.8 | -12.6 | -8.2 | -14.1 | -20.4 | -22.6 | -28.7 | -31.9 | -36.2 |
| Principal 8 | classical | 60 | 261.6 | -18.0 | -8.0 | -14.5 | -21.4 | -22.3 | -29.0 | -33.3 | -35.9 |
| Principal 8 | classical | 72 | 523.3 | -21.4 | -10.0 | -15.9 | -22.2 | -25.1 | -31.6 | -34.4 | -55.3 |
| Principal 8 | classical | 84 | 1046.5 | -24.2 | -9.2 | -16.4 | -23.0 | -24.7 | -33.3 | -39.5 | -57.9 |
| Bourdon 8 | base | 36 | 65.4 | -13.7 | -88.1 | -14.4 | -88.7 | -28.9 | -86.7 | -41.3 | -88.2 |
| Bourdon 8 | base | 48 | 130.8 | -14.5 | -86.7 | -12.2 | -84.9 | -28.8 | -85.6 | -40.9 | -88.8 |
| Bourdon 8 | base | 60 | 261.6 | -19.4 | -83.2 | -12.6 | -87.5 | -28.5 | -87.0 | -42.3 | -85.5 |
| Bourdon 8 | base | 72 | 523.3 | -23.5 | -85.1 | -14.1 | -83.0 | -31.2 | -88.3 | -43.4 | -90.4 |
| Bourdon 8 | base | 84 | 1046.5 | -26.6 | -80.9 | -14.5 | -86.6 | -31.0 | -88.5 | -44.5 | -92.3 |
| Bourdon 8 | classical | 36 | 65.4 | -13.7 | -86.2 | -14.4 | -89.3 | -28.9 | -86.8 | -41.3 | -90.2 |
| Bourdon 8 | classical | 48 | 130.8 | -14.5 | -87.5 | -12.2 | -84.9 | -28.8 | -86.2 | -40.9 | -88.6 |
| Bourdon 8 | classical | 60 | 261.6 | -19.4 | -83.0 | -12.6 | -87.1 | -28.5 | -87.2 | -42.3 | -85.2 |
| Bourdon 8 | classical | 72 | 523.3 | -23.5 | -85.9 | -14.1 | -82.9 | -31.2 | -87.6 | -43.4 | -89.8 |
| Bourdon 8 | classical | 84 | 1046.5 | -26.6 | -81.9 | -14.4 | -85.3 | -30.9 | -89.9 | -44.6 | -93.3 |
| Gambe 8 | base | 36 | 65.4 | -18.0 | -2.7 | -4.8 | -8.9 | -16.4 | -23.3 | -53.4 | -61.0 |
| Gambe 8 | base | 48 | 130.8 | -22.3 | -2.0 | -2.7 | -6.3 | -15.3 | -22.1 | -58.4 | -67.5 |
| Gambe 8 | base | 60 | 261.6 | -25.4 | -2.1 | -3.2 | -6.7 | -15.4 | -23.2 | -61.0 | -68.0 |
| Gambe 8 | base | 72 | 523.3 | -26.2 | -3.6 | -4.5 | -8.2 | -19.9 | -27.7 | -74.2 | -83.0 |
| Gambe 8 | base | 84 | 1046.5 | -29.6 | -3.1 | -5.3 | -8.0 | -12.8 | -21.8 | -62.2 | -74.0 |
| Gambe 8 | classical | 36 | 65.4 | -18.0 | -2.7 | -4.8 | -8.9 | -16.5 | -23.2 | -53.7 | -61.1 |
| Gambe 8 | classical | 48 | 130.8 | -22.3 | -2.0 | -2.7 | -6.3 | -15.3 | -22.1 | -58.5 | -67.3 |
| Gambe 8 | classical | 60 | 261.6 | -25.4 | -2.1 | -3.2 | -6.7 | -15.4 | -23.2 | -60.2 | -68.3 |
| Gambe 8 | classical | 72 | 523.3 | -26.2 | -3.6 | -4.5 | -8.2 | -19.9 | -27.6 | -73.2 | -84.7 |
| Gambe 8 | classical | 84 | 1046.5 | -29.6 | -3.2 | -5.3 | -8.2 | -12.8 | -21.8 | -61.6 | -74.1 |

## Attaque

| Jeu | Style | MIDI | H1 t10/t50/t90 (ms) | H1 t50 (périodes) | Mode suivant | Avance (ms) | Avance (périodes) | Crête H2 (dB) | Crête H3 (dB) |
|---|---|---|---|---|---|---|---|---|---|
| Principal 8 | base | 36 | 133.4/193.3/237.2 | 12.6 | H2 | -2.8 | -0.2 | +3.4 | +6.5 |
| Principal 8 | base | 48 | 41.2/71.5/94.8 | 9.4 | H2 | -7.2 | -0.9 | +1.8 | +4.9 |
| Principal 8 | base | 60 | 14.4/27.8/37.7 | 7.3 | H2 | +5.3 | +1.4 | +1.8 | +4.1 |
| Principal 8 | base | 72 | 5.0/18.3/27.1 | 9.6 | H2 | +11.1 | +5.8 | +1.4 | +4.0 |
| Principal 8 | base | 84 | 1.9/5.6/8.2 | 5.8 | H2 | +2.9 | +3.1 | +3.8 | +6.5 |
| Principal 8 | classical | 36 | 134.4/194.1/238.0 | 12.7 | H2 | -1.6 | -0.1 | +3.4 | +6.5 |
| Principal 8 | classical | 48 | 34.6/63.0/86.3 | 8.2 | H2 | -6.6 | -0.9 | +1.7 | +4.8 |
| Principal 8 | classical | 60 | 11.4/22.2/32.9 | 5.8 | H2 | +10.5 | +2.7 | +2.2 | +4.6 |
| Principal 8 | classical | 72 | 4.0/13.9/22.5 | 7.3 | H2 | +9.7 | +5.1 | +2.6 | +3.9 |
| Principal 8 | classical | 84 | 1.6/3.6/5.3 | 3.7 | H2 | +1.3 | +1.4 | +9.2 | +11.8 |
| Bourdon 8 | base | 36 | 62.0/86.2/107.9 | 5.6 | H3 | -7.4 | -0.5 | +0.9 | +1.8 |
| Bourdon 8 | base | 48 | 14.2/23.6/32.3 | 3.1 | H3 | -2.5 | -0.3 | +0.7 | +1.5 |
| Bourdon 8 | base | 60 | 5.5/9.9/13.8 | 2.6 | H3 | -0.1 | -0.0 | +0.5 | +1.5 |
| Bourdon 8 | base | 72 | 2.9/5.0/7.0 | 2.6 | H3 | -0.6 | -0.3 | +0.5 | +1.4 |
| Bourdon 8 | base | 84 | 1.5/2.5/3.5 | 2.6 | H3 | +0.2 | +0.3 | +1.0 | +2.9 |
| Bourdon 8 | classical | 36 | 34.8/51.9/65.0 | 3.4 | H3 | -5.8 | -0.4 | +1.6 | +2.9 |
| Bourdon 8 | classical | 48 | 9.8/16.8/22.2 | 2.2 | H3 | -1.6 | -0.2 | +1.8 | +3.7 |
| Bourdon 8 | classical | 60 | 4.2/7.4/10.0 | 1.9 | H3 | -0.5 | -0.1 | +1.9 | +3.8 |
| Bourdon 8 | classical | 72 | 1.7/3.3/4.6 | 1.7 | H3 | -0.2 | -0.1 | +1.8 | +3.8 |
| Bourdon 8 | classical | 84 | 1.0/1.7/2.2 | 1.8 | H3 | -0.0 | -0.0 | +2.7 | +5.7 |
| Gambe 8 | base | 36 | 265.6/420.4/531.4 | 27.5 | H2 | -19.8 | -1.3 | -18.7 | -17.4 |
| Gambe 8 | base | 48 | 66.5/142.0/199.0 | 18.6 | H2 | -12.9 | -1.7 | +1.9 | +3.4 |
| Gambe 8 | base | 60 | 34.6/69.6/98.3 | 18.2 | H2 | -6.9 | -1.8 | +1.4 | +3.4 |
| Gambe 8 | base | 72 | 4.2/40.1/55.9 | 21.0 | H2 | +32.4 | +17.0 | +1.1 | +3.3 |
| Gambe 8 | base | 84 | 1.6/12.2/21.0 | 12.8 | H2 | +9.5 | +10.0 | +2.3 | +7.1 |
| Gambe 8 | classical | 36 | 251.9/406.8/517.9 | 26.6 | H2 | -17.4 | -1.1 | -13.2 | -11.7 |
| Gambe 8 | classical | 48 | 42.0/122.1/179.1 | 16.0 | H2 | -11.1 | -1.5 | +1.9 | +3.5 |
| Gambe 8 | classical | 60 | 13.7/52.7/81.6 | 13.8 | H2 | +37.6 | +9.8 | +1.4 | +3.4 |
| Gambe 8 | classical | 72 | 3.0/24.4/40.0 | 12.8 | H2 | +20.2 | +10.6 | +1.1 | +3.3 |
| Gambe 8 | classical | 84 | 1.4/8.4/14.5 | 8.8 | H2 | +6.2 | +6.5 | +7.9 | +12.0 |

Notes :
- Pour la Gambe MIDI 36, les crêtes négatives (−19 et −13 dB) viennent de la fenêtre de 300 ms, plus courte que l'attaque (t50 de H1 ≈ 420 ms).
- Le niveau tenu de H2 du Bourdon est à −81 à −93 dB : la colonne « crête H2 » n'a pas de sens pour lui.

## Diapason, CPU (ctypes) et mémoire

| Jeu | Style | MIDI | Diapason tenu (cents) | Écart-type (cents) | Étendue (cents) | 50–200 ms (cents) | ns/éch. (ctypes, blocs 256) | Suréch. | Tampon (éch.) | Retards (Kio) |
|---|---|---|---|---|---|---|---|---|---|---|
| Principal 8 | base | 36 | -0.01 | 0.03 | 0.11 | +2.35 | 157 | 1 | 512 | 8 |
| Principal 8 | base | 48 | -0.01 | 0.03 | 0.10 | +0.16 | 161 | 1 | 256 | 4 |
| Principal 8 | base | 60 | -0.07 | 0.03 | 0.11 | -0.18 | 158 | 1 | 128 | 2 |
| Principal 8 | base | 72 | -0.10 | 0.03 | 0.11 | -0.19 | 153 | 1 | 64 | 1 |
| Principal 8 | base | 84 | -0.05 | 0.03 | 0.10 | -0.14 | 157 | 1 | 64 | 1 |
| Principal 8 | classical | 36 | -0.01 | 0.03 | 0.14 | +3.55 | 159 | 1 | 512 | 8 |
| Principal 8 | classical | 48 | -0.01 | 0.02 | 0.07 | -0.10 | 158 | 1 | 256 | 4 |
| Principal 8 | classical | 60 | -0.07 | 0.02 | 0.09 | -0.14 | 159 | 1 | 128 | 2 |
| Principal 8 | classical | 72 | -0.09 | 0.02 | 0.09 | -0.19 | 154 | 1 | 64 | 1 |
| Principal 8 | classical | 84 | -0.03 | 0.03 | 0.08 | -0.14 | 161 | 1 | 64 | 1 |
| Bourdon 8 | base | 36 | -0.02 | 0.06 | 0.18 | +1.24 | 155 | 1 | 256 | 4 |
| Bourdon 8 | base | 48 | -0.06 | 0.07 | 0.21 | -0.25 | 151 | 1 | 128 | 2 |
| Bourdon 8 | base | 60 | -0.02 | 0.10 | 0.30 | -0.32 | 155 | 1 | 64 | 1 |
| Bourdon 8 | base | 72 | -0.07 | 0.09 | 0.33 | -0.40 | 152 | 1 | 32 | 0 |
| Bourdon 8 | base | 84 | -0.04 | 0.08 | 0.29 | -0.37 | 156 | 1 | 32 | 0 |
| Bourdon 8 | classical | 36 | -0.03 | 0.07 | 0.23 | +1.06 | 153 | 1 | 256 | 4 |
| Bourdon 8 | classical | 48 | -0.06 | 0.06 | 0.19 | -0.30 | 152 | 1 | 128 | 2 |
| Bourdon 8 | classical | 60 | -0.02 | 0.08 | 0.27 | -0.33 | 150 | 1 | 64 | 1 |
| Bourdon 8 | classical | 72 | -0.06 | 0.10 | 0.29 | -0.34 | 155 | 1 | 32 | 0 |
| Bourdon 8 | classical | 84 | +0.00 | 0.10 | 0.34 | -0.33 | 150 | 1 | 32 | 0 |
| Gambe 8 | base | 36 | -0.18 | 0.05 | 0.17 | +0.81 | 153 | 1 | 512 | 8 |
| Gambe 8 | base | 48 | -0.01 | 0.05 | 0.17 | +0.07 | 154 | 1 | 256 | 4 |
| Gambe 8 | base | 60 | -0.01 | 0.05 | 0.17 | -0.06 | 157 | 1 | 128 | 2 |
| Gambe 8 | base | 72 | -0.05 | 0.06 | 0.18 | -0.20 | 152 | 1 | 64 | 1 |
| Gambe 8 | base | 84 | -0.03 | 0.06 | 0.20 | -0.20 | 156 | 1 | 64 | 1 |
| Gambe 8 | classical | 36 | -0.18 | 0.05 | 0.16 | +1.97 | 151 | 1 | 512 | 8 |
| Gambe 8 | classical | 48 | -0.01 | 0.05 | 0.17 | +0.06 | 155 | 1 | 256 | 4 |
| Gambe 8 | classical | 60 | -0.01 | 0.06 | 0.17 | -0.06 | 152 | 1 | 128 | 2 |
| Gambe 8 | classical | 72 | -0.05 | 0.05 | 0.17 | -0.21 | 152 | 1 | 64 | 1 |
| Gambe 8 | classical | 84 | -0.02 | 0.05 | 0.15 | -0.20 | 158 | 1 | 64 | 1 |

## Profil CPU natif par étage (`organ_pipe_profile`)

| Jeu | MIDI | Facteur | Trame complète (ns) | Noyau physique (ns) | Décimation (ns) | Rayonnement + correcteurs (ns) | Retard seul (ns) |
|---|---|---|---|---|---|---|---|
| Principal | 36 | 1 | 99 | 53 | 3 | 36 | 7 |
| Principal | 60 | 1 | 104 | 57 | 3 | 37 | 9 |
| Principal | 84 | 1 | 102 | 61 | 3 | 37 | 7 |
| Principal | 108 | 4 | 310 | 220 | 48 | 27 | 23 |
| Principal | 120 | 8 | 561 | 457 | 109 | 14 | 58 |
| Bourdon | 36 | 1 | 95 | 50 | 3 | 35 | 7 |
| Bourdon | 60 | 1 | 103 | 51 | 8 | 43 | 7 |
| Bourdon | 84 | 1 | 97 | 54 | 3 | 37 | 7 |
| Bourdon | 108 | 4 | 277 | 211 | 48 | 20 | 23 |
| Bourdon | 120 | 8 | 519 | 449 | 100 | 6 | 47 |
| Gambe | 36 | 1 | 96 | 50 | 3 | 38 | 7 |
| Gambe | 60 | 1 | 97 | 52 | 3 | 36 | 7 |
| Gambe | 84 | 1 | 100 | 56 | 3 | 38 | 11 |
| Gambe | 108 | 4 | 292 | 206 | 64 | 25 | 24 |
| Gambe | 120 | 8 | 553 | 431 | 100 | 11 | 47 |

Les étages « décimation », « rayonnement » et « retard seul » sont mesurés isolément, avec du bruit en entrée. Leur somme ne donne pas exactement la trame complète.
