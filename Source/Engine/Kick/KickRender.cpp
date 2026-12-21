// Render del bombo completo de Kickopotamus: traducción de B.renderPart y B.renderKick, y lectura del bombo (JSON)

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
        const std::map<int, Sample>* samples;
    };

    /** Una capa (sin volumen): motor → color → desplazar → fundidos → polaridad. R vacío = mono. */
    void renderPart (const Part& pt, const Kick& K, const Ctx& c, F32& L, F32& R)
    {
        const double sr = c.sr;
        const int n = c.n;
        const double tr = pt.kt ? c.tr : 0;

        EngineContext ec;
        ec.sr = sr; ec.n = n; ec.beat = c.beat; ec.lenBeats = c.lenBeats; ec.loop = c.loop; ec.ts = pt.str;
        ec.f0 = midiHz (K.key + pt.pit + tr);
        ec.seed = (pt.seed != 0 && ! std::isnan (pt.seed) ? pt.seed : 1) * 131 + (double) (hash (pt.type) % 997);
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
            if (auto* smp = pv.get ("smp"); smp != nullptr && smp->isObject()) pt.smpId = (int) smp->numberOr ("id", 0);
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
    const double lenBeats = loop ? K.len : 4;
    const int n = (int) iround (beat * lenBeats);

    Ctx c { sr, beat, lenBeats, n, opt.tr, loop, opt.samples };
    const bool anySolo = std::any_of (K.parts.begin(), K.parts.end(), [] (const Part& p) { return p.solo; });

    F32 sumL ((size_t) n), sumR ((size_t) n);

    for (auto& pt : K.parts)
    {
        const bool aud = anySolo ? pt.solo : ! pt.mute;
        if (! aud) continue;

        F32 L, R;
        renderPart (pt, K, c, L, R);
        if (L.empty() && R.empty()) continue;

        const double g = db2g (pt.vol);
        mulAdd (sumL, L, g);
        mulAdd (sumR, R.empty() ? L : R, g);
    }

    // Con ganancia automática la suma entra a los efectos a 0 dB de pico
    const bool autoG = K.outAuto;
    const double pkIn = jmax (peak (sumL), peak (sumR)), gIn = autoG && pkIn > 1e-6 ? 1 / pkIn : 1;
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
    const double ag = autoG && pk > 1e-6 ? ceil / pk : 1, g = ag * db2g (K.outGain);
    F32 oL ((size_t) n), oR ((size_t) n);
    int clips = 0;

    for (int i = 0; i < n; ++i)
    {
        double a = (double) pL[(size_t) i] * g, b = (double) pR[(size_t) i] * g;
        if (a > ceil) { a = ceil; ++clips; } else if (a < -ceil) { a = -ceil; ++clips; }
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
    res.outL = std::move (oL);
    res.outR = std::move (oR);
    clearCaches();
    return res;
}

}
