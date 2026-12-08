#pragma once
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
#include <xmmintrin.h>
#endif
namespace organ {
// Preserve host floating-point flags; only affect this rendering scope.
class ScopedDenormals {
#if defined(__SSE2__) || defined(_M_X64) || (defined(_M_IX86_FP) && _M_IX86_FP >= 2)
    unsigned old = _mm_getcsr();

public:
    ScopedDenormals() noexcept {
        _mm_setcsr(old | 0x8040u);
    }
    ~ScopedDenormals() {
        _mm_setcsr(old);
    }
#else
public:
    ScopedDenormals() noexcept = default;
#endif
    ScopedDenormals(const ScopedDenormals &) = delete;
    ScopedDenormals &operator=(const ScopedDenormals &) = delete;
};
}
