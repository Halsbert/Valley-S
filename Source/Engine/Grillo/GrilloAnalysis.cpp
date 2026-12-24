// El análisis que hace la página de Grillo al añadir un audio (AN.analyze de Grillo.html), traducido: cortes, tempo,
// tonalidad, nota y categoría. Así un clip arrastrado desde Valley queda en la biblioteca igual que uno cargado en su
// ventana. Tests/Grillo/make_analysis.js y GrilloCompare --analisis lo comparan con el original.
#include "GrilloSamples.h"

#include <algorithm>
#include <map>

namespace valley::grillo
{
namespace
{
    using F = std::vector<float>;
    using D = std::vector<double>;

    void fft (D& re, D& im)
    {
        const int n = (int) re.size();
        static thread_local std::map<int, std::pair<D, D>> tables;
        auto& [c, s] = tables[n];

        if (c.empty())
        {
            c.resize ((size_t) n / 2);
            s.resize ((size_t) n / 2);
            for (int k = 0; k < n / 2; ++k) { c[(size_t) k] = std::cos ((2 * PI * k) / n); s[(size_t) k] = std::sin ((2 * PI * k) / n); }
        }

        for (int i = 1, j = 0; i < n; ++i)
        {
            int bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) { std::swap (re[(size_t) i], re[(size_t) j]); std::swap (im[(size_t) i], im[(size_t) j]); }
        }

        for (int len = 2; len <= n; len <<= 1)
        {
            const int h = len >> 1, step = n / len;

            for (int j = 0; j < h; ++j)
            {
                const double cr = c[(size_t) (j * step)], ci = -s[(size_t) (j * step)];

                for (int i = j; i < n; i += len)
                {
                    const auto a = (size_t) i, b = (size_t) (i + h);
                    const double tr = re[b] * cr - im[b] * ci, ti = re[b] * ci + im[b] * cr;
                    re[b] = re[a] - tr; im[b] = im[a] - ti; re[a] += tr; im[a] += ti;
                }
            }
        }
    }

    struct Decimated { F y; double sr; };

    Decimated decimate (const F& x, double sr)
    {
        const int d = std::max (1, (int) std::floor (sr / 11025));
        if (d == 1) return { x, sr };
        F y (x.size() / (size_t) d);

        for (size_t i = 0; i < y.size(); ++i)
        {
            double s = 0;
            for (int k = 0; k < d; ++k) s += x[i * (size_t) d + (size_t) k];
            y[i] = (float) (s / d);
        }

        return { std::move (y), sr / d };
    }

    /** Las magnitudes de cada cuadro. n: cuántas muestras de y se miran. */
    template <typename Callback>
    void stft (const float* y, int n, int win, int hop, Callback&& cb)
    {
        F w ((size_t) win), mag ((size_t) win / 2);
        for (int i = 0; i < win; ++i) w[(size_t) i] = (float) (0.5 - 0.5 * std::cos ((2 * PI * i) / win));
        D re ((size_t) win), im ((size_t) win);

        for (int s = 0; s + win <= n; s += hop)
        {
            for (int i = 0; i < win; ++i) { re[(size_t) i] = (double) y[s + i] * w[(size_t) i]; im[(size_t) i] = 0; }
            fft (re, im);
            for (int k = 0; k < win / 2; ++k) mag[(size_t) k] = (float) std::hypot (re[(size_t) k], im[(size_t) k]);
            cb (mag);
        }
    }

    struct Onset { double t, s; };
    struct Onsets { std::vector<Onset> times; F env; double hopS = 0; };

    Onsets findOnsets (const F& x, double sr, double sens)
    {
        const int win = 512, hop = 128;
        const auto [y, ds] = decimate (x, sr);
        Onsets out;
        out.hopS = hop / ds;
        if ((int) y.size() < win * 2) return out;

        F prev;
        bool first = true;

        stft (y.data(), (int) y.size(), win, hop, [&] (const F& mag)
        {
            double s = 0;
            F cur (mag.size());

            for (size_t k = 1; k < mag.size(); ++k)
            {
                cur[k] = (float) std::log1p ((double) mag[k] * 10);
                if (! first) if (const double d = (double) cur[k] - prev[k]; d > 0) s += d;
            }

            out.env.push_back ((float) (first ? 0 : s));
            first = false;
            prev = std::move (cur);
        });

        auto& env = out.env;
        const float mx = env.empty() ? 0.0f : std::max (0.0f, *std::max_element (env.begin(), env.end()));
        if (mx <= 0) return out;
        for (auto& v : env) v = (float) ((double) v / mx);

        const int W = 8, n = (int) env.size(), minGap = (int) jsRound (0.07 / (hop / ds));
        const double k = 1.1 + (1 - sens) * 1.2, floor = 0.05 + (1 - sens) * 0.15;
        double last = -1e9;
        std::vector<std::pair<int, float>> res;

        for (int i = 1; i < n - 1; ++i)
        {
            const float e = env[(size_t) i];
            if (! (e > env[(size_t) i - 1] && e >= env[(size_t) i + 1])) continue;
            F loc (env.begin() + std::max (0, i - W), env.begin() + std::min (n, i + W + 1));
            std::sort (loc.begin(), loc.end());
            const double med = loc[loc.size() >> 1];
            if (e > med * k + floor && i - last >= minGap) { res.push_back ({ i, e }); last = i; }
        }

        // Se afina con la envolvente a resolución completa
        const int N = (int) x.size(), W2 = (int) jsRound (sr * 0.002);

        for (auto& [i, s] : res)
        {
            const double t = std::max (0.0, i * out.hopS + (win / ds) * 0.5 - out.hopS * 1.5);
            const int c = (int) jsRound (t * sr), a = std::max (0, c - (int) jsRound (sr * 0.03)), b = std::min (N - W2, c + (int) jsRound (sr * 0.04));
            double mxE = 0;
            D E;

            for (int p = a; p < b; p += W2)
            {
                double e = 0;
                for (int q = 0; q < W2; ++q) e += std::abs ((double) x[(size_t) (p + q)]);
                E.push_back (e);
                mxE = std::max (mxE, e);
            }

            int mi = 0;
            for (size_t j = 0; j < E.size(); ++j) if (E[j] >= mxE * 0.35) { mi = (int) j; break; }
            out.times.push_back ({ std::max (0, a + mi * W2 - W2) / sr, s });
        }

        return out;
    }

    D slicesFrom (const F& x, double sr)
    {
        const size_t max = 16;
        const double dur = (double) x.size() / sr;
        std::vector<Onset> list;
        for (auto& o : findOnsets (x, sr, 0.5).times) if (o.t > 0.02 && o.t < dur - 0.03) list.push_back (o);
        std::stable_sort (list.begin(), list.end(), [] (auto& a, auto& b) { return a.s > b.s; });
        if (list.size() > max - 1) list.resize (max - 1);

        D all { 0 }, out;
        for (auto& o : list) all.push_back (o.t / dur);
        std::sort (all.begin(), all.end());
        for (double v : all) if (out.empty() || v - out.back() > 0.01) out.push_back (jsRound (v * 1e5) / 1e5);
        return out;
    }

    double findBpm (const F& x, double sr)
    {
        const double dur = (double) x.size() / sr;
        if (dur < 1.2) return 0;
        const auto on = findOnsets (x, sr, 0.6);
        const auto& env = on.env;
        const int n = (int) env.size();
        if (n < 32) return 0;
        double best = 0, bestV = -1;

        for (double bpm = 60; bpm <= 190; bpm += 0.5)
        {
            const double lag = 60 / bpm / on.hopS;
            double s = 0;
            int c = 0;

            for (int i = 0; i + lag * 2 < n; ++i)
            {
                const double j = i + lag;
                const int j0 = (int) std::floor (j);
                const double f = j - j0;
                s += env[(size_t) i] * (env[(size_t) j0] * (1 - f) + env[(size_t) j0 + 1] * f);
                ++c;
            }

            if (c == 0) continue;
            const double w = std::exp (-0.5 * std::pow (std::log2 (bpm / 115) / 0.9, 2)), v = (s / c) * w;
            if (v > bestV) { bestV = v; best = bpm; }
        }

        if (best == 0) return 0;
        double snap = 0, sd = 1e9;

        for (double bars : { 0.5, 1.0, 2.0, 3.0, 4.0, 8.0, 16.0 })
        {
            const double b = (60 * 4 * bars) / dur;
            for (double cand : { b, b * 2, b / 2 })
                if (cand >= 60 && cand <= 190)
                    if (const double d = std::abs (std::log2 (cand / best)); d < sd) { sd = d; snap = cand; }
        }

        return jsRound ((sd < 0.09 ? snap : best) * 10) / 10;
    }

    void findKey (const F& x, double sr, Analysis& out)
    {
        const auto [y, ds] = decimate (x, sr);
        const int win = 2048;
        if ((int) y.size() < win * 2) return;
        double ch[12] {};
        const double binHz = ds / win;

        stft (y.data(), (int) y.size(), win, 1024, [&, binHz] (const F& mag)
        {
            for (int k = (int) std::ceil (60 / binHz); k < std::min ((double) mag.size(), 2100 / binHz); ++k)
            {
                const int pc = (((int) jsRound (12 * std::log2 (k * binHz / 440) + 69) % 12) + 12) % 12;
                ch[pc] += std::sqrt ((double) mag[(size_t) k]);
            }
        });

        static const double MAJ[12] = { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 },
                            MIN[12] = { 6.33, 2.68, 3.52, 5.38, 2.6, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        double bv = -2;
        int root = -1;
        bool minor = false;

        for (int r = 0; r < 12; ++r)
            for (const bool mn : { false, true })
            {
                double ma = 0, mb = 0, n = 0, da = 0, db = 0;
                const auto rot = [&] (int i) { return (mn ? MIN : MAJ)[(i - r + 12) % 12]; };
                for (int i = 0; i < 12; ++i) { ma += ch[i]; mb += rot (i); }
                ma /= 12; mb /= 12;
                for (int i = 0; i < 12; ++i) { const double u = ch[i] - ma, v = rot (i) - mb; n += u * v; da += u * u; db += v * v; }
                const double c = n / std::sqrt (da * db != 0 ? da * db : 1);
                if (c > bv) { bv = c; root = r; minor = mn; }
            }

        if (root < 0 || bv < 0.55) return;
        out.keyRoot = root;
        out.keyMinor = minor;
        out.keyConfidence = bv;
    }

    void findFeatures (const F& x, double sr, const Pitch& pitch, Analysis& a)
    {
        const int N = (int) x.size();
        double pk = 0, ss = 0;
        int zc = 0, pkI = 0;

        for (int i = 0; i < N; ++i)
        {
            const double v = x[(size_t) i], m = std::abs (v);
            ss += v * v;
            if (m > pk) { pk = m; pkI = i; }
            if (i > 0 && (v >= 0) != (x[(size_t) i - 1] >= 0)) ++zc;
        }

        const int win = 2048;
        double cen = 0, cw = 0, flat = 0, lowE = 0, allE = 0;
        int fc = 0;

        if (N >= win)
        {
            const int lim = std::min (N, (int) std::floor (sr * 2)), hop = std::max (512, lim / 96), kl = (int) jsRound ((300 * win) / sr);

            stft (x.data(), lim, win, hop, [&] (const F& mag)
            {
                double s = 0, ws = 0, lg = 0, ar = 0;
                int cnt = 0;

                for (int k = 1; k < (int) mag.size(); ++k)
                {
                    const double m = mag[(size_t) k], p = m * m + 1e-12;
                    s += m; ws += m * k; lg += std::log (p); ar += p; ++cnt;
                    if (k <= kl) lowE += p;
                    allE += p;
                }

                if (s > 1e-4) { cen += (ws / s) * (sr / win) * s; cw += s; flat += std::exp (lg / cnt) / (ar / cnt); ++fc; }
            });
        }

        a.dur = N / sr;
        a.rms = std::sqrt (ss / std::max (1, N));
        a.peak = pk;
        a.centroid = cw != 0 ? cen / cw : 1000;
        a.flatness = fc != 0 ? flat / fc : 0.5;
        a.zcr = (double) zc / std::max (1, N) * sr;
        a.attack = pkI / sr;
        const double pc = pitch.confidence, low = allE > 0 ? lowE / allE : 0;

        if (a.dur < 0.8)
            a.category = a.centroid < 450 || low > 0.6 ? "BOMBO" : a.centroid > 5000 && low < 0.02 ? "PLATO" : pc > 0.9 ? "TONAL" : "CAJA";
        else if (a.bpm != 0 && a.dur > 1.5 && a.slices.size() >= 4 && pc < 0.9)
            a.category = "LOOP";
        else
            a.category = pc > 0.75 ? "TONAL" : "TEXTURA";

        a.mx = clamp (std::log2 (std::max (60.0, a.centroid) / 60) / std::log2 (10000.0 / 60), 0, 1);
        a.my = clamp (pc * 0.7 + (1 - std::min (1.0, a.flatness * 2)) * 0.3, 0, 1);
    }
}

Analysis analyseForLibrary (const Sample& smp)
{
    const int N = smp.length();
    const double sr = smp.sampleRate;
    F m (smp.left);

    if (! smp.isMono())
        for (int i = 0; i < N; ++i)
            m[(size_t) i] = (float) (((double) smp.left[(size_t) i] + smp.right[(size_t) i]) * 0.5);

    Analysis a;
    const double dur = N / sr;
    const auto pitch = findPitch (m.data(), N, sr);
    a.slices = dur > 0.25 ? slicesFrom (m, sr) : D { 0 };
    a.bpm = a.slices.size() < 4 || dur < 2 ? 0 : findBpm (m, sr);
    if (dur >= 1.5) findKey (m, sr, a);
    findFeatures (m, sr, pitch, a);

    if (pitch.confidence > 0.7 && pitch.hz > 30)
    {
        const double note = 69 + 12 * std::log2 (pitch.hz / 440);
        a.root = (int) jsRound (note);
        a.cents = (int) jsRound ((note - a.root) * 100);
    }

    const int nb = 64;
    a.mini.assign ((size_t) nb * 2, 0.0f);

    for (int b = 0; b < nb; ++b)
    {
        const int from = (int) ((int64_t) b * N / nb), to = std::max (from + 1, (int) ((int64_t) (b + 1) * N / nb));
        float lo = 0, hi = 0;
        for (int i = from; i < to && i < N; ++i) { lo = std::min (lo, m[(size_t) i]); hi = std::max (hi, m[(size_t) i]); }
        a.mini[(size_t) b * 2] = lo;
        a.mini[(size_t) b * 2 + 1] = hi;
    }

    return a;
}
}
