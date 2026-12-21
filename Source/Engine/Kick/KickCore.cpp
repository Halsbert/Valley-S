// Utilidades del motor de Kickopotamus: traducción de B.* (BOMBO · utilidades, FFT, filtros, distorsión y reverb)

#include "KickCore.h"

#include <algorithm>
#include <cstdio>

namespace valley::kick
{

namespace
{
    /** q || def: en JavaScript 0 (o NaN) cuenta como «sin valor» */
    inline double orDef (double v, double def)  { return v != 0 && ! std::isnan (v) ? v : def; }
}

//==============================================================================
F32 noise (int n, double seed, double sr)
{
    Rng r (seed);
    F32 y ((size_t) std::max (0, n));

    if (sr == 0 || sr == 48000)
    {
        for (int i = 0; i < n; ++i) y[(size_t) i] = (float) (r() * 2 - 1);
        return y;
    }

    // A otras frecuencias se genera a 48 kHz y se remuestrea, para que el ruido sea el mismo en el tiempo
    const double k = 48000 / sr;
    const int m = (int) std::ceil (n * k) + 2;
    F32 b ((size_t) m);
    for (int i = 0; i < m; ++i) b[(size_t) i] = (float) (r() * 2 - 1);

    for (int i = 0; i < n; ++i)
    {
        const double ps = i * k, a = std::floor (ps), f = ps - a;
        const size_t ia = (size_t) a;
        y[(size_t) i] = (float) ((double) b[ia] * (1 - f) + (double) b[ia + 1] * f);
    }

    return y;
}

double peak (const F32& x)
{
    double p = 0;
    for (float v : x) { const double a = v < 0 ? -(double) v : (double) v; if (a > p) p = a; }
    return p;
}

double rms (const F32& x, int a, int b)
{
    double s = 0;
    for (int i = a; i < b; ++i) s += (double) x[(size_t) i] * (double) x[(size_t) i];
    return std::sqrt (s / jmax (1, b - a));
}

void mulAdd (F32& dst, const F32& src, double g)
{
    const size_t n = std::min (dst.size(), src.size());
    for (size_t i = 0; i < n; ++i) dst[i] = (float) ((double) dst[i] + (double) src[i] * g);
}

void gain (F32& x, double g)
{
    for (auto& v : x) v = (float) ((double) v * g);
}

double fadeShape (double x, int s)
{
    x = x < 0 ? 0 : x > 1 ? 1 : x;

    switch (s)
    {
        case 1: return std::sin (x * PI / 2);
        case 2: return 0.5 - 0.5 * std::cos (x * PI);
        case 3: return 1 - (1 - x) * (1 - x) * (1 - x);
        case 4: return x * x * x;
        default: return x;
    }
}

//==============================================================================
// FFT radix-2 (B.fftPlan / B.fft)
namespace
{
    struct FftPlan { int n = 0; F64 cos, sin; std::vector<uint32_t> rev; };

    thread_local std::map<int, std::unique_ptr<FftPlan>> fftPlans;

    const FftPlan& fftPlan (int n)
    {
        auto& p = fftPlans[n];

        if (p == nullptr)
        {
            p = std::make_unique<FftPlan>();
            p->n = n;
            p->cos.resize ((size_t) n / 2);
            p->sin.resize ((size_t) n / 2);
            p->rev.resize ((size_t) n);

            for (int i = 0; i < n / 2; ++i)
            {
                p->cos[(size_t) i] = std::cos (TAU * i / n);
                p->sin[(size_t) i] = std::sin (TAU * i / n);
            }

            int bits = 0;
            while ((1 << bits) < n) ++bits;

            for (int i = 0; i < n; ++i)
            {
                uint32_t r = 0;
                for (int b = 0; b < bits; ++b)
                    if (i & (1 << b)) r |= 1u << (bits - 1 - b);
                p->rev[(size_t) i] = r;
            }
        }

        return *p;
    }
}

void fft (F64& re, F64& im, bool inv)
{
    const int n = (int) re.size();
    const auto& P = fftPlan (n);

    for (int i = 0; i < n; ++i)
    {
        const int j = (int) P.rev[(size_t) i];
        if (j > i) { std::swap (re[(size_t) i], re[(size_t) j]); std::swap (im[(size_t) i], im[(size_t) j]); }
    }

    for (int size = 2; size <= n; size <<= 1)
    {
        const int half = size >> 1, step = n / size;

        for (int i = 0; i < n; i += size)
        {
            for (int j = 0, k = 0; j < half; ++j, k += step)
            {
                const double wr = P.cos[(size_t) k], wi = inv ? P.sin[(size_t) k] : -P.sin[(size_t) k];
                const size_t a = (size_t) (i + j), b = a + (size_t) half;
                const double tr = re[b] * wr - im[b] * wi, ti = re[b] * wi + im[b] * wr;
                re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
            }
        }
    }

    if (inv)
        for (int i = 0; i < n; ++i) { re[(size_t) i] /= n; im[(size_t) i] /= n; }
}

F32 convolve (const F32& x, const F32& h, int outLen)
{
    const int need = (int) (x.size() + h.size()) - 1, n = nextPow2 (need);

    F64 hre ((size_t) n), him ((size_t) n);
    for (size_t i = 0; i < std::min (h.size(), (size_t) n); ++i) hre[i] = h[i];
    fft (hre, him, false);

    F64 re ((size_t) n), im ((size_t) n);
    for (size_t i = 0; i < x.size(); ++i) re[i] = x[i];
    fft (re, im, false);

    for (int i = 0; i < n; ++i)
    {
        const double a = re[(size_t) i], b = im[(size_t) i];
        re[(size_t) i] = a * hre[(size_t) i] - b * him[(size_t) i];
        im[(size_t) i] = a * him[(size_t) i] + b * hre[(size_t) i];
    }

    fft (re, im, true);

    F32 y ((size_t) std::max (0, outLen));
    const int m = std::min (outLen, n);
    for (int i = 0; i < m; ++i) y[(size_t) i] = (float) re[(size_t) i];
    return y;
}

//==============================================================================
// Bicuadráticos RBJ (B.bq)
namespace bq
{
    namespace
    {
        Bq mk (double b0, double b1, double b2, double a0, double a1, double a2)  { return { b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0 }; }

        void W (double sr, double f, double& c, double& s)
        {
            f = clamp (f, 5, sr * 0.49);
            const double w = TAU * f / sr;
            c = std::cos (w); s = std::sin (w);
        }
    }

    Bq lp (double sr, double f, double q)    { double c, s; W (sr, f, c, s); const double al = s / (2 * orDef (q, 0.7071)); return mk ((1 - c) / 2, 1 - c, (1 - c) / 2, 1 + al, -2 * c, 1 - al); }
    Bq hp (double sr, double f, double q)    { double c, s; W (sr, f, c, s); const double al = s / (2 * orDef (q, 0.7071)); return mk ((1 + c) / 2, -(1 + c), (1 + c) / 2, 1 + al, -2 * c, 1 - al); }
    Bq bp (double sr, double f, double q)    { double c, s; W (sr, f, c, s); const double al = s / (2 * orDef (q, 0.7071)); return mk (al, 0, -al, 1 + al, -2 * c, 1 - al); }
    Bq notch (double sr, double f, double q) { double c, s; W (sr, f, c, s); const double al = s / (2 * orDef (q, 0.7071)); return mk (1, -2 * c, 1, 1 + al, -2 * c, 1 - al); }
    Bq ap (double sr, double f, double q)    { double c, s; W (sr, f, c, s); const double al = s / (2 * orDef (q, 0.7071)); return mk (1 - al, -2 * c, 1 + al, 1 + al, -2 * c, 1 - al); }

    Bq peak (double sr, double f, double q, double db)
    {
        double c, s; W (sr, f, c, s);
        const double A = std::pow (10.0, db / 40), al = s / (2 * orDef (q, 1));
        return mk (1 + al * A, -2 * c, 1 - al * A, 1 + al / A, -2 * c, 1 - al / A);
    }

    Bq ls (double sr, double f, double q, double db)
    {
        double c, s; W (sr, f, c, s);
        const double A = std::pow (10.0, db / 40), al = s / (2 * orDef (q, 0.7071)), t = 2 * std::sqrt (A) * al;
        return mk (A * ((A + 1) - (A - 1) * c + t), 2 * A * ((A - 1) - (A + 1) * c), A * ((A + 1) - (A - 1) * c - t),
                   (A + 1) + (A - 1) * c + t, -2 * ((A - 1) + (A + 1) * c), (A + 1) + (A - 1) * c - t);
    }

    Bq hs (double sr, double f, double q, double db)
    {
        double c, s; W (sr, f, c, s);
        const double A = std::pow (10.0, db / 40), al = s / (2 * orDef (q, 0.7071)), t = 2 * std::sqrt (A) * al;
        return mk (A * ((A + 1) + (A - 1) * c + t), -2 * A * ((A - 1) + (A + 1) * c), A * ((A + 1) + (A - 1) * c - t),
                   (A + 1) - (A - 1) * c + t, 2 * ((A - 1) - (A + 1) * c), (A + 1) - (A - 1) * c - t);
    }
}

F32& biquad (F32& x, const Bq& c)
{
    const double b0 = c.b0, b1 = c.b1, b2 = c.b2, a1 = c.a1, a2 = c.a2;
    double z1 = 0, z2 = 0;

    for (auto& s : x)
    {
        const double v = s, y = b0 * v + z1;
        z1 = b1 * v - a1 * y + z2;
        z2 = b2 * v - a2 * y;
        s = (float) y;
    }

    return x;
}

F32& lowpass (F32& x, double sr, double f, double q, int pend)
{
    biquad (x, bq::lp (sr, f, q));
    if (pend == 24) biquad (x, bq::lp (sr, f, q));
    return x;
}

F32& highpass (F32& x, double sr, double f, double q, int pend)
{
    biquad (x, bq::hp (sr, f, q));
    if (pend == 24) biquad (x, bq::hp (sr, f, q));
    return x;
}

F32& dcBlock (F32& x, double sr, double fc)
{
    const double R = 1 - TAU * orDef (fc, 8) / sr;
    double px = 0, py = 0;

    for (auto& s : x)
    {
        const double v = s, y = v - px + R * py;
        px = v; py = y; s = (float) y;
    }

    return x;
}

F32& onePole (F32& x, double sr, double f, bool hp)
{
    const double a = 1 - std::exp (-TAU * clamp (f, 1, sr * 0.49) / sr);
    double z = 0;

    for (auto& s : x)
    {
        z += a * ((double) s - z);
        s = (float) (hp ? (double) s - z : z);
    }

    return x;
}

//==============================================================================
// Remuestreo ×2 con FIR de media banda centrado (B._hb, B.up2, B.down2)
namespace
{
    const F64& halfBand()
    {
        static const F64 c = []
        {
            const double M = 23, beta = 8.0;
            F64 r (12);

            auto I0 = [] (double x)
            {
                double s = 1, t = 1;
                for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; if (t < 1e-12 * s) break; }
                return s;
            };

            for (int t = 0; t < 12; ++t)
            {
                const double k = 2 * (t - 12) + 1;
                r[(size_t) t] = std::sin (PI * k / 2) / (PI * k) * I0 (beta * std::sqrt (1 - (k / M) * (k / M))) / I0 (beta);
            }

            return r;
        }();

        return c;
    }
}

F32 up2 (const F32& x)
{
    const size_t n = x.size();
    const auto& c = halfBand();
    F32 y (n * 2), xp (n + 23);
    std::copy (x.begin(), x.end(), xp.begin() + 11);

    for (size_t i = 0; i < n; ++i)
    {
        y[2 * i] = x[i];
        double s = 0;
        for (size_t t = 0; t < 12; ++t) s += c[t] * ((double) xp[i + 23 - t] + (double) xp[i + t]);
        y[2 * i + 1] = (float) (2 * s);
    }

    return y;
}

F32 down2 (const F32& x)
{
    const size_t N = x.size(), n = N >> 1;
    const auto& c = halfBand();
    F32 y (n), xp (N + 46);
    std::copy (x.begin(), x.end(), xp.begin() + 23);

    for (size_t i = 0; i < n; ++i)
    {
        const size_t b = 2 * i;
        double s = 0.5 * xp[b + 23];
        for (size_t t = 0; t < 12; ++t) s += c[t] * ((double) xp[b + 46 - 2 * t] + (double) xp[b + 2 * t]);
        y[i] = (float) s;
    }

    return y;
}

F32 up4 (const F32& x)    { return up2 (up2 (x)); }
F32 down4 (const F32& x)  { return down2 (down2 (x)); }

std::pair<F32, F32> lr4 (const F32& x, double sr, double f)
{
    F32 lo = x, hi = x;
    const auto cl = bq::lp (sr, f, 0.7071), ch = bq::hp (sr, f, 0.7071);
    biquad (lo, cl); biquad (lo, cl); biquad (hi, ch); biquad (hi, ch);
    return { std::move (lo), std::move (hi) };
}

std::vector<F32> split3 (const F32& x, double sr, double f1, double f2)
{
    auto a = lr4 (x, sr, f1);
    auto b = lr4 (a.second, sr, f2);
    auto c = lr4 (a.first, sr, f2);
    F32 lo = std::move (c.first);
    for (size_t i = 0; i < lo.size(); ++i) lo[i] = (float) ((double) lo[i] + (double) c.second[i]);
    return { std::move (lo), std::move (b.first), std::move (b.second) };
}

F32 steady (const F32& x, const std::function<void (F32&)>& fn)
{
    const size_t n = x.size();
    F32 t (n * 2);
    std::copy (x.begin(), x.end(), t.begin());
    std::copy (x.begin(), x.end(), t.begin() + (long) n);
    fn (t);
    return F32 (t.begin() + (long) n, t.begin() + (long) (2 * n));
}

F32 wrapPad (const F32& x, int k, const std::function<F32 (const F32&)>& fn)
{
    if (k == 0) return fn (x);

    const int n = (int) x.size();
    F32 t ((size_t) (n + 2 * k));
    std::copy (x.begin(), x.end(), t.begin() + k);

    for (int i = 0; i < k; ++i)
    {
        t[(size_t) i] = x[(size_t) ((n - k + i) % n)];
        t[(size_t) (n + k + i)] = x[(size_t) (i % n)];
    }

    F32 r = fn (t);
    return F32 (r.begin() + k, r.begin() + k + n);
}

F32 follow (const F32& x, double sr, double atk, double rel)
{
    const double a = std::exp (-1 / (sr * atk / 1000)), r = std::exp (-1 / (sr * rel / 1000));
    F32 y (x.size());
    double e = 0;

    for (size_t i = 0; i < x.size(); ++i)
    {
        const double v = x[i] < 0 ? -(double) x[i] : (double) x[i];
        e = v > e ? a * e + (1 - a) * v : r * e + (1 - r) * v;
        y[i] = (float) e;
    }

    return y;
}

//==============================================================================
// Distorsión (B.shapeFn, B.shape)
ShapeFn::ShapeFn (int m, double gg)
    : mode (m), g (gg), tb (std::tanh (0.35)), fz (1 / (1 + jmax (0, gg - 1) * 0.6))
{
}

double ShapeFn::operator() (double v) const
{
    switch (mode)
    {
        case 1: return v > 1 ? 1 : v < -1 ? -1 : v;
        case 2: return (std::tanh (v + 0.35) - tb) / (1 + tb);
        case 3: return v >= 0 ? 1 - std::exp (-v) : std::exp (v) - 1;
        case 4: return std::sin (PI / 2 * (v > 6 ? 6 : v < -6 ? -6 : v));
        case 5: { const double t = jsMod (jsMod (v + 1, 4) + 4, 4); return t < 2 ? t - 1 : 3 - t; }
        case 6: return std::tanh ((v + 0.7 * (v < 0 ? -v : v)) * 0.7);
        case 7: { const double a = v < 0 ? -v : v, c = a > g ? 1 : a / g; return (v < 0 ? -1 : 1) * std::pow (c, fz); }
        case 8: return v > 1 ? 1 : v < -0.5 ? -0.5 : v;
        default: return std::tanh (v);
    }
}

F32 shape (const F32& x, int mode, double driveDb)
{
    const double g = db2g (driveDb);

    if (mode == 9)
    {
        // BITS: menos bits y menos frecuencia de muestreo cuanto más drive
        const double a = clamp (driveDb / 48, 0, 1), q = std::pow (2.0, 11 - 9.5 * a);
        const long long hold = std::max (1LL, iround (1 + 23 * a * a));
        F32 y (x.size());
        double h = 0;

        for (size_t i = 0; i < x.size(); ++i)
        {
            if ((long long) i % hold == 0) h = jsRound (clamp ((double) x[i] * (1 + a * 3), -1, 1) * q) / q;
            y[i] = (float) h;
        }

        return y;
    }

    const ShapeFn f (mode, g);
    F32 u = up4 (x);
    for (auto& v : u) v = (float) f ((double) v * g);
    return down4 (u);
}

//==============================================================================
// Respuestas de reverb (B.makeIR) con su caché, como en el original
namespace
{
    thread_local std::map<std::string, F32> irCache;

    std::string fixed (double v, int digits)
    {
        char b[64];
        std::snprintf (b, sizeof (b), "%.*f", digits, v);
        return b;
    }

    std::string num (double v)
    {
        char b[64];
        if (v == std::floor (v) && std::abs (v) < 1e15) std::snprintf (b, sizeof (b), "%lld", (long long) v);
        else std::snprintf (b, sizeof (b), "%.17g", v);
        return b;
    }
}

void clearCaches()
{
    irCache.clear();
}

const F32& makeIR (double sr, double dec, double seed, double damp, double col)
{
    const std::string key = num (sr) + "|" + fixed (dec, 3) + "|" + num (seed) + "|" + fixed (damp, 2) + "|" + std::to_string (toInt32 (col));

    if (auto it = irCache.find (key); it != irCache.end())
        return it->second;

    if (sr != 48000)
    {
        // Se calcula siempre a 48 kHz y se remuestrea: el grano del rumble es el mismo a cualquier frecuencia
        const F32 b = makeIR (48000, dec, seed, damp, col);
        const int m = (int) std::max (64LL, iround ((double) b.size() * sr / 48000));
        const double k = 48000 / sr;
        F32 y ((size_t) m);
        double e = 0;

        for (int i = 0; i < m; ++i)
        {
            const double ps = i * k, a = std::floor (ps), f = ps - a;
            const size_t ia = (size_t) a;
            y[(size_t) i] = ia + 1 < b.size() ? (float) ((double) b[ia] * (1 - f) + (double) b[ia + 1] * f) : 0.0f;
            e += (double) y[(size_t) i] * (double) y[(size_t) i];
        }

        e = 1 / std::sqrt (e != 0 ? e : 1);
        for (auto& v : y) v = (float) ((double) v * e);
        return irCache[key] = std::move (y);
    }

    const int n = (int) std::max (64LL, iround (sr * dec));
    Rng r (seed * 7919 + 13);
    F32 h ((size_t) n);
    const double f0 = orDef (col, sr * 0.42), f1 = jmax (60, f0 * std::pow (0.02, damp)), fr = std::pow (f1 / f0, 32.0 / n),
                 dk = std::exp (-std::log (1000.0) / n);
    const int fin = (int) std::max (1LL, iround (sr * 0.002));
    double z = 0, z2 = 0, fc = f0, a = 0, env = 1;

    for (int i = 0; i < n; ++i)
    {
        if ((i & 31) == 0) { a = 1 - std::exp (-TAU * jmin (fc, sr * 0.45) / sr); fc *= fr; }
        z += a * ((r() * 2 - 1) - z);
        z2 += a * (z - z2);
        h[(size_t) i] = (float) (z2 * env * (i < fin ? (double) i / fin : 1));
        env *= dk;
    }

    double e = 0;
    for (float v : h) e += (double) v * (double) v;
    e = 1 / std::sqrt (e != 0 ? e : 1);
    for (auto& v : h) v = (float) ((double) v * e);

    return irCache[key] = std::move (h);
}

//==============================================================================
double lfo (double ph, int s)
{
    const double f = ph - std::floor (ph);

    switch (s)
    {
        case 1: return f;
        case 2: return 1 - std::abs (2 * f - 1);
        case 3: return f < 0.5 ? 1 : 0;
        case 4: return 0.5 + 0.5 * std::cos (TAU * f);
        default: return 1 - f;
    }
}

double duckCurve (double x, double hold, double rise, double curve, double cola)
{
    double v;
    if (x < hold) v = 0;
    else if (x < hold + rise) v = std::pow ((x - hold) / rise, curve);
    else v = 1;

    if (cola < 0.999 && x > cola) { const double e = 1 - (x - cola) / (1 - cola); v *= e * e; }
    return v;
}

double shapeAt (const std::vector<std::pair<double, double>>& pts, double x, double suave)
{
    if (pts.empty()) return 1;
    if (x <= pts[0].first) return pts[0].second;

    for (size_t i = 1; i < pts.size(); ++i)
    {
        if (x <= pts[i].first)
        {
            const auto& a = pts[i - 1];
            const auto& b = pts[i];
            const double d = b.first - a.first;
            double t = d > 1e-6 ? (x - a.first) / d : 1;
            if (suave != 0) t = t + suave * ((0.5 - 0.5 * std::cos (PI * t)) - t);
            return a.second + (b.second - a.second) * t;
        }
    }

    return pts.back().second;
}

}
