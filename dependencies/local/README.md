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
