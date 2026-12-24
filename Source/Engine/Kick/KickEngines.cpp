// Motores de las capas de Kickopotamus: traducción de B.ENG (golpe, crunch, trans, rumble, realce, muestra).
// Las de Suricaja están en Engine/Caja/CajaEngines.cpp.

#include "KickCore.h"

#include <algorithm>

namespace valley::kick
{

namespace
{
    // Ritmos del movimiento (B.DIVS), ecos del rumble (B.ECOS) y patrones del realce (B.PATS)
    const double DIVS[] = { 2, 3, 4, 6, 8, 12, 16, 24 };
    const double ECOS[] = { 0, 0.25, 1.0 / 3, 0.375, 0.5 };
    const double PATS[][2] = { { 0, 0 }, { 0.25, 0 }, { 0.5, 0.5 }, { 1.0 / 3, 0 }, { 0.125, 0 }, { 0.25, 0.25 } };

    template <typename T, size_t N>
    const T& at (const T (&arr)[N], long long i)  { return arr[(size_t) std::clamp (i, 0LL, (long long) N - 1)]; }

    inline float f32 (double v)  { return (float) v; }

    //==============================================================================
    // GOLPE: el cuerpo, un seno que baja de tono muy rápido hasta la nota
    void golpe (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double pA = p ("pA", 30), pT = p ("pT", 35), cA = p ("cA", 18), cT = p ("cT", 2.5), fase = p ("fase", 0),
                     pAa = p ("aA", 0.3), pAh = p ("aH", 10), pAd = p ("aD", 220), aC = p ("aC", 1.6), forma = p ("forma", 0.15);

        const double sr = c.sr, ts = c.ts;
        const int n = c.n;
        F32 y ((size_t) n);

        const double t1 = jmax (1e-4, pT * ts / 1000), t2 = jmax (5e-5, cT * ts / 1000);
        const double aA = pAa * ts / 1000, aH = pAh * ts / 1000, aD = jmax (0.005, pAd * ts / 1000);
        const double k = forma > 0.001 ? 0.2 + forma * forma * 14 : 0, kn = k != 0 ? 1 / std::tanh (k) : 1;
        const double d1 = std::exp (-1 / (t1 * sr)), d2 = std::exp (-1 / (t2 * sr)), fmax = sr * 0.45;
        double e1 = pA, e2 = cA, ph = fase / 360;
        const int end = (int) std::min ((double) n, std::ceil ((aA + aH + aD) * sr));

        for (int i = 0; i < end; ++i)
        {
            const double t = i / sr;
            double f = c.f0 * std::pow (2.0, (e1 + e2) / 12);
            if (f > fmax) f = fmax;
            e1 *= d1; e2 *= d2;
            double s = std::sin (TAU * ph);
            ph += f / sr;
            if (k != 0) s = std::tanh (k * s) * kn;

            double a;
            if (t < aA) a = 0.5 - 0.5 * std::cos (PI * t / aA);
            else if (t < aA + aH) a = 1;
            else { const double x = (t - aA - aH) / aD; a = x >= 1 ? 0 : std::pow (1 - x, aC); }

            y[(size_t) i] = f32 (s * a);
        }

        o.L = std::move (y);
    }

    //==============================================================================
    // CRUNCH: la cola distorsionada y afinada (psy, reverse bass, zaag)
    void crunch (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double oct = p ("oct", 0), pd = p ("pd", 0), ruido = p ("ruido", 0), pA = p ("pA", 12), ppT = p ("pT", 60), drop = p ("drop", 0),
                     notas = p ("notas", 1), paso = p ("paso", 0.25), ini = p ("ini", 0.12), fin = p ("fin", 0.97), gate = p ("gate", 0.9),
                     acento = p ("acento", 1), patk = p ("atk", 4), atkC = p ("atkC", 1), dec = p ("dec", 0.4), caida = p ("caida", 0.5),
                     prel = p ("rel", 12), corte = p ("corte", 20000), fEnv = p ("fEnv", 0), pfDec = p ("fDec", 60), reso = p ("reso", 0.2),
                     mvDiv = p ("mvDiv", 4), mvS = p ("mvS", 0), mvA = p ("mvA", 0), mvF = p ("mvF", 0), mvC = p ("mvC", 0), preD = p ("preD", 6),
                     e1F = p ("e1F", 700), e1G = p ("e1G", 9), e1Q = p ("e1Q", 1.2), d1M = p ("d1M", 1), d1D = p ("d1D", 24), asim = p ("asim", 0.15),
                     psub = p ("sub", 0.6), cuerpo = p ("cuerpo", 0);

        // Notas dentro del tiempo (crunch.notes)
        struct Note { double s, e, v; };
        std::vector<Note> notes;
        {
            const double bt = c.beat * c.ts, lim = fin * bt;
            const long long N = iround (notas);

            for (long long k = 0; k < N; ++k)
            {
                const double s = (ini + (double) k * paso) * bt;
                if (s >= lim - 8) break;
                double e = N > 1 ? s + paso * gate * bt : lim;
                if (e > lim) e = lim;
                notes.push_back ({ s, e, N > 1 && k == 0 ? acento : 1 });
            }
        }

        const int OS = 4;
        const double sr = c.sr * OS;
        const int n = c.n * OS;
        for (auto& q : notes) { q.s = jsRound (q.s * OS); q.e = jsRound (q.e * OS); }

        F32 y ((size_t) n), sub ((size_t) c.n);
        const double f0 = c.f0 * std::pow (2.0, jsRound (oct)), fmax = c.sr * 0.45;
        const double pT = jmax (1e-4, ppT * c.ts / 1000), atk = jmax (2e-4, patk * c.ts / 1000), rel = jmax (5e-4, prel / 1000), fDec = jmax (1e-3, pfDec * c.ts / 1000);
        const bool useLP = corte < 19000 || fEnv > 0.01, useBell = e1G > 0.05;
        Svf lp (sr), lp2 (sr), bell (sr), pf1 (sr);
        const double qLP = 0.6 + reso * reso * 9, A = std::pow (10.0, e1G / 40), mB = (A * A - 1) / (e1Q * A);
        const ShapeFn fn ((int) iround (d1M), db2g (d1D));
        const double g = db2g (d1D), rate = at (DIVS, iround (mvDiv)) * c.sr / c.beat;
        const bool useMv = mvA > 0.005 || mvF > 0.01 || mvC > 0.01, usePost = mvC > 0.01;
        const double gp = db2g (preD);
        const bool usePre = preD > 0.05;
        const double bias = asim * 0.8, fb = fn (bias), nb = 1 / (1 + std::abs (fb));
        const bool usePD = pd > 0.001;
        const double d = 0.5 - 0.49 * clamp (pd, 0, 1);
        Rng rn (c.seed + 77);
        const int sS = (int) iround (mvS);

        long long ni = -1;
        const Note* nt = nullptr;
        double ph = 0, phS = 0, len = 0, inc = 0, aPre = 0, aPost = 0, l = 1;
        const double subK = std::pow (2.0, -jsRound (oct));

        for (int i = 0; i < n; ++i)
        {
            bool fresh = false;

            while (ni + 1 < (long long) notes.size() && i >= notes[(size_t) (ni + 1)].s)
            {
                ++ni; nt = &notes[(size_t) ni]; ph = 0; phS = 0; len = (nt->e - nt->s) / sr; fresh = true;
            }

            if (nt == nullptr || i >= nt->e)
            {
                if (useLP) { lp.tick (0); lp2.tick (0); }
                if (useBell) bell.tick (0);
                continue;
            }

            if (fresh || (i & 3) == 0)
            {
                // Control: tono, envolventes, movimiento y filtros
                const double tn = (i - nt->s) / sr, x = tn / len, tr = (nt->e - i) / sr;
                double f = f0 * std::pow (2.0, (pA * std::exp (-tn / pT) + drop * x * x) / 12);
                if (f > fmax) f = fmax;
                inc = f / sr;

                const double att = tn < atk ? std::pow (tn / atk, atkC) : 1, xs = tn < atk ? 1 : jmax (0, 1 - (tn - atk) / jmax (1e-4, len - atk));
                aPre = att * (dec > 0.001 ? std::pow (xs, dec) : 1) * nt->v;
                aPost = att * (caida > 0.001 ? std::pow (xs, caida) : 1) * (tr < rel ? tr / rel : 1) * jmin (1, nt->v);

                if (useMv) { l = lfo (tn * rate, sS); aPre *= 1 - mvA * (1 - l); }
                if (useLP && (fresh || (i & 7) == 0)) { const double fc = jmin (corte * std::pow (2.0, fEnv * std::exp (-tn / fDec)), sr * 0.2); lp.set (fc, qLP); lp2.set (fc, 0.707); }
                if (useBell && (fresh || (i & 7) == 0)) bell.set (e1F * (useMv ? std::pow (2.0, mvF * (l - 0.5)) : 1), e1Q * A);
                if (usePost && (fresh || (i & 7) == 0)) pf1.set (15000 * std::pow (2.0, -mvC * (1 - l)), 1.1);
                sub[(size_t) (i >> 2)] = f32 (std::sin (TAU * phS) * aPost);
            }

            const double pf = ph - std::floor (ph);
            ph += inc; phS += inc * subK;

            // Oscilador: seno que la distorsión de fase lleva hacia una sierra
            double s;
            if (usePD)
            {
                double q = pf + d * 0.5;
                if (q >= 1) q -= 1;
                const double pw = q < d ? 0.5 * q / d : 0.5 + 0.5 * (q - d) / (1 - d);
                s = -std::cos (TAU * pw);
            }
            else
            {
                s = std::sin (TAU * pf);
            }

            if (ruido > 0.001) s = s * (1 - ruido * 0.6) + (rn() * 2 - 1) * ruido;
            s *= aPre;
            if (useLP) { lp.tick (s); lp2.tick (lp.lp); s = lp2.lp; }
            if (usePre) s = std::tanh (s * gp);
            if (useBell) { bell.tick (s); s += mB * bell.bp; }
            s = (fn (s * g + bias) - fb) * nb;
            if (usePost) { pf1.tick (s); s = pf1.lp; }
            y[(size_t) i] = f32 (s * aPost);
        }

        o.L = down4 (y);
        if (asim > 0.01) dcBlock (o.L, c.sr, 12);

        // El sub limpio y el estante de graves se añaden después del COLOR de la capa
        if (psub > 0.001) { gain (sub, psub); o.post = std::move (sub); o.hasPost = true; }
        o.shelf = std::abs (cuerpo) > 0.05 ? cuerpo : 0;
    }

    //==============================================================================
    // TRANSITORIO: clic, tok, zaag, top de golpe, percusión o ruido
    void trans (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double ptipo = p ("tipo", 0), freq = p ("freq", 2500), sw = p ("sw", 12), pdec = p ("dec", 12), dur = p ("dur", 0.3),
                     ruido = p ("ruido", 0.3), tono = p ("tono", 5000), pnDec = p ("nDec", 8), ancho = p ("ancho", 0.3);

        const int OS = 4;
        const double sr = c.sr * OS, ts = c.ts;
        const long long tipo = iround (ptipo);
        const double dec = pdec * ts / 1000, nDec = pnDec * ts / 1000;
        const int n = (int) std::min ((double) c.n * OS, std::ceil (jmax (dec, nDec) * sr * 1.05) + 64);
        F32 y ((size_t) std::max (0, n));
        const double fmax = c.sr * 0.45, k = 0.3 + dur * dur * 16, kn = 1 / std::tanh (k);
        const double swT = jmax (2e-4, dec * (tipo == 3 ? 0.33 : 0.22));
        double ph = 0, ph2 = 0;

        for (int i = 0; i < n; ++i)
        {
            const double t = i / sr, x = t / dec;
            if (x >= 1) break;
            double f = freq * std::pow (2.0, sw * std::exp (-t / swT) / 12);
            if (f > fmax) f = fmax;
            ph += f / sr;

            double s;
            const double pf = ph - std::floor (ph);
            if (tipo == 2) s = 1 - 2 * pf;
            else if (tipo == 4) { ph2 += f * 1.593 / sr; s = 0.62 * std::sin (TAU * ph) + 0.38 * std::sin (TAU * ph2); }
            else s = std::sin (TAU * ph);

            const double a = tipo == 1 || tipo == 4 ? std::pow (1 - x, 2.2) : std::pow (1 - x, 3) * (t < 0.0002 ? t / 0.0002 : 1);
            y[(size_t) i] = f32 (std::tanh (k * s * a) * kn);
        }

        F32 od = down4 (y);
        if (tipo == 3) highpass (od, c.sr, freq * 0.9, 0.7, 24);
        else if (tipo == 2) highpass (od, c.sr, jmin (freq, 900) * 0.8, 0.7, 12);

        F32 L ((size_t) c.n), R ((size_t) c.n);
        const double tg = tipo == 5 ? 0 : 1 - ruido * 0.5;
        for (size_t i = 0; i < od.size() && i < (size_t) c.n; ++i) { L[i] = f32 ((double) od[i] * tg); R[i] = f32 ((double) od[i] * tg); }

        const double ng = tipo == 5 ? 1 : ruido;

        if (ng > 0.001)
        {
            const int m = (int) std::min ((double) c.n, std::ceil (nDec * c.sr) + 32);

            auto mk = [&] (double seed)
            {
                F32 z = noise (m, seed, c.sr);
                biquad (z, bq::bp (c.sr, tono, 0.9));
                biquad (z, bq::hp (c.sr, tono * 0.4, 0.7));

                for (int i = 0; i < m; ++i)
                {
                    const double x = i / (nDec * c.sr);
                    z[(size_t) i] = f32 ((double) z[(size_t) i] * (x >= 1 ? 0 : std::pow (1 - x, 3) * (i < 6 ? i / 6.0 : 1) * 2.6));
                }

                return z;
            };

            const F32 a = mk (c.seed + 3);
            const F32 b = ancho > 0.01 ? mk (c.seed + 4) : a;
            const double w = ancho * 0.5;

            for (int i = 0; i < m; ++i)
            {
                const double av = a[(size_t) i], bv = b[(size_t) i];
                L[(size_t) i] = f32 ((double) L[(size_t) i] + (av * (1 - w) + bv * w) * ng);
                R[(size_t) i] = f32 ((double) R[(size_t) i] + (av * (1 - w) - bv * w) * ng);
            }
        }

        o.L = std::move (L);
        o.R = std::move (R);
    }

    //==============================================================================
    // RUMBLE: golpe fantasma → reverb → paso bajo → saturación → bombeo
    void rumble (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double gDec = p ("gDec", 160), gSw = p ("gSw", 14), eco = p ("eco", 0), ecoFb = p ("ecoFb", 0.5), rev = p ("rev", 1.1),
                     ppre = p ("pre", 0), damp = p ("damp", 0.5), seco = p ("seco", 0), vari = p ("vari", 1), corte = p ("corte", 140),
                     reso = p ("reso", 0.25), tonal = p ("tonal", 0.5), satM = p ("satM", 0), sat = p ("sat", 12), duck = p ("duck", 1),
                     dHold = p ("dHold", 0.12), dRise = p ("dRise", 0.3), dC = p ("dC", 1.4), cola = p ("cola", 1), psub = p ("sub", 0);

        const double sr = c.sr, bt = c.beat * c.ts;
        const int n = c.n;
        const int per = c.loop ? (int) iround (c.beat * c.lenBeats) : 0;

        // 1. Golpe fantasma con sus ecos
        const double gD = gDec * c.ts / 1000, step = at (ECOS, iround (eco)) * bt;
        const int reps = step > 0 && ecoFb > 0.02 ? (int) jmin (10, std::ceil (std::log (0.03) / std::log (ecoFb))) : 0;
        const int sLen = (int) std::ceil (gD * sr + reps * step) + 8;
        F32 src ((size_t) sLen);
        double ph = 0;
        const int gl = (int) std::ceil (gD * sr);
        F32 one ((size_t) gl);

        for (int i = 0; i < gl; ++i)
        {
            const double t = i / sr, x = t / gD;
            ph += c.f0 * std::pow (2.0, gSw * std::exp (-t / 0.012) / 12) / sr;
            one[(size_t) i] = f32 (std::sin (TAU * ph) * std::pow (1 - x, 1.8));
        }

        for (int k = 0; k <= reps; ++k)
        {
            const long long off = iround (k * step);
            const double g = std::pow (ecoFb, k);
            for (long long i = 0; i < gl && off + i < sLen; ++i)
                src[(size_t) (off + i)] = f32 ((double) src[(size_t) (off + i)] + (double) one[(size_t) i] * g);
        }

        // 2. Reverb por convolución; en bucle todo se pliega al largo del bucle (régimen permanente)
        const F32 ir = makeIR (sr, rev, (double) iround (vari), damp, 6000);
        const int pre = (int) iround (ppre * sr / 1000);

        auto fold = [] (const F32& x, int N)
        {
            F32 z ((size_t) N);
            if ((int) x.size() <= N) { std::copy (x.begin(), x.end(), z.begin()); return z; }
            for (size_t i = 0; i < x.size(); ++i) z[i % (size_t) N] = f32 ((double) z[i % (size_t) N] + (double) x[i]);
            return z;
        };

        F32 y;

        if (per != 0)
        {
            const F32 xs = fold (src, per), hf = fold (ir, per), full = convolve (xs, hf, 2 * per);
            y.assign ((size_t) per, 0.0f);
            for (int i = 0; i < 2 * per; ++i) { auto& v = y[(size_t) ((i + pre) % per)]; v = f32 ((double) v + (double) full[(size_t) i]); }
            if (seco > 0.001) for (int i = 0; i < per; ++i) y[(size_t) i] = f32 ((double) y[(size_t) i] + (double) xs[(size_t) i] * seco * 0.5);
        }
        else
        {
            const F32 h = (int) ir.size() > n ? F32 (ir.begin(), ir.begin() + n) : ir;
            const F32 sx = (int) src.size() > n ? F32 (src.begin(), src.begin() + n) : src;
            const F32 w = convolve (sx, h, n);
            y.assign ((size_t) n, 0.0f);
            for (int i = 0; i + pre < n; ++i) y[(size_t) (i + pre)] = w[(size_t) i];
            if (seco > 0.001) for (int i = 0; i < n && i < sLen; ++i) y[(size_t) i] = f32 ((double) y[(size_t) i] + (double) src[(size_t) i] * seco * 0.5);
        }

        // 3. Filtro; después se mezcla con un seno en la nota (TONAL) y se satura todo junto
        const double q = 0.7 + reso * reso * 7;
        const Bq cl = bq::lp (sr, corte, q), cl2 = bq::lp (sr, corte, 0.7071), cp = bq::lp (sr, jmin (corte * 1.8, sr * 0.4), 0.7071);
        const bool hasTn = tonal > 0.01;
        const Bq tn = hasTn ? bq::peak (sr, c.f0, 4, tonal * 12) : Bq {};
        const int mode = (int) iround (satM);
        const double bN = c.beat;
        const int N = per != 0 ? per : n;

        auto proc = [&] (F32& z) { biquad (z, cl); biquad (z, cl2); if (hasTn) biquad (z, tn); highpass (z, sr, 22, 0.7, 12); };
        if (per != 0) y = steady (y, proc); else proc (y);

        const double pk = peak (y);
        if (pk > 1e-9) gain (y, 0.9 / pk);

        // Fuera del bucle el seno se apaga al ritmo de la reverb
        auto tEnv = [&] (int i) { return per != 0 ? 1.0 : jmin (1, std::pow (10.0, -3 * (i / sr - gD) / rev)); };
        const int off = c.off;
        auto sine = [&] (int i) { return std::sin (TAU * c.f0 * (i - off) / sr); };

        if (off != 0)
        {
            F32 t ((size_t) N);
            for (int i = 0; i < N; ++i)
            {
                const int j = i - off;
                t[(size_t) i] = per != 0 ? y[(size_t) (((j % N) + N) % N)] : (j >= 0 && j < N ? y[(size_t) j] : 0.0f);
            }
            y = std::move (t);
        }

        if (tonal > 0.01)
        {
            const double m = tonal, a = 1 - m * 0.85;
            for (int i = 0; i < N; ++i) y[(size_t) i] = f32 ((double) y[(size_t) i] * a + sine (i) * m * 0.9 * tEnv (i));
        }

        if (sat > 0.05)
        {
            y = wrapPad (y, per != 0 ? 48 : 0, [&] (const F32& z) { return shape (z, mode, sat); });
            if (per != 0) y = steady (y, [&] (F32& z) { biquad (z, cp); }); else biquad (y, cp);
        }

        // 4. Sub limpio y bombeo, siempre al compás
        F32 out ((size_t) n), post;
        const bool hasPost = psub > 0.001;
        if (hasPost) post.assign ((size_t) n, 0.0f);
        const int fin = per != 0 && duck < 0.999 ? (int) iround (sr * 0.002) : 0;

        for (int i = 0; i < n; ++i)
        {
            const double x = jsMod (i, bN) / bN, dk = 1 - duck * (1 - duckCurve (x, dHold, dRise, dC, 1));
            const double cz = cola < 0.999 && x > cola ? std::pow (1 - (x - cola) / (1 - cola), 2) : 1;
            const int k = i % N;
            const double e = dk * cz * (k < fin ? (double) k / fin : 1);
            out[(size_t) i] = f32 ((double) y[(size_t) k] * e);
            if (hasPost) post[(size_t) i] = f32 (sine (k) * psub * e * tEnv (i));
        }

        o.L = std::move (out);
        if (hasPost) { o.post = std::move (post); o.hasPost = true; }
    }

    //==============================================================================
    // REALCE: aire, sala, schranz, soplo, metal
    void realce (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double ptipo = p ("tipo", 0), vari = p ("vari", 1), tinte = p ("tinte", 0), rev = p ("rev", 0.25), php = p ("hp", 1500),
                     plp = p ("lp", 12000), pq = p ("q", 0.1), ini = p ("ini", 0), patk = p ("atk", 1), pdec = p ("dec", 120), pfin = p ("fin", 1),
                     ppat = p ("pat", 0), pDec = p ("pDec", 0.5), sat = p ("sat", 0), duck = p ("duck", 0), ancho = p ("ancho", 0.6);

        const double sr = c.sr, bt = c.beat * c.ts;
        const int n = c.n;
        const long long tipo = iround (ptipo);
        const double seed = (double) (iround (vari) * 31 + 5) + c.vs;   // vs: el grano de cada variante (Suricaja)
        const int per = c.loop ? (int) iround (c.beat * c.lenBeats) : 0;
        const double q = 0.7 + pq * pq * 9;

        auto band = [&] (F32& z)
        {
            if (std::abs (tinte) > 0.02) biquad (z, bq::hs (sr, 2500, 0.6, tinte * 12));
            biquad (z, bq::hp (sr, php, q)); biquad (z, bq::hp (sr, php, 0.7071));
            biquad (z, bq::lp (sr, plp, q)); biquad (z, bq::lp (sr, plp, 0.7071));
        };

        auto mk = [&] (double sd)
        {
            F32 z;

            if (tipo == 1 || tipo == 4)
            {
                // SALA / METAL: un golpe corto excita una sala o un banco de resonadores
                F32 ex ((size_t) std::ceil (sr * 0.012));
                Rng r (sd + 9);
                double ph = 0;

                for (size_t i = 0; i < ex.size(); ++i)
                {
                    const double x = (double) i / (double) ex.size();
                    ph += 180 * std::pow (2.0, 3 * std::exp (-(double) i / (sr * 0.002))) / sr;
                    ex[i] = f32 ((std::sin (TAU * ph) * 0.8 + (r() * 2 - 1) * 0.6) * std::pow (1 - x, 2));
                }

                if (tipo == 1)
                {
                    const F32 ir = makeIR (sr, rev, sd, 0.45, sr * 0.42);

                    if (per != 0)
                    {
                        F32 f ((size_t) per);
                        for (size_t i = 0; i < ir.size(); ++i) f[i % (size_t) per] = f32 ((double) f[i % (size_t) per] + (double) ir[i]);
                        const F32 w = convolve (ex, f, 2 * per);
                        z.assign ((size_t) per, 0.0f);
                        for (int i = 0; i < 2 * per; ++i) z[(size_t) (i % per)] = f32 ((double) z[(size_t) (i % per)] + (double) w[(size_t) i]);
                    }
                    else
                    {
                        const F32 h = (int) ir.size() > n ? F32 (ir.begin(), ir.begin() + n) : ir;
                        z = convolve (ex, h, n);
                    }

                    gain (z, 3);
                }
                else
                {
                    const int N = per != 0 ? per : n;
                    F32 src ((size_t) N);
                    std::copy (ex.begin(), ex.begin() + (long) std::min (ex.size(), (size_t) N), src.begin());
                    z.assign ((size_t) N, 0.0f);
                    const double base = jmax (90, php), Q = clamp (rev * base * 0.45, 3, 300);
                    const double rat[] = { 1, 1.483, 2.092, 2.771, 3.614, 4.207, 5.39 };

                    for (int k = 0; k < 7; ++k)
                    {
                        const double f = base * rat[k] * (1 + jsMod (sd, 7) * 0.004 * k);
                        if (f > sr * 0.45) break;
                        F32 t = src;
                        biquad (t, bq::bp (sr, f, Q * (1 - k * 0.08)));
                        mulAdd (z, t, 9 / (1 + k * 0.5));
                    }
                }
            }
            else
            {
                z = noise (per != 0 ? per : n, sd, sr);
            }

            if (tipo == 4)
            {
                biquad (z, bq::lp (sr, plp, 0.7071));
                if (std::abs (tinte) > 0.02) biquad (z, bq::hs (sr, 2500, 0.6, tinte * 12));
            }
            else if (per != 0) z = steady (z, band);
            else band (z);

            // Nivel de referencia: el ruido por su valor eficaz, las salas por su pico
            if (tipo == 1 || tipo == 4) { const double pk = peak (z); if (pk > 1e-9) gain (z, 0.9 / pk); }
            else { const double r = rms (z, 0, (int) z.size()); if (r > 1e-9) gain (z, 0.5 / r); }
            return z;
        };

        const F32 a = mk (seed);
        const F32 b = ancho > 0.01 ? mk (seed + 101) : a;
        const int N = per != 0 ? per : n;
        const double w = ancho * 0.5;
        F32 L ((size_t) n), R ((size_t) n);
        const auto& pat = at (PATS, iround (ppat));
        const double stepN = pat[0] * bt, offN = pat[1] * bt;
        const double s0 = ini * bt, s1 = pfin * bt, atk = jmax (1, patk * c.ts * sr / 1000), dec = jmax (8, pdec * c.ts * sr / 1000), relN = jmax (8, sr * 0.004);
        const double gS = db2g (sat), ns = tipo == 1 || tipo == 4 ? 1 : 0.5, bN = c.beat;

        for (int i = 0; i < n; ++i)
        {
            if (i < s0 || i >= s1) continue;
            const double t = i - s0;
            double e = t < atk ? std::pow (t / atk, 1.5) : (t - atk) < dec ? std::pow (1 - (t - atk) / dec, 2) : 0;
            if (e <= 0) continue;
            if (s1 - i < relN) e *= (s1 - i) / relN;

            if (stepN > 0)
            {
                const double u = i - offN;
                if (u < 0) continue;
                const double xp = jsMod (u, stepN) / (stepN * pDec);
                e *= xp >= 1 ? 0 : std::pow (1 - xp, 2) * jmin (1, xp * stepN * pDec / 24);
            }

            if (duck > 0.001) e *= 1 - duck * (1 - duckCurve (jsMod (i, bN) / bN, 0.1, 0.3, 1.4, 1));

            const double av = a[(size_t) (i % N)], bv = b[(size_t) (i % N)];
            double l = (av * (1 - w) + bv * w) * ns * e, r = (av * (1 - w) - bv * w) * ns * e;
            if (sat > 0.05) { l = clamp (l * gS, -1, 1); r = clamp (r * gS, -1, 1); }
            L[(size_t) i] = f32 (l); R[(size_t) i] = f32 (r);
        }

        o.L = std::move (L);
        o.R = std::move (R);
    }

    //==============================================================================
    // MUESTRA: audio propio como una capa más
    F32 stretch (const F32& x, double k, double sr)
    {
        if (std::abs (k - 1) < 0.01) return x;

        const int g = (int) iround (sr * 0.046), hop = g >> 2, n = (int) iround ((double) x.size() * k);
        F32 y ((size_t) (n + g)), w ((size_t) (n + g));

        for (int off = 0; off < n; off += std::max (1, hop))
        {
            const long long src = iround (off / k);

            for (int i = 0; i < g; ++i)
            {
                const double h = 0.5 - 0.5 * std::cos (TAU * i / g);
                const double v = src + i < (long long) x.size() ? (double) x[(size_t) (src + i)] : 0;
                y[(size_t) (off + i)] = f32 ((double) y[(size_t) (off + i)] + v * h);
                w[(size_t) (off + i)] = f32 ((double) w[(size_t) (off + i)] + h);
            }
        }

        for (int i = 0; i < n; ++i) y[(size_t) i] = w[(size_t) i] > 1e-3 ? f32 ((double) y[(size_t) i] / (double) w[(size_t) i]) : 0.0f;
        y.resize ((size_t) n);
        return y;
    }

    void muestra (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const int n = c.n;
        F32 L ((size_t) n), R ((size_t) n);
        const Sample* sm = nullptr;

        if (c.samples != nullptr && ! c.smpId.empty())
            if (auto it = c.samples->find (c.smpId); it != c.samples->end())
                sm = it->second.get();

        if (sm == nullptr || sm->L.empty()) { o.L = std::move (L); o.R = std::move (R); return; }

        const double ini = p ("ini", 0), gan = p ("gan", 0), afinar = p ("afinar", 0), prev = p ("rev", 0), norm = p ("norm", 1);
        double ratio = (sm->sr / c.sr) * std::pow (2.0, c.pit / 12);
        if (iround (afinar) != 0 && sm->f0 > 20) ratio *= c.f0key / sm->f0;
        const double g = db2g (gan) * (iround (norm) != 0 && sm->peak > 1e-6 ? 1 / sm->peak : 1), i0 = ini * sm->sr / 1000;
        const bool rev = iround (prev) == 1;

        auto one = [&] (const F32& src)
        {
            const double N = (double) src.size();
            const int m = (int) std::min (std::ceil ((N - i0) / ratio), std::ceil (n / c.ts) + 8);
            F32 y ((size_t) std::max (0, m));

            for (int i = 0; i < m; ++i)
            {
                double ps = i0 + i * ratio;
                if (rev) ps = N - 1 - ps;
                const double a = std::floor (ps);
                if (a < 0 || a + 1 >= N) continue;
                const double f = ps - a;
                y[(size_t) i] = f32 (((double) src[(size_t) a] * (1 - f) + (double) src[(size_t) a + 1] * f) * g);
            }

            if (ratio > 1.02) lowpass (y, c.sr, jmin (c.sr * 0.45, c.sr * 0.47 / ratio), 0.7071, 24);
            return stretch (y, c.ts, c.sr);
        };

        const F32 a = one (sm->L);
        const F32 b = ! sm->R.empty() ? one (sm->R) : a;
        std::copy (a.begin(), a.begin() + (long) std::min ((size_t) n, a.size()), L.begin());
        std::copy (b.begin(), b.begin() + (long) std::min ((size_t) n, b.size()), R.begin());
        o.L = std::move (L);
        o.R = std::move (R);
    }
}

bool renderEngine (const std::string& type, const EngineContext& c, const Params& p, EngineOutput& o)
{
    if (type == "golpe")   { golpe (c, p, o);   return true; }
    if (type == "crunch")  { crunch (c, p, o);  return true; }
    if (type == "trans")   { trans (c, p, o);   return true; }
    if (type == "rumble")  { rumble (c, p, o);  return true; }
    if (type == "realce")  { realce (c, p, o);  return true; }
    if (type == "muestra") { muestra (c, p, o); return true; }
    return renderCajaEngine (type, c, p, o) || renderPercuEngine (type, c, p, o);
}

}
