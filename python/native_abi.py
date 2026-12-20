"""ctypes bindings to the shared C++ DSP. CDLL releases the GIL during rendering."""
import ctypes as C
import os
from pathlib import Path

P = C.c_void_p
I = C.c_int
D = C.c_double
S = C.c_char_p
U = C.c_uint
FP = C.POINTER(C.c_float)
DP = C.POINTER(D)


class MixVoice(C.Structure):
    _fields_ = [('pipe',P),('gate',I),('zone',I),('frames',I),('releaseLeft',I),
                ('fromGain',D),('toGain',D),('angle',D)]


def requested():
    return os.environ.get('VIBEORGAN_NATIVE', '1') != '0'


def _load():
    root = Path(__file__).resolve().parent.parent
    custom = os.environ.get('VIBEORGAN_NATIVE_LIBRARY')
    names = ('vibeorgan_native.dll', 'libvibeorgan_native.so', 'libvibeorgan_native.dylib')
    folders = [root / 'python', root / 'build' / 'core', root / 'build' / 'core' / 'Release', root / 'build-core', root / 'build-core' / 'Release']
    paths = [Path(custom)] if custom else [d / name for d in folders for name in names]
    path = next((p for p in paths if p.is_file()), None)
    if path is None:
        raise RuntimeError('Native DSP library not found; build vibeorgan_native or set VIBEORGAN_NATIVE_LIBRARY')
    lib = C.CDLL(str(path))
    lib.vo_abi_version.restype = I
    if lib.vo_abi_version() != 5:
        raise RuntimeError('Unsupported native DSP ABI; rebuild vibeorgan_native (ABI 5)')
    signatures = {
        'abi_version': (I, []), 'error': (S, []), 'open': (P, [S,I,I]), 'close': (None,[P]),
        'divisions': (I,[P]), 'division_name': (S,[P,I]), 'active': (I,[P]), 'latency': (I,[P]),
        'note': (None,[P,I,I,I]), 'all_off': (None,[P]), 'reset': (None,[P]), 'stop': (None,[P,I,I]),
        'coupler': (None,[P,I,I,I]), 'trem': (None,[P,I,D,D]), 'tuning': (I,[P,D,I]),
        'wet': (None,[P,D]), 'gain': (None,[P,D]), 'width': (None,[P,D]), 'bypass': (None,[P,I]),
        'pressure': (D,[P,I]), 'render': (I,[P,FP,FP,I]),
        'late_network': (I,[P,I]), 'late_default': (I,[P]), 'balance': (None,[P,D,D,D]),
        'zones': (I,[P]), 'zone_name': (S,[P,I]), 'monitor_wet': (None,[P,D]),
        'monitor_render': (I,[P,DP,DP,I,I]), 'pipe_open': (P,[S,DP,I,D,U]),
        'pipe_open_character': (P,[S,DP,I,D,U,DP,I]),
        'pipe_close': (None,[P]), 'pipe_reset': (None,[P,U]), 'pipe_render': (I,[P,DP,DP,I,I]),
        'pipe_release_samples': (I,[P]), 'pipe_mix': (I,[C.POINTER(MixVoice),I,DP,I,I]),
        'pipe_render_probe': (I,[P,DP,DP,DP,I,I]), 'pipe_jet_coefficients': (I,[P,DP,I])}
    for name, (restype, argtypes) in signatures.items():
        f = getattr(lib, 'vo_' + name)
        f.restype = restype
        f.argtypes = argtypes
    return lib


_lib = None


def library():
    global _lib
    if _lib is None:
        _lib = _load()
    return _lib


def _error(lib):
    return RuntimeError((lib.vo_error() or b'Native DSP error').decode('utf-8', 'replace'))


class NativeHandle:
    """Own exactly one native resource; close is safe to call more than once."""

    close_function = None

    def close(self):
        handle = getattr(self, 'handle', None)
        if handle:
            getattr(self.lib, self.close_function)(handle)
            self.handle = None

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def __del__(self):
        self.close()
