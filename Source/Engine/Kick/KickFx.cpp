// Rack de efectos del máster de Kickopotamus: traducción de B.FX y B.fxChain

#include "KickCore.h"

#include <algorithm>

namespace valley::kick
{

namespace
{
    inline float f32 (double v)  { return (float) v; }

    using Pair = std::pair<F32, F32>;

    /** each(): el mismo proceso a cada canal */
    template <typename Fn>
    Pair each (const F32& L, const F32& R, Fn fn)  { return { fn (L), fn (R) }; }

    //==============================================================================
    // 1. DISTORSIÓN
    Pair dist (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const double modo = p ("modo", 0), drive = p ("drive", 12), enfF = p ("enfF", 800), enfG = p ("enfG", 0), prot = p ("prot", 20),
                     tono = p ("tono", 20000), sal = p ("sal", 0);
        const int mode = (int) iround (modo);
        const double g = db2g (sal);

        return each (L, R, [&] (const F32& x)
        {
            F32 lo, hi;
            bool hasLo = false;
            if (prot > 24) { auto s = lr4 (x, c.sr, prot); lo = std::move (s.first); hi = std::move (s.second); hasLo = true; }
            else hi = x;

            if (std::abs (enfG) > 0.05) biquad (hi, bq::peak (c.sr, enfF, 1, enfG));
            F32 y = shape (hi, mode, drive);
            if (tono < 19500) lowpass (y, c.sr, tono, 0.7071, 12);
            if (mode == 2 || mode == 6 || mode == 8) dcBlock (y, c.sr, 6);
            for (size_t i = 0; i < y.size(); ++i) y[i] = f32 ((double) y[i] * g + (hasLo ? (double) lo[i] : 0.0));
            return y;
        });
    }

    //==============================================================================
    // 2. ECUALIZADOR de 6 bandas (B.eqCoefs)
    Pair eq (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        static const double EQD[6][4] = { { 4, 28, 0, 0.7 }, { 2, 60, 0, 0.7 }, { 1, 250, 0, 1.2 }, { 1, 900, 0, 1.2 }, { 1, 3500, 0, 1.2 }, { 3, 9000, 0, 0.7 } };
        std::vector<Bq> cs;
        const double sr = c.sr;

        for (int b = 0; b < 6; ++b)
        {
            const std::string s = std::to_string (b);
            const long long t = iround (p (("t" + s).c_str(), EQD[b][0]));
            const double f = p (("f" + s).c_str(), EQD[b][1]), g = p (("g" + s).c_str(), EQD[b][2]), q = p (("q" + s).c_str(), EQD[b][3]);
            if (t == 0) continue;

            if (t == 1) { if (std::abs (g) > 0.02) cs.push_back (bq::peak (sr, f, q, g)); }
            else if (t == 2) { if (std::abs (g) > 0.02) cs.push_back (bq::ls (sr, f, jmin (q, 1.2), g)); }
            else if (t == 3) { if (std::abs (g) > 0.02) cs.push_back (bq::hs (sr, f, jmin (q, 1.2), g)); }
            else if (t == 4) { cs.push_back (bq::hp (sr, f, q)); cs.push_back (bq::hp (sr, f, 0.7071)); }
            else if (t == 5) { cs.push_back (bq::lp (sr, f, q)); cs.push_back (bq::lp (sr, f, 0.7071)); }
            else cs.push_back (bq::notch (sr, f, q));
        }

        return each (L, R, [&] (const F32& x) { F32 y = x; for (auto& k : cs) biquad (y, k); return y; });
    }

    //==============================================================================
    // 3. MID / SIDE
    Pair ms (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const double mid = p ("mid", 0), side = p ("side", 0), mono = p ("mono", 120), ens = p ("ens", 0), ensF = p ("ensF", 1200), aire = p ("aire", 0);
        const size_t n = L.size();
        F32 M (n), S (n);

        for (size_t i = 0; i < n; ++i) { M[i] = f32 (((double) L[i] + (double) R[i]) * 0.5); S[i] = f32 (((double) L[i] - (double) R[i]) * 0.5); }

        if (ens > 0.005)
        {
            F32 h = M;
            highpass (h, c.sr, ensF, 0.7071, 24);
            const size_t d = (size_t) iround (c.sr * 0.0093), d2 = (size_t) iround (c.sr * 0.0147);
            for (size_t i = d2; i < n; ++i) S[i] = f32 ((double) S[i] + ((double) h[i - d] * 0.65 - (double) h[i - d2] * 0.45) * ens);
        }

        if (mono > 21) highpass (S, c.sr, mono, 0.7071, 24);
        if (aire > 0.05) biquad (S, bq::hs (c.sr, 5000, 0.7, aire));

        const double gm = db2g (mid), gs = db2g (side);
        F32 l (n), r (n);
        for (size_t i = 0; i < n; ++i) { l[i] = f32 ((double) M[i] * gm + (double) S[i] * gs); r[i] = f32 ((double) M[i] * gm - (double) S[i] * gs); }
        return { std::move (l), std::move (r) };
    }

    //==============================================================================
    // 4. MOLDEADOR: curva de volumen a lo largo del tiempo
    Pair molde (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        static const std::vector<std::pair<double, double>> bombeo = { { 0, 1 }, { 0.04, 1 }, { 0.1, 0.15 }, { 0.45, 0.85 }, { 0.7, 1 }, { 1, 1 } };
        const double prof = p ("prof", 1), suave = p ("suave", 0.6), largo = p ("largo", 1);
        const auto& pts = p.hasPts ? p.pts : bombeo;
        const size_t n = L.size();
        F32 g (n);
        const double bN = c.beat * largo;

        for (size_t i = 0; i < n; ++i) g[i] = f32 (1 - prof * (1 - shapeAt (pts, jsMod ((double) i, bN) / bN, suave)));

        return each (L, R, [&] (const F32& x)
        {
            F32 y (n);
            for (size_t i = 0; i < n; ++i) y[i] = f32 ((double) x[i] * (double) g[i]);
            return y;
        });
    }

    //==============================================================================
    // 5. TRANSITORIOS
    Pair transFx (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const double atq = p ("atq", 3), sost = p ("sost", 0), vel = p ("vel", 0.4);
        const size_t n = L.size();
        F32 m (n);
        for (size_t i = 0; i < n; ++i) m[i] = f32 (jmax (std::abs ((double) L[i]), std::abs ((double) R[i])));

        const F32 ef = follow (m, c.sr, 0.3 + vel * 3, 12 + vel * 50), es = follow (m, c.sr, 12 + vel * 45, 90 + vel * 260);
        const double ga = db2g (atq) - 1, gs = db2g (sost) - 1;
        F32 g (n);

        for (size_t i = 0; i < n; ++i)
        {
            const double f = ef[i], s = es[i], mx = jmax (jmax (f, s), 1e-7), a = f > s ? (f - s) / mx : 0, b = s > f ? (s - f) / mx : 0;
            g[i] = f32 (1 + ga * a + gs * b);
        }

        onePole (g, c.sr, 400, false);

        return each (L, R, [&] (const F32& x)
        {
            F32 y (n);
            for (size_t i = 0; i < n; ++i) y[i] = f32 ((double) x[i] * (double) g[i]);
            return y;
        });
    }

    //==============================================================================
    // 6. FINALIZADOR: realce de graves, graves en mono y recortador
    Pair finalFx (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const double real = p ("real", 0), realF = p ("realF", 70), mono = p ("mono", 150), modo = p ("modo", 0), emp = p ("emp", 3);
        F32 l = L, r = R;
        const size_t n = l.size();

        if (real > 0.05) { const Bq k = bq::ls (c.sr, realF, 0.8, real); biquad (l, k); biquad (r, k); }

        if (mono > 21)
        {
            F32 S (n);
            for (size_t i = 0; i < n; ++i)
            {
                S[i] = f32 (((double) l[i] - (double) r[i]) * 0.5);
                l[i] = f32 (((double) l[i] + (double) r[i]) * 0.5);
            }

            highpass (S, c.sr, mono, 0.7071, 24);

            for (size_t i = 0; i < n; ++i)
            {
                const double m = l[i];
                l[i] = f32 (m + (double) S[i]);
                r[i] = f32 (m - (double) S[i]);
            }
        }

        const bool md = iround (modo) != 0;

        auto sh = [&] (const F32& x)
        {
            if (md) return shape (x, 1, emp);

            // Recorte suave: lineal hasta -2,5 dB y rodilla hasta el techo
            const double g = db2g (emp), k = 0.75, w = 1 - k;
            F32 u = up4 (x);

            for (auto& s : u)
            {
                const double v = (double) s * g, a = v < 0 ? -v : v;
                if (a > k) { const double e = (a - k) / w, o = k + w * e / (1 + e); s = f32 (v < 0 ? -o : o); }
                else s = f32 (v);
            }

            return down4 (u);
        };

        return { sh (l), sh (r) };
    }

    //==============================================================================
    // 7. MULTIBANDA: compresión hacia arriba y hacia abajo en tres bandas
    Pair multi (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const double prof = p ("prof", 0.4), tiempo = p ("tiempo", 0.4), arriba = p ("arriba", 0.5), abajo = p ("abajo", 0.6),
                     x1 = p ("x1", 120), x2 = p ("x2", 2500), gL = p ("gL", 0), gM = p ("gM", 0), gH = p ("gH", 0);
        const size_t n = L.size();
        const auto bl = split3 (L, c.sr, x1, x2), br = split3 (R, c.sr, x1, x2);
        const double gs[3] = { db2g (gL), db2g (gM), db2g (gH) };
        F32 l (n), r (n);
        const double tm = 0.4 + tiempo * 3;
        const double atk[3] = { 8, 3, 1 }, rel[3] = { 90, 50, 25 }, TD[3] = { -9, -14, -20 }, TU[3] = { -26, -32, -38 };

        for (int b = 0; b < 3; ++b)
        {
            F32 m (n);
            for (size_t i = 0; i < n; ++i) m[i] = f32 (jmax (std::abs ((double) bl[(size_t) b][i]), std::abs ((double) br[(size_t) b][i])));

            const F32 e = follow (m, c.sr, atk[b] * tm, rel[b] * tm);
            const double Td = TD[b], Tu = TU[b];
            F32 g (n);

            for (size_t i = 0; i < n; ++i)
            {
                const double d = 20 * std::log10 ((double) e[i] + 1e-9);
                double gd = 0;
                if (d > Td) gd = -(d - Td) * 0.75 * abajo;
                else if (d < Tu && d > -70) gd = jmin (18, (Tu - d) * 0.6) * arriba * clamp ((d + 70) / 20, 0, 1);
                g[i] = f32 (std::pow (10.0, gd * prof / 20) * gs[b]);
            }

            onePole (g, c.sr, 300, false);

            for (size_t i = 0; i < n; ++i)
            {
                l[i] = f32 ((double) l[i] + (double) bl[(size_t) b][i] * (double) g[i]);
                r[i] = f32 ((double) r[i] + (double) br[(size_t) b][i] * (double) g[i]);
            }
        }

        return { std::move (l), std::move (r) };
    }

    //==============================================================================
    // 8. FILTRO con barrido al compás
    Pair filtro (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const double ptipo = p ("tipo", 0), corte = p ("corte", 2000), reso = p ("reso", 0.2), env = p ("env", 0), eDec = p ("eDec", 120);
        const long long t = iround (ptipo);
        const double sr = c.sr, bN = c.beat, q = 0.6 + reso * reso * 14, dec = eDec * sr / 1000;
        const size_t n = L.size();

        auto fc = [&] (size_t i) { return clamp (corte * std::pow (2.0, env * std::exp (-jsMod ((double) i, bN) / dec)), 20, sr * 0.45); };

        return each (L, R, [&] (const F32& x)
        {
            F32 y (n);

            if (t <= 5)
            {
                Svf a (sr), b (sr);
                const bool two = t == 1 || t == 3;

                for (size_t i = 0; i < n; ++i)
                {
                    if ((i & 15) == 0) { const double f = fc (i); a.set (f, q); b.set (f, 0.7071); }
                    a.tick (x[i]);
                    double v = t <= 1 ? a.lp : t <= 3 ? a.hp : t == 4 ? a.bp * a.k : (double) x[i] - a.k * a.bp;
                    if (two) { b.tick (v); v = t == 1 ? b.lp : b.hp; }
                    y[i] = f32 (v);
                }
            }
            else if (t <= 7)
            {
                // Peine con realimentación
                F32 buf (4096);
                const double fb = (t == 6 ? 1 : -1) * (0.3 + reso * 0.65);
                long long w = 0;

                for (size_t i = 0; i < n; ++i)
                {
                    const double d = clamp (sr / fc (i), 2, 4000), rp = (double) w - d, i0 = std::floor (rp), fr = rp - i0;
                    const long long ii = (long long) i0;
                    const double v = (double) buf[(size_t) ((ii + 8192) & 4095)] * (1 - fr) + (double) buf[(size_t) ((ii + 8193) & 4095)] * fr;
                    const double o = (double) x[i] + v * fb;
                    buf[(size_t) (w & 4095)] = f32 (o);
                    ++w;
                    y[i] = f32 (o * (1 - std::abs (fb) * 0.5));
                }
            }
            else
            {
                // Fáser de 6 etapas
                F32 z (6);
                double last = 0;

                for (size_t i = 0; i < n; ++i)
                {
                    const double tn = std::tan (PI * fc (i) / sr), a = (tn - 1) / (tn + 1);
                    double v = (double) x[i] + last * reso * 0.85;

                    for (size_t k = 0; k < 6; ++k)
                    {
                        const double o = a * v + (double) z[k];
                        z[k] = f32 (v - a * o);
                        v = o;
                    }

                    last = v;
                    y[i] = f32 (((double) x[i] + v) * 0.5);
                }
            }

            return y;
        });
    }

    //==============================================================================
    // 9. SALA: reverb por convolución con puerta al compás (solo efecto: se mezcla encima)
    Pair sala (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const double tam = p ("tam", 0.5), ppre = p ("pre", 5), damp = p ("damp", 0.5), php = p ("hp", 200), plp = p ("lp", 9000),
                     puerta = p ("puerta", 2), duck = p ("duck", 0.5), ancho = p ("ancho", 0.8), vari = p ("vari", 1);
        const double sr = c.sr, bN = c.beat;
        const size_t n = L.size();
        const int per = c.per;
        const int pre = (int) iround (ppre * sr / 1000);

        F32 mono (n);
        for (size_t i = 0; i < n; ++i) mono[i] = f32 (((double) L[i] + (double) R[i]) * 0.5);

        auto run = [&] (double seed)
        {
            const F32 ir = makeIR (sr, tam, seed, damp, sr * 0.42);
            F32 y (n);

            if (per != 0)
            {
                F32 f ((size_t) per);
                for (size_t i = 0; i < ir.size(); ++i) f[i % (size_t) per] = f32 ((double) f[i % (size_t) per] + (double) ir[i]);
                const F32 src (mono.begin(), mono.begin() + (long) std::min (n, (size_t) per));
                const F32 w = convolve (src, f, 2 * per);

                for (int i = 0; i < 2 * per; ++i)
                {
                    const double v = w[(size_t) i];
                    for (size_t k = (size_t) ((i + pre) % per); k < n; k += (size_t) per) y[k] = f32 ((double) y[k] + v);
                }
            }
            else
            {
                const F32 h = ir.size() > n ? F32 (ir.begin(), ir.begin() + (long) n) : ir;
                const F32 w = convolve (mono, h, (int) n);
                for (size_t i = 0; i + (size_t) pre < n; ++i) y[i + (size_t) pre] = w[i];
            }

            biquad (y, bq::hp (sr, php, 0.7071));
            biquad (y, bq::lp (sr, plp, 0.7071));

            for (size_t i = 0; i < n; ++i)
            {
                const double x = jsMod ((double) i, bN) / bN;
                double g = 1 - duck * (1 - duckCurve (x, 0.06, 0.35, 1.3, 1));

                if (puerta < 1.99)
                {
                    const double pos = (double) i / bN, gp = per != 0 ? x : pos;
                    if (gp > puerta) g = 0;
                    else if (puerta - gp < 0.02) g *= (puerta - gp) / 0.02;
                }

                y[i] = f32 ((double) y[i] * (g * 1.4));
            }

            return y;
        };

        const double sd = (double) iround (vari);
        const F32 a = run (sd);
        const F32 b = ancho > 0.01 ? run (sd + 200) : a;
        const double w = ancho * 0.5;
        F32 l (n), r (n);

        for (size_t i = 0; i < n; ++i)
        {
            l[i] = f32 ((double) a[i] * (1 - w) + (double) b[i] * w);
            r[i] = f32 ((double) a[i] * (1 - w) - (double) b[i] * w);
        }

        return { std::move (l), std::move (r) };
    }
}

namespace
{
    //==============================================================================
    // ECO (Suricaja): retardo al tempo con realimentación, filtros dentro del bucle y rebote entre lados
    const double ECODIV[] = { 1.0 / 6, 0.25, 1.0 / 3, 0.375, 0.5, 2.0 / 3, 0.75, 1, 1.5, 2 };

    Pair eco (const F32& L, const F32& R, const Params& p, const FxContext& c)
    {
        const size_t n = L.size();
        const long long di = std::clamp (iround (p ("div", 4)), 0LL, 9LL);
        const int d = (int) std::max (1LL, iround (ECODIV[di] * c.beat));
        const double fb = p ("fb", 0.4), pp = p ("ancho", 0.6);
        F32 wL (n), wR (n);
        const Bq ch = bq::hp (c.sr, p ("hp", 300), 0.7071), cl = bq::lp (c.sr, p ("lp", 6000), 0.7071);
        double z[8] = {};

        // Paso alto y paso bajo en serie, con su estado (forma directa II traspuesta)
        auto run = [&] (double v, int k)
        {
            double y = ch.b0 * v + z[k]; z[k] = ch.b1 * v - ch.a1 * y + z[k + 1]; z[k + 1] = ch.b2 * v - ch.a2 * y; v = y;
            y = cl.b0 * v + z[k + 2]; z[k + 2] = cl.b1 * v - cl.a1 * y + z[k + 3]; z[k + 3] = cl.b2 * v - cl.a2 * y;
            return y;
        };

        for (size_t i = (size_t) d; i < n; ++i)
        {
            const size_t j = i - (size_t) d;
            const double l = L[j], r = R[j], m = (l + r) * 0.5, il = (1 - pp) * l + pp * m, ir = (1 - pp) * r;
            const double a = run (il + fb * ((1 - pp) * (double) wL[j] + pp * (double) wR[j]), 0);
            wL[i] = f32 (a);
            wR[i] = f32 (run (ir + fb * ((1 - pp) * (double) wR[j] + pp * (double) wL[j]), 4));
        }

        return { std::move (wL), std::move (wR) };
    }
}

//==============================================================================
void fxChain (F32& L, F32& R, const std::vector<FxSlot>& chain, const FxContext& c)
{
    for (auto& f : chain)
    {
        if (! f.on) continue;

        Pair o;
        bool wetOnly = false;

        if (f.type == "dist") o = dist (L, R, f.p, c);
        else if (f.type == "eq") o = eq (L, R, f.p, c);
        else if (f.type == "ms") o = ms (L, R, f.p, c);
        else if (f.type == "molde") o = molde (L, R, f.p, c);
        else if (f.type == "trans") o = transFx (L, R, f.p, c);
        else if (f.type == "final") o = finalFx (L, R, f.p, c);
        else if (f.type == "multi") o = multi (L, R, f.p, c);
        else if (f.type == "filtro") o = filtro (L, R, f.p, c);
        else if (f.type == "sala") { o = sala (L, R, f.p, c); wetOnly = true; }
        else if (f.type == "eco") { o = eco (L, R, f.p, c); wetOnly = true; }
        else continue;

        const double mix = clamp (f.mix, 0, 1);
        const size_t n = L.size();

        if (wetOnly)
        {
            for (size_t i = 0; i < n; ++i)
            {
                L[i] = f32 ((double) L[i] + (double) o.first[i] * mix * 2);
                R[i] = f32 ((double) R[i] + (double) o.second[i] * mix * 2);
            }
        }
        else if (mix >= 0.999)
        {
            L = std::move (o.first);
            R = std::move (o.second);
        }
        else
        {
            for (size_t i = 0; i < n; ++i)
            {
                L[i] = f32 ((double) L[i] * (1 - mix) + (double) o.first[i] * mix);
                R[i] = f32 ((double) R[i] * (1 - mix) + (double) o.second[i] * mix);
            }
        }
    }
}

}
