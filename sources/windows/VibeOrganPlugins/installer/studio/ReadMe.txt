VibeOrgan Studio C++ - Windows x64

US patent
  The late reverberation of VibeOrgan is a scattering delay network
  (SDN), patented in the United States (US 8,908,875 B2, until about
  2032 according to Google Patents). In the United States, using,
  distributing or building on VibeOrgan may require a licence from the
  patent holders. Whether VibeOrgan falls under the claims has not been
  assessed by a patent attorney. Details:
  https://github.com/pemaceelectro-cmd/vibeorgan/blob/main/docs/SDN_IMPLEMENTATION.md#us-patent-on-the-sdn
  Other patents:
  https://github.com/pemaceelectro-cmd/vibeorgan/blob/main/PATENTS.md

Installed location
  Installation for all users:
    C:\Program Files\VibeOrgan Studio\vibeorgan_studio.exe
  Installation for the current user:
    %LOCALAPPDATA%\Programs\VibeOrgan Studio\vibeorgan_studio.exe

Start VibeOrgan Studio from the Start menu. The DLL and Tcl files,
VibeOrgan.ico and the lib and factory-voices folders must stay beside
the executable. Audio preferences are saved in
%APPDATA%\VibeOrgan\Studio.

Examples: the examples folder, beside the executable, contains
  organs   10 example organs (.organ.json) and, in compositions,
           8 composition templates
  voices   31 example pipes (.voice.organ)
  stops    44 example stops (.stop.json)
  tonal    classical and romantic style variants: for each,
           31 pipes (voice_banks) and 44 stops (stop_library)
  presets  13 reverb presets (presets\reverb)
Studio's open dialogs start in organs, voices, stops and
presets\reverb. The Start menu also has a shortcut to the
examples folder.

Audio drivers: MME, DirectSound, WASAPI, WDM-KS and ASIO (tested with
ASIO4ALL v2 only). Installed ASIO drivers are loaded when the device list
is built, which can take a few seconds at start-up.

Uninstall: Windows Settings > Apps > VibeOrgan Studio.

Python is not required. The licenses of the third-party components
are in the licenses folder.

License: VibeOrgan is licensed under the GNU General Public License
version 3 (licenses\GPL-3.0.txt). libportaudio64bit.dll includes the
Steinberg ASIO SDK, used under the GPLv3 (licenses\ASIO_SDK.txt). The
complete corresponding source code is available at
https://github.com/pemaceelectro-cmd/vibeorgan (PortAudio master 4587471
built with ASIO SDK 2.3.4; see dependencies/local/README.md).
ASIO is a trademark of Steinberg Media Technologies GmbH.
