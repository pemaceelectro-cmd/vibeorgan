# Acoustic validation

New `python/acoustic_validation.py` compares two isolated-note WAV recordings, or one reference WAV against the native rendering of a selected voice bank/MIDI note. It measures independently estimated F0, relative harmonics, centroid, nonharmonic residual, spectral peaks, RMS, attack, release, pitch/amplitude fluctuations. Optional plot requires matplotlib. Specify annotated note boundaries; a null release result means the threshold was not reached. Recording level, room, microphone and formants are not isolated by the tool. Spectral peaks are not direct resonator formant measurements. Residual energy includes leakage/modulation, not solely noise. A synthetic 440 Hz sanity check gave 440.000000017 Hz; this validates the tool on a sine, not the physical model's realism.

Example:

```
python python/acoustic_validation.py reference.wav --voice "examples/voices/01 Principal.voice.organ" --midi 60 --reference-onset 0.1 --reference-off 2.1 --output metrics.json --plot harmonics.png
```

Reference candidates discovered during research:

- Pipe Organ Map, Bureå: https://pipeorganmap.com/learn/media/organ-mechanics/audio/burea-three-pipe-voices.mp3 (Principal, Gedakt, Trumpet; CC BY-SA 2.5 Sweden as credited by source). Combined level-matched excerpt; not a calibrated release/level reference.
- Ilmenau organ isolated-note recordings: https://doi.org/10.5281/zenodo.19497225 (Principal, Doppelflöte, Scharff; CC BY-NC-SA 4.0).
- Heers organ recordings: https://doi.org/10.5281/zenodo.22707773 (including Bourdon, Flûte, Gambe, Montre, Prestant, Salicional, Trompette; CC BY-NC-SA 4.0).

Confirm exact license and recording conditions for each file before use; noncommercial licenses require separate permission for uses outside those terms. No audio from these sources is bundled. Downloads from the execution container failed, so no reference waveform was measured and no synthetic-vs-real numerical result is claimed. No voicing bank or historical organ composition was altered based on these sources. Further work: obtain properly licensed isolated reference notes, run comparisons across compass, distinguish room/recording effects and conduct listening tests before retuning or revoicing. Vox humana, reeds and mutations especially need documented data.
