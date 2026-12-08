# Local binary dependencies (Windows)

This folder is not versioned except for this file. Place the following files here; the VPO and
Studio CMake projects find them automatically. Pass `-DVIBEORGAN_LOCAL_DEPS=<folder>` to CMake to
use another folder.

| File | Used by |
| --- | --- |
| `portaudio.lib` (import library, with `portaudio.def`/`.exp` if generated) | VPO (`VPO_PORTAUDIO_LIBRARY`), Studio (`STUDIO_PORTAUDIO`) |
| `libportaudio64bit.dll` | copied beside VPO and Studio; installed by the VPO and Studio installers |
| `tcl86t.dll`, `tk86t.dll`, `zlib1.dll`, `vcruntime140.dll` | copied beside `vibeorgan_studio.exe` |
| `lib/` (`tcl8`, `tcl8.6`, `tk8.6` script folders) | copied to `build/studio/lib` |

The Tcl/Tk files come from a Python 3 installation: `tcl86t.dll`, `tk86t.dll` and `zlib1.dll`
from `<python>/DLLs`, `vcruntime140.dll` from `<python>`, and `lib/` from the `tcl8`, `tcl8.6`
and `tk8.6` folders of `<python>/tcl`. Studio still links the Tcl/Tk import libraries given to CMake with
`-DSTUDIO_TCL=<python>/tcl/tcl86t.lib -DSTUDIO_TK=<python>/tcl/tk86t.lib`.

## PortAudio with ASIO

The current `libportaudio64bit.dll` is built from PortAudio master (commit `4587471`, 2026-12-03)
with ASIO, WASAPI, WDM-KS, DirectSound and MME, and with the static MSVC runtime. The previous
non-ASIO files are kept in `portaudio-no-asio/`. To rebuild, from a Visual Studio x64 prompt:

```bat
git clone https://github.com/PortAudio/portaudio.git build\portaudio-asio\src
cmake -S build\portaudio-asio\src -B build\portaudio-asio\out -G Ninja -DCMAKE_BUILD_TYPE=Release ^
  -DPA_USE_ASIO=ON -DPA_BUILD_SHARED_LIBS=ON -DPA_DLL_LINK_WITH_STATIC_RUNTIME=ON
cmake --build build\portaudio-asio\out
copy build\portaudio-asio\out\portaudio.dll dependencies\local\libportaudio64bit.dll
copy build\portaudio-asio\out\portaudio.def dependencies\local\portaudio.def
lib /machine:x64 /def:dependencies\local\portaudio.def /name:libportaudio64bit.dll ^
  /out:dependencies\local\portaudio.lib
```

CMake downloads the Steinberg ASIO SDK 2.3.4 itself. The SDK is dual-licensed: GPLv3, or the
Steinberg ASIO license, which requires a signed agreement before publishing. Choose one before
redistributing the DLL (installers).
