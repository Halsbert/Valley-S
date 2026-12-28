#pragma once

#include <algorithm>
#include <cmath>

#if defined (__SSE2__) || defined (_M_X64) || (defined (_M_IX86_FP) && _M_IX86_FP >= 2)
 #include <emmintrin.h>
 #define VALLEY_ORIGIN_SSE 1
#endif

/*
    Cuatro números a la vez: SSE2 en PC (lo tienen todos los de 64 bits) y, donde no haya, uno a uno con las mismas cuentas.
*/
namespace valley::origin2
{
   #if VALLEY_ORIGIN_SSE
    struct f4
    {
        __m128 v;
        f4() = default;
        f4 (__m128 x)  : v (x) {}
        f4 (float x)   : v (_mm_set1_ps (x)) {}
        f4 (float a, float b, float c, float d)  : v (_mm_setr_ps (a, b, c, d)) {}
        static f4 load (const float* p)     { return _mm_loadu_ps (p); }
        void store (float* p) const         { _mm_storeu_ps (p, v); }
    };
    inline f4 operator+ (f4 a, f4 b)        { return _mm_add_ps (a.v, b.v); }
    inline f4 operator- (f4 a, f4 b)        { return _mm_sub_ps (a.v, b.v); }
    inline f4 operator* (f4 a, f4 b)        { return _mm_mul_ps (a.v, b.v); }
    inline f4 operator/ (f4 a, f4 b)        { return _mm_div_ps (a.v, b.v); }
    inline f4 min (f4 a, f4 b)              { return _mm_min_ps (a.v, b.v); }
    inline f4 max (f4 a, f4 b)              { return _mm_max_ps (a.v, b.v); }
    inline f4 sqrt (f4 a)                   { return _mm_sqrt_ps (a.v); }
    inline void turn4 (f4& a, f4& b, f4& c, f4& d)      { _MM_TRANSPOSE4_PS (a.v, b.v, c.v, d.v); }
   #else
    struct f4
    {
        float v[4];
        f4() = default;
        f4 (float x)   : v { x, x, x, x } {}
        f4 (float a, float b, float c, float d)  : v { a, b, c, d } {}
        static f4 load (const float* p)     { return { p[0], p[1], p[2], p[3] }; }
        void store (float* p) const         { for (int i = 0; i < 4; ++i) p[i] = v[i]; }
    };
    template <typename Fn> f4 each (Fn&& f)   { return { f (0), f (1), f (2), f (3) }; }
    inline f4 operator+ (f4 a, f4 b)        { return each ([&] (int i) { return a.v[i] + b.v[i]; }); }
    inline f4 operator- (f4 a, f4 b)        { return each ([&] (int i) { return a.v[i] - b.v[i]; }); }
    inline f4 operator* (f4 a, f4 b)        { return each ([&] (int i) { return a.v[i] * b.v[i]; }); }
    inline f4 operator/ (f4 a, f4 b)        { return each ([&] (int i) { return a.v[i] / b.v[i]; }); }
    inline f4 min (f4 a, f4 b)              { return each ([&] (int i) { return std::min (a.v[i], b.v[i]); }); }
    inline f4 max (f4 a, f4 b)              { return each ([&] (int i) { return std::max (a.v[i], b.v[i]); }); }
    inline f4 sqrt (f4 a)                   { return each ([&] (int i) { return std::sqrt (a.v[i]); }); }
    inline void turn4 (f4& a, f4& b, f4& c, f4& d)
    {
        f4* rows[] = { &a, &b, &c, &d };
        for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) std::swap (rows[i]->v[j], rows[j]->v[i]);
    }
   #endif

    inline f4& operator+= (f4& a, f4 b)     { a = a + b; return a; }
    inline f4& operator-= (f4& a, f4 b)     { a = a - b; return a; }
    inline f4& operator*= (f4& a, f4 b)     { a = a * b; return a; }

    /** Saturación suave: como tanh cerca de cero (x − x³/3) y con codo más redondo, hasta ±1,22. Sin exponenciales. */
    inline f4 soften (f4 x)                 { return x / sqrt (f4 (1.0f) + f4 (2.0f / 3.0f) * x * x); }
}
