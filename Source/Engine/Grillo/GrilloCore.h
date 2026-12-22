#pragma once

// Motor de Grillo: traducción a C++ del motor de GRILLO (Resources/Grillo/Grillo.html, el AudioWorklet).
// Cada función sigue a la original línea a línea para que suene igual: las cuentas van en double (como los
// números de JavaScript) y se guardan en float donde el original usa Float32Array.
// Sin JUCE: se compila también solo, para compararlo con el original (Tests/Grillo).
// Nada de lo que corre en el hilo de audio reserva memoria.

#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include "GrilloIds.h"

namespace valley::grillo
{
    constexpr double PI = 3.141592653589793;
    constexpr double TAU = PI * 2;
    constexpr double ROOT2 = 1.4142135623730951;

    /** Muestras por bloque del motor (el bloque del AudioWorklet). */
    constexpr int BS = 128;

    //==============================================================================
    // Lo que hace JavaScript con los números
    inline double clamp (double x, double a, double b)  { return x < a ? a : x > b ? b : x; }
    inline double jmax (double a, double b)             { return a > b ? a : b; }
    inline double jmin (double a, double b)             { return a < b ? a : b; }
    inline int imax (int a, int b)                      { return a > b ? a : b; }
    inline int imin (int a, int b)                      { return a < b ? a : b; }

    /** Math.round: redondea .5 hacia arriba (también en negativos). */
    inline double jsRound (double x)
    {
        const double r = std::floor (x);
        return x - r >= 0.5 ? r + 1.0 : r;
    }

    inline int iround (double x)                        { return (int) jsRound (x); }

    /** x.toFixed (d), como número entero (para saber si dos valores darían el mismo texto). scale = 10^d */
    inline int64_t fixedKey (double x, double scale)
    {
        const double a = std::abs (x), p = a * scale, e = std::fma (a, scale, -p), f = std::floor (p), t = (p - f) - 0.5;
        const auto n = (int64_t) (t > 0 || (t == 0 && e >= 0) ? f + 1.0 : f);
        return (n << 1) | (x < 0 ? 1 : 0);
    }

    inline double dbg (double db)                       { return std::pow (10.0, db / 20.0); }
    inline double mtof (double n)                       { return 440.0 * std::pow (2.0, (n - 69.0) / 12.0); }

    /** tanh rápida (Padé), exacta en ±3 y saturada fuera */
    inline double ftanh (double x)
    {
        if (x > 3) return 1;
        if (x < -3) return -1;
        const double x2 = x * x;
        return (x * (27 + x2)) / (27 + 9 * x2);
    }

    /** El azar del motor. El original usa Math.random; aquí, un generador con semilla (para repetir y comparar). */
    struct Random
    {
        uint32_t s = 1234;
        double next()                                   { s = s * 1664525u + 1013904223u; return (double) s / 4294967296.0; }
    };

    //==============================================================================
    // Parámetros
    enum class Curve : uint8_t { lin, exp, integer, options, toggle };

    struct Param
    {
        const char* id;
        const char* label;
        const char* unit;
        double min, max, def;
        Curve curve;
        double lmin, lr;               // solo con curva exponencial
        const char* const* options;
        int numOptions;

        bool modable() const           { return curve == Curve::lin || curve == Curve::exp || curve == Curve::integer; }
        bool bipolar() const           { return min < 0 && max > 0; }
    };

    /** De valor real a 0..1 (y al revés). */
    double pNorm (const Param&, double value);
    double pDen (const Param&, double n);

    struct ParamList
    {
        const Param* p;
        int n;

        const Param& operator[] (int i) const           { return p[i]; }
        int indexOf (std::string_view id) const;
    };

    struct ModType    { const char* id; const char* name; bool voice; ParamList params; };
    struct FxType     { const char* id; const char* name; ParamList params; };

    struct FilterType
    {
        const char* name;
        const char* cutLabel;
        const char* resLabel;
        const char* varLabel;
        int group, alg, mode, mx[3], numMx, order, sign, loopFilter, post;
        bool fat;
        int onePole, variant, tap, feedForward, dist, stages, rings, residue, set, alt, notch, eqMode;
    };

    extern const ParamList soundParams, masterParams;
    extern const ModType modTypes[numModTypes];
    extern const FxType fxTypes[numFxTypes];
    extern const FilterType filterTypes[numFilterTypes];
    extern const char* const punchNames[numPunch];
    extern const int punchBanks[2][16];
    extern const double expanderModes[15][5];
    extern const double formants[3][5][3];
    extern const double defaultLfoPoints[][3];
    extern const int numDefaultLfoPoints;

    constexpr int maxParams = 68;                       // los del sonido, que son los que más tienen
    constexpr int maxFxParams = 9, maxModParams = 10;

    // Tiempos en pulsos (negras)
    constexpr double SPEEDS[] = { 0.25, 0.5, 0.75, 1, 1.5, 2 };
    constexpr double DLY_B[] = { 0, 0.125, 0.25, 1.0 / 6, 0.375, 0.5, 1.0 / 3, 0.75, 1, 2.0 / 3, 1.5, 2, 4 };
    constexpr double LFO_B[] = { 0, 32, 16, 8, 4, 2, 1, 0.5, 0.25, 0.125, 2.0 / 3, 1.0 / 3, 1.0 / 6, 1.5, 0.75 };
    constexpr double ARP_B[] = { 1, 0.5, 0.25, 0.125, 1.0 / 3, 1.0 / 6 };
    constexpr double STEP_B[] = { 0, 0.125, 0.25, 0.5, 1, 2, 4 };

    //==============================================================================
    // Tablas de onda
    constexpr int SIN_N = 4096, HN = 1024, WT_S = 1024, WT_LV = 8, SHP_N = 1024;

    struct WaveTables
    {
        float sine[SIN_N + 1];
        float hann[HN + 2];
        float defaultWave[WT_LV * WT_S];                // una sola posición: seno
        float defaultPartials[32];

        WaveTables();
    };

    extern const WaveTables tables;

    /** Seno por tabla: la fase va en ciclos. */
    inline double fsin (double ph)
    {
        ph -= std::floor (ph);
        const double x = ph * SIN_N;
        const int i = (int) x;
        const double a = tables.sine[i];
        return a + ((double) tables.sine[i + 1] - a) * (x - i);
    }

    /** Ventana de un grano: x de 0 a HN. Si el grano se acorta mientras suena, x puede pasarse y vale 0
        (en el original ahí salía un valor no numérico y se reiniciaba el sonido). */
    inline double grainWindow (double x)                { return tables.hann[x < HN + 1 ? (int) x : HN + 1]; }

    inline double blep (double t, double dt)
    {
        if (t < dt)      { t /= dt; return t + t - t * t - 1; }
        if (t > 1 - dt)  { t = (t - 1) / dt; return t * t + t + t + 1; }
        return 0;
    }

    inline double herm (const float* d, int i, double f, int n)
    {
        const double xm1 = d[i > 0 ? i - 1 : 0], x0 = d[i], x1 = d[i + 1 < n ? i + 1 : n - 1], x2 = d[i + 2 < n ? i + 2 : n - 1];
        const double c = (x1 - xm1) * 0.5, v = x0 - x1, w = c + v, a = w + v + (x2 - x0) * 0.5, b = w + a;
        return ((a * f - b) * f + c) * f + x0;
    }

    int mipLevel (double f, double sr);

    /** Lectura interpolada de un búfer circular de tamaño potencia de 2 (M = tamaño - 1). */
    inline double ringRead (const float* b, int M, double p)
    {
        const double fl = std::floor (p), f = p - fl;
        const auto i = (int64_t) fl;
        const double a = b[i & M];
        return a + ((double) b[(i + 1) & M] - a) * f;
    }

    //==============================================================================
    // Formas por puntos: LFO dibujados y carriles de automatización
    struct Point { double x, y, c; };

    double pointsValue (const Point* pts, int n, double x);
    /** Tabla de SHP_N + 1 valores con la forma de un LFO por puntos. */
    void shapeTable (const Point* pts, int n, float* out);
    /** Valor de un carril de automatización en el paso x; -1 si no tiene puntos. */
    double laneValue (const Point* pts, int n, double len, double x);

    /** ¿Suena un paso con esta condición en esta vuelta? */
    bool conditionOk (int condition, int64_t cycle);
}
