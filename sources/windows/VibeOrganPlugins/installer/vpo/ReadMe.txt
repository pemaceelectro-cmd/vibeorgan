VibeOrgan VPO - Windows x64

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
    C:\Program Files\VibeOrgan VPO\VibeOrganVPOApp.exe
  Installation for the current user:
    %LOCALAPPDATA%\Programs\VibeOrgan VPO\VibeOrganVPOApp.exe

Start VibeOrgan VPO from the Start menu. Keep libportaudio64bit.dll next
to the executable. VibeOrganVPO.exe is the command-line tool
(VibeOrganVPO.exe --help). The last session (organ, audio and MIDI
settings, combinations) is saved to
%LOCALAPPDATA%\VibeOrgan\VPO\last.vpo.json.

Example organs: the Organs folder next to the executable holds 10 organs
(.organ.json) and, in compositions, 8 composition templates. In the
Console tab, Load organ... opens in this folder. The Start menu also has
a shortcut to it.

Audio drivers: MME, DirectSound, WASAPI, WDM-KS and ASIO. To use an ASIO
driver, choose ASIO in Audio Settings, select the device, click Apply
audio, then ASIO panel to open the driver's own settings (buffer size,
outputs). Tested with ASIO4ALL v2 only.

Large registrations (tutti) can exceed real time on a 4-core laptop
processor. See README.md.

Uninstall: Windows Settings > Apps > VibeOrgan VPO.

Third-party licenses are in the licenses folder.

License: libportaudio64bit.dll includes the Steinberg ASIO SDK, used under
the GNU General Public License version 3 (licenses\GPL-3.0.txt and
licenses\ASIO_SDK.txt). This distribution of VibeOrgan VPO is therefore
covered by the GPLv3. The complete corresponding source code is available
at https://github.com/pemaceelectro-cmd/vibeorgan (PortAudio master
4587471 built with ASIO SDK 2.3.4; see dependencies/local/README.md).
ASIO is a trademark of Steinberg Media Technologies GmbH.
