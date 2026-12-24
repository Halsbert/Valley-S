// Motores de las capas de Percuspín: traducción de B.ENG.metal, sacudida, campana y madera
// (Resources/Percu/Percuspin.html, <script id="dsp">). Las demás capas de un sonido son las de Suricaja y Bombo.
// Como en el resto del motor, las cuentas van en double y se guardan en float donde el original usa Float32Array.

#include "../Kick/KickCore.h"

#include <algorithm>
#include <array>

namespace valley::kick
{

namespace
{
    inline float f32 (double v)  { return (float) v; }
    inline void addTo (float& dst, double v)  { dst = f32 ((double) dst + v); }

    /** Muestras que se calculan: las que pide la capa, sin pasar del golpe (ni bajar de cero con datos dañados). */
    int upTo (double limit, double wanted)
    {
        return wanted > 0 ? (int) std::min (limit, wanted) : 0;
    }

    int even (int n)  { return n + (n & 1); }

    /** Los motores de la página devuelven siempre c.n muestras (su fit). */
    void finish (EngineOutput& o, F32 L, F32 R, int n)
    {
        L.resize ((size_t) n);
        if (! R.empty()) R.resize ((size_t) n);
        o.L = std::move (L);
        o.R = std::move (R);
    }

    /** L y R juntos a pico 1 (R vacío: mono) */
    void norm (F32& L, F32& R)
    {
        const double pk = jmax (peak (L), R.empty() ? 0.0 : peak (R));
        if (pk > 1e-9) { gain (L, 1 / pk); if (! R.empty()) gain (R, 1 / pk); }
    }

    double orOne (double v)  { return v != 0 ? v : 1; }

    /** Corrección polyBLEP de un salto de la onda */
    inline double blep (double t, double dt)
    {
        if (t < dt)     { t /= dt; return t + t - t * t - 1; }
        if (t > 1 - dt) { t = (t - 1) / dt; return t * t + t + t + 1; }
        return 0;
    }

    /** Suma a y una onda rectangular (B.pulse) */
    void pulse (F32& y, double sr, double f, double duty, double ph, double g)
    {
        const double dt = std::min (0.45, f / sr);

        for (auto& s : y)
        {
            double t2 = ph - duty;
            if (t2 < 0) t2 += 1;
            addTo (s, g * ((ph < duty ? 1 : -1) + blep (ph, dt) - blep (t2, dt)));
            ph += dt;
            if (ph >= 1) ph -= 1;
        }
    }

    /** Un resonador de dos polos que cae −60 dB en T segundos (una fila de B.modal) */
    struct Mode { double f, a, T, ph = 0, gl = 1, gr = 1; };
    struct Stereo { F32 L, R; };

    Stereo modal (int n, double sr, const std::vector<Mode>& modes, long long atk)
    {
        Stereo o { F32 ((size_t) n), F32 ((size_t) n) };
        const double fmax = sr * 0.45;
        if (n < 1) return o;

        for (auto& m : modes)
        {
            if (! (m.f > 20) || m.f >= fmax || ! (m.a > 1e-6)) continue;

            const double T = jmax (0.002, m.T), w = TAU * m.f / sr, rr = std::exp (-6.907755 / (T * sr)), c1 = 2 * rr * std::cos (w), c2 = rr * rr;
            const int len = upTo (n, std::ceil (T * 1.2 * sr) + 2);
            double y1 = m.a * std::sin (m.ph), y0 = m.a * rr * std::sin (w + m.ph);
            addTo (o.L[0], y1 * m.gl); addTo (o.R[0], y1 * m.gr);
            if (len > 1) { addTo (o.L[1], y0 * m.gl); addTo (o.R[1], y0 * m.gr); }

            for (int i = 2; i < len; ++i)
            {
                const double y = c1 * y0 - c2 * y1;
                y1 = y0; y0 = y;
                addTo (o.L[(size_t) i], y * m.gl);
                addTo (o.R[(size_t) i], y * m.gr);
            }
        }

        if (atk > 1)
            for (int i = 0; i < atk && i < n; ++i)
            {
                const double k = 0.5 - 0.5 * std::cos (PI * i / (double) atk);
                o.L[(size_t) i] = f32 ((double) o.L[(size_t) i] * k);
                o.R[(size_t) i] = f32 ((double) o.R[(size_t) i] * k);
            }

        return o;
    }

    /** Ruido blanco a cualquier frecuencia, sin remuestrear */
    F32 white (int n, double seed)
    {
        Rng r (seed);
        F32 y ((size_t) n);
        for (auto& v : y) v = f32 (r() * 2 - 1);
        return y;
    }

    /** Q de un filtro de banda de tantas octavas (B.octQ) */
    double octQ (double oct)  { return 1 / (2 * std::sinh (std::log (2.0) / 2 * jmax (0.05, oct))); }

    /** Ataque en coseno de atN muestras */
    inline double attack (int i, long long atN)  { return i < atN ? 0.5 - 0.5 * std::cos (PI * i / (double) atN) : 1; }

    //==============================================================================
    // METAL: charles y platos. Los osciladores de la 808, en anillo, FM o un plato de muchos modos
    const double F808[] = { 205.3, 304.4, 369.6, 522.7, 540, 800 };
    const double DUTY808 = 0.4798;

    /** Aparta los parciales de la serie armónica más cercana */
    double warp (double r, double d)
    {
        const double hm = jmax (1, (double) iround (r));
        return jmax (0.5, hm + (r - hm) * d);
    }

    void plato (const EngineContext& c, const Params& p, double D, double kp, double seed, EngineOutput& o)
    {
        const double sr = c.sr, fmax = sr * 0.45, est = p ("est", 0.3), lav = p ("lavado", 0), inarm = p ("inarm", 0.5), afin = p ("afin", 1),
                     cupula = p ("cupula", 0), ruido = p ("ruido", 0.15), chispa = p ("chispa", 0.4);
        const int n = upTo (c.n, std::ceil (D * 1.15 * sr) + 64), M = 96;
        Rng r (seed);
        const double fLo = clamp (320 * afin * kp, 60, 4000), fHi = std::min (fmax, 17500.0), cf = p ("col", 7100) * kp, hpf = p ("hp", 6000) * kp, bw = jmax (0.4, p ("ancho", 1.2));
        std::vector<Mode> lo, hi;
        auto pan = [&]
        {
            const double s = (r() * 2 - 1) * est;
            return std::pair<double, double> { 1 - jmax (0, s), 1 - jmax (0, -s) };
        };

        for (int k = 0; k < M; ++k)
        {
            const double u = std::pow (clamp ((k + 0.5 + (r() - 0.5) * (0.15 + 1.7 * inarm)) / M, 0, 1), 0.75), f = fLo * std::pow (fHi / fLo, u);
            const double lb = std::log2 (f / cf) / (bw * 0.7), w = std::exp (-0.5 * lb * lb) + 0.1, hp = 1 / std::sqrt (1 + std::pow (hpf / f, 4));
            const double a = (0.35 + 0.65 * r()) * w * hp;
            const bool up = f > cf;
            const double T = D * std::min (1.0, std::pow (f / fLo, -0.33)) * (up ? 1 + lav : 1);
            const auto g = pan();
            const double ph = r() * TAU;
            (up ? hi : lo).push_back ({ f, a, T, ph, g.first, g.second });
        }

        if (cupula > 0.01)
        {
            const double bell[][3] = { { 1, 1, 0.75 }, { 1.5, 0.6, 0.6 }, { 2.08, 0.5, 0.5 }, { 2.67, 0.35, 0.4 }, { 3.4, 0.25, 0.3 } };
            for (int j = 0; j < 5; ++j) { const auto g = pan(); lo.push_back ({ 650 * afin * kp * bell[j][0], cupula * bell[j][1] * 2.2, D * bell[j][2], j * 0.7, g.first, g.second }); }
        }

        auto A = modal (n, sr, lo, 0);
        const auto H = modal (n, sr, hi, 0);
        F32& L = A.L;
        F32& R = A.R;
        const double tw = (0.05 + 0.25 * lav) * sr;

        for (int i = 0; i < n; ++i)
        {
            const double sw = 1 - lav * std::exp (-i / tw);
            addTo (L[(size_t) i], (double) H.L[(size_t) i] * sw);
            addTo (R[(size_t) i], (double) H.R[(size_t) i] * sw);
        }

        if (ruido > 0.001)
        {
            // Ruido por el mismo filtro, más corto
            const double q = octQ (bw), Dn = D * 0.45;
            auto mk = [&] (double sd)
            {
                F32 y = white (n, sd);
                biquad (y, bq::bp (sr, clamp (cf, 200, fmax), q));
                biquad (y, bq::hp (sr, clamp (hpf, 100, fmax), 0.7));
                return y;
            };
            const F32 z = mk (seed + 5);
            const F32 z2 = est > 0.01 ? mk (seed + 6) : F32();
            const double pz = jmax (peak (z), 1e-9), pk = jmax (peak (L), 1e-9), g = ruido * pk / pz * 0.8;

            for (int i = 0; i < n; ++i)
            {
                const double u = i / (Dn * sr), e = u >= 1 ? 0 : (1 - u) * (1 - u), v = z[(size_t) i];
                addTo (L[(size_t) i], v * e * g);
                addTo (R[(size_t) i], (z2.empty() ? v : v * (1 - est * 0.5) + (double) z2[(size_t) i] * est * 0.5) * e * g);
            }
        }

        // CURVA: la caída general; y el ataque (CHISPA)
        const double De = D * 1.15, ce = p ("aC", 2.5) * 0.4;
        const long long atN = std::max (1LL, iround ((0.1 + 4 * (1 - chispa)) / 1000 * sr));

        for (int i = 0; i < n; ++i)
        {
            const double u = i / (De * sr), e = u >= 1 ? 0 : std::pow (1 - u, ce) * attack (i, atN);
            L[(size_t) i] = f32 ((double) L[(size_t) i] * e);
            R[(size_t) i] = f32 ((double) R[(size_t) i] * e);
        }

        if (chispa > 0.01)
        {
            const int m = upTo (n, (double) iround (0.003 * sr));
            F32 z = white (m, seed + 9);
            const double pk = jmax (peak (L), 1e-9) * chispa * 0.8;
            biquad (z, bq::hp (sr, 6000, 0.7));

            for (int i = 0; i < m; ++i)
            {
                const double e = std::exp (-i / (0.0004 * sr)) * pk;
                addTo (L[(size_t) i], (double) z[(size_t) i] * e);
                addTo (R[(size_t) i], (double) z[(size_t) i] * e);
            }
        }

        norm (L, R);
        finish (o, std::move (A.L), std::move (A.R), c.n);
    }

    void metal (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const long long md = iround (p ("modelo", 0));
        const double ts = c.ts, kp = std::pow (2.0, c.pit / 12), D = jmax (0.004, p ("dec", 60) * ts / 1000), seed = c.seed + (double) iround (p ("vari", 1)) * 7919;
        if (md == 3) { plato (c, p, D, kp, seed, o); return; }

        const double afin = p ("afin", 1), inarm = p ("inarm", 0.5), aC = p ("aC", 2.5), chispa = p ("chispa", 0.4), ruido = p ("ruido", 0.15), est = p ("est", 0.3);
        const int OS = 2;
        const double sr = c.sr * OS, lav = md == 0 ? p ("lavado", 0) : 0;
        const int n = even (upTo ((double) c.n * OS, std::ceil ((D * (1 + 2 * lav) + 0.006) * sr) + 64));
        std::array<double, 6> fq {};

        for (size_t k = 0; k < 6; ++k)
            fq[k] = F808[0] * afin * kp * warp (F808[k] / F808[0], inarm * 2) * (md == 1 ? 1.37 : 1);

        auto osc = [&] (double sd, double det)
        {
            Rng r (sd);
            F32 x ((size_t) n);

            if (md == 0)
            {
                for (double f : fq) { const double ph = r(); pulse (x, sr, f * det, DUTY808, ph, 1.0 / 6); }
            }
            else if (md == 1)
            {
                // ANILLO: tres pares de osciladores multiplicados entre sí
                F32 a ((size_t) n), b ((size_t) n);

                for (size_t k = 0; k < 3; ++k)
                {
                    std::fill (a.begin(), a.end(), 0.0f);
                    std::fill (b.begin(), b.end(), 0.0f);
                    const double pa = r(), pb = r();
                    pulse (a, sr, fq[k] * det, 0.5, pa, 1);
                    pulse (b, sr, fq[k + 3] * det, 0.5, pb, 1);
                    for (size_t i = 0; i < x.size(); ++i) addTo (x[i], (double) a[i] * (double) b[i] / 3);
                }
            }
            else
            {
                // FM: la INARMONÍA es la realimentación de la moduladora
                const double fc = 1600 * afin * kp * det, fm = fc * p ("fmR", 1.41), dI = std::exp (-1 / (jmax (0.002, D * 0.5) * sr)), fb = inarm * 1.2;
                double pc = r(), pm = r(), ix = p ("fmI", 6), mp = 0;

                for (auto& s : x)
                {
                    const double m = std::sin (TAU * pm + fb * mp);
                    mp = m;
                    s = f32 (std::sin (TAU * pc + ix * m));
                    pc += fc / sr; pm += fm / sr;
                    if (pc >= 1) pc -= 1;
                    if (pm >= 1) pm -= 1;
                    ix *= dI;
                }
            }

            return x;
        };

        const double q = octQ (p ("ancho", 1.2)), cf = clamp (p ("col", 7100) * kp, 200, sr * 0.45), hpf = clamp (p ("hp", 6000) * kp, 200, sr * 0.45);
        const long long atN = std::max (1LL, iround ((0.1 + 3 * (1 - chispa)) / 1000 * sr));
        auto env = [&] (int i, double Dd)
        {
            const double u = i / (Dd * sr);
            return u >= 1 ? 0.0 : std::pow (1 - u, aC) * attack (i, atN);
        };

        auto shaped = [&] (F32 x, double sd)
        {
            if (ruido > 0.001)
            {
                const F32 z = white (n, sd + 11);
                const double k = 1 - ruido * 0.7, g = ruido * 0.8;
                for (size_t i = 0; i < x.size(); ++i) x[i] = f32 ((double) x[i] * k + (double) z[i] * g);
            }

            F32 hi = x, out ((size_t) n);
            biquad (hi, bq::bp (sr, cf, q));
            biquad (hi, bq::hp (sr, hpf, 0.9));
            biquad (hi, bq::hp (sr, hpf, 0.6));
            for (int i = 0; i < n; ++i) out[(size_t) i] = f32 ((double) hi[(size_t) i] * env (i, D));

            if (lav > 0.01)
            {
                // 808: la banda de abajo del plato, que dura más
                F32 lo = x;
                const double D2 = D * (1 + 2 * lav), g2 = lav * 0.9;
                biquad (lo, bq::bp (sr, cf * 0.485, q));
                biquad (lo, bq::hp (sr, std::min (hpf, cf * 0.3), 0.7));
                for (int i = 0; i < n; ++i) addTo (out[(size_t) i], (double) lo[(size_t) i] * env (i, D2) * g2);
            }

            if (chispa > 0.01)
            {
                // El clic del primer instante, sin el filtro de banda
                const int m = upTo (n, (double) iround (0.004 * sr));
                F32 z (x.begin(), x.begin() + m);
                const double tau = 0.0005 * sr;
                biquad (z, bq::hp (sr, 5000, 0.7));
                for (int i = 0; i < m; ++i) addTo (out[(size_t) i], (double) z[(size_t) i] * std::exp (-i / tau) * chispa);
            }

            return out;
        };

        const F32 a = shaped (osc (seed, 1), seed);
        F32 L = down2 (a), R;

        if (est > 0.01)
        {
            F32 b = shaped (osc (seed + 101, 1 + 0.0015 * est), seed + 101);
            for (size_t i = 0; i < b.size(); ++i) b[i] = f32 ((double) a[i] * (1 - est) + (double) b[i] * est);
            R = down2 (b);
        }

        norm (L, R);
        finish (o, std::move (L), std::move (R), c.n);
    }

    //==============================================================================
    // SACUDIDA: shakers, maracas, cabasas, panderetas y cascabeles (PhISEM de Perry Cook)
    struct Shaker { double sd; std::vector<std::pair<double, double>> jingles; };
    const Shaker SACUP[] = {
        { 0.96, {} }, { 0.95, {} }, { 0.97, {} },
        { 0.95, { { 1, 1 }, { 1.45, 0.8 }, { 0.62, 0.45 } } },
        { 0.97, { { 0.3, 0.5 }, { 0.64, 0.8 }, { 0.78, 0.9 }, { 1, 1 }, { 1.18, 0.8 } } }
    };

    void sacudida (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double sr = c.sr, ts = c.ts, kp = std::pow (2.0, c.pit / 12), beatS = c.beat / sr;
        const long long tipo = iround (p ("tipo", 0));
        const Shaker& T = SACUP[tipo >= 0 && tipo < 5 ? tipo : 0];
        const double granos = p ("granos", 32), energia = p ("energia", 0.7), patk = p ("atk", 8), pdec = p ("dec", 120), sepa = p ("sepa", 0.25),
                     reso = p ("reso", 4500), hueco = p ("hueco", 0.4), sonT = p ("sonT", 6000), est = p ("est", 0.3);
        const bool two = iround (p ("gesto", 0)) == 1;
        const double dec = pdec * ts / 1000 * (0.7 + 0.6 * energia), t2 = two ? sepa * beatS : 0;
        const int n = upTo (c.n, std::ceil ((t2 + patk * ts / 1000 + dec * 1.3 + 0.25) * sr));

        // Energía: sube en ATAQUE y cae −60 dB en CAÍDA; con IDA Y VUELTA hay una segunda, algo más floja
        F32 E ((size_t) n);
        const double atk = patk * ts / 1000, k = 6.9078 / (jmax (0.005, dec) * sr);
        auto add = [&] (double t0, double a)
        {
            const long long i0 = iround (t0 * sr), aN = std::max (1LL, iround (atk * sr));

            for (long long i = std::max (0LL, i0); i < n; ++i)
            {
                const double j = (double) (i - i0);
                addTo (E[(size_t) i], a * (j < aN ? 0.5 - 0.5 * std::cos (PI * j / (double) aN) : std::exp (-(j - (double) aN) * k)));
            }
        };
        add (0, 1);
        if (two) add (sepa * beatS, 0.8);

        const double rate = std::min (0.9, granos / 1024 * 22050 / sr), sdec = std::pow (T.sd, 22050 / sr), ring = tipo >= 3 ? p ("sonajas", 0.7) : 0;

        auto one = [&] (double sd)
        {
            Rng r (sd);
            F32 x ((size_t) n);
            double lev = 0;

            for (int i = 0; i < n; ++i)
            {
                if (r() < rate) lev += (double) E[(size_t) i] * (0.4 + 0.8 * r());
                x[(size_t) i] = f32 (lev * (r() * 2 - 1));
                lev *= sdec;
            }

            // Cáscara: un filtro de banda que va de ancho (ruido) a estrecho (casi afinado)
            F32 y = x, out ((size_t) n);
            biquad (y, bq::bp (sr, clamp (reso * kp, 200, sr * 0.45), 0.5 / jmax (0.03, 1.15 - 1.1 * hueco)));
            mulAdd (out, y, (1 - 0.55 * ring) / orOne (peak (y)));

            if (ring > 0.001 && ! T.jingles.empty())
            {
                // Sonajas: resonadores muy estrechos que siguen sonando después de cada choque
                F32 z ((size_t) n);
                Rng rr (sd + 5);

                for (auto& [ra, g] : T.jingles)
                {
                    const double fj = clamp (sonT * kp * ra * (1 + (rr() - 0.5) * 0.03), 300, sr * 0.45);
                    F32 w = x;
                    biquad (w, bq::bp (sr, fj, PI * fj * (0.02 + 0.05 * rr())));
                    biquad (w, bq::bp (sr, fj, 6));
                    mulAdd (z, w, g / orOne (peak (w)));
                }

                mulAdd (out, z, ring / orOne (peak (z)));
            }

            return out;
        };

        const double seed = c.seed + (double) iround (p ("vari", 1)) * 7919;
        F32 L = one (seed), R;

        if (est > 0.01)
        {
            const F32 b = one (seed + 77);
            const double w = est * 0.5;
            R.resize (L.size());

            for (size_t i = 0; i < L.size(); ++i)
            {
                const double av = L[i], bv = b[i];
                L[i] = f32 (av * (1 - w) + bv * w);
                R[i] = f32 (av * (1 - w) - bv * w);
            }
        }

        norm (L, R);
        finish (o, std::move (L), std::move (R), c.n);
    }

    //==============================================================================
    // Modos de CAMPANA y MADERA: razón, ganancia y razón de caída
    struct Partial { double ra, g, dk; };

    /** Los modos en un banco; con ESTÉREO cada uno es una pareja que late distinto a cada lado. */
    std::vector<Mode> spread (const std::vector<Partial>& modes, double D, double est, double amount, double grow)
    {
        std::vector<Mode> out;

        for (size_t k = 0; k < modes.size(); ++k)
        {
            const auto& m = modes[k];
            const double T = D * m.dk;

            if (est > 0.01)
            {
                const double d = amount * est * (1 + (double) k * grow);
                out.push_back ({ m.ra * (1 - d), m.g, T, 0, 1, 0 });
                out.push_back ({ m.ra * (1 + d), m.g, T, 0, 0, 1 });
            }
            else
            {
                out.push_back ({ m.ra, m.g, T });
            }
        }

        return out;
    }

    double longest (const std::vector<Partial>& modes)
    {
        double d = 1;
        for (auto& m : modes) d = jmax (d, m.dk);
        return d;
    }

    //==============================================================================
    // CAMPANA: el cencerro de la 808, uno de verdad, una campana de iglesia o la FM de las DX
    const std::vector<Partial> CENCERRO = { { 1, 1, 1 }, { 1.48, 0.8, 0.85 }, { 2.03, 0.45, 0.6 }, { 2.51, 0.3, 0.5 }, { 3.12, 0.2, 0.4 } };
    const std::vector<Partial> CAMPANA = { { 0.5, 0.55, 1 }, { 1, 0.8, 0.7 }, { 1.2, 0.6, 0.55 }, { 1.5, 0.4, 0.5 }, { 2, 1, 0.45 }, { 2.5, 0.4, 0.3 },
                                           { 2.67, 0.35, 0.28 }, { 3, 0.3, 0.25 }, { 4, 0.2, 0.18 } };
    const double SEP808 = 800.0 / 540;

    void campana (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const long long md = iround (p ("modelo", 0));
        const double ts = c.ts, f0 = c.f0, D = jmax (0.01, p ("dec", 300) * ts / 1000), est = p ("est", 0.2), dur = p ("dur", 0.5), atS = (0.08 + 2.5 * (1 - dur)) / 1000;
        const double sep = p ("sep", SEP808), arm = p ("arm", 0.5), aC = p ("aC", 2);

        if (md != 1 && md != 2)
        {
            const int OS = 2;
            const double sr = c.sr * OS;
            const int n = even (upTo ((double) c.n * OS, std::ceil ((D + 0.01) * sr) + 64));
            const long long atN = std::max (1LL, iround (atS * sr));

            auto one = [&] (double sd, double det)
            {
                Rng r (sd);
                F32 x ((size_t) n);

                if (md == 0)
                {
                    // 808: dos cuadradas por un filtro de banda, con una caída en dos tramos
                    const double p1 = r(), p2 = r();
                    pulse (x, sr, f0 * det, 0.5, p1, 0.5);
                    pulse (x, sr, f0 * sep * det, 0.5, p2, 0.5 * (0.4 + 1.2 * arm));
                    biquad (x, bq::bp (sr, clamp (p ("col", 2600), 100, sr * 0.45), 1.6));
                    biquad (x, bq::hp (sr, f0 * 0.6, 0.7));

                    for (int i = 0; i < n; ++i)
                    {
                        const double t = i / sr, u = t / D, e = u >= 1 ? 0 : (0.62 * std::exp (-t / 0.011) + 0.38) * std::pow (1 - u, aC);
                        x[(size_t) i] = f32 ((double) x[(size_t) i] * (e * attack (i, atN)));
                    }
                }
                else
                {
                    // FM: ARMÓNICOS añade una segunda portadora en SEPARACIÓN
                    const double fm = f0 * p ("fmR", 3.5) * det, dI = std::exp (-1 / (jmax (0.001, p ("fmT", 120) * ts / 1000) * sr)), a2 = arm * 0.7;
                    double pc = r(), pc2 = r(), pm = r(), ix = p ("fmI", 3.5);

                    for (int i = 0; i < n; ++i)
                    {
                        const double m = std::sin (TAU * pm), u = i / (D * sr), e = u >= 1 ? 0 : std::pow (1 - u, aC) * attack (i, atN);
                        x[(size_t) i] = f32 ((std::sin (TAU * pc + ix * m) + a2 * std::sin (TAU * pc2 + ix * 0.6 * m)) * e / (1 + a2));
                        pc += f0 * det / sr; pc2 += f0 * sep * det / sr; pm += fm / sr;
                        if (pc >= 1) pc -= 1;
                        if (pc2 >= 1) pc2 -= 1;
                        if (pm >= 1) pm -= 1;
                        ix *= dI;
                    }
                }

                return x;
            };

            const F32 a = one (c.seed, 1);
            F32 L = down2 (a), R;

            if (est > 0.01)
            {
                F32 b = one (c.seed + 31, 1 + 0.002 * est);
                for (size_t i = 0; i < b.size(); ++i) b[i] = f32 ((double) a[i] * (1 - est) + (double) b[i] * est);
                R = down2 (b);
            }

            norm (L, R);
            finish (o, std::move (L), std::move (R), c.n);
            return;
        }

        // CENCERRO y CAMPANA: banco de modos
        const double sr = c.sr, s = std::log (sep) / std::log (SEP808);
        std::vector<Partial> modes;

        for (auto& m : md == 1 ? CENCERRO : CAMPANA)
        {
            const double ra = std::pow (m.ra, s);
            modes.push_back ({ f0 * ra, m.g * (ra > 1.01 ? 0.2 + 1.6 * arm : 1) * std::pow (ra, (dur - 0.5) * 1.2), m.dk });
        }

        const double dmax = longest (modes);
        const int n = upTo (c.n, std::ceil (D * dmax * 1.1 * sr) + 64);
        auto out = modal (n, sr, spread (modes, D, est, 0.0009, 0.35), iround (atS * sr));
        const double De = D * dmax * 1.08, ce = aC * 0.35;

        for (int i = 0; i < n; ++i)
        {
            const double u = i / (De * sr), e = u >= 1 ? 0 : std::pow (1 - u, ce);
            out.L[(size_t) i] = f32 ((double) out.L[(size_t) i] * e);
            out.R[(size_t) i] = f32 ((double) out.R[(size_t) i] * e);
        }

        norm (out.L, out.R);
        finish (o, std::move (out.L), std::move (out.R), c.n);
    }

    //==============================================================================
    // MADERA: las claves de la 808, una caja china o una lámina libre o de marimba
    const std::vector<Partial> MADP[] = {
        { { 1, 1, 1 } },
        { { 1, 1, 1 }, { 1.47, 0.55, 0.6 }, { 2.68, 0.35, 0.35 } },
        { { 1, 1, 1 }, { 2.756, 0.5, 0.45 }, { 5.404, 0.25, 0.25 }, { 8.933, 0.12, 0.15 } },
        { { 1, 1, 1 }, { 4, 0.35, 0.3 }, { 10, 0.12, 0.15 } }
    };

    void madera (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const long long md = std::clamp (iround (p ("modelo", 0)), 0LL, 2LL);
        const double sr = c.sr, f0 = c.f0, D = jmax (0.003, p ("dec", 60) * c.ts / 1000), est = p ("est", 0.1), dur = p ("dur", 0.5), reso = p ("reso", 0.4),
                     hueco = p ("hueco", 0.5), tubo = p ("tubo", 0);
        std::vector<Partial> modes;

        for (auto& m : MADP[md == 2 && iround (p ("afin", 0)) == 1 ? 3 : md])
        {
            const bool first = modes.empty();
            modes.push_back ({ f0 * m.ra, m.g * (first ? 1 : 0.3 + 1.4 * dur), first ? 1 : m.dk * (0.3 + 1.4 * reso) });
        }

        if (md == 1 && hueco > 0.01) modes.push_back ({ f0 * 0.62, 0.7 * hueco, 1.8 });
        if (md == 2 && tubo > 0.01) { modes[0].g *= 1 + 0.8 * tubo; modes[0].dk *= 1 + 3 * tubo; }

        const int n = upTo (c.n, std::ceil (D * longest (modes) * 1.2 * sr) + 64);
        auto out = modal (n, sr, spread (modes, D, est, 0.0012, 0.4), iround ((0.05 + 1.5 * (1 - dur)) / 1000 * sr));

        // El golpe: un clic corto de ruido (más con mazo duro; en CAJA CHINA, el «toc» del hueco)
        const double kn = md == 1 ? 0.35 + 0.4 * dur : 0.12 + 0.35 * dur;
        const int m = upTo (n, (double) iround (0.004 * sr));
        F32 z = white (m, c.seed + 13);
        const double pk = jmax (peak (out.L), 1e-9) * kn;
        biquad (z, bq::bp (sr, clamp (f0 * (md == 1 ? 1.5 : 2.5), 200, sr * 0.45), 1.2));
        const double pz = orOne (peak (z));

        for (int i = 0; i < m; ++i)
        {
            const double e = std::exp (-i / (0.0007 * sr)) * pk / pz;
            addTo (out.L[(size_t) i], (double) z[(size_t) i] * e);
            addTo (out.R[(size_t) i], (double) z[(size_t) i] * e);
        }

        norm (out.L, out.R);
        finish (o, std::move (out.L), std::move (out.R), c.n);
    }
}

bool renderPercuEngine (const std::string& type, const EngineContext& c, const Params& p, EngineOutput& o)
{
    if (type == "metal")    { metal (c, p, o);    return true; }
    if (type == "sacudida") { sacudida (c, p, o); return true; }
    if (type == "campana")  { campana (c, p, o);  return true; }
    if (type == "madera")   { madera (c, p, o);   return true; }
    return false;
}

}
