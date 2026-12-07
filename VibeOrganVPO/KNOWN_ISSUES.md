# Known issues and limitations

- `VibeOrganVPOApp` provides six graphical tabs on Windows. Advanced mappings, registration memory, crescendo, room and zone settings use validated JSON editors.
- The graphical application has been checked with the mouse at 800 x 600 and 1280 x 800. Physical multitouch and moving between monitors with different DPI settings remain unverified. Touch input uses Win32 pointer messages.
- Without a configured crescendo, the Console tab installs a 12-level default derived from stop names and rank pitches. The session then stores it as the organ's crescendo.
- Long stop names are wrapped on two lines and truncated with an ellipsis when they still do not fit, mainly at 720 x 480.
- The organ document has no persistent stop IDs. VPO derives IDs from division, stop name and the occurrence among identical names. Renaming a stop or reordering indistinguishable duplicates can change its ID.
- The organ document has no keyboard-role, expression, piston or crescendo layout. VPO recognizes the conventional `pedal` and `swell` division IDs by default. Applications can supply explicit pedalboard and expression mappings and crescendo steps through `ConsoleOptions`.
- VPO restores registrations from the last session or a registration file. Choosing a different organ starts a fresh organ-specific registration unless one is imported.
- Standalone voice and stop imports are pending. The initial entry point accepts complete organ documents.
- Build verification covers Windows x64 with MSVC and Ninja. Linux and macOS binaries remain untested. The desktop and physical MIDI backends currently use Windows APIs.
- Some localized MSVC/Ninja build trees can miss compiler-reported header dependencies. Start a fresh build tree when validating existing binaries after shared engine changes. The engine sources now depend explicitly on the private state header.
- Dependency notices are staged by CMake. The checked-out VibeOrgan project has no repository-wide license file specifying redistribution rights for its source and assets. See the [distribution notes](README.md#third-party-licenses-and-distribution).
- Live MIDI input uses WinMM on Windows. The simulated backend is platform-independent. Device recovery follows topology changes visible to WinMM. Drivers without an interface path use manufacturer, product, display name and occurrence, so indistinguishable ports can change identity when their enumeration order changes.
- WinMM hot-plug behavior has yet to be verified with physical hardware. Persisted MIDI feedback supports declarative binary and variable-byte frames. Application-supplied feedback callbacks are session-local code.
- MIDI output and echo suppression have been exercised with simulated ports. Hardware protocols and device-specific display or motor behavior still require validation.
- Device, driver and output format changes use a new stream. Organ changes use the bridge's live exchange and replace the active console and its in-memory MIDI assignments.
- Expression uses smoothed division attenuation in the existing acoustic zones. Enclosure geometry and frequency-dependent shutter transmission remain unmodelled.
- The shared organ document stores direct unison couplers. The VPO octave controls are session settings. Inter-division cycles are reported through the console API and all routes act directly on physically held keys.
