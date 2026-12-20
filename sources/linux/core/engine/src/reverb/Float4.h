#pragma once
// Four single-precision lanes: SSE on x86-64, plain loops elsewhere. Both give
// the same results. Compilers do not vectorise the recursions of the delay
// network by themselves (their states and coefficients share one structure).
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
namespace organ::reverb {
struct Float4 {
    __m128 v;
    static Float4 load(const float *p) noexcept { return {_mm_loadu_ps(p)}; }
    static Float4 all(float x) noexcept { return {_mm_set1_ps(x)}; }
    void store(float *p) const noexcept { _mm_storeu_ps(p, v); }
    friend Float4 operator+(Float4 a, Float4 b) noexcept { return {_mm_add_ps(a.v, b.v)}; }
    friend Float4 operator-(Float4 a, Float4 b) noexcept { return {_mm_sub_ps(a.v, b.v)}; }
    friend Float4 operator*(Float4 a, Float4 b) noexcept { return {_mm_mul_ps(a.v, b.v)}; }
};
} // namespace organ::reverb
#else
namespace organ::reverb {
struct Float4 {
    float v[4];
    static Float4 load(const float *p) noexcept { return {{p[0], p[1], p[2], p[3]}}; }
    static Float4 all(float x) noexcept { return {{x, x, x, x}}; }
    void store(float *p) const noexcept {
        for (int i = 0; i < 4; ++i)
            p[i] = v[i];
    }
    friend Float4 operator+(Float4 a, const Float4 &b) noexcept {
        for (int i = 0; i < 4; ++i)
            a.v[i] += b.v[i];
        return a;
    }
    friend Float4 operator-(Float4 a, const Float4 &b) noexcept {
        for (int i = 0; i < 4; ++i)
            a.v[i] -= b.v[i];
        return a;
    }
    friend Float4 operator*(Float4 a, const Float4 &b) noexcept {
        for (int i = 0; i < 4; ++i)
            a.v[i] *= b.v[i];
        return a;
    }
};
} // namespace organ::reverb
#endif
