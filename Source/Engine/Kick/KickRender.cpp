// Render del bombo completo de Kickopotamus y de la caja de Suricaja: traducción de B.renderPart y B.renderKick,
// y lectura del bombo o la caja (JSON). Suricaja añade el TOQUE: nivel del golpe, variantes y golpe de referencia.

#include "KickCore.h"

#include <algorithm>

namespace valley::kick
{

namespace
{
    inline float f32 (double v)  { return (float) v; }

    void readParams (const json::Value* v, Params& out)
    {
        if (v == nullptr || ! v->isObject()) return;

        for (auto& kv : v->obj)
        {
            if (kv.second.isNumber())
            {
                out.num[kv.first] = kv.second.num;
            }
            else if (kv.second.isBool())
            {
                out.num[kv.first] = kv.second.b ? 1.0 : 0.0;
            }
            else if (kv.first == "pts" && kv.second.isArray())
            {
                out.hasPts = true;
                for (auto& pt : kv.second.arr)
                    if (pt.isArray() && pt.arr.size() >= 2 && pt.arr[0].isNumber() && pt.arr[1].isNumber())
                        out.pts.emplace_back (pt.arr[0].num, pt.arr[1].num);
            }
        }
    }

    struct Ctx
    {
        double sr, beat, lenBeats;
        int n, tr;
        bool loop;
        const SampleMap* samples;
    };

    /** Una capa (sin volumen): motor → color → desplazar → fundidos → polaridad. R vacío = mono. */
    double seedOr1 (double s)  { return s != 0 && ! std::isnan (s) ? s : 1; }

    void renderPart (const Part& pt, const Kick& K, const Ctx& c, const Variant& v, F32& L, F32& R)
    {
        const double sr = c.sr;
        const int n = c.n;
        const double tr = pt.kt ? c.tr + v.dt : 0;

        EngineContext ec;
        ec.sr = sr; ec.n = n; ec.beat = c.beat; ec.lenBeats = c.lenBeats; ec.loop = c.loop; ec.ts = pt.str * v.tk;
        ec.f0 = midiHz (K.key + pt.pit + tr);
        ec.seed = seedOr1 (pt.seed) * 131 + (double) (hash (pt.type) % 997) + v.vs;
        ec.vs = v.vs;
        ec.smpId = pt.smpId;
        ec.samples = c.samples;
        ec.off = (int) iround (pt.off * sr / 1000);
        ec.pit = pt.pit + tr;
        ec.f0key = midiHz (K.key + tr);

        EngineOutput o;
        if (! renderEngine (pt.type, ec, pt.p, o)) { L.assign ((size_t) n, 0.0f); R.clear(); return; }

        L = std::move (o.L);
        R = std::move (o.R);
        const bool st = ! R.empty();
        const Params& col = pt.c;

        auto color = [&] (F32& x)
        {
            const double eF = col ("eF", 800), eG = col ("eG", 0), dM = col ("dM", 0), dD = col ("dD", 0), dX = col ("dX", 1), hp = col ("hp", 10), lp = col ("lp", 20000);

            if (std::abs (eG) > 0.05) biquad (x, bq::peak (sr, eF, 1, eG));

            if (dD > 0.05)
            {
                const int m = (int) iround (dM);
                const double w = dX;
                F32 d = shape (x, m, dD);
                if (m == 2 || m == 6 || m == 8) dcBlock (d, sr, 6);
                if (w < 0.999) for (size_t i = 0; i < d.size(); ++i) d[i] = f32 ((double) d[i] * w + (double) x[i] * (1 - w));
                x = std::move (d);
            }

            if (hp > 12) biquad (x, bq::hp (sr, hp, 0.7071));
            if (lp < 19500) biquad (x, bq::lp (sr, lp, 0.7071));
        };

        color (L);
        if (st) color (R);

        if (o.hasPost) { mulAdd (L, o.post, 1); if (st) mulAdd (R, o.post, 1); }
        if (o.shelf != 0) { const Bq k = bq::ls (sr, 90, 0.7, o.shelf); biquad (L, k); if (st) biquad (R, k); }

        // Desplazar: el rumble se desplaza por dentro; lo demás se mueve y se rellena con silencio
        const int sh = pt.type == "rumble" ? 0 : (int) iround (pt.off * sr / 1000);

        if (sh != 0)
        {
            auto mv = [&] (const F32& x)
            {
                F32 y ((size_t) n);

                if (sh > 0)
                {
                    const int m = std::min (sh, n);
                    std::copy (x.begin(), x.begin() + (n - m), y.begin() + m);
                    return y;
                }

                // Al adelantar una capa, su final se funde en 4 ms para que no haga clic
                const int from = std::min (-sh, n);
                std::copy (x.begin() + from, x.begin() + n, y.begin());
                const int e0 = std::max (0, n + sh), f = (int) std::min ((long long) e0, iround (sr * 0.004));
                for (int i = 0; i < f; ++i) { auto& v = y[(size_t) (e0 - 1 - i)]; v = f32 ((double) v * (0.5 - 0.5 * std::cos (PI * i / f))); }
                return y;
            };

            L = mv (L);
            if (st) R = mv (R);
        }

        // Fundidos y recorte
        const int s0 = std::max (0, sh), fi = (int) iround (pt.fi * sr / 1000);
        const int eN = pt.end >= 1.999 ? n : (int) std::min ((long long) n, iround (pt.end * c.beat));
        const int fo = (int) std::max (1LL, iround (pt.fo * sr / 1000));
        const int fs = (int) iround (pt.fs);

        auto fd = [&] (F32& x)
        {
            for (int i = 0; i < fi && s0 + i < n; ++i) { auto& v = x[(size_t) (s0 + i)]; v = f32 ((double) v * fadeShape ((double) i / fi, fs)); }

            if (eN < n || pt.end < 1.999)
            {
                for (int i = std::max (0, eN - fo); i < eN; ++i) { auto& v = x[(size_t) i]; v = f32 ((double) v * fadeShape ((double) (eN - i) / fo, fs)); }
                for (int i = std::max (0, eN); i < n; ++i) x[(size_t) i] = 0;
            }

            if (pt.pol < 0) for (int i = 0; i < n; ++i) x[(size_t) i] = -x[(size_t) i];
        };

        fd (L);
        if (st) fd (R);
    }
}

//==============================================================================
Variant variant (double partSeed, int k, double amt)
{
    if (k == 0 || ! (amt > 0)) return {};
    Rng r (toUint32 (seedOr1 (partSeed) * 7919 + k * 104729.0 + 17));
    Variant v;
    v.dt = (r() * 2 - 1) * 0.1 * amt;
    v.tk = 1 + (r() * 2 - 1) * 0.06 * amt;
    v.vs = k * 7919.0;
    v.dg = (r() * 2 - 1) * amt;
    return v;
}

double velLevel (double vel, double curva)
{
    return std::pow (clamp (vel, 0, 1), std::pow (2.0, -1.5 * curva));
}

double loudness (const F32& L, const F32& R, double sr)
{
    const int m = (int) std::min ((long long) L.size(), iround (sr * 0.15));
    double s = 0;
    for (int i = 0; i < m; ++i) { const double v = ((double) L[(size_t) i] + (double) R[(size_t) i]) * 0.5; s += v * v; }
    return std::sqrt (s / std::max (1, m));
}

//==============================================================================
double detectF0 (const F32& x, double sr, double lo, double hi)
{
    // B.spectrum de lo que queda al quitar el ataque (el primer 18 %), con ventana de Hann
    const int n = 1 << 17, a = (int) std::floor ((double) x.size() * 0.18), L = std::min ((int) x.size() - a, n);
    if (L < 2) return 0;

    F64 re ((size_t) n), im ((size_t) n);
    for (int i = 0; i < L; ++i) re[(size_t) i] = (double) x[(size_t) (a + i)] * (0.5 - 0.5 * std::cos (TAU * i / (L - 1)));
    fft (re, im, false);

    const double k = 4.0 / L;
    const auto m = [&] (int i) -> double { return f32 (std::sqrt (re[(size_t) i] * re[(size_t) i] + im[(size_t) i] * im[(size_t) i]) * k); };

    int bi = 0;
    double bv = 0;
    const int i0 = (int) std::ceil (lo * n / sr), i1 = std::min (n / 2 - 2, (int) std::floor (hi * n / sr));
    for (int i = i0; i <= i1; ++i) if (const double v = m (i); v > bv) { bv = v; bi = i; }
    if (bi == 0) return 0;

    const double y0 = m (bi - 1), y1 = m (bi), y2 = m (bi + 1), den = 2 * (y0 - 2 * y1 + y2), d = (y0 - y2) / (den != 0 ? den : 1);
    return (bi + clamp (d, -0.5, 0.5)) * sr / n;
}

void measure (Sample& s)
{
    F32 m = s.L;
    s.peak = 0;

    for (size_t i = 0; i < m.size(); ++i)
    {
        const double l = s.L[i], r = s.R.empty() ? l : (double) s.R[i];
        m[i] = f32 ((l + r) * 0.5);
        s.peak = std::max ({ s.peak, std::abs (l), std::abs (r) });
    }

    s.f0 = detectF0 (m, s.sr);
}

//==============================================================================
bool parseKick (const json::Value& v, Kick& k)
{
    if (! v.isObject()) return false;

    k = Kick();
    k.name = v.stringOr ("name", "");
    k.style = v.stringOr ("style", "");
    k.bpm = v.numberOr ("bpm", 150);
    k.key = v.numberOr ("key", 31);
    k.len = v.numberOr ("len", 1);

    if (auto* parts = v.get ("parts"); parts != nullptr && parts->isArray())
    {
        for (auto& pv : parts->arr)
        {
            if (! pv.isObject()) continue;
            Part pt;
            pt.type = pv.stringOr ("type", "");
            pt.id = (int) pv.numberOr ("id", 0);
            pt.vol = pv.numberOr ("vol", 0);
            pt.vel = pv.numberOr ("vel", 1);
            pt.pit = pv.numberOr ("pit", 0);
            pt.str = pv.numberOr ("str", 1);
            pt.off = pv.numberOr ("off", 0);
            pt.fi = pv.numberOr ("fi", 0);
            pt.end = pv.numberOr ("end", 2);
            pt.fo = pv.numberOr ("fo", 6);
            pt.fs = pv.numberOr ("fs", 0);
            pt.pol = pv.numberOr ("pol", 1);
            pt.seed = pv.numberOr ("seed", 0);
            pt.mute = pv.boolOr ("mute", false);
            pt.solo = pv.boolOr ("solo", false);
            pt.kt = pv.boolOr ("kt", false);          // como en JavaScript: si falta, no sigue la nota
            readParams (pv.get ("p"), pt.p);
            readParams (pv.get ("c"), pt.c);
            if (auto* smp = pv.get ("smp"); smp != nullptr && smp->isObject()) pt.smpId = smp->stringOr ("id", "");
            k.parts.push_back (std::move (pt));
        }
    }

    if (auto* fx = v.get ("fx"); fx != nullptr && fx->isArray())
    {
        for (auto& fv : fx->arr)
        {
            if (! fv.isObject()) continue;
            FxSlot f;
            f.type = fv.stringOr ("type", "");
            f.on = fv.boolOr ("on", false);
            f.mix = fv.numberOr ("mix", 1);
            readParams (fv.get ("p"), f.p);
            k.fx.push_back (std::move (f));
        }
    }

    if (auto* o = v.get ("out"); o != nullptr && o->isObject())
    {
        k.outGain = o->numberOr ("gain", 0);
        k.outCeil = o->numberOr ("ceil", -0.3);
        k.outFade = o->numberOr ("fade", 5);
        k.outAuto = o->boolOr ("auto", true);
    }

    if (auto* t = v.get ("toque"); t != nullptr && t->isObject())
    {
        k.rango = t->numberOr ("rango", 24);
        k.curva = t->numberOr ("curva", 0);
        k.brillo = t->numberOr ("brillo", 0.3);
        k.ten = t->numberOr ("ten", 0.5);
        k.vari = t->numberOr ("vari", 0.4);
    }

    k.cut = v.boolOr ("cut", false);
    k.cola = clamp (v.numberOr ("cola", 0), 0, 20);   // la página no pasa de 6; un archivo dañado, a saber

    return true;
}

bool parseKick (const std::string& text, Kick& k)
{
    json::Value v;
    return json::parse (text, v) && parseKick (v, k);
}

//==============================================================================
RenderResult renderKick (const Kick& K, const RenderOptions& opt)
{
    clearCaches();

    RenderResult res;
    const double sr = opt.sr != 0 ? opt.sr : 48000.0;
    const double beat = sr * 60 / K.bpm;
    const bool loop = K.len != 0;
    const double lenBeats = loop ? K.len : K.cola > 0 ? K.cola * K.bpm / 60 : 4;
    const int whole = (int) iround (beat * lenBeats);

    Ctx c { sr, beat, lenBeats, whole, opt.tr, loop, opt.samples };
    const bool anySolo = std::any_of (K.parts.begin(), K.parts.end(), [] (const Part& p) { return p.solo; });

    F32 sumL ((size_t) whole), sumR ((size_t) whole);

    const double lv = clamp (opt.lvl, 0, 1);
    const int vk = opt.vari;

    for (auto& pt : K.parts)
    {
        const bool aud = anySolo ? pt.solo : ! pt.mute;
        if (! aud) continue;

        // Cada variante mueve el tono, los tiempos, el grano y el nivel; los golpes fuertes suben de tono (TENSIÓN)
        Variant v = variant (pt.seed, vk, K.vari);
        v.dt += K.ten * (lv - 1);

        F32 L, R;
        renderPart (pt, K, c, v, L, R);
        if (L.empty() && R.empty()) continue;

        const double g = db2g (pt.vol + v.dg - pt.vel * K.rango * (1 - lv));
        mulAdd (sumL, L, g);
        mulAdd (sumR, R.empty() ? L : R, g);
    }

    // Las capas se calculan enteras (algunas se igualan con su largo). Lo que cuesta son los efectos: ahí se acorta
    const int n = ! loop && opt.maxSeconds > 0 ? (int) std::min ((long long) whole, iround (opt.maxSeconds * sr)) : whole;
    sumL.resize ((size_t) n);
    sumR.resize ((size_t) n);

    // BRILLO: los golpes flojos pasan por un paso bajo que se cierra cuanto más flojos son
    if (K.brillo > 0.001 && lv < 0.999)
    {
        const Bq k = bq::lp (sr, 18000 * std::pow (2.0, -5 * K.brillo * (1 - lv)), 0.7071);
        biquad (sumL, k);
        biquad (sumR, k);
    }

    // Con ganancia automática la suma entra a los efectos a 0 dB de pico. Los golpes flojos y las variantes usan las
    // ganancias del golpe de referencia: así entran más flojos a los efectos y distorsionan menos
    const bool autoG = K.outAuto;
    const double pkIn = jmax (peak (sumL), peak (sumR)), gIn = opt.hasRef ? opt.refGIn : autoG && pkIn > 1e-6 ? 1 / pkIn : 1;
    if (gIn != 1) { gain (sumL, gIn); gain (sumR, gIn); }

    // En bucle la suma llega a cero al final del tiempo
    const int fdN = (int) std::min ((long long) n, std::max (8LL, iround (K.outFade * sr / 1000)));
    if (loop)
    {
        for (int i = 0; i < fdN; ++i)
        {
            const double k = 0.5 - 0.5 * std::cos (PI * i / fdN);
            sumL[(size_t) (n - 1 - i)] = f32 ((double) sumL[(size_t) (n - 1 - i)] * k);
            sumR[(size_t) (n - 1 - i)] = f32 ((double) sumR[(size_t) (n - 1 - i)] * k);
        }
    }

    const double f0 = midiHz (K.key + opt.tr);
    fxChain (sumL, sumR, K.fx, { sr, beat, f0, 0 });
    F32& pL = sumL;
    F32& pR = sumR;
    dcBlock (pL, sr, 4);
    dcBlock (pR, sr, 4);

    // Salida: ganancia automática al techo, ganancia manual, recorte de seguridad y fundido final
    const double ceil = db2g (K.outCeil), pk = jmax (peak (pL), peak (pR));
    const double ag = opt.hasRef ? opt.refAg : autoG && pk > 1e-6 ? ceil / pk : 1;
    double g = ag * db2g (K.outGain);

    // Volumen según la velocidad: el golpe flojo sale RANGO·(1 − nivel) dB por debajo del de referencia, pase lo que
    // pase en los efectos. Cada variante se mueve además ±0,5 dB·VARIACIÓN
    const double ld = loudness (pL, pR, sr) * g;

    if (opt.hasRef && opt.refL > 1e-9 && ld > 1e-9 && (lv < 1 || vk != 0))
    {
        const double tgt = opt.refL * db2g (-K.rango * (1 - lv) + (vk != 0 ? variant (7, vk, K.vari).dg * 0.5 : 0));
        g *= std::min (tgt / ld, pk * g > 1e-9 ? ceil / (pk * g) : 1);
    }

    F32 oL ((size_t) n), oR ((size_t) n);
    int clips = 0;
    const double cc = ceil * 1.0002;   // un recorte de verdad pasa del techo más de una milésima de dB

    for (int i = 0; i < n; ++i)
    {
        double a = (double) pL[(size_t) i] * g, b = (double) pR[(size_t) i] * g;
        if (a > ceil) { if (a > cc) ++clips; a = ceil; } else if (a < -ceil) { if (a < -cc) ++clips; a = -ceil; }
        if (b > ceil) b = ceil; else if (b < -ceil) b = -ceil;
        oL[(size_t) i] = f32 (a); oR[(size_t) i] = f32 (b);
    }

    int N = n;

    if (! loop)
    {
        // Cola completa: recorta el silencio del final
        int last = 0;
        const double th = db2g (-66);
        for (int i = n - 1; i >= 0; --i)
            if (std::abs ((double) oL[(size_t) i]) > th || std::abs ((double) oR[(size_t) i]) > th) { last = i; break; }

        N = (int) std::min ((long long) n, last + iround (sr * 0.02));

        if (N == n && n < whole)
        {
            RenderOptions all = opt;   // dura más de lo previsto
            all.maxSeconds = 0;
            return renderKick (K, all);
        }

        oL.resize ((size_t) N);
        oR.resize ((size_t) N);

        if (N == n)
        {
            const int f = (int) iround (n * 0.2);
            for (int i = 0; i < f; ++i)
            {
                const double k = 0.5 - 0.5 * std::cos (PI * i / f);
                oL[(size_t) (N - 1 - i)] = f32 ((double) oL[(size_t) (N - 1 - i)] * k);
                oR[(size_t) (N - 1 - i)] = f32 ((double) oR[(size_t) (N - 1 - i)] * k);
            }
        }
    }

    const int fN = (int) std::min ((long long) N, std::max (8LL, iround (K.outFade * sr / 1000)));
    for (int i = 0; i < fN; ++i)
    {
        const double k = 0.5 - 0.5 * std::cos (PI * i / fN);
        oL[(size_t) (N - 1 - i)] = f32 ((double) oL[(size_t) (N - 1 - i)] * k);
        oR[(size_t) (N - 1 - i)] = f32 ((double) oR[(size_t) (N - 1 - i)] * k);
    }

    res.sr = sr; res.n = N; res.beat = beat; res.loop = loop; res.f0 = f0;
    res.autoGain = g2db (ag * gIn); res.clips = clips; res.postGain = g; res.inGain = gIn;
    res.refGIn = gIn; res.refAg = ag; res.refL = ld;
    res.outL = std::move (oL);
    res.outR = std::move (oR);
    clearCaches();
    return res;
}

}
