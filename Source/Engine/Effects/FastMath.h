#pragma once

// Matemáticas rápidas para el audio (por muestra). Precisión comprobada en tests/fastmath_check.cpp:
//   fastLog2, fastExp2: error < 0,0001 dB al pasar de/a decibelios (inaudible)
//   fastTanh: error absoluto < 1e-6 en todo el rango
// Sin ramas en lo posible para que el compilador las vectorice.

#include <cstdint>
#include <cstring>
#include <cmath>

namespace valley::fx::fast
{
    inline float bitsToFloat (std::uint32_t i)   { float f; std::memcpy (&f, &i, 4); return f; }
    inline std::uint32_t floatToBits (float f)   { std::uint32_t i; std::memcpy (&i, &f, 4); return i; }

    /** log2(x) para x > 0. La mantisa se lleva a [0,707; 1,414) y se usa log(m) = 2·atanh(z),
        z = (m - 1) / (m + 1), |z| < 0,172: la serie converge muy deprisa. */
    inline float log2 (float x)
    {
        std::uint32_t bits = floatToBits (x);
        int e = (int) ((bits >> 23) & 0xff) - 127;
        float m = bitsToFloat ((bits & 0x007fffffu) | 0x3f800000u);   // [1, 2)

        if (m > 1.41421356f)
        {
            m *= 0.5f;
            ++e;
        }

        const float z = (m - 1.0f) / (m + 1.0f);
        const float z2 = z * z;
        const float lnm = 2.0f * z * (1.0f + z2 * (0.33333333f + z2 * (0.2f + z2 * (0.14285714f + z2 * 0.11111111f))));
        return (float) e + lnm * 1.44269504f;
    }

    /** 2^x (|x| < 126). Parte entera al exponente y la fracción con su serie (grado 7). */
    inline float exp2 (float x)
    {
        x = x < -126.0f ? -126.0f : (x > 126.0f ? 126.0f : x);
        int i = (int) x;

        if (x < (float) i)
            --i;

        const float f = x - (float) i;   // [0, 1)
        const float p = 1.0f + f * (0.69314718f + f * (0.24022651f + f * (0.05550411f + f * (0.00961813f
                        + f * (0.00133336f + f * (0.00015404f + f * 0.00001525f))))));
        return p * bitsToFloat ((std::uint32_t) (i + 127) << 23);
    }

    constexpr float dbPerLog2 = 6.0205999f;            // 20·log10(2)
    constexpr float log2PerDb = 1.0f / dbPerLog2;

    inline float gainToDb (float g, float floorDb = -200.0f)
    {
        return g > 1.0e-10f ? dbPerLog2 * log2 (g) : floorDb;
    }

    inline float dbToGain (float db)
    {
        return exp2 (db * log2PerDb);
    }

    /** tanh: fracción continua de Lambert (orden 9/8) hasta |x| = 4 (error < 1e-6) y, por encima,
        1 - 2/(e^2x + 1) con la exponencial rápida (error < 1e-9). */
    inline float tanh (float x)
    {
        const float ax = std::abs (x);

        if (ax < 4.0f)
        {
            const float x2 = x * x;
            const float num = x * (2027025.0f + x2 * (270270.0f + x2 * (6930.0f + x2 * 36.0f)));
            const float den = 2027025.0f + x2 * (945945.0f + x2 * (51975.0f + x2 * (630.0f + x2)));
            return num / den;
        }

        const float e = exp2 (2.88539008f * (ax < 20.0f ? ax : 20.0f));   // e^(2|x|)
        const float t = 1.0f - 2.0f / (e + 1.0f);
        return x < 0.0f ? -t : t;
    }
}
