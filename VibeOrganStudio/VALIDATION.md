# Native Studio validation — full-bank tuning and audio output

Linux x86-64, GCC, CMake Release, Tcl/Tk 8.6, PortAudio v19. The original shared DSP, Python application and factory example banks are unchanged.

## Full-bank tuning

The CLI independently processed all 128 rows of four factory voices at A440 with the bank footage multiplier. Every accepted row passed six measurements (two noise seeds, three sustained windows per seed). The worst absolute error is shown below. Measurements use the native pipe at nominal pressure, not a resampled organ or a room recording.

| Voice | Verified | Failed | Excluded | Worst error (cents) |
| --- | ---: | ---: | ---: | ---: |
| Principal | 112 | 0 | 16 | 0.5643 |
| Bourdon | 112 | 0 | 16 | 0.2478 |
| Trumpet | 112 | 0 | 16 | 0.6078 |
| Piccolo | 113 | 0 | 15 | 0.7901 |

449 eligible rows verified, 63 frequency-excluded rows, no failures across these four banks. Excluded rows are below 20 Hz or at/above 21.6 kHz. Per-note reports are in `validation/`. The calibrated output banks were written to temporary files for tests, not substituted for the factory examples. This is not a new exhaustive audit of every factory bank.

`studio_calibration` additionally detunes a Flue and a Reed at MIDI 69, checks actual recovery to within one cent using a third seed, checks that only the tuning offset changed, verifies exclusion and tests cancellation without mutating the source bank.

## Audio output and desktop

- `studio_audio_test` successfully enumerated and explicitly selected the ALSA null stereo sink, opened 128-, 1024- and automatic-frame streams, rejected an invalid size and rendered an organ with a 512-frame request. This is a virtual sink, not physical hardware.
- The GUI smoke test at 800 x 600 passed all four workspaces, audio device selection with a 512-frame request, preview playback, bank cancellation, complete bank tuning and review/apply.
- Full native CTest suite: 11/11 passed, including the new calibration regression. See `validation/ctest-final.log`.
- Reproduce the extended GUI test on Linux from the project root using an installed ALSA/PortAudio runtime:

```sh
ALSA_CONFIG_PATH="$PWD/VibeOrganStudio/validation/alsa-null.conf" \
VIBEORGAN_STUDIO_TEST_AUDIO=1 VIBEORGAN_STUDIO_TEST_CALIBRATION=1 \
xvfb-run -a -s '-screen 0 800x600x24' ./build-studio/vibeorgan_studio ./examples --smoke
```

The JACK warning in the logs indicates no JACK server; the tested ALSA null sink opened successfully. No Windows, macOS, ASIO or physical hardware validation was performed. Actual device latency and achievable buffer sizes depend on the audio driver. Optional Python fast/reference and extremes-only tuning modes remain unported; full individual calibration is available. Settings are session-local.
