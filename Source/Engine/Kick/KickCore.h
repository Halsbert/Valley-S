#pragma once

// Motor de Kickopotamus y Suricaja: traducción a C++ del motor de BOMBO (Resources/Kick/Bombo.html, <script id="dsp">)
// y de lo que le añade SURICAJA (Resources/Caja/Suricaja.html): las capas de caja (Source/Engine/Caja), el ECO y el TOQUE.
// Suricaja comparte con Bombo todo lo demás, así que un bombo es una caja sin TOQUE y las dos usan el mismo render.
// Cada función sigue a la original línea a línea para que el sonido sea el mismo: las cuentas se hacen en double
// (como los números de JavaScript) y se guardan en float donde el original usa Float32Array.
// Sin JUCE: se compila también solo, para compararlo con el original (Tests/Kick).

#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "KickJson.h"

namespace valley::kick
{
    using F32 = std::vector<float>;
    using F64 = std::vector<double>;

    constexpr double PI = 3.141592653589793;
    constexpr double TAU = PI * 2;

    //==============================================================================
    // Lo que hace JavaScript con los números
    inline double clamp (double v, double a, double b)  { return v < a ? a : v > b ? b : v; }
    inline double jmax (double a, double b)             { return a > b ? a : b; }
    inline double jmin (double a, double b)             { return a < b ? a : b; }
    inline double db2g (double d)                       { return std::pow (10.0, d / 20.0); }
    inline double g2db (double g)                       { return 20.0 * std::log10 (jmax (g, 1e-12)); }
    inline double midiHz (double m)                     { return 440.0 * std::pow (2.0, (m - 69.0) / 12.0); }
    inline int nextPow2 (int n)                         { int p = 1; while (p < n) p <<= 1; return p; }

    /** Math.round: redondea .5 hacia arriba (también en negativos). */
    inline double jsRound (double x)
    {
        if (! std::isfinite (x)) return x;
        double r = std::floor (x);
        if (x - r >= 0.5) r += 1.0;
        return r;
    }

    inline long long iround (double x)  { return (long long) jsRound (x); }

    /** x >>> 0 */
    inline uint32_t toUint32 (double x)
    {
        if (! std::isfinite (x)) return 0;
        double d = std::trunc (x);
        d = std::fmod (d, 4294967296.0);
        if (d < 0) d += 4294967296.0;
        return (uint32_t) d;
    }

    inline int32_t toInt32 (double x)  { return (int32_t) toUint32 (x); }

    /** a % b de JavaScript con números reales (signo del dividendo) */
    inline double jsMod (double a, double b)  { return std::fmod (a, b); }

    //==============================================================================
    /** Generador mulberry32 con semilla: los mismos números que B.rng. */
    struct Rng
    {
        explicit Rng (double seed)  { a = toUint32 (seed); if (a == 0) a = 1; }

        double operator()()
        {
            a += 0x6d2b79f5u;
            uint32_t t = (a ^ (a >> 15)) * (1u | a);
            t = (t + ((t ^ (t >> 7)) * (61u | t))) ^ t;
            return (double) (t ^ (t >> 14)) / 4294967296.0;
        }

        uint32_t a = 1;
    };

    /** FNV-1a sobre los caracteres (B.hash) */
    inline uint32_t hash (const std::string& s)
    {
        uint32_t h = 0x811c9dc5u;
        for (unsigned char c : s) { h ^= c; h *= 0x01000193u; }
        return h;
    }

    //==============================================================================
    // Parámetros de una capa o de un efecto: números (y la lista de puntos del moldeador)
    struct Params
    {
        std::map<std::string, double> num;
        std::vector<std::pair<double, double>> pts;
        bool hasPts = false;

        double operator() (const char* id, double def) const
        {
            auto it = num.find (id);
            return it != num.end() ? it->second : def;
        }

        bool operator== (const Params&) const = default;
    };

    //==============================================================================
    // Un bombo (el «K» de BOMBO)
    struct Sample
    {
        F32 L, R;            // R vacío si es mono
        double sr = 48000.0, f0 = 0.0, peak = 0.0;
    };

    /** Las muestras de un bombo por su identificador (el de la página: «s…»; las que añade Valley: «v…»). */
    using SampleMap = std::map<std::string, std::shared_ptr<const Sample>>;

    /** Tono de una muestra entre lo y hi Hz, 0 si no lo hay (B.detectF0). */
    double detectF0 (const F32& x, double sr, double lo = 28, double hi = 140);
    /** Rellena el tono y el pico, como la página al cargar un audio (IO.loadSample). */
    void measure (Sample&);

    struct Part
    {
        std::string type;
        int id = 0;
        double vol = 0, pit = 0, str = 1, off = 0, fi = 0, end = 2, fo = 6, fs = 0, pol = 1, seed = 0;
        double vel = 1;      // (Suricaja) cuánto depende la capa de la velocidad
        bool mute = false, solo = false, kt = true;
        Params p, c;
        std::string smpId;   // muestra propia (capa MUESTRA)

        bool operator== (const Part&) const = default;
    };

    struct FxSlot
    {
        std::string type;
        bool on = true;
        double mix = 1.0;
        Params p;

        bool operator== (const FxSlot&) const = default;
    };

    struct Kick
    {
        std::string name, style;
        double bpm = 150, key = 31, len = 1;
        std::vector<Part> parts;
        std::vector<FxSlot> fx;
        double outGain = 0, outCeil = -0.3, outFade = 5;
        bool outAuto = true;

        /** TOQUE de Suricaja (B.TOQUE): dinámica y variación. Un bombo de Bombo lleva los de fábrica y, como
            siempre se toca al nivel 1 y en la variante 0, no cambian nada. */
        double rango = 24, curva = 0, brillo = 0.3, ten = 0.5, vari = 0.4;
        bool cut = false;    // (Suricaja) CORTAR: una nota corta la anterior
        double cola = 0;     // (Percuspín) segundos que se calculan de un golpe suelto; 0: cuatro tiempos

        bool operator== (const Kick&) const = default;
    };

    /** Lo que cambia cada variante de un golpe en una capa (B.variant): tono, tiempos, grano y nivel. */
    struct Variant { double dt = 0, tk = 1, vs = 0, dg = 0; };
    Variant variant (double partSeed, int k, double amt);

    /** Velocidad (0..1) → nivel del golpe según la CURVA (B.velLevel). */
    double velLevel (double vel, double curva);

    /** Lee un bombo en el formato completo de BOMBO (el que guarda la app, no el comprimido de los presets). */
    bool parseKick (const json::Value&, Kick&);
    bool parseKick (const std::string& jsonText, Kick&);

    //==============================================================================
    struct RenderOptions
    {
        double sr = 48000.0;
        int tr = 0;                                   // transposición (notas del teclado)
        const SampleMap* samples = nullptr;

        // (Suricaja) nivel del golpe (1 = el más fuerte), variante (0..3) y ganancias del golpe de referencia
        double lvl = 1;
        int vari = 0;
        bool hasRef = false;
        double refGIn = 1, refAg = 1, refL = 0;

        /** (Percuspín) Segundos que se calculan de un golpe suelto, 0: todos. Un golpe flojo o una variante dura casi lo
            mismo que el de referencia: no hace falta calcular el silencio que le sigue. Si no cabe, se calcula entero. */
        double maxSeconds = 0;
    };

    struct RenderResult
    {
        double sr = 48000.0, beat = 0, f0 = 0, autoGain = 0, postGain = 1, inGain = 1;
        int n = 0, clips = 0;
        bool loop = true;
        F32 outL, outR;
        double refGIn = 1, refAg = 1, refL = 0;       // para los golpes flojos y las variantes (opt.ref)
    };

    /** El bombo entero (B.renderKick): capas → suma → efectos → salida. */
    RenderResult renderKick (const Kick&, const RenderOptions&);

    //==============================================================================
    // Utilidades del motor (las de B.*)
    F32 noise (int n, double seed, double sr);
    double peak (const F32&);
    double rms (const F32&, int a, int b);
    void mulAdd (F32& dst, const F32& src, double g);
    void gain (F32& x, double g);
    double fadeShape (double x, int s);

    void fft (F64& re, F64& im, bool inv);
    struct IrSpec { F64 re, im; int n = 0; size_t len = 0; };
    F32 convolve (const F32& x, const F32& h, int outLen);

    struct Bq { double b0, b1, b2, a1, a2; };
    namespace bq
    {
        Bq lp (double sr, double f, double q);
        Bq hp (double sr, double f, double q);
        Bq bp (double sr, double f, double q);
        Bq notch (double sr, double f, double q);
        Bq ap (double sr, double f, double q);
        Bq peak (double sr, double f, double q, double db);
        Bq ls (double sr, double f, double q, double db);
        Bq hs (double sr, double f, double q, double db);
    }

    F32& biquad (F32& x, const Bq& c);
    F32& lowpass (F32& x, double sr, double f, double q, int pend);
    F32& highpass (F32& x, double sr, double f, double q, int pend);
    F32& dcBlock (F32& x, double sr, double fc);
    F32& onePole (F32& x, double sr, double f, bool hp);

    /** SVF trapezoidal (B.Svf) */
    struct Svf
    {
        explicit Svf (double rate)  : sr (rate) { set (1000, 0.707); }

        void set (double f, double q)
        {
            const double g = std::tan (PI * clamp (f, 10, sr * 0.47) / sr), kk = 1 / jmax (q, 0.05);
            k = kk; a1 = 1 / (1 + g * (g + kk)); a2 = g * a1; a3 = g * a2;
        }

        void reset()  { a = 0; b = 0; }

        void tick (double v0)
        {
            const double v3 = v0 - b, v1 = a1 * a + a2 * v3, v2 = b + a2 * a + a3 * v3;
            a = 2 * v1 - a; b = 2 * v2 - b; lp = v2; bp = v1; hp = v0 - k * v1 - v2;
        }

        double sr, a = 0, b = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, lp = 0, bp = 0, hp = 0;
    };

    F32 up2 (const F32&);
    F32 down2 (const F32&);
    F32 up4 (const F32&);
    F32 down4 (const F32&);

    std::pair<F32, F32> lr4 (const F32& x, double sr, double f);
    std::vector<F32> split3 (const F32& x, double sr, double f1, double f2);
    F32 steady (const F32& x, const std::function<void (F32&)>& fn);
    F32 wrapPad (const F32& x, int k, const std::function<F32 (const F32&)>& fn);
    F32 follow (const F32& x, double sr, double atk, double rel);

    /** Curva de cada modo de distorsión (B.shapeFn): v ya multiplicada por el drive */
    struct ShapeFn
    {
        ShapeFn (int m, double gg);
        double operator() (double v) const;
        int mode;
        double g, tb, fz;
    };

    F32 shape (const F32& x, int mode, double driveDb);

    /** Respuesta de reverb (B.makeIR). La caché vive mientras dura un render. */
    const F32& makeIR (double sr, double dec, double seed, double damp, double col);
    void clearCaches();

    double lfo (double ph, int s);
    double duckCurve (double x, double hold, double rise, double curve, double cola);
    double shapeAt (const std::vector<std::pair<double, double>>& pts, double x, double suave);

    //==============================================================================
    // Motores de las capas y efectos
    struct EngineContext
    {
        double sr = 48000, beat = 0, lenBeats = 1, ts = 1, f0 = 0, seed = 0, pit = 0, f0key = 0, vs = 0;
        int n = 0, off = 0;
        std::string smpId;
        bool loop = true;
        const SampleMap* samples = nullptr;
    };

    struct EngineOutput
    {
        F32 L, R;            // R vacío: mono (la misma señal en los dos lados)
        F32 post;            // sub limpio que se suma después del color
        bool hasPost = false;
        double shelf = 0;
    };

    bool renderEngine (const std::string& type, const EngineContext&, const Params&, EngineOutput&);
    /** Las capas de Suricaja: parche, bordonera, baqueta y palmada (Source/Engine/Caja/CajaEngines.cpp). */
    bool renderCajaEngine (const std::string& type, const EngineContext&, const Params&, EngineOutput&);
    /** Las capas de Percuspín: metal, sacudida, campana y madera (Source/Engine/Percu/PercuEngines.cpp). */
    bool renderPercuEngine (const std::string& type, const EngineContext&, const Params&, EngineOutput&);
    /** Sonoridad de un golpe: RMS de los primeros 150 ms de (L+R)/2 (B.loud). */
    double loudness (const F32& L, const F32& R, double sr);

    struct FxContext { double sr = 48000, beat = 0, f0 = 0; int per = 0; };
    void fxChain (F32& L, F32& R, const std::vector<FxSlot>& chain, const FxContext&);
}
