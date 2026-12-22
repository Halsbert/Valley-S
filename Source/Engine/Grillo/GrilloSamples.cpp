#include "GrilloSamples.h"

#include <algorithm>

namespace valley::grillo
{
//==============================================================================
// Análisis
namespace
{
    /** FFT del original: potencia de 2, en el sitio. */
    class Fft
    {
    public:
        explicit Fft (int size)  : n (size), c ((size_t) size / 2), s ((size_t) size / 2)
        {
            for (int k = 0; k < n / 2; ++k) { c[(size_t) k] = std::cos ((2 * PI * k) / n); s[(size_t) k] = std::sin ((2 * PI * k) / n); }
        }

        void run (double* re, double* im, bool inverse) const
        {
            const double sg = inverse ? 1 : -1;

            for (int i = 1, j = 0; i < n; ++i)
            {
                int bit = n >> 1;
                for (; j & bit; bit >>= 1) j ^= bit;
                j ^= bit;
                if (i < j) { std::swap (re[i], re[j]); std::swap (im[i], im[j]); }
            }

            for (int len = 2; len <= n; len <<= 1)
            {
                const int h = len >> 1, step = n / len;

                for (int j = 0; j < h; ++j)
                {
                    const double cr = c[(size_t) (j * step)], ci = sg * s[(size_t) (j * step)];

                    for (int i = j; i < n; i += len)
                    {
                        const int b = i + h;
                        const double tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                        re[b] = re[i] - tr; im[b] = im[i] - ti; re[i] += tr; im[i] += ti;
                    }
                }
            }

            if (inverse) for (int i = 0; i < n; ++i) { re[i] /= n; im[i] /= n; }
        }

    private:
        int n;
        std::vector<double> c, s;
    };

    Pitch yin (const float* x, int W, double sr, double fmin, double fmax)
    {
        const int tmin = (int) std::floor (sr / fmax), tmax = imin ((int) std::floor (sr / fmin), W - 1);
        std::vector<float> d ((size_t) tmax + 2), dn ((size_t) tmax + 2);

        for (int t = tmin; t <= tmax; ++t)
        {
            double a = 0;
            for (int i = 0; i < W - tmax; ++i) { const double q = (double) x[i] - x[i + t]; a += q * q; }
            d[(size_t) t] = (float) a;
        }

        double run = 0;
        dn[0] = 1;

        for (int t = 1; t <= tmax; ++t)
        {
            if (t < tmin) { dn[(size_t) t] = 1; continue; }
            run += d[(size_t) t];
            dn[(size_t) t] = run > 0 ? (float) ((d[(size_t) t] * (double) (t - tmin + 1)) / run) : 1.0f;
        }

        int tau = -1;

        for (int t = tmin + 1; t < tmax; ++t)
            if (dn[(size_t) t] < 0.18)
            {
                while (t + 1 < tmax && dn[(size_t) t + 1] < dn[(size_t) t]) ++t;
                tau = t;
                break;
            }

        if (tau < 0)
        {
            double mv = 2;
            for (int t = tmin + 1; t < tmax; ++t) if (dn[(size_t) t] < mv) { mv = dn[(size_t) t]; tau = t; }
            if (mv > 0.45) return {};
        }

        const double a = dn[(size_t) tau - 1], b = dn[(size_t) tau], c = dn[(size_t) tau + 1], den = a + c - 2 * b, sh = den != 0 ? (0.5 * (a - c)) / den : 0;
        return { sr / (tau + clamp (sh, -1, 1)), clamp (1 - b, 0, 1) };
    }
}

Pitch findPitch (const float* x, int n, double sr)
{
    const int W = imin (4096, (int) std::floor (sr * 0.08));
    if (n < W * 2) return {};

    // El trozo con más energía del primer segundo y medio
    const int hop = W / 2, lim = imin (n - W, (int) std::floor (sr * 1.5));
    double best = 0;
    int bs = 0;

    for (int s = (int) std::floor (sr * 0.03); s < lim; s += hop)
    {
        double e = 0;
        for (int i = 0; i < W; i += 4) e += (double) x[s + i] * x[s + i];
        if (e > best) { best = e; bs = s; }
    }

    Pitch found;

    for (int k = -1; k <= 1; ++k)
        if (const int s = bs + k * hop; s >= 0 && s + W < n)
            if (const auto r = yin (x + s, W, sr, 40, 1600); r.hz > 0 && (found.hz == 0 || r.confidence > found.confidence))
                found = r;

    return found;
}

void analyse (Sample& smp)
{
    const int N = smp.length(), S = WT_S;
    std::vector<float> mixed;
    const float* x = smp.L();

    if (! smp.isMono())
    {
        mixed.resize ((size_t) N);
        for (int i = 0; i < N; ++i) mixed[(size_t) i] = (float) (((double) smp.left[(size_t) i] + smp.right[(size_t) i]) * 0.5);
        x = mixed.data();
    }

    if (N < 4) { smp.waveFrames = 0; smp.wave.clear(); smp.partials.clear(); return; }

    const auto at = [&] (int i) -> double { return i >= 0 && i < N ? x[i] : 0; };
    const auto pitch = findPitch (x, N, smp.sampleRate);
    const int nf = imax (1, imin (32, N / 2048));
    smp.waveFrames = nf;
    smp.wave.assign ((size_t) (nf * WT_LV * S), 0.0f);
    smp.partials.assign ((size_t) (nf * 32), 0.0f);

    const double cyc = pitch.confidence > 0.6 && pitch.hz > 30 ? smp.sampleRate / pitch.hz : 0;
    static const Fft fft (WT_S);
    std::vector<float> frame ((size_t) S);
    std::vector<double> re ((size_t) S), im ((size_t) S), r2 ((size_t) S), i2 ((size_t) S);
    auto& fr = frame;

    for (int j = 0; j < nf; ++j)
    {
        const int center = (int) std::floor (((j + 0.5) / nf) * N);

        if (cyc > 0 && cyc * 2 < N)
        {
            // Un ciclo entero, desde un paso por cero
            int st = imax (1, imin (N - (int) std::ceil (cyc) - 2, (int) std::floor (center - cyc / 2)));
            for (int k = 0; k < cyc && st + k + 1 < N - cyc - 1; ++k) if (at (st + k - 1) < 0 && at (st + k) >= 0) { st += k; break; }

            for (int i = 0; i < S; ++i)
            {
                const double p = st + ((double) i / S) * cyc;
                const int ip = (int) std::floor (p);
                fr[(size_t) i] = (float) (at (ip) + (at (ip + 1) - at (ip)) * (p - ip));
            }

            const int X = 48;
            const double d = (double) fr[0] - fr[(size_t) S - 1];
            for (int i = 0; i < X; ++i) { auto& v = fr[(size_t) (S - X + i)]; v = (float) (v + d * ((i + 1.0) / X) * 0.5); }
        }
        else
        {
            const int C = imin (S, N - 1), X = imin (128, C >> 2), st = (int) clamp (center - (C >> 1), X, imax (X, N - C - 1));
            const double xs = (double) (X * S) / C;

            for (int i = 0; i < S; ++i)
            {
                const int p = st + (int) std::floor (((double) i / S) * C);
                double v = at (p);
                if (i >= S - xs) { const double w = (i - (S - xs)) / xs; v = v * (1 - w) + at (p - C) * w; }
                fr[(size_t) i] = (float) v;
            }
        }

        double mean = 0, peak = 0;
        for (float v : fr) mean += v;
        mean /= S;
        for (auto& v : fr) { v = (float) (v - mean); peak = jmax (peak, std::abs (v)); }
        const double g = peak > 1e-6 ? 1 / peak : 0;
        for (int i = 0; i < S; ++i) { re[(size_t) i] = fr[(size_t) i] * g; im[(size_t) i] = 0; }
        fft.run (re.data(), im.data(), false);

        float* const part = smp.partials.data() + j * 32;
        double mx = 0;
        for (int k = 1; k <= 32; ++k) { const double a = std::hypot (re[(size_t) k], im[(size_t) k]); part[k - 1] = (float) a; if (a > mx) mx = a; }
        if (mx > 0) for (int k = 0; k < 32; ++k) part[k] = (float) (part[k] / mx);

        // Cada nivel, con la mitad de armónicos que el anterior
        for (int l = 0; l < WT_LV; ++l)
        {
            const int H = 512 >> l;

            for (int k = 0; k < S; ++k)
            {
                const int kk = k <= S / 2 ? k : S - k;
                const bool out = kk > H || k == 0 || k == S / 2;
                r2[(size_t) k] = out ? 0 : re[(size_t) k]; i2[(size_t) k] = out ? 0 : im[(size_t) k];
            }

            fft.run (r2.data(), i2.data(), true);
            double p2 = 0;
            for (double v : r2) p2 = jmax (p2, std::abs (v));
            const double gg = p2 > 1e-9 ? jmin (1.5, 1 / p2) : 0;
            float* const o = smp.wave.data() + (j * WT_LV + l) * S;
            for (int i = 0; i < S; ++i) o[i] = (float) (r2[(size_t) i] * gg);
        }
    }
}

//==============================================================================
// Fábrica
namespace
{
    constexpr double SR = factorySampleRate, T = PI * 2;
    using Buffer = std::vector<float>;

    struct Noise
    {
        uint32_t seed = 20261106;
        double next()                                   { seed = seed * 1664525u + 1013904223u; return (seed / 4294967296.0) * 2 - 1; }
    };

    Buffer makeBuffer (double seconds)                  { return Buffer ((size_t) jsRound (SR * seconds)); }

    struct Svf
    {
        double a = 0, b = 0, a1 = 0, a2 = 0, a3 = 0, low = 0;

        void set (double fc, double k)                  { const double g = std::tan ((PI * fc) / SR); a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2; }

        /** Banda; en low queda el paso bajo. */
        double next (double x)
        {
            const double v3 = x - b, v1 = a1 * a + a2 * v3, v2 = b + a2 * a + a3 * v3;
            a = 2 * v1 - a; b = 2 * v2 - b; low = v2;
            return v1;
        }
    };

    Buffer kick (Noise& noise, double pitch = 1)
    {
        auto x = makeBuffer (0.7);
        double ph = 0;

        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / SR, f = (44 + 125 * std::exp (-t / 0.028)) * pitch;
            ph += f / SR;
            const double v = std::sin (T * ph) * std::exp (-t / 0.33) + noise.next() * std::exp (-t / 0.0015) * 0.35;
            x[i] = (float) (std::tanh (v * 1.7) * 0.92);
        }

        return x;
    }

    Buffer snare (Noise& noise, double pitch = 1)
    {
        auto x = makeBuffer (0.4);
        double lp = 0;

        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / SR;
            const double tone = (std::sin (T * 182 * pitch * t) + 0.6 * std::sin (T * 331 * pitch * t)) * std::exp (-t / 0.045) * 0.55;
            const double n = noise.next();
            lp += 0.45 * (n - lp);
            x[i] = (float) (std::tanh ((tone + (n - lp * 0.6) * std::exp (-t / 0.115) * 0.85) * 1.4) * 0.85);
        }

        return x;
    }

    Buffer hat (Noise& noise, double seconds, double decay)
    {
        auto x = makeBuffer (seconds);
        constexpr double F[] = { 205.3, 304.4, 369.6, 522.7, 540, 800 };
        double ph[6] {}, h1 = 0, h2 = 0, p1 = 0, p2 = 0;
        Svf bp;
        bp.set (9000, 1 / 1.2);

        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / SR;
            double m = 0;
            for (int k = 0; k < 6; ++k) { ph[k] += (F[k] * 2.1) / SR; m += std::fmod (ph[k], 1) < 0.5 ? 1 : -1; }
            const double s = m * 0.12 + noise.next() * 0.5;
            h1 = s - p1 + 0.92 * h1; p1 = s; h2 = h1 - p2 + 0.92 * h2; p2 = h1;
            x[i] = (float) (bp.next (h2) * std::exp (-t / decay) * 1.6 * jmin (1, t * SR / 20));
        }

        return x;
    }

    Buffer clap (Noise& noise)
    {
        auto x = makeBuffer (0.45);
        Svf bp;
        bp.set (1150, 1 / 1.6);

        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / SR;
            double e = 0;
            for (double o : { 0.0, 0.011, 0.022, 0.033 }) if (t >= o) e = jmax (e, std::exp (-(t - o) / 0.0045));
            if (t >= 0.033) e = jmax (e, 0.55 * std::exp (-(t - 0.033) / 0.12));
            x[i] = (float) (std::tanh (bp.next (noise.next()) * e * 3.2) * 0.8);
        }

        return x;
    }

    Buffer bass()
    {
        auto x = makeBuffer (1.5);
        const double f = 65.406, dt = f / SR;
        double ph = 0, lp = 0, lp2 = 0;

        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / SR;
            ph += dt; if (ph >= 1) ph -= 1;
            double saw = 2 * ph - 1;
            if (ph < dt) { const double q = ph / dt; saw -= q + q - q * q - 1; } else if (ph > 1 - dt) { const double q = (ph - 1) / dt; saw -= q * q + q + q + 1; }
            const double fc = 180 + 2600 * std::exp (-t / 0.14), c = 1 - std::exp ((-T * fc) / SR);
            lp += c * (saw - lp); lp2 += c * (lp - lp2);
            x[i] = (float) ((lp2 * 0.8 + std::sin (T * ph) * 0.35) * std::exp (-t / 1.1) * jmin (1, t * 400) * 0.9);
        }

        return x;
    }

    Buffer bell()
    {
        auto x = makeBuffer (3);
        const double f = 523.25;

        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / SR, I = 3.5 * std::exp (-t / 0.5);
            const double v = std::sin (T * f * t + I * std::sin (T * f * 3.5 * t)) * std::exp (-t / 1.1) + 0.25 * std::sin (T * f * 2.76 * t) * std::exp (-t / 0.4);
            x[i] = (float) (v * 0.55 * jmin (1, t * 2000));
        }

        return x;
    }

    void choir (Noise& noise, Buffer& L, Buffer& R)
    {
        const double f0 = 261.63;
        L = makeBuffer (3); R = makeBuffer (3);
        constexpr double FM[][3] = { { 750, 90, 1 }, { 1150, 110, 0.6 }, { 2600, 160, 0.25 }, { 3300, 200, 0.12 } };
        double amp[40];

        for (int h = 1; h <= 40; ++h)
        {
            const double fh = f0 * h;
            double a = 0;
            for (auto& m : FM) { const double q = (fh - m[0]) / m[1]; a += m[2] * std::exp (-0.5 * q * q); }
            amp[h - 1] = (a + 0.02) / std::sqrt ((double) h);
        }

        constexpr double voices[][2] = { { -9, 0.2 }, { 0, 0.5 }, { 8, 0.8 }, { 3, 0.35 }, { -4, 0.65 } };

        for (auto& vc : voices)
        {
            const double fv = f0 * std::pow (2.0, vc[0] / 1200), vr = 4.6 + noise.next() * 0.6, vo = noise.next() * 3;
            const double gl = std::cos (vc[1] * PI / 2) * 1.4, gr = std::sin (vc[1] * PI / 2) * 1.4;
            double ph[40] {};

            for (size_t i = 0; i < L.size(); ++i)
            {
                const double t = (double) i / SR, vib = 1 + 0.004 * std::sin (T * vr * t + vo);
                double v = 0;
                for (int h = 0; h < 40; ++h) { ph[h] += (fv * (h + 1) * vib) / SR; if (fv * (h + 1) < 16000) v += amp[h] * std::sin (T * ph[h]); }
                v *= jmin (1, t / 0.18) * jmin (1, (3 - t) / 0.35) * 0.11;
                L[i] = (float) (L[i] + v * gl); R[i] = (float) (R[i] + v * gr);
            }
        }
    }

    Buffer vowels (Noise& noise)
    {
        constexpr double V[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 290, 2290, 3010 }, { 570, 840, 2410 }, { 320, 870, 2240 } };
        constexpr int seq[] = { 0, 1, 2, 3, 4, 0 }, count = 6;
        const double seg = 0.4;
        auto x = makeBuffer (seg * count);
        const auto n = (double) x.size();
        double st[6] {}, ph = 0;

        for (size_t i = 0; i < x.size(); ++i)
        {
            const double t = (double) i / SR;
            const int s = imin (count - 1, (int) std::floor (t / seg)), nx = imin (count - 1, s + 1);
            const double fr = t / seg - s, sm = fr < 0.75 ? 0 : (fr - 0.75) / 0.25;
            const double f0 = 140 * (1 + 0.15 * std::sin ((T * t) / 2.4)) * (1 + 0.006 * std::sin (T * 5.5 * t));
            ph += f0 / SR; if (ph >= 1) ph -= 1;
            const double src = 2 * ph - 1 + noise.next() * 0.04;
            double out = 0;

            for (int k = 0; k < 3; ++k)
            {
                const double F = V[seq[s]][k] + (V[seq[nx]][k] - V[seq[s]][k]) * sm;
                const double g = std::tan ((PI * F) / SR), q = 1 / (F / (60 + k * 40)), a1 = 1 / (1 + g * (g + q)), a2 = g * a1, a3 = g * a2;
                double* const o = st + k * 2;
                const double v3 = src - o[1], v1 = a1 * o[0] + a2 * v3, v2 = o[1] + a2 * o[0] + a3 * v3;
                o[0] = 2 * v1 - o[0]; o[1] = 2 * v2 - o[1];
                constexpr double gains[] = { 1, 0.7, 0.35 };
                out += v1 * gains[k];
            }

            const double syl = jmin (1, fr * 12) * jmin (1, (1 - fr) * 8 + 0.35);
            x[i] = (float) (out * 0.32 * syl * jmin (1, t * 50) * jmin (1, (n - (double) i) / (SR * 0.05)));
        }

        return x;
    }

    void wind (Noise& noise, Buffer& L, Buffer& R)
    {
        L = makeBuffer (4); R = makeBuffer (4);

        const auto channel = [&noise] (Buffer& X, double r, double o)
        {
            Svf a, b;

            for (size_t i = 0; i < X.size(); ++i)
            {
                const double t = (double) i / SR, fc = 500 * std::pow (2.6, std::sin (T * r * t + o));
                a.set (fc, 0.12); b.set (fc * 2.7, 0.3);
                const double x = noise.next(), v1 = a.next (x), w1 = b.next (x);
                X[i] = (float) ((v1 * 0.06 + w1 * 0.1) * jmin (1, t / 0.8) * jmin (1, (4 - t) / 0.8));
            }
        };

        channel (L, 0.13, 0.7);
        channel (R, 0.17, 1.9);
    }

    void breakbeat (Noise& noise, Buffer& L, Buffer& R)
    {
        const double sd = (60.0 / 100 / 4) * SR;
        const int n = (int) jsRound (sd * 32);
        L.assign ((size_t) n, 0.0f); R.assign ((size_t) n, 0.0f);
        const auto K = kick (noise, 1.05), S = snare (noise, 1.08), H = hat (noise, 0.1, 0.02), O = hat (noise, 0.4, 0.16);

        const auto put = [&] (const Buffer& smp, int step, double g, double pan)
        {
            const int o = (int) jsRound (step * sd + (step % 2 ? 0.1 * sd : 0));

            for (int i = 0; i < (int) smp.size() && o + i < n; ++i)
            {
                auto& l = L[(size_t) (o + i)]; auto& r = R[(size_t) (o + i)];
                l = (float) (l + smp[(size_t) i] * g * (1 - pan * 0.5)); r = (float) (r + smp[(size_t) i] * g * (1 + pan * 0.5));
            }
        };

        for (int s : { 0, 7, 10, 16, 18, 23, 26 }) put (K, s, 0.9, 0);
        for (int s : { 4, 12, 20, 28 })            put (S, s, 0.85, -0.1);
        for (int s : { 9, 15, 25, 31 })            put (S, s, 0.28, -0.1);
        for (int s = 0; s < 32; s += 2)            if (s != 30 && s != 14) put (H, s, s % 4 ? 0.35 : 0.55, 0.4);
        put (O, 14, 0.4, 0.4); put (O, 30, 0.45, 0.4);
        for (auto* b : { &L, &R }) for (auto& v : *b) v = (float) (std::tanh (v * 1.1) * 0.9);
    }
}

std::vector<FactorySample> makeFactorySamples()
{
    // El orden importa: todas sacan su ruido del mismo sitio
    Noise noise;
    Buffer chL, chR, wdL, wdR, brL, brR;
    choir (noise, chL, chR); wind (noise, wdL, wdR); breakbeat (noise, brL, brR);

    std::vector<FactorySample> list;
    const auto add = [&list] (const char* key, const char* name, Buffer l, Buffer r = {}) { list.push_back ({ key, name, std::move (l), std::move (r) }); };
    add ("bajo", "BAJO DO2", bass());
    add ("campana", "CAMPANA DO5", bell());
    add ("coro", "CORO AAH", std::move (chL), std::move (chR));
    add ("vocales", "VOCALES AEIOU", vowels (noise));
    add ("bombo", "BOMBO", kick (noise));
    add ("caja", "CAJA", snare (noise));
    add ("hat", "HAT CERRADO", hat (noise, 0.12, 0.028));
    add ("hato", "HAT ABIERTO", hat (noise, 0.6, 0.2));
    add ("palmas", "PALMAS", clap (noise));
    add ("viento", "VIENTO", std::move (wdL), std::move (wdR));
    add ("break", "BREAK 100", std::move (brL), std::move (brR));

    for (auto& s : list)
    {
        double peak = 0;
        for (auto* b : { &s.left, &s.right }) for (float v : *b) peak = jmax (peak, std::abs (v));
        const double g = peak > 0 ? 0.9 / peak : 1;
        for (auto* b : { &s.left, &s.right }) for (auto& v : *b) v = (float) (v * g);
    }

    return list;
}
}
