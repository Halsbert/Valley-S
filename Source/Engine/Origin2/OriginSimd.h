#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>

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
    inline f4 abs (f4 a)                    { return _mm_andnot_ps (_mm_set1_ps (-0.0f), a.v); }
    /** a < b ? yes : no, cada uno el suyo. */
    inline f4 pick (f4 a, f4 b, f4 yes, f4 no)          { const __m128 m = _mm_cmplt_ps (a.v, b.v); return _mm_or_ps (_mm_and_ps (m, yes.v), _mm_andnot_ps (m, no.v)); }
    /** Con el signo de otro. */
    inline f4 signed_ (f4 size, f4 sign)    { const __m128 s = _mm_set1_ps (-0.0f); return _mm_or_ps (_mm_andnot_ps (s, size.v), _mm_and_ps (s, sign.v)); }
    inline f4 nearest (f4 a)                { return _mm_cvtepi32_ps (_mm_cvtps_epi32 (a.v)); }
    /** { izquierda y derecha de una voz, izquierda y derecha de la otra }, y al revés. */
    inline f4 load2 (const float* a, const float* b)    { return _mm_loadh_pi (_mm_loadl_pi (_mm_setzero_ps(), (const __m64*) a), (const __m64*) b); }
    inline void store2 (f4 x, float* a, float* b)       { _mm_storel_pi ((__m64*) a, x.v); _mm_storeh_pi ((__m64*) b, x.v); }
    /** En cada voz, la izquierda por la derecha. */
    inline f4 swapSides (f4 a)              { return _mm_shuffle_ps (a.v, a.v, _MM_SHUFFLE (2, 3, 0, 1)); }

    /** 2 elevado a un entero. */
    inline f4 power2 (f4 whole)             { return _mm_castsi128_ps (_mm_slli_epi32 (_mm_add_epi32 (_mm_cvtps_epi32 (whole.v), _mm_set1_epi32 (127)), 23)); }

    /** Las fases van en 32 bits (un ciclo son 2³²). Medidas desde `from`, en ciclos, de −0,5 a 0,5. */
    inline f4 cyclesFrom (const uint32_t* phase, uint32_t from)
    {
        return _mm_mul_ps (_mm_cvtepi32_ps (_mm_sub_epi32 (_mm_loadu_si128 ((const __m128i*) phase), _mm_set1_epi32 ((int) from))), _mm_set1_ps (1.0f / 4294967296.0f));
    }
    /** Ciclos a fase; sobra lo que pase de un ciclo. */
    inline void addCycles (uint32_t* phase, f4 cycles)
    {
        const __m128i turn = _mm_cvtps_epi32 (_mm_mul_ps ((cycles - nearest (cycles)).v, _mm_set1_ps (4294967296.0f)));
        _mm_storeu_si128 ((__m128i*) phase, _mm_add_epi32 (_mm_loadu_si128 ((const __m128i*) phase), turn));
    }
    inline void setCycles (uint32_t* phase, uint32_t from, f4 cycles)
    {
        _mm_storeu_si128 ((__m128i*) phase, _mm_add_epi32 (_mm_set1_epi32 ((int) from), _mm_cvtps_epi32 (_mm_mul_ps ((cycles - nearest (cycles)).v, _mm_set1_ps (4294967296.0f)))));
    }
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
    inline f4 abs (f4 a)                    { return each ([&] (int i) { return std::abs (a.v[i]); }); }
    inline f4 pick (f4 a, f4 b, f4 yes, f4 no)          { return each ([&] (int i) { return a.v[i] < b.v[i] ? yes.v[i] : no.v[i]; }); }
    inline f4 signed_ (f4 size, f4 sign)    { return each ([&] (int i) { return std::copysign (size.v[i], sign.v[i]); }); }
    inline f4 nearest (f4 a)                { return each ([&] (int i) { return std::nearbyint (a.v[i]); }); }
    inline f4 load2 (const float* a, const float* b)    { return { a[0], a[1], b[0], b[1] }; }
    inline void store2 (f4 x, float* a, float* b)       { a[0] = x.v[0]; a[1] = x.v[1]; b[0] = x.v[2]; b[1] = x.v[3]; }
    inline f4 swapSides (f4 a)              { return { a.v[1], a.v[0], a.v[3], a.v[2] }; }
    inline f4 power2 (f4 a)                 { return each ([&] (int i) { return std::exp2 (a.v[i]); }); }
    inline f4 cyclesFrom (const uint32_t* phase, uint32_t from)     { return each ([&] (int i) { return (float) (int32_t) (phase[i] - from) * (1.0f / 4294967296.0f); }); }
    inline uint32_t turnOf (float cycles)   { return (uint32_t) (int64_t) std::llrint ((double) cycles * 4294967296.0); }
    inline void addCycles (uint32_t* phase, f4 cycles)              { for (int i = 0; i < 4; ++i) phase[i] += turnOf (cycles.v[i]); }
    inline void setCycles (uint32_t* phase, uint32_t from, f4 cycles)   { for (int i = 0; i < 4; ++i) phase[i] = from + turnOf (cycles.v[i]); }
    inline void turn4 (f4& a, f4& b, f4& c, f4& d)
    {
        f4* rows[] = { &a, &b, &c, &d };
        for (int i = 0; i < 4; ++i) for (int j = i + 1; j < 4; ++j) std::swap (rows[i]->v[j], rows[j]->v[i]);
    }
   #endif

    inline f4& operator+= (f4& a, f4 b)     { a = a + b; return a; }
    inline f4& operator-= (f4& a, f4 b)     { a = a - b; return a; }
    inline f4& operator*= (f4& a, f4 b)     { a = a * b; return a; }

    /** sen (πx) y cos (πx) para x de −0,5 a 0,5: por su serie, error por debajo de −140 dB. */
    inline f4 sinPi (f4 x)
    {
        const f4 u = x * x;
        return x * (f4 (3.14159265f) + u * (f4 (-5.16771278f) + u * (f4 (2.55016404f) + u * (f4 (-0.59926453f) + u * (f4 (0.08214589f) - u * f4 (0.00737043f))))));
    }
    inline f4 cosPi (f4 x)
    {
        const f4 u = x * x;
        return f4 (1.0f) + u * (f4 (-4.93480220f) + u * (f4 (4.05871213f) + u * (f4 (-1.33526277f) + u * (f4 (0.23533063f) + u * (f4 (-0.02580689f) + u * f4 (0.00192957f))))));
    }
    /** 2ˣ, para x de −126 a 126 (error relativo por debajo de 10⁻⁵). */
    inline f4 exp2 (f4 x)
    {
        const f4 whole = nearest (x), f = x - whole;
        const f4 p = f4 (1.0f) + f * (f4 (0.69314718f) + f * (f4 (0.24022651f) + f * (f4 (0.05550411f) + f * (f4 (0.00961813f) + f * f4 (0.00133336f)))));
        return p * power2 (whole);
    }
    /** El ángulo de (x, y) entre π, con x ≥ 0: de −0,5 a 0,5. */
    inline f4 anglePi (f4 y, f4 x)
    {
        const f4 a = abs (y), t = min (a, x) / max (max (a, x), f4 (1.0e-30f)), u = t * t;
        const f4 p = t * (f4 (0.9999993329f) + u * (f4 (-0.3332985605f) + u * (f4 (0.1994653599f) + u * (f4 (-0.1390853351f) + u * (f4 (0.0964200441f)
                       + u * (f4 (-0.0559098861f) + u * (f4 (0.0218612288f) - u * f4 (0.0040540580f))))))));
        return signed_ (pick (x, a, f4 (0.5f) - p * f4 (0.318309886f), p * f4 (0.318309886f)), y);
    }

    /** Saturación suave: como tanh cerca de cero (x − x³/3) y con codo más redondo, hasta ±1,22. Sin exponenciales. */
    inline f4 soften (f4 x)                 { return x / sqrt (f4 (1.0f) + f4 (2.0f / 3.0f) * x * x); }
}
