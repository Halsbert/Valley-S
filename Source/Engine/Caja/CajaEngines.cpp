// Motores de las capas de Suricaja: traducción de B.ENG.parche, bordonera, baqueta y palmada
// (Resources/Caja/Suricaja.html, <script id="dsp">). TONO y AIRE son el GOLPE y el REALCE de Bombo (Engine/Kick).
// Como en el resto del motor, las cuentas van en double y se guardan en float donde el original usa Float32Array.

#include "../Kick/KickCore.h"

#include <algorithm>
#include <array>
#include <iterator>

namespace valley::kick
{

namespace
{
    inline float f32 (double v)  { return (float) v; }
    inline void addTo (float& dst, double v)  { dst = f32 ((double) dst + v); }

    //==============================================================================
    // PARCHE: el cuerpo de la caja. 808 y 909, MEMBRANA con los modos de un parche redondo, o FM

    // Modos de una membrana circular ideal: m y cero de Bessel j_mn (el primero es la fundamental)
    const double MEMB[][2] = { { 0, 2.404826 }, { 1, 3.831706 }, { 2, 5.135622 }, { 0, 5.520078 }, { 3, 6.380162 }, { 1, 7.015587 },
                               { 4, 7.588342 }, { 2, 8.417244 }, { 0, 8.653728 }, { 5, 8.771484 }, { 3, 9.761023 }, { 6, 9.93611 },
                               { 1, 10.173468 }, { 4, 11.064709 }, { 7, 11.08637 }, { 2, 11.619841 }, { 0, 11.791534 } };

    /** J_m(x) por su serie (B.besselJ) */
    double besselJ (int m, double x)
    {
        double t = 1;
        for (int k = 1; k <= m; ++k) t *= x / (2 * k);
        double s = t;
        const double q = -(x * x) / 4;

        for (int k = 1; k < 80; ++k)
        {
            t *= q / (k * (k + m));
            s += t;
            if (std::abs (t) < 1e-17) break;
        }

        return s;
    }

    struct Mode { double ra, a, dk; };

    /** Parciales del parche: razón de frecuencia, amplitud y razón de caída (B.parcheModes) */
    std::vector<Mode> parcheModes (const Params& p, double f0, double sr)
    {
        const long long md = iround (p ("modelo", 2));
        const double dur = p ("dur", 0.5), arm = p ("arm", 0.5), sep = p ("sep", 1.594), pos = p ("pos", 0.3), apagar = p ("apagar", 0.3);
        const double fc = 800 * std::pow (2.0, 5 * dur), kd = -0.5 - 1.5 * apagar;
        auto soft = [fc] (double f) { return 1 / (1 + (f / fc) * (f / fc)); };
        std::vector<Mode> out;

        if (md == 2)
        {
            const double g = std::log (sep) / std::log (1.594), r = 0.05 + 0.85 * pos, j0 = MEMB[0][1];

            for (size_t k = 0; k < std::size (MEMB); ++k)
            {
                const int m = (int) MEMB[k][0];
                const double j = MEMB[k][1], ra = std::pow (j / j0, g);
                if (f0 * ra > sr * 0.45) continue;
                const double a = std::abs (besselJ (m, j * r)) / (1 + 0.35 * m) * (k != 0 ? 2 * arm : 1) * soft (f0 * ra);
                if (a < 1e-5) continue;
                out.push_back ({ ra, a, std::pow (ra, kd) });
            }
        }
        else
        {
            out.push_back ({ 1, soft (f0), 1 });
            if (arm > 0.001 && f0 * sep < sr * 0.45)
                out.push_back ({ sep, arm * soft (f0 * sep), std::pow (sep, kd) * (md == 1 ? 0.7 : 1) });
        }

        return out;
    }

    void parche (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const long long md = iround (p ("modelo", 2));
        const double pA = p ("pA", 5), pT = p ("pT", 12), pAd = p ("aD", 160), aC = p ("aC", 1.8), dur = p ("dur", 0.5), sep = p ("sep", 1.594),
                     fmI = p ("fmI", 3), fmR = p ("fmR", 1.41), fmT = p ("fmT", 40);

        const int OS = md == 3 ? 4 : 1;
        const double sr = c.sr * OS, ts = c.ts, f0 = c.f0;
        F32 out ((size_t) c.n * (size_t) OS);

        const auto modes = parcheModes (p, f0, c.sr);
        const double aD = jmax (0.005, pAd * ts / 1000), atk = (0.05 + (1 - dur) * 2) * ts / 1000;
        const int atN = (int) std::max (1LL, iround (atk * sr));

        double longest = 0, sum = 0;
        for (auto& m : modes) { longest = jmax (longest, m.dk); sum += m.a; }
        if (modes.empty() || sum < 1e-9) { o.L.assign ((size_t) c.n, 0.0f); return; }

        const int end = (int) std::min ((double) out.size(), std::ceil ((aD * longest + atk) * sr) + 2);
        F64 bend ((size_t) std::max (0, end));
        const double d1 = std::exp (-1 / (jmax (1e-4, pT * ts / 1000) * sr)), fmax = c.sr * 0.45;
        double e = pA;
        for (int i = 0; i < end; ++i) { bend[(size_t) i] = std::pow (2.0, e / 12); e *= d1; }

        auto env = [&] (int i, double dk)
        {
            const double t = i / sr, x = t / (aD * dk);
            if (x >= 1) return 0.0;
            const double a = std::pow (1 - x, aC);
            return i < atN ? a * (0.5 - 0.5 * std::cos (PI * i / atN)) : a;
        };

        if (md == 3)
        {
            // FM: portadora (y una segunda a SEPARACIÓN) modulada por un seno cuyo índice se limpia con el tiempo
            const double iT = jmax (1e-4, fmT * ts / 1000), dI = std::exp (-1 / (iT * sr));
            const double a2 = modes.size() > 1 ? modes[1].a : 0, g = 1 / (modes[0].a + a2);
            double pc = 0, pc2 = 0, pm = 0, ix = fmI;

            for (int i = 0; i < end; ++i)
            {
                double f = f0 * bend[(size_t) i];
                if (f > fmax) f = fmax;
                const double mod = ix * std::sin (TAU * pm);
                ix *= dI; pm += f * fmR / sr; pc += f / sr; pc2 += f * sep / sr;
                double s = modes[0].a * std::sin (TAU * pc + mod) * env (i, 1);
                if (a2 != 0) s += a2 * std::sin (TAU * pc2 + mod) * env (i, modes[1].dk);
                out[(size_t) i] = f32 (s * g);
            }

            o.L = down4 (out);
            return;
        }

        const double k909 = md == 1 ? 1.2 : 0, kn = k909 != 0 ? 1 / std::tanh (k909) : 1;

        for (auto& m : modes)
        {
            const double a = m.a / sum;
            const int n = (int) std::min ((double) end, std::ceil ((aD * m.dk + atk) * sr) + 1);
            double ph = 0;

            for (int i = 0; i < n; ++i)
            {
                double f = f0 * m.ra * bend[(size_t) i];
                if (f > fmax) f = fmax;
                double s = std::sin (TAU * ph);
                ph += f / sr;
                if (k909 != 0) s = std::tanh (k909 * s) * kn;
                addTo (out[(size_t) i], s * a * env (i, m.dk));
            }
        }

        o.L = std::move (out);
    }

    //==============================================================================
    // BORDONERA: el «chss» de la caja. Ruido analógico, bordones que zumban con el parche o chasquidos sueltos
    void bordonera (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double ptipo = p ("tipo", 0), pcol = p ("col", 4500), ancho = p ("ancho", 2), vari = p ("vari", 1), paD = p ("aD", 200),
                     aC = p ("aC", 1.8), pret = p ("ret", 1.5), ten = p ("ten", 0.5), zum = p ("zum", 0.3), dens = p ("dens", 0.5), est = p ("est", 0.5);

        const double sr = c.sr, ts = c.ts;
        const int n = c.n;
        const long long tipo = iround (ptipo);
        const double seed = (double) (iround (vari) * 31 + 7) + c.vs, kp = std::pow (2.0, c.pit / 12);
        const double aD = jmax (0.005, paD * (1.6 - 1.2 * ten) * ts / 1000);
        const int ret = (int) iround (pret * ts * sr / 1000), atN = (int) std::max (1LL, iround (sr * 0.001));
        const int m = (int) std::min ((double) n, ret + atN + std::ceil (aD * sr) + 2);
        F32 L ((size_t) n), R ((size_t) n);

        if (m <= ret) { o.L = std::move (L); o.R = std::move (R); return; }

        const double col = pcol * kp;
        const double flo = clamp (col * std::pow (2.0, -ancho / 2), 30, sr * 0.45), fhi = clamp (col * std::pow (2.0, ancho / 2), 60, sr * 0.45);

        auto mk = [&] (double sd)
        {
            F32 z;

            if (tipo == 2)
            {
                // CRUJIDO: impulsos sueltos a ritmo aleatorio; con mucha densidad se vuelven ruido
                z.assign ((size_t) m, 0.0f);
                Rng r (sd);
                const double rate = 200 * std::pow (50.0, dens);
                double t = -std::log (1 - r() * 0.999) / rate;

                while (t * sr < m)
                {
                    const int i = (int) std::floor (t * sr);
                    const double u = r();
                    addTo (z[(size_t) i], (r() < 0.5 ? -1 : 1) * (0.25 + 0.75 * u * u));
                    t += -std::log (1 - r() * 0.999) / rate;
                }
            }
            else
            {
                z = noise (m, sd, sr);
            }

            biquad (z, bq::hp (sr, flo, 0.7071)); biquad (z, bq::hp (sr, flo, 0.7071));
            biquad (z, bq::lp (sr, fhi, 0.7071)); biquad (z, bq::lp (sr, fhi, 0.7071));
            const double rm = rms (z, ret, m), pk = peak (z);
            double g = rm > 1e-9 ? 0.3 / rm : 0;
            if (tipo == 2 && pk * g > 1.5) g = 1.5 / pk;
            gain (z, g);
            return z;
        };

        // Zumbido: los bordones golpean el parche de abajo una vez por ciclo de la nota
        F32 zm ((size_t) m);
        const double zq = tipo == 1 ? 4 + 16 * ten : 2, zn = std::pow (2 * PI * zq, 0.25), f0 = c.f0;
        Rng zr (seed + 77);
        double ph = 0, fz = f0;

        for (int i = 0; i < m; ++i)
        {
            if (zum < 0.001) { zm[(size_t) i] = 1; continue; }
            const double v = std::pow (0.5 + 0.5 * std::cos (TAU * ph), zq) * zn;
            ph += fz / sr;
            if (ph >= 1) { ph -= 1; fz = f0 * (1 + (zr() - 0.5) * (tipo == 1 ? 0.06 : 0.02)); }
            zm[(size_t) i] = f32 (1 - zum + zum * v);
        }

        const F32 a = mk (seed);
        const F32 b = est > 0.01 ? mk (seed + 101) : a;
        const double w = est * 0.5;

        for (int i = ret; i < m; ++i)
        {
            const int t = i - ret;
            const double x = t / (aD * sr);
            if (x >= 1) break;
            double e = std::pow (1 - x, aC) * (double) zm[(size_t) i];
            if (t < atN) e *= 0.5 - 0.5 * std::cos (PI * t / atN);
            const double av = a[(size_t) i], bv = b[(size_t) i];
            L[(size_t) i] = f32 ((av * (1 - w) + bv * w) * e);
            R[(size_t) i] = f32 ((av * (1 - w) - bv * w) * e);
        }

        o.L = std::move (L);
        o.R = std::move (R);
    }

    //==============================================================================
    // BAQUETA: el primer instante del golpe. Clic, madera, rimshot, aro, zap, ruido o la mano de Percuspín

    // Parciales de cada tipo: razón, ganancia y razón de caída (B.BAQP)
    struct Partial { double ra, g, dk; };
    const std::vector<Partial> BAQP[] = {
        { { 1, 1, 1 } },
        { { 1, 1, 1 }, { 2.76, 0.6, 0.55 } },
        { { 1, 1, 1 }, { 1.47, 0.85, 0.9 }, { 2.09, 0.7, 0.8 }, { 2.56, 0.55, 0.7 }, { 3.17, 0.45, 0.6 } },
        { { 1, 1, 1 }, { 1.58, 0.6, 0.7 }, { 2.73, 0.35, 0.5 } },
        { { 1, 1, 1 } },
        {},
        { { 1, 1, 1 }, { 2.3, 0.4, 0.5 } }   // MANO: solo en Percuspín
    };

    void baqueta (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double ptipo = p ("tipo", 0), freq = p ("freq", 3000), sw = p ("sw", 8), pdec = p ("dec", 10), reso = p ("reso", 0.3), dur = p ("dur", 0.3),
                     ruido = p ("ruido", 0.3), ptono = p ("tono", 5000), pnDec = p ("nDec", 6), ancho = p ("ancho", 0.3);

        const int OS = 4;
        const double sr = c.sr * OS, ts = c.ts, kp = std::pow (2.0, c.pit / 12), fq = freq * kp;
        const long long tipo = std::clamp (iround (ptipo), 0LL, 6LL);
        const auto& parts = BAQP[tipo];
        const double ring = tipo == 2 ? 1 + 4 * reso : tipo == 3 ? 1 + 3 * reso : tipo == 6 ? 1 + 2 * reso : 1;
        const double dec = jmax (2e-4, pdec * ts / 1000), nDec = pnDec * ts / 1000;
        F32 L ((size_t) c.n), R ((size_t) c.n);

        if (! parts.empty())
        {
            double gs = 0, dmax = 0;
            std::vector<Partial> pr;

            for (size_t j = 0; j < parts.size(); ++j)
            {
                const auto& q = parts[j];
                const double g = j != 0 && tipo == 1 ? q.g * reso / 0.6 : q.g, d = dec * (j != 0 ? q.dk * ring : 1);
                gs += g; dmax = jmax (dmax, d);
                pr.push_back ({ q.ra, g, d });
            }

            const int n = (int) std::min ((double) c.n * OS, std::ceil (dmax * sr * 1.02) + 64);
            F32 y ((size_t) std::max (0, n));
            const double fmax = c.sr * 0.45, k = 0.3 + dur * dur * 16, kn = 1 / std::tanh (k);
            const double swT = jmax (2e-4, dec * (tipo == 4 ? 0.12 : 0.22));
            const double ex = tipo == 0 ? 3 : tipo == 2 || tipo == 6 ? 2.5 : tipo == 4 ? 2 : 2.2;
            const double mA = (0.6 + 2 * (1 - dur)) / 1000;   // la mano es blanda: tarda un poco en apoyarse
            std::array<double, 8> ph {};

            for (int i = 0; i < n; ++i)
            {
                const double t = i / sr, b = std::pow (2.0, sw * std::exp (-t / swT) / 12);
                double s = 0;

                for (size_t j = 0; j < pr.size(); ++j)
                {
                    const double x = t / pr[j].dk;
                    if (x >= 1) continue;
                    double f = fq * pr[j].ra * b;
                    if (f > fmax) f = fmax;
                    ph[j] += f / sr;
                    s += pr[j].g * std::sin (TAU * ph[j]) * std::pow (1 - x, ex);
                }

                if (tipo == 0 && t < 0.0002) s *= t / 0.0002;
                else if (tipo == 6 && t < mA) s *= 0.5 - 0.5 * std::cos (PI * t / mA);
                y[(size_t) i] = f32 (std::tanh (k * s / gs) * kn);
            }

            const F32 od = down4 (y);
            const double tg = 1 - ruido * 0.5;
            for (size_t i = 0; i < od.size() && i < (size_t) c.n; ++i) { L[i] = f32 ((double) od[i] * tg); R[i] = f32 ((double) od[i] * tg); }
        }

        const double ng = tipo == 5 ? 1 : ruido;

        if (ng > 0.001)
        {
            const int m = (int) std::min ((double) c.n, std::ceil (nDec * c.sr) + 32);
            const double tono = clamp (ptono * kp, 100, c.sr * 0.45);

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
                addTo (L[(size_t) i], (av * (1 - w) + bv * w) * ng);
                addTo (R[(size_t) i], (av * (1 - w) - bv * w) * ng);
            }
        }

        o.L = std::move (L);
        o.R = std::move (R);
    }

    //==============================================================================
    // PALMADA: varias palmadas casi a la vez y una cola (808, 909, manos o grupo)
    struct Clap { double t, a, f, pan; };

    /** Momentos, volumen, tono y posición de cada palmada (B.claps) */
    std::vector<Clap> claps (const Params& p, double ts, double seed)
    {
        Rng r (seed * 3 + 1);
        const long long tipo = iround (p ("tipo", 0));
        const bool grp = tipo == 3;
        const double des = p ("des", 0.3), ancho = p ("ancho", 0.5);
        const long long N = iround (p ("num", 4)) * (grp ? 3 : 1);
        const double sep = p ("sep", 10) * ts / 1000 * (grp ? 0.45 : 1);
        std::vector<Clap> out;
        double t = 0;

        for (long long k = 0; k < N; ++k)
        {
            const double j = (r() - 0.5) * des * (grp ? 1.6 : 0.8), u = r(), v = r(), w = r();
            if (k != 0) t += sep * jmax (0.15, 1 + j);
            out.push_back ({ t, 1 - des * 0.5 * u, tipo >= 2 ? std::pow (2.0, des * 0.6 * (v * 2 - 1)) : 1, ancho * (w * 2 - 1) });
        }

        return out;
    }

    void palmada (const EngineContext& c, const Params& p, EngineOutput& o)
    {
        const double ptipo = p ("tipo", 0), pdec = p ("dec", 8), ptono = p ("tono", 1200), reso = p ("reso", 0.3), vari = p ("vari", 1),
                     cola = p ("cola", 0.5), cDec = p ("cDec", 180), ancho = p ("ancho", 0.5);

        const double sr = c.sr, ts = c.ts;
        const int n = c.n;
        const long long tipo = iround (ptipo);
        const double seed = (double) (iround (vari) * 31 + 11) + c.vs, kp = std::pow (2.0, c.pit / 12);
        F32 L ((size_t) n), R ((size_t) n);
        const auto cl = claps (p, ts, seed);
        const bool grp = tipo == 3;
        const double dec = pdec * ts / 1000 * (grp ? 1.6 : 1), q = 0.7 + reso * reso * 10;
        const double tono = ptono * kp;
        const int dN = (int) std::max (8LL, iround (dec * sr)), aN = (int) std::max (1LL, iround (sr * (tipo == 2 ? 0.0003 : 0.0001)));

        auto band = [&] (F32 z, double f, double qq)
        {
            biquad (z, bq::bp (sr, clamp (f, 100, sr * 0.45), qq));
            if (tipo == 1) biquad (z, bq::hp (sr, clamp (f * 0.5, 50, sr * 0.45), 0.7071));
            const double rm = rms (z, 0, (int) z.size());
            if (rm > 1e-9) gain (z, 0.35 / rm);
            return z;
        };

        const double last = cl.empty() ? 0 : cl.back().t;
        const int M = (int) std::min ((double) n, std::ceil ((last + dec) * sr) + dN + 4);
        const bool hasShared = tipo < 2;
        const F32 shared = hasShared ? band (noise (M, seed, sr), tono, q) : F32();

        for (size_t k = 0; k < cl.size(); ++k)
        {
            const auto& b = cl[k];
            const long long s0 = iround (b.t * sr);
            if (s0 >= n) continue;

            const F32 z = hasShared ? F32() : band (noise (dN + 8, seed + 31 * (double) (k + 1), sr), tono * b.f, q);
            const double gl = std::cos ((b.pan + 1) * PI / 4) * std::sqrt (2.0), gr = std::sin ((b.pan + 1) * PI / 4) * std::sqrt (2.0);

            for (int i = 0; i < dN && s0 + i < n; ++i)
            {
                const double x = (double) i / dN;
                double e = tipo == 0 ? 1 - x : tipo == 1 ? (1 - x) * (1 - x) : std::pow (1 - x, 2.5);
                if (i < aN) e *= (double) i / aN;
                const size_t si = (size_t) (s0 + i);
                const double src = hasShared ? (si < shared.size() ? (double) shared[si] : 0.0) : (double) z[(size_t) i];
                const double v = src * e * b.a;
                addTo (L[si], v * gl);
                addTo (R[si], v * gr);
            }
        }

        if (cola > 0.001)
        {
            // Cola: el mismo ruido, más ancho, que sale de la última palmada
            const double cD = jmax (0.01, cDec * ts / 1000);
            const int t0 = (int) iround (last * sr);
            const int m = (int) std::min ((double) (n - t0), std::ceil (cD * sr) + 2);

            if (m > 8)
            {
                auto mk = [&] (double sd) { return band (noise (m, sd, sr), tono * 0.9, jmax (0.6, q * 0.6)); };
                const F32 a = mk (seed + 500);
                const F32 b = ancho > 0.01 ? mk (seed + 601) : a;
                const double w = ancho * 0.5, g = cola * 0.6;
                const int at = (int) iround (sr * 0.002);

                for (int i = 0; i < m; ++i)
                {
                    const double x = i / (cD * sr);
                    if (x >= 1) break;
                    double e = std::pow (1 - x, 3) * g;
                    if (i < at) e *= (double) i / at;
                    const double av = a[(size_t) i], bv = b[(size_t) i];
                    addTo (L[(size_t) (t0 + i)], (av * (1 - w) + bv * w) * e);
                    addTo (R[(size_t) (t0 + i)], (av * (1 - w) - bv * w) * e);
                }
            }
        }

        o.L = std::move (L);
        o.R = std::move (R);
    }
}

bool renderCajaEngine (const std::string& type, const EngineContext& c, const Params& p, EngineOutput& o)
{
    if (type == "parche")    { parche (c, p, o);    return true; }
    if (type == "bordonera") { bordonera (c, p, o); return true; }
    if (type == "baqueta")   { baqueta (c, p, o);   return true; }
    if (type == "palmada")   { palmada (c, p, o);   return true; }
    return false;
}

}
