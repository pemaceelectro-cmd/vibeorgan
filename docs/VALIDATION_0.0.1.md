# VibeOrgan 0.0.1 — historical validation (before native coefficient port)

For the latest native C++ validation, see `NATIVE_COEFFICIENT_PORT.md`. The Python subprocess described below has since been removed.

- Python syntax compilation: passed.
- MIDI preview regression: 6/6 passed.
- All ten existing `.organ.json` example documents loaded by the Python model.
- C++17 core and document-loading executable compiled under Linux. CTest core regression passed using the actual Le Havre JSON, including synthesis, couplers, tremulant and release.
- Native document compiler/loader checked at 48 kHz on all ten organ examples and 44.1 kHz on Le Havre (see log below).
- MSVC static runtime policy preserved. Windows linker, iPlug2 wrappers, GUI and process creation were not tested in this environment.
- The compiler runs outside the audio callback, synchronously when opening a file. The native application still requires Python to prepare coefficients; no full C++ port of preparation has been made. The DAW state stores compiled coefficients and currently needs reopening the instrument if its rate differs from the host.
- Document schema identifiers and schema version were intentionally retained, so older `.organ.json` files remain readable. Historical audit files retain their original terminology.

## Document test log
```
216 pipes exported
1056 pipes exported
522 pipes exported
1232 pipes exported
944 pipes exported
1840 pipes exported
2714 pipes exported
2087 pipes exported
1680 pipes exported
1172 pipes exported
01 Harlton - Bishop and Starr 1869: 4 stops at 48000 Hz
02 Le Havre - Sacre Coeur: 18 stops at 48000 Hz
03 Moulins - Notre Dame choir: 10 stops at 48000 Hz
04 Porto Vecchio - Saint Jean Baptiste: 19 stops at 48000 Hz
05 Lyon - Sacre Coeur: 15 stops at 48000 Hz
06 Paris - Notre Dame choir: 30 stops at 48000 Hz
07 Sezanne - Saint Denis: 36 stops at 48000 Hz
08 Chester - St Werburgh: 35 stops at 48000 Hz
09 Lyon - Ahrend classical choir: 28 stops at 48000 Hz
10 Caen - Abbaye aux Dames romantic: 20 stops at 48000 Hz
1056 pipes exported
02 Le Havre - Sacre Coeur: 18 stops at 44100 Hz

```
