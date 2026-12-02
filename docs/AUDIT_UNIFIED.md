# Unified native targets audit

Basis: Organ_Suite_Native_UI.zip. The direct CLAP wrapper and generated build tree were removed. The Python and C++ source trees and examples are retained. The official iPlug2 CMake reference (https://iplug2.github.io/docs/md_cmake.html) documents CLAP/VST3/APP, LINK and IGRAPHICS.

## Changes
- All formats link one static DSP library; missing format targets produce a configuration error.
- Windows resource fallback applies to all three targets, with UTF-8 C++ source compilation on MSVC. macOS CLAP plist template handled when present.
- Fixed OrganPanel's anonymous-namespace mismatch with the global friend declaration (private members were inaccessible / ambiguous).
- Removed overlapping header text, reduced stop knob diameter to fit rows, separated configuration pages from the decorative console, widened routing/coupler cards, improved footer spacing and UTF-8 truncation. Drawing attempts a non-blocking lock rather than waiting on audio; contention still possible.
- DSP algorithms and Python formats unchanged.

## Verified
- CMake Release core library and test executable built; CTest 1/1 passed using Le Havre bank.
- Python compileall passed; preview start tests 6/6 passed.
- SDK access attempted with git ls-remote; failed DNS resolution. No native wrapper build or visual/DAW test.

## Remaining risks
- Host automation for stops/couplers/tremulant was present in the direct CLAP adapter but is not exposed by the unified adapter (only wet and gain exposed). Custom state compatibility with old direct CLAP is not provided.
- Audio try-lock can skip blocks and cause a note panic during UI edits/drawing. Full real-time safe command queue and UI snapshots are future work.
- Bank sample rate fixed; no native .organ.json parser. Decorative keyboards not playable.
- SDK resource handling, host state and interface need testing on actual targets. Historical reports describe previous versions, not new validation.
