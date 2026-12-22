#include "GrilloEngine.h"

// La voz: 8 motores de síntesis + oscilador + filtro + envolventes.
namespace valley::grillo
{
namespace
{
    /** Frecuencias centrales de las 16 bandas del vocoder. */
    struct VocoderBands
    {
        float f[16];
        VocoderBands() { for (int b = 0; b < 16; ++b) f[b] = (float) (120 * std::pow (7500.0 / 120, b / 15.0)); }
    };

    const VocoderBands vocoderBands;

    double wave (int k, double ph, double dt, Random& rng)
    {
        switch (k)
        {
            case 0:  return fsin (ph);
            case 1:  return 1 - 4 * std::abs (ph - 0.5);
            case 2:  return 2 * ph - 1 - blep (ph, dt);
            case 3:  return (ph < 0.5 ? 1 : -1) + blep (ph, dt) - blep (std::fmod (ph + 0.5, 1.0), dt);
            default: return rng.next() * 2 - 1;
        }
    }

    /** Vuelta de la fase. El original resta 1; con notas altísimas haría falta restar más y se saldría de la tabla. */
    inline void wrap (double& ph)                       { if (ph >= 1) ph -= std::floor (ph); }

    /** Lectura lineal de una muestra. */
    inline double lerp (const float* d, int i, double f)  { const double a = d[i]; return a + ((double) d[i + 1] - a) * f; }
}

//==============================================================================
void Voice::finish()
{
    active = false;

    if (sample != nullptr)
    {
        sample->voices.fetch_sub (1, std::memory_order_acq_rel);
        sample = nullptr;
    }
}

void Voice::start (int64_t newAge, int si, int n, double vel, double g, int off, const Zone* zone, int sl)
{
    finish();
    active = true; sound = si; age = newAge; note = n; velocity = vel; slice = sl;
    gate = g; delay = off; rel = false; kill = 0; done = false; fresh = true; ended = false;
    aS = 1; aL = 0; fS = 1; fL = 0;
    for (auto& x : lock) x = -1;
    std::memset (ms, 0, sizeof (ms));
    std::memset (modOut, 0, sizeof (modOut));
    std::memset (lfoPhase, 0, sizeof (lfoPhase));

    hasZone = zone != nullptr;
    zoneRoot = hasZone ? zone->root : 60;
    zoneCents = hasZone ? zone->cents : 0;
    sample = hasZone ? zone->sample.get() : nullptr;
    if (sample != nullptr) sample->voices.fetch_add (1, std::memory_order_acq_rel);

    flt.reset(); pg = -1; pcn = -1;
    ph = 0; oph = 0; cph = 0; mph = 0; mprev = 0;
    numGrains = 0; gNext = 0; scan = 0;
    std::memset (aPh, 0, sizeof (aPh));
    std::memset (aAm, 0, sizeof (aAm));
    ksW = 0; ksLP = 0; dcx = 0; dcy = 0; exc = 0;
    std::memset (vs, 0, sizeof (vs));
    std::memset (ve, 0, sizeof (ve));
    vph = 0;
}

void Voice::release()
{
    if (aS > 0 && aS < 3) { aS = 3; fS = 3; }
    rel = true;
    gate = 0;
}

void Voice::computeParams (const Sound& cs)
{
    for (int p = 0; p < soundParams.n; ++p)
    {
        const double x = (double) (lock[p] >= 0 ? lock[p] : cs.cur[p]) + cs.acc[p] + acc[p];

        // Con el mando quieto, el valor es el de antes: se ahorra la exponencial
        if (sumsValid && x == lastSum[p])
            continue;

        lastSum[p] = x;
        const double c = x < 0 ? 0 : x > 1 ? 1 : x;
        ne[p] = (float) c;
        pe[p] = (float) pDen (soundParams[p], c);
    }

    sumsValid = true;
}

void Voice::computeRegion (const Sound& cs)
{
    if (sample == nullptr) { ra = 0; rb = 0; return; }

    const int N = sample->length();
    double a = 0, b = 1;

    if (cs.chop)
    {
        const int num = (int) cs.slices.size(), k = slice % num;
        a = cs.slices[(size_t) k];
        b = k + 1 < num ? cs.slices[(size_t) k + 1] : 1;
        if (b <= a) b = 1;
    }

    const double st = pe[si::start], ln = pe[si::len];
    const double A = a + st * (b - a), B = jmin (b, A + ln * (b - a));
    ra = jmax (0, jmin (A * N, N - 3));
    rb = clamp (B * N, ra + 2, N - 2);
}

//==============================================================================
void Voice::spawn (double position, double inc, double len, double off, double gl, double gr, double grainAge)
{
    if (numGrains >= maxGrains)
        return;

    const int k = numGrains++;
    gP[k] = position; gI[k] = (float) inc; gA[k] = (int) grainAge; gN[k] = imax (16, (int) len);
    gL[k] = (float) gl; gR[k] = (float) gr; gO[k] = (int) off;
}

void Voice::renderGrains (const Sample& s, int n)
{
    const float *const L = s.L(), *const R = s.R();
    const int N = s.length() - 1;
    const bool same = s.isMono();

    for (int k = 0; k < numGrains; ++k)
    {
        double p = gP[k];
        int a = gA[k];
        const double inc = gI[k], l = gL[k], r = gR[k];
        const int len = gN[k];
        const double wk = (double) HN / len;

        for (int i = gO[k]; i < n && a < len; ++i, ++a)
        {
            if (p >= 0 && p < N)
            {
                const int ip = (int) p;
                const double f = p - ip, w = tables.hann[(int) (a * wk)], v = lerp (L, ip, f);
                bL[i] = (float) (bL[i] + v * w * l);
                bR[i] = (float) (bR[i] + (same ? v : lerp (R, ip, f)) * w * r);
            }

            p += inc;
        }

        gP[k] = p; gA[k] = a; gO[k] = 0;
    }

    for (int k = 0; k < numGrains;)
    {
        if (gA[k] >= gN[k])
        {
            const int j = --numGrains;
            gP[k] = gP[j]; gI[k] = gI[j]; gA[k] = gA[j]; gN[k] = gN[j]; gL[k] = gL[j]; gR[k] = gR[j]; gO[k] = gO[j];
        }
        else ++k;
    }
}

//==============================================================================
void Voice::render (const VoiceContext& e, const Sound& cs, float* outL, float* outR, int n)
{
    int s0 = 0;
    if (delay > 0) { if (delay >= n) { delay -= n; return; } s0 = delay; delay = 0; }

    std::memset (bL, 0, sizeof (bL));
    std::memset (bR, 0, sizeof (bR));
    computeRegion (cs);

    const double semi = pe[si::tune] + pe[si::fine] / 100.0;
    const double ratio = std::pow (2.0, (note - zoneRoot + semi - zoneCents / 100) / 12);
    const double f0 = mtof (note + semi);

    switch (engine)
    {
        case 0:  sampler (e, s0, n, ratio); break;
        case 1:  stretch (e, s0, n, ratio); break;
        case 2:  granular (e, s0, n, ratio); break;
        case 3:  wavetable (e, s0, n, f0); break;
        case 4:  fm (e, s0, n, f0); break;
        case 5:  additive (e, s0, n, f0); break;
        case 6:  physical (e, s0, n, f0); break;
        default: vocoder (e, s0, n, f0); break;
    }

    if (pe[si::osc_lvl] > 0.0005) oscillator (e, s0, n, f0);
    fresh = false;
    // ¿Salida mono? Entonces el filtro procesa un solo canal
    mono = engine >= 3 || (engine <= 1 && sample != nullptr && sample->isMono());
    post (e, s0, n, outL, outR);
    if (! active) finish();
}

void Voice::sampler (const VoiceContext& e, int s0, int n, double ratio)
{
    if (sample == nullptr) { done = true; return; }

    const float *const L = sample->L(), *const R = sample->R();
    const int N = sample->length();
    const bool same = sample->isMono(), rev = pe[si::rev] > 0.5, loop = pe[si::loop] > 0.5;
    const double inc = ((ratio * sample->sampleRate) / e.sr) * (rev ? -1 : 1), a = ra, b = rb, span = b - a;
    double p = pos;

    for (int i = s0; i < n; ++i)
    {
        if (inc > 0 ? p >= b : p < a)
        {
            if (loop && span > 2) p = inc > 0 ? a + std::fmod (p - b, span) : b - std::fmod (a - p, span);
            else { done = true; break; }
        }

        const int ip = (int) clamp (p, 0, N - 1);
        const double f = p - ip;
        double vl = herm (L, ip, f, N), vr = same ? vl : herm (R, ip, f, N);

        if (! loop)
        {
            const double rem = inc > 0 ? (b - p) / inc : (p - a) / -inc;
            if (rem < 64) { const double g = rem / 64; vl *= g; vr *= g; }
        }

        if (fadeIn < 32) { const double g = fadeIn / 32.0; vl *= g; vr *= g; ++fadeIn; }
        bL[i] = (float) vl; bR[i] = (float) vr;
        p += inc;
    }

    pos = p;
}

/** Granular sincronizado: tono y velocidad independientes. */
void Voice::stretch (const VoiceContext& e, int s0, int n, double ratio)
{
    if (sample == nullptr) { done = true; return; }

    const bool rev = pe[si::rev] > 0.5, loop = pe[si::loop] > 0.5;
    const double dir = rev ? -1 : 1, glen = jmax (32, (pe[si::st_size] * e.sr) / 1000), hop = glen / 4;
    const double adv = ((pe[si::st_speed] * sample->sampleRate) / e.sr) * dir, ginc = ((ratio * sample->sampleRate) / e.sr) * dir;
    const double a = ra, b = rb, span = b - a;
    double nx = fresh ? s0 : gNext, q = sp, tp = 0;

    while (nx < n)
    {
        q += adv * (nx - tp); tp = nx;

        if (dir > 0 ? q >= b : q < a)
        {
            if (loop && span > 2) q = dir > 0 ? a + std::fmod (q - b, span) : b - std::fmod (a - q, span);
            else ended = true;
        }

        if (! ended)
        {
            const double j = (e.rng->next() - 0.5) * hop * 0.25 * std::abs (adv);
            spawn (q + j, ginc, glen, nx, 0.5, 0.5, fresh && nx == s0 ? glen / 2 : 0);
        }

        fresh = false;
        nx += hop;
    }

    q += adv * (n - tp); sp = q; gNext = nx - n;
    renderGrains (*sample, n);
    if (ended && numGrains == 0) done = true;
}

void Voice::granular (const VoiceContext& e, int s0, int n, double ratio)
{
    if (sample == nullptr) { done = true; return; }

    const double ssr = sample->sampleRate, a = ra, span = jmax (2, rb - ra);
    const double dens = pe[si::gr_dens], glen = jmax (32, (pe[si::gr_size] * e.sr) / 1000);
    const double spray = pe[si::gr_spray], pr_ = pe[si::gr_pitch], wid = pe[si::gr_width], dir = pe[si::rev] > 0.5 ? -1 : 1;
    const double base = pe[si::gr_pos] * span, scanInc = (pe[si::gr_scan] * ssr) / e.sr;
    const double g = 0.95 / std::sqrt (jmax (1, (dens * glen) / e.sr));
    double nx = fresh ? s0 : gNext;

    while (nx < n)
    {
        double c = base + scan + scanInc * nx + (e.rng->next() - 0.5) * spray * span;
        c = a + std::fmod (std::fmod (c, span) + span, span);
        const double inc = ((ratio * std::pow (2.0, ((e.rng->next() * 2 - 1) * pr_) / 12) * ssr) / e.sr) * dir;
        const double pn = (e.rng->next() - 0.5) * wid, an = (pn + 0.5) * (PI / 2);
        spawn (c, inc, glen, nx, std::cos (an) * ROOT2 * g, std::sin (an) * ROOT2 * g, 0);
        nx += jmax (1, (e.sr / dens) * (0.75 + e.rng->next() * 0.5));
    }

    gNext = nx - n; scan = std::fmod (scan + scanInc * n, span);
    renderGrains (*sample, n);
}

//==============================================================================
namespace
{
    /** Dos posiciones vecinas de la tabla de ondas y cuánto pesa cada una. */
    struct WaveReader
    {
        const float *A, *B;
        double mix;

        WaveReader (const Sample* s, double position, int level)
        {
            const bool own = s != nullptr && s->waveFrames > 0;
            const float* const D = own ? s->wave.data() : tables.defaultWave;
            const int nf = own ? s->waveFrames : 1;
            const double fp = position * (nf - 1);
            const int fi = (int) std::floor (fp), fj = imin (nf - 1, fi + 1);
            mix = fp - fi;
            A = D + (fi * WT_LV + level) * WT_S;
            B = D + (fj * WT_LV + level) * WT_S;
        }

        double read (double phase) const
        {
            const double x = phase * WT_S, t = x - std::floor (x);
            const int j = (int) ((int64_t) x & (WT_S - 1)), j1 = (j + 1) & (WT_S - 1);
            const double va = A[j] + ((double) A[j1] - A[j]) * t, vb = B[j] + ((double) B[j1] - B[j]) * t;
            return (va + (vb - va) * mix) * 0.36;
        }
    };
}

void Voice::wavetable (const VoiceContext& e, int s0, int n, double f0)
{
    const double inc = f0 / e.sr, bend = pe[si::wt_bend];
    const WaveReader wt (sample, pe[si::wt_pos], mipLevel (f0, e.sr));

    for (int i = s0; i < n; ++i)
    {
        double q = ph;
        if (bend > 0) q = std::pow (q, 1 + bend * 3); else if (bend < 0) q = 1 - std::pow (1 - q, 1 - bend * 3);
        bL[i] = bR[i] = (float) wt.read (q);
        ph += inc; wrap (ph);
    }
}

/** Portadora: la onda del audio. Moduladora: un seno. */
void Voice::fm (const VoiceContext& e, int s0, int n, double f0)
{
    const double ratio = pe[si::fm_ratio], idx = pe[si::fm_index], fb = pe[si::fm_fb];
    const WaveReader wt (sample, pe[si::fm_pos], mipLevel (f0 * (1 + idx * jmin (ratio, 4) * 0.5), e.sr));
    const double ci = f0 / e.sr, mi = (f0 * ratio) / e.sr, k = idx / TAU;

    for (int i = s0; i < n; ++i)
    {
        const double m = fsin (mph + fb * mprev * 0.3);
        mprev = m; mph += mi; wrap (mph);
        double q = cph + k * m;
        q -= std::floor (q);
        bL[i] = bR[i] = (float) wt.read (q);
        cph += ci; wrap (cph);
    }
}

/** Resíntesis de 32 armónicos. */
void Voice::additive (const VoiceContext& e, int s0, int n, double f0)
{
    const float* const P = sample != nullptr && ! sample->partials.empty() ? sample->partials.data() : nullptr;
    const int nf = sample != nullptr && sample->waveFrames > 0 ? sample->waveFrames : 1;
    const double parts = pe[si::ad_parts], tilt = pe[si::ad_tilt], odd = pe[si::ad_odd], str = pe[si::ad_str];
    const double fp = pe[si::ad_pos] * (nf - 1);
    const int fi = (int) std::floor (fp), fj = imin (nf - 1, fi + 1);
    const double fr = fp - fi;
    double ss = 0;

    for (int k = 0; k < 32; ++k)
    {
        const int h = k + 1;
        double a = P != nullptr ? P[fi * 32 + k] + ((double) P[fj * 32 + k] - P[fi * 32 + k]) * fr : tables.defaultPartials[k];
        if (h > parts) a *= jmax (0, 1 - (h - parts));
        a *= std::pow ((double) h, tilt * 1.2);
        if (h > 1) { if (odd > 0 && (h & 1)) a *= 1 - odd; else if (odd < 0 && ! (h & 1)) a *= 1 + odd; }
        const double fk = f0 * std::pow ((double) h, 1 + str * 0.25);
        if (fk > e.sr * 0.45) a = 0;
        aTg[k] = (float) a; aInc[k] = (float) (fk / e.sr); ss += a * a;
    }

    const double norm = ss > 1e-12 ? 0.3 / std::sqrt (ss) : 0;
    const int cnt = n - s0;

    for (int k = 0; k < 32; ++k)
    {
        const double target = aTg[k] * norm;
        double a = aAm[k];
        if (a == 0 && target == 0) continue;
        const double da = (target - a) / cnt, di = aInc[k];
        double p = aPh[k];
        wrap (p);

        for (int i = s0; i < n; ++i)
        {
            const double x = p * SIN_N;
            const int j = (int) x;
            bL[i] = (float) (bL[i] + a * lerp (tables.sine, j, x - j));
            p += di; wrap (p); a += da;
        }

        aPh[k] = (float) p; aAm[k] = (float) target;
    }

    for (int i = s0; i < n; ++i) bR[i] = bL[i];
}

/** Cuerda de Karplus-Strong excitada por el audio. */
void Voice::physical (const VoiceContext& e, int s0, int n, double f0)
{
    const double sr = e.sr, L = clamp (sr / f0 - 0.5, 2, 8000), T60 = 0.04 * std::pow (500.0, pe[si::ph_decay]);
    const double g = std::pow (10.0, (-3 * (L / sr)) / T60), c = 1 - pe[si::ph_damp] * 0.93;
    const double amount = pe[si::ph_exc], dry = pe[si::ph_dry], inc = sample != nullptr ? sample->sampleRate / sr : 0;
    double p = pos;

    for (int i = s0; i < n; ++i)
    {
        double x = 0;

        if (sample != nullptr)
        {
            if (p < rb - 1)
            {
                const int ip = (int) p;
                const double f = p - ip;
                x = (lerp (sample->L(), ip, f) + sample->R()[ip] + ((double) sample->R()[ip + 1] - sample->R()[ip]) * f) * 0.5;
                p += inc;
            }
        }
        else if (exc < L * 2) { x = (e.rng->next() * 2 - 1) * (1 - exc / (L * 2)); exc += 1; }

        double rp = ksW - L;
        if (rp < 0) { rp += 8192; if (rp >= 8192) rp = 0; }
        const int ri = (int) rp;
        const double rf = rp - ri, r0 = ks[ri];
        ksLP += c * (r0 + (ks[(ri + 1) & 8191] - r0) * rf - ksLP);
        double y = x * amount + g * ksLP;
        if (y > 2) y = 2; else if (y < -2) y = -2;
        ks[ksW] = (float) y; ksW = (ksW + 1) & 8191;
        const double o = y - dcx + 0.995 * dcy; dcx = y; dcy = o;
        bL[i] = bR[i] = (float) (o * 0.2 + x * dry);
    }

    pos = p;
}

/** 16 bandas; la voz sigue las notas sin cambiar de velocidad. */
void Voice::vocoder (const VoiceContext& e, int s0, int n, double f0)
{
    const double sr = e.sr, k = 1 / (2 + pe[si::vc_q] * 22), sh = std::pow (2.0, pe[si::vc_form] / 12);

    for (int b = 0; b < 16; ++b)
    {
        double g = std::tan ((PI * jmin (vocoderBands.f[b], sr * 0.45)) / sr), a1 = 1 / (1 + g * (g + k));
        vcm[b * 3] = (float) a1; vcm[b * 3 + 1] = (float) (g * a1); vcm[b * 3 + 2] = (float) (g * g * a1);
        g = std::tan ((PI * jmin (vocoderBands.f[b] * sh, sr * 0.45)) / sr); a1 = 1 / (1 + g * (g + k));
        vcc[b * 3] = (float) a1; vcc[b * 3 + 1] = (float) (g * a1); vcc[b * 3 + 2] = (float) (g * g * a1);
    }

    const double car = pe[si::vc_car], dt = f0 / sr, dry = pe[si::vc_dry];
    const double inc = sample != nullptr ? (pe[si::vc_speed] * sample->sampleRate) / sr : 0;
    const bool loop = pe[si::loop] > 0.5;
    const double at = 1 - std::exp (-1 / (0.003 * sr)), rl = 1 - std::exp (-1 / (0.03 * sr)), gain = 11 * (0.6 + pe[si::vc_q]);
    double p = pos;

    for (int i = s0; i < n; ++i)
    {
        double m = 0;

        if (sample != nullptr && inc > 0)
        {
            if (p >= rb - 1 && loop) p = ra + std::fmod (p - ra, jmax (2, rb - ra - 1));

            if (p < rb - 1)
            {
                const int ip = (int) p;
                const double f = p - ip;
                m = (lerp (sample->L(), ip, f) + sample->R()[ip] + ((double) sample->R()[ip + 1] - sample->R()[ip]) * f) * 0.5;
                p += inc;
            }
        }

        double c;
        if (car == 0)      c = 2 * vph - 1 - blep (vph, dt);
        else if (car == 1) c = (vph < 0.5 ? 1 : -1) + blep (vph, dt) - blep (std::fmod (vph + 0.5, 1.0), dt);
        else               c = e.rng->next() * 2 - 1;
        vph += dt; wrap (vph);
        double out = 0;

        for (int b = 0; b < 16; ++b)
        {
            float* const s = vs + b * 4;
            const float *const cm = vcm + b * 3, *const cc = vcc + b * 3;
            double v3 = m - s[1], v1 = (double) cm[0] * s[0] + cm[1] * v3, v2 = s[1] + (double) cm[1] * s[0] + cm[2] * v3;
            s[0] = (float) (2 * v1 - s[0]); s[1] = (float) (2 * v2 - s[1]);
            const double am = v1 < 0 ? -v1 * k : v1 * k;
            ve[b] = (float) (ve[b] + (am - ve[b]) * (am > ve[b] ? at : rl));
            v3 = c - s[3]; v1 = (double) cc[0] * s[2] + cc[1] * v3; v2 = s[3] + (double) cc[1] * s[2] + cc[2] * v3;
            s[2] = (float) (2 * v1 - s[2]); s[3] = (float) (2 * v2 - s[3]);
            out += v1 * k * ve[b];
        }

        bL[i] = bR[i] = (float) (out * gain + m * dry);
    }

    pos = p;
}

void Voice::oscillator (const VoiceContext& e, int s0, int n, double f0)
{
    const double lvl = pe[si::osc_lvl] * 0.45, w = pe[si::osc_wave] * 4.0;
    const double f = f0 * std::pow (2.0, pe[si::osc_oct] + pe[si::osc_det] / 1200.0), dt = jmin (0.45, f / e.sr);
    const int i0 = imin (3, (int) std::floor (w));
    const double fr = w - i0;

    for (int i = s0; i < n; ++i)
    {
        const double a = wave (i0, oph, dt, *e.rng), b = fr > 0 ? wave (i0 + 1, oph, dt, *e.rng) : 0;
        const double v = (a + (b - a) * fr) * lvl;
        bL[i] = (float) (bL[i] + v); bR[i] = (float) (bR[i] + v);
        oph += dt; if (oph >= 1) oph -= 1;
    }
}

//==============================================================================
/** Envolventes → filtro (por tramos de 16 muestras) → amplificador y panorama. */
void Voice::post (const VoiceContext& e, int s0, int n, float* outL, float* outR)
{
    const double sr = e.sr;
    const double aInc_ = 1 / (pe[si::aa] * sr), aD = std::exp (-4.6 / (pe[si::ad] * sr)), aSu = pe[si::as], aR = std::exp (-4.6 / (pe[si::ar] * sr));
    const double fInc = 1 / (pe[si::fa] * sr), fD = std::exp (-4.6 / (pe[si::fd] * sr)), fSu = pe[si::fs], fR = std::exp (-4.6 / (pe[si::fr] * sr));
    int end = n;

    for (int i = s0; i < n; ++i)
    {
        if (gate > 0) { gate -= 1; if (gate <= 0) { gate = 0; if (aS > 0) aS = 3; fS = 3; rel = true; } }

        if (aS == 1)      { aL += aInc_; if (aL >= 1) { aL = 1; aS = 2; } }
        else if (aS == 2) aL = aSu + (aL - aSu) * aD;
        else if (aS == 3) { aL *= aR; if (aL < 1e-4) { aL = 0; aS = 0; } }

        if (fS == 1)      { fL += fInc; if (fL >= 1) { fL = 1; fS = 2; } }
        else if (fS == 2) fL = fSu + (fL - fSu) * fD;
        else              fL *= fR;

        double a = aL;
        if (kill > 0) { a *= kill / 96.0; if (--kill == 0) { aS = 0; aL = 0; } }
        AE[i] = (float) a; FE[i] = (float) fL;
        if (aS == 0) { end = i + 1; break; }
    }

    // Filtro
    const int ft = (int) pe[si::flt_type];
    const double fenv = pe[si::fenv], drv = pe[si::drive], fmix = pe[si::fmix], flv = pe[si::flvl], fvr = pe[si::fvar];
    const double cn1 = ne[si::cut] + pe[si::ktrk] * ((note - 60) / 12.0) * 0.1003;
    if (pcn < 0) pcn = cn1;
    const bool open = ft == 0 && cn1 >= 0.997 && fenv > -0.0001 && drv <= 0.001 && fvr < 0.001 && flv > -0.01 && flv < 0.01;

    if (fmix > 0.0005 && ! open)
    {
        const double res = pe[si::res], fpan = pe[si::fpan], lvl = dbg (flv);
        const int span = n - s0;

        for (int i0 = s0; i0 < end; i0 += 16)
        {
            const int i1 = i0 + 16 < end ? i0 + 16 : end;
            double c = pcn + (cn1 - pcn) * ((double) (i0 - s0) / span) + FE[i0] * fenv;
            c = c < 0 ? 0 : c > 1 ? 1 : c;
            flt.set (ft, 20 * std::pow (1000.0, c), res, fvr, c, drv, fpan);
            flt.run (bL, bR, i0, i1, drv, fmix, lvl, mono);
        }
    }

    pcn = cn1;

    // Amplificador y panorama
    const double vsn = pe[si::vsens], g1 = dbg (pe[si::vol]) * (1 - vsn + vsn * velocity);
    const double pan = pe[si::pan], an = ((pan + 1) * PI) / 4, gl1 = std::cos (an) * ROOT2, gr1 = std::sin (an) * ROOT2;
    if (pg < 0) { pg = g1; pl = gl1; pr = gr1; }
    const double dG = (g1 - pg) / n, dL = (gl1 - pl) / n, dR = (gr1 - pr) / n;
    double g = pg + dG * s0, l = pl + dL * s0, r = pr + dR * s0;

    for (int i = s0; i < end; ++i)
    {
        const double amp = AE[i] * g;
        outL[i] = (float) (outL[i] + bL[i] * amp * l); outR[i] = (float) (outR[i] + bR[i] * amp * r);
        g += dG; l += dL; r += dR;
    }

    pg = g1; pl = gl1; pr = gr1;
    if (aS == 0 || done) active = false;
}

double Voice::head() const
{
    if (sample == nullptr) return -1;
    if (engine == 1) return sp / sample->length();
    if (engine >= 2 && engine <= 5) return -1;
    return pos / sample->length();
}
}
