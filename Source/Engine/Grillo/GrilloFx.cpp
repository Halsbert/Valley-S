#include "GrilloFx.h"

namespace valley::grillo
{
//==============================================================================
void SimpleSvf::set (double fc, double res, double sr)
{
    if (fc == lf && res == lr)
        return;

    lf = fc; lr = res;
    const double g = std::tan ((PI * clamp (fc, 10, sr * 0.48)) / sr);
    k = 2 - 1.97 * res;
    a1 = 1 / (1 + g * (g + k)); a2 = g * a1; a3 = g * a2;
}

void SimpleSvf::run (float* L, float* R, int n, int type, double mix)
{
    for (int i = 0; i < n; ++i)
    {
        double x = L[i], v3 = x - b, v1 = a1 * a + a2 * v3, v2 = b + a2 * a + a3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
        double y = type == 0 ? v2 : type == 1 ? x - k * v1 - v2 : type == 2 ? v1 * 1.4 : x - k * v1;
        L[i] = (float) (x + (y - x) * mix);
        x = R[i]; v3 = x - d; v1 = a1 * c + a2 * v3; v2 = d + a2 * c + a3 * v3; c = 2 * v1 - c; d = 2 * v2 - d;
        y = type == 0 ? v2 : type == 1 ? x - k * v1 - v2 : type == 2 ? v1 * 1.4 : x - k * v1;
        R[i] = (float) (x + (y - x) * mix);
    }
}

double PitchShift::run (double x, double ratio, double W)
{
    b[(size_t) ((int64_t) w & M)] = (float) x;
    d -= ratio - 1;
    if (d < 0) d += W; else if (d >= W) d -= W;
    const double d1 = d, d2 = d1 + W * 0.5 >= W ? d1 - W * 0.5 : d1 + W * 0.5;
    const double s1 = std::sin ((PI * d1) / W), s2 = std::sin ((PI * d2) / W);
    const double y = ringRead (b.data(), M, w - d1 - 1) * s1 * s1 + ringRead (b.data(), M, w - d2 - 1) * s2 * s2;
    w += 1;
    if (w > 1e9) w = (double) ((int64_t) w & M);
    return y;
}

namespace
{
    //==============================================================================
    /** Ganancias de la señal directa y de la del efecto. */
    struct Mix
    {
        explicit Mix (double m)  : dry (jmin (1, 2 - 2 * m)), wet (jmin (1, 2 * m)) {}
        double dry, wet;
    };

    /** Posición del secuenciador en pasos, o un reloj libre si no suena. */
    double fxSteps (double& freeClock, const FxContext& e, int n)
    {
        if (e.playing)
            return e.steps();

        freeClock += n / e.spStep;
        return freeClock - n / e.spStep;
    }

    inline double absMax (double a, double b)   { a = std::abs (a); b = std::abs (b); return a > b ? a : b; }

    using Buffer = std::vector<float>;
    inline void zero (Buffer& b)                { std::fill (b.begin(), b.end(), 0.0f); }

    /** Lectura de un búfer circular de cualquier tamaño (w es la posición de escritura). */
    inline double readBack (const Buffer& b, int N, int w, double d)
    {
        double p = w - d;
        while (p < 0) p += N;
        if (p >= N) p = 0;                      // un negativo diminuto se redondea a N al sumarle N
        const int i = (int) p, j = i + 1 >= N ? 0 : i + 1;
        const double a = b[(size_t) i];
        return a + ((double) b[(size_t) j] - a) * (p - i);
    }

    //==============================================================================
    class DriveFx  : public Effect
    {
    public:
        explicit DriveFx (double s)  : sr (s) {}
        void clear() override        { l = r = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const int type = (int) v[0];
            const double g = 1 + v[1] * v[1] * 40, c = 1 - std::exp ((-TAU * 300 * std::pow (60.0, v[2])) / sr);
            const double out = dbg (v[3]) / (1 + v[1] * 0.6), mix = v[4];

            const auto shape = [type] (double x)
            {
                return type == 0 ? std::tanh (x) : type == 1 ? (x > 1 ? 1 : x < -1 ? -1 : x) : type == 2 ? std::sin (x) : std::tanh (x + 0.35) - 0.3364;
            };

            for (int i = 0; i < n; ++i)
            {
                const double xl = L[i], xr = R[i];
                l += c * (shape (xl * g) - l); r += c * (shape (xr * g) - r);
                L[i] = (float) (xl + (l * out - xl) * mix); R[i] = (float) (xr + (r * out - xr) * mix);
            }
        }

    private:
        double sr, l = 0, r = 0;
    };

    //==============================================================================
    class CrushFx  : public Effect
    {
    public:
        explicit CrushFx (double s)  : sr (s) {}
        void clear() override        { ph = hl = hr = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const double q = std::pow (2.0, v[0] - 1), inc = v[1] / sr, mix = v[2];

            for (int i = 0; i < n; ++i)
            {
                ph += inc;
                if (ph >= 1) { ph -= std::floor (ph); hl = jsRound (L[i] * q) / q; hr = jsRound (R[i] * q) / q; }
                L[i] = (float) (L[i] + (hl - L[i]) * mix); R[i] = (float) (R[i] + (hr - R[i]) * mix);
            }
        }

    private:
        double sr, ph = 0, hl = 0, hr = 0;
    };

    //==============================================================================
    /** Filtro como efecto: los mismos 96 tipos que el filtro del sonido.
        v = tipo, corte, resonancia, drive, var, estéreo, mezcla, nivel */
    class FilterFx  : public Effect
    {
    public:
        explicit FilterFx (double s)  : memory (StereoFilter::coresNeeded)   { f.prepare (s, memory.core (0), memory.core (1)); }
        void clear() override         { f.reset(); lc = -1; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const int ti = iround (v[0]);
            const double c1 = std::log (clamp (v[1], 20, 20000) / 20) / std::log (1000.0), lvl = dbg (v[7]);
            if (lc < 0) lc = c1;

            for (int i0 = 0; i0 < n; i0 += 32)
            {
                const int i1 = imin (n, i0 + 32);
                const double c = lc + (c1 - lc) * ((double) i1 / n);
                f.set (ti, 20 * std::pow (1000.0, c), v[2], v[4], c, v[3], v[5]);
                f.run (L, R, i0, i1, v[3], v[6], lvl, false);
            }

            lc = c1;
        }

    private:
        FilterMemory memory;
        StereoFilter f;
        double lc = -1;
    };

    //==============================================================================
    class ChorusFx  : public Effect
    {
    public:
        explicit ChorusFx (double s)  : sr (s), bl (N), br (N) {}
        void clear() override         { zero (bl); zero (br); w = 0; ph = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const double inc = v[0] / sr, dep = v[1] * 0.006 * sr, base = 0.012 * sr;
            const Mix m (v[2]);

            for (int i = 0; i < n; ++i)
            {
                bl[(size_t) w] = L[i]; br[(size_t) w] = R[i];
                const double a = fsin (ph), b = fsin (ph + 0.25);
                const double wl = readBack (bl, N, w, base + dep * (0.5 + 0.5 * a)), wr = readBack (br, N, w, base + dep * (0.5 + 0.5 * b));
                L[i] = (float) (L[i] * m.dry + wl * m.wet); R[i] = (float) (R[i] * m.dry + wr * m.wet);
                w = (w + 1) % N; ph += inc;
            }

            ph -= std::floor (ph);
        }

    private:
        static constexpr int N = 8192;
        double sr, ph = 0;
        Buffer bl, br;
        int w = 0;
    };

    //==============================================================================
    class PhaserFx  : public Effect
    {
    public:
        explicit PhaserFx (double s)  : sr (s) {}
        void clear() override         { for (int i = 0; i < 6; ++i) zl[i] = zr[i] = 0; ph = fl = fr = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const double inc = v[0] / sr, dep = v[1], fb = v[2];
            const Mix mx (v[3]);

            for (int i = 0; i < n; ++i)
            {
                const double m = 0.5 + 0.5 * fsin (ph); ph += inc;
                const double fc = 180 * std::pow (2.0, dep * 6 * m), t = std::tan ((PI * jmin (fc, sr * 0.45)) / sr), a = (t - 1) / (t + 1);
                double x = L[i] + fl * fb, y = R[i] + fr * fb;

                for (int s = 0; s < 6; ++s)
                {
                    const double o = a * x + zl[s]; zl[s] = (float) (x - a * o); x = o;
                    const double p = a * y + zr[s]; zr[s] = (float) (y - a * p); y = p;
                }

                fl = x; fr = y;
                L[i] = (float) (L[i] * mx.dry + x * mx.wet); R[i] = (float) (R[i] * mx.dry + y * mx.wet);
            }

            ph -= std::floor (ph);
        }

    private:
        double sr, ph = 0, fl = 0, fr = 0;
        float zl[6] {}, zr[6] {};
    };

    //==============================================================================
    class DelayFx  : public Effect
    {
    public:
        explicit DelayFx (double s)  : sr (s), N ((int) std::ceil (s * 6.2)), bl ((size_t) N), br ((size_t) N) {}
        void clear() override        { zero (bl); zero (br); w = 0; d = -1; l = r = 0; }
        void setTempo (double b) override  { bpm = b; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const int sy = (int) v[0];
            const double tgt = clamp (sy > 0 ? (DLY_B[sy] * 60) / bpm * sr : (v[1] / 1000) * sr, 1, N - 4);
            if (d < 0) d = tgt;
            const double fb = v[2], c = 1 - std::exp ((-TAU * 500 * std::pow (30.0, v[3])) / sr);
            const bool pp = v[4] > 0.5;
            const Mix m (v[5]);

            for (int i = 0; i < n; ++i)
            {
                d += (tgt - d) * 0.0008;
                const double wl = readBack (bl, N, w, d), wr = readBack (br, N, w, d);
                l += c * (wl - l); r += c * (wr - r);
                if (pp) { bl[(size_t) w] = (float) (((double) L[i] + R[i]) * 0.5 + r * fb); br[(size_t) w] = (float) (l * fb); }
                else    { bl[(size_t) w] = (float) (L[i] + l * fb); br[(size_t) w] = (float) (R[i] + r * fb); }
                L[i] = (float) (L[i] * m.dry + wl * m.wet); R[i] = (float) (R[i] * m.dry + wr * m.wet);
                if (++w >= N) w = 0;
            }
        }

    private:
        double sr;
        int N;
        Buffer bl, br;
        int w = 0;
        double d = -1, l = 0, r = 0, bpm = 120;
    };

    //==============================================================================
    class ReverbFx  : public Effect
    {
    public:
        explicit ReverbFx (double sampleRate)  : sr (sampleRate), pN ((int) std::ceil (sampleRate * 0.25)), pl ((size_t) pN), pr ((size_t) pN)
        {
            static constexpr double C[] = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 }, A[] = { 556, 441, 341, 225 };
            const double s = sampleRate / 44100;
            for (int k = 0; k < 8; ++k) { cl[k].b.resize ((size_t) iround (C[k] * s)); cr[k].b.resize ((size_t) iround ((C[k] + 23) * s)); }
            for (int k = 0; k < 4; ++k) { al[k].b.resize ((size_t) iround (A[k] * s)); ar[k].b.resize ((size_t) iround ((A[k] + 23) * s)); }
        }

        void clear() override
        {
            for (auto* set : { cl, cr }) for (int k = 0; k < 8; ++k) set[k].clear();
            for (auto* set : { al, ar }) for (int k = 0; k < 4; ++k) set[k].clear();
            zero (pl); zero (pr); pw = 0;
        }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const double fb = 0.7 + v[0] * 0.28, dmp = v[1] * 0.45, wid = v[3], w1 = wid / 2 + 0.5, w2 = (1 - wid) / 2;
            const int pre = imin (pN - 1, iround ((v[2] / 1000) * sr));
            const Mix m (v[4]);

            for (int i = 0; i < n; ++i)
            {
                pl[(size_t) pw] = L[i]; pr[(size_t) pw] = R[i];
                int rp = pw - pre; if (rp < 0) rp += pN;
                const double inp = ((double) pl[(size_t) rp] + pr[(size_t) rp]) * 0.015;
                pw = (pw + 1) % pN;
                double ol = 0, orr = 0;

                for (int k = 0; k < 8; ++k)
                {
                    ol += cl[k].comb (inp, dmp, fb);
                    orr += cr[k].comb (inp, dmp, fb);
                }

                for (int k = 0; k < 4; ++k)
                {
                    ol = al[k].allpass (ol);
                    orr = ar[k].allpass (orr);
                }

                const double wl = ol * w1 + orr * w2, wr = orr * w1 + ol * w2;
                L[i] = (float) (L[i] * m.dry + wl * m.wet * 3); R[i] = (float) (R[i] * m.dry + wr * m.wet * 3);
            }
        }

    private:
        struct Line
        {
            Buffer b;
            size_t i = 0;
            double f = 0;

            void clear()                                    { zero (b); i = 0; f = 0; }
            double comb (double in, double dmp, double fb)  { const double y = b[i]; f = y * (1 - dmp) + f * dmp; b[i] = (float) (in + f * fb); if (++i >= b.size()) i = 0; return y; }
            double allpass (double x)                       { const double y = b[i]; b[i] = (float) (x + y * 0.5); if (++i >= b.size()) i = 0; return y - x; }
        };

        double sr;
        int pN;
        Buffer pl, pr;
        int pw = 0;
        Line cl[8], cr[8], al[4], ar[4];
    };

    //==============================================================================
    class CompressorFx  : public Effect
    {
    public:
        explicit CompressorFx (double s)  : sr (s) {}
        void clear() override             { env = gr = 0; }
        double gainReduction() const override  { return gr; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const double thr = v[0], ratio = v[1], at = std::exp (-1 / ((v[2] / 1000) * sr)), rt = std::exp (-1 / ((v[3] / 1000) * sr)), mk = v[4];
            double grMax = 0;

            for (int i = 0; i < n; ++i)
            {
                const double x = absMax (L[i], R[i]);
                env = x > env ? at * env + (1 - at) * x : rt * env + (1 - rt) * x;
                const double db = 20 * std::log10 (env + 1e-9), over = db - thr;
                double red = 0;
                if (over > 3) red = over * (1 - 1 / ratio);
                else if (over > -3) { const double o = over + 3; red = ((o * o) / 12) * (1 - 1 / ratio); }
                const double g = dbg (mk - red);
                L[i] = (float) (L[i] * g); R[i] = (float) (R[i] * g);
                if (red > grMax) grMax = red;
            }

            gr = grMax;
        }

    private:
        double sr, env = 0, gr = 0;
    };

    //==============================================================================
    class EqFx  : public Effect
    {
    public:
        explicit EqFx (double s)  : sr (s) {}
        void clear() override     { lo = {}; mi = {}; hi = {}; for (auto& x : key) x = INT64_MIN; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            // El original solo recalcula si cambia el valor redondeado que usa como clave
            const int64_t k[] = { fixedKey (v[0], 100), fixedKey (v[1], 100), fixedKey (v[2], 1), fixedKey (v[3], 100) };

            if (std::memcmp (k, key, sizeof (k)) != 0)
            {
                std::memcpy (key, k, sizeof (k));
                lo.set (0, 120, v[0], 0.7, sr); mi.set (1, v[2], v[1], 0.9, sr); hi.set (2, 7000, v[3], 0.7, sr);
            }

            if (v[0] != 0) lo.run (L, R, n);
            if (v[1] != 0) mi.run (L, R, n);
            if (v[3] != 0) hi.run (L, R, n);
        }

    private:
        struct Biquad
        {
            double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, x1 = 0, x2 = 0, y1 = 0, y2 = 0, u1 = 0, u2 = 0, v1 = 0, v2 = 0;

            void set (int type, double f, double g, double q, double sr)
            {
                const double A = std::pow (10.0, g / 40), w = (TAU * clamp (f, 10, sr * 0.45)) / sr, cs = std::cos (w), sn = std::sin (w), al = sn / (2 * q);
                double B0, B1, B2, A0, A1, A2;

                if (type == 0)
                {
                    const double s = 2 * std::sqrt (A) * al;
                    B0 = A * (A + 1 - (A - 1) * cs + s); B1 = 2 * A * (A - 1 - (A + 1) * cs); B2 = A * (A + 1 - (A - 1) * cs - s);
                    A0 = A + 1 + (A - 1) * cs + s; A1 = -2 * (A - 1 + (A + 1) * cs); A2 = A + 1 + (A - 1) * cs - s;
                }
                else if (type == 2)
                {
                    const double s = 2 * std::sqrt (A) * al;
                    B0 = A * (A + 1 + (A - 1) * cs + s); B1 = -2 * A * (A - 1 + (A + 1) * cs); B2 = A * (A + 1 + (A - 1) * cs - s);
                    A0 = A + 1 - (A - 1) * cs + s; A1 = 2 * (A - 1 - (A + 1) * cs); A2 = A + 1 - (A - 1) * cs - s;
                }
                else { B0 = 1 + al * A; B1 = -2 * cs; B2 = 1 - al * A; A0 = 1 + al / A; A1 = -2 * cs; A2 = 1 - al / A; }

                b0 = B0 / A0; b1 = B1 / A0; b2 = B2 / A0; a1 = A1 / A0; a2 = A2 / A0;
            }

            void run (float* L, float* R, int n)
            {
                for (int i = 0; i < n; ++i)
                {
                    double x = L[i], y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                    x2 = x1; x1 = x; y2 = y1; y1 = y; L[i] = (float) y;
                    x = R[i]; y = b0 * x + b1 * u1 + b2 * u2 - a1 * v1 - a2 * v2;
                    u2 = u1; u1 = x; v2 = v1; v1 = y; R[i] = (float) y;
                }
            }
        };

        double sr;
        Biquad lo, mi, hi;
        int64_t key[4] { INT64_MIN, INT64_MIN, INT64_MIN, INT64_MIN };
    };

    //==============================================================================
    /** REPETIDOR: repite trozos a tempo por sí solo, con azar. */
    class RepeatFx  : public Effect
    {
    public:
        explicit RepeatFx (double s)  : sr (s), hl (N), hr (N) {}

        void clear() override
        {
            zero (hl); zero (hr); w = 0; on = false; S = 0; G = 1; p = 0; left = 0; k = 0; rate = 1; lastI = -1e9; mg = 0; pd = 0; g0 = 1; freeClock = 0;
        }

        void process (float* L, float* R, int n, const double* v, FxContext& e) override
        {
            static constexpr double everyT[] = { 4, 8, 16, 32 }, gateT[] = { 1, 2, 4, 8, 16, 32 }, gridT[] = { 4, 2, 1, 0.5, 0.25, 4.0 / 3, 2.0 / 3 };
            const double sp = e.spStep, every = everyT[(int) v[0]], gate = gateT[(int) v[2]], grid = gridT[(int) v[3]], mix = v[6], step = 1 / (0.003 * sr);
            const double pos0 = fxSteps (freeClock, e, n);

            for (int i = 0; i < n; ++i)
            {
                const double xl = L[i], xr = R[i];
                hl[(size_t) (w & M)] = L[i]; hr[(size_t) (w & M)] = R[i];
                const double I = std::floor ((pos0 + i / sp) / every);

                if (I != lastI)
                {
                    lastI = I;

                    if (e.random() < v[1])
                    {
                        on = true; S = (double) w; G = jmax (64, jsRound (grid * sp)); g0 = grid; p = 0; k = 0; left = jsRound (gate * sp); pd = v[5]; rate = 1;
                    }
                }

                double yl = xl, yr = xr;

                if (on)
                {
                    const double win = jmin (jmin (1, p / 48), (G - p) / 48);
                    yl = ringRead (hl.data(), M, S + p) * win; yr = ringRead (hr.data(), M, S + p) * win;
                    p += rate;

                    if (p >= G)
                    {
                        p = 0; ++k; rate = std::pow (2.0, (-pd * k) / 12);

                        if (v[4] > 0 && e.random() < v[4])
                        {
                            const double opts[] = { g0 / 2, g0, g0 * 2, g0 / 3 * 2 };
                            G = jmax (64, jsRound (opts[(int) std::floor (e.random() * 4)] * sp));
                            G = jmin (G, N - 4);
                        }
                    }

                    left -= 1;
                    if (left <= 0) on = false;
                    if (mg < 1) mg = jmin (1, mg + step);
                }
                else if (mg > 0) mg = jmax (0, mg - step);

                if (mg > 0) { const double a = mg * mix; L[i] = (float) (xl + (yl - xl) * a); R[i] = (float) (xr + (yr - xr) * a); }
                ++w;
            }

            if (w > 1000000000) { w &= M; S = (double) ((int64_t) S & M); }
        }

    private:
        static constexpr int N = 1 << 17, M = N - 1;
        double sr;
        Buffer hl, hr;
        int64_t w = 0;
        bool on = false;
        double S = 0, G = 1, p = 0, left = 0, rate = 1, lastI = -1e9, mg = 0, pd = 0, g0 = 1, freeClock = 0;
        int k = 0;
    };

    //==============================================================================
    /** CUERPO: resonadores modales afinados. */
    class BodyFx  : public Effect
    {
    public:
        explicit BodyFx (double s)  : sr (s) {}
        void clear() override       { std::memset (st, 0, sizeof (st)); std::memset (c, 0, sizeof (c)); for (auto& x : key) x = INT64_MIN; nm = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            static constexpr double modes[6][8] =
            {
                { 1, 2, 3, 4, 5, 6, 7, 8 }, { 1, 2.756, 5.404, 8.933, 13.345, 18.638 }, { 1, 3.99, 9.95, 17.7 },
                { 1, 1.594, 2.136, 2.296, 2.653, 2.918, 3.156, 3.501 }, { 1, 1.6, 2.6, 3.4, 4.2, 5.0, 5.8, 6.8 }, { 0.56, 0.92, 1.19, 1.71, 2.0, 2.74, 3.0, 3.76 }
            };
            static constexpr int counts[] = { 8, 6, 4, 8, 8, 8 };

            const int type = (int) clamp (v[0], 0, 5);
            const double f0 = mtof (v[1] + v[2] / 100);
            const int64_t kk[] = { type, fixedKey (f0, 100), fixedKey (v[3], 1000), fixedKey (v[4], 1000), fixedKey (v[5], 1000) };

            if (std::memcmp (kk, key, sizeof (kk)) != 0)
            {
                std::memcpy (key, kk, sizeof (kk));
                const double T60 = 0.04 * std::pow (2.0, v[3] * 7.5), br = v[4];
                nm = counts[type];

                for (int m = 0; m < nm; ++m)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const double f = f0 * modes[type][m] * (1 + (ch ? 1 : -1) * v[5] * 0.006 * (m + 1));
                        double* const o = c + (m * 2 + ch) * 3;
                        if (f > sr * 0.45) { o[0] = o[1] = o[2] = 0; continue; }
                        const double t = T60 / (1 + m * (1 - br) * 0.9), r = std::exp (-6.91 / (t * sr)), w = (TAU * f) / sr;
                        o[0] = 2 * r * std::cos (w); o[1] = -r * r; o[2] = 2 * std::sin (w) * std::pow (1 - r * r, 0.42) * (1 / (1 + m * (1.2 - br))) * 0.35;
                    }
            }

            const Mix mx (v[6]);

            for (int i = 0; i < n; ++i)
            {
                const double xl = L[i], xr = R[i];
                double yl = 0, yr = 0;

                for (int m = 0; m < nm; ++m)
                {
                    const double* const o = c + m * 6;
                    double* const s = st + m * 4;
                    double y = o[2] * xl + o[0] * s[0] + o[1] * s[1]; s[1] = s[0]; s[0] = y; yl += y;
                    y = o[5] * xr + o[3] * s[2] + o[4] * s[3]; s[3] = s[2]; s[2] = y; yr += y;
                }

                L[i] = (float) (xl * mx.dry + yl * mx.wet); R[i] = (float) (xr * mx.dry + yr * mx.wet);
            }

            if (! (std::abs (st[0]) < 1e6)) std::memset (st, 0, sizeof (st));
        }

    private:
        double sr, c[48] {}, st[32] {};
        int64_t key[5] { INT64_MIN, INT64_MIN, INT64_MIN, INT64_MIN, INT64_MIN };
        int nm = 0;
    };

    //==============================================================================
    /** Transformada de Hilbert con pasatodos: parte real e imaginaria. */
    struct Hilbert
    {
        double s[32] {}, d = 0, re = 0, im = 0;

        void run (double x)
        {
            static constexpr double A[] = { 0.6923878, 0.9360654322959, 0.988229522686, 0.9987488452737 }, B[] = { 0.4021921162426, 0.856171088242, 0.9722909545651, 0.9952884791278 };
            double a = x, b = x;
            for (int k = 0; k < 4; ++k) { const double c = A[k] * A[k]; double* const o = s + k * 4;      const double y = c * (a + o[3]) - o[1]; o[1] = o[0]; o[0] = a; o[3] = o[2]; o[2] = y; a = y; }
            for (int k = 0; k < 4; ++k) { const double c = B[k] * B[k]; double* const o = s + 16 + k * 4; const double y = c * (b + o[3]) - o[1]; o[1] = o[0]; o[0] = b; o[3] = o[2]; o[2] = y; b = y; }
            re = d; d = a; im = b;   // la rama A lleva un retardo de una muestra
        }
    };

    /** DESPLAZADOR: tono (dos cabezas), frecuencia (Hilbert) o anillo. */
    class ShiftFx  : public Effect
    {
    public:
        explicit ShiftFx (double s)  : sr (s) {}
        void clear() override        { pl.clear(); pr.clear(); hl = {}; hr = {}; ph = fl = fr = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const int mode = (int) v[0];
            const Mix m (v[6]);
            const double fb = v[5];

            if (mode == 0)
            {
                const double ratio = std::pow (2.0, (v[1] + v[2] / 100) / 12), W = jmax (64, (v[4] / 1000) * sr);

                for (int i = 0; i < n; ++i)
                {
                    const double yl = pl.run (L[i] + fb * fl, ratio, W), yr = pr.run (R[i] + fb * fr, ratio, W);
                    fl = yl; fr = yr;
                    L[i] = (float) (L[i] * m.dry + yl * m.wet); R[i] = (float) (R[i] * m.dry + yr * m.wet);
                }
            }
            else if (mode == 1)
            {
                const double inc = v[3] / sr;

                for (int i = 0; i < n; ++i)
                {
                    const double c = fsin (ph + 0.25), s = fsin (ph); ph += inc; ph -= std::floor (ph);
                    hl.run (L[i] + fb * fl); const double yl = hl.re * c + hl.im * s;
                    hr.run (R[i] + fb * fr); const double yr = hr.re * c + hr.im * s;
                    fl = yl; fr = yr;
                    L[i] = (float) (L[i] * m.dry + yl * m.wet); R[i] = (float) (R[i] * m.dry + yr * m.wet);
                }
            }
            else
            {
                const double inc = std::abs (v[3]) / sr;

                for (int i = 0; i < n; ++i)
                {
                    const double q = fsin (ph); ph += inc; ph -= std::floor (ph);
                    L[i] = (float) (L[i] * m.dry + L[i] * q * m.wet); R[i] = (float) (R[i] * m.dry + R[i] * q * m.wet);
                }
            }

            if (! (std::abs (fl) < 1e3)) { fl = 0; fr = 0; }
        }

    private:
        double sr, ph = 0, fl = 0, fr = 0;
        PitchShift pl, pr;
        Hilbert hl, hr;
    };

    //==============================================================================
    /** RETARDO GRANULAR. */
    class GrainDelayFx  : public Effect
    {
    public:
        explicit GrainDelayFx (double s)  : sr (s), bl (N), br (N) {}
        void clear() override             { zero (bl); zero (br); w = 0; gc = 0; next = 0; d = -1; }

        void process (float* L, float* R, int n, const double* v, FxContext& e) override
        {
            const double tgt = clamp (v[0] > 0 ? (DLY_B[(int) v[0]] * 60) / e.bpm * sr : (v[1] / 1000) * sr, 64, N * 0.6);
            if (d < 0) d = tgt;
            const double ratio = std::pow (2.0, v[2] / 12), spray = (v[3] / 1000) * sr, rate = v[4], gl = clamp (jsRound ((2 / rate) * sr), 256, sr * 0.4), fb = v[5];
            const Mix m (v[6]);
            const double hop = gl / 2, wk = HN / gl;

            for (int i = 0; i < n; ++i)
            {
                d += (tgt - d) * 0.0005;
                next -= 1;

                if (next <= 0)
                {
                    next = jmax (16, jsRound (hop * (0.85 + e.random() * 0.3)));

                    for (int ch = 0; ch < 2 && gc < 32; ++ch)
                    {
                        const double back = jmax (d + e.random() * spray, gl * jmax (0, ratio - 1) + 4);
                        const int k = gc++; gp[k] = w - back; ga[k] = 0; gn[k] = ch;
                    }
                }

                double yl = 0, yr = 0;

                for (int k = 0; k < gc;)
                {
                    const int a = ga[k];
                    const double s = ringRead ((gn[k] ? br : bl).data(), M, gp[k]) * grainWindow (a * wk);
                    if (gn[k]) yr += s; else yl += s;
                    gp[k] += ratio; ga[k] = a + 1;
                    if (ga[k] >= gl) { const int j = --gc; gp[k] = gp[j]; ga[k] = ga[j]; gn[k] = gn[j]; }
                    else ++k;
                }

                yl *= 0.9; yr *= 0.9;
                const double xl = L[i], xr = R[i];
                bl[(size_t) ((int64_t) w & M)] = (float) ftanh (xl + yl * fb); br[(size_t) ((int64_t) w & M)] = (float) ftanh (xr + yr * fb);
                L[i] = (float) (xl * m.dry + yl * m.wet); R[i] = (float) (xr * m.dry + yr * m.wet);
                w += 1;
            }

            if (w > 1e9)
            {
                const double masked = (double) ((int64_t) w & M), s = w - masked;
                w = masked;
                for (int k = 0; k < gc; ++k) gp[k] -= s;
            }
        }

    private:
        static constexpr int N = 1 << 17, M = N - 1;
        double sr;
        Buffer bl, br;
        double w = 0, next = 0, d = -1, gp[32] {};
        int ga[32] {}, gn[32] {}, gc = 0;
    };

    //==============================================================================
    class GateFx  : public Effect
    {
    public:
        explicit GateFx (double s)  : sr (s) {}
        void clear() override       { g = hold = lv = 0; open = false; }

        void process (float* L, float* R, int n, const double* v, FxContext& e) override
        {
            const double thr = dbg (v[0]), thc = thr * 0.7, at = 1 - std::exp (-1 / ((v[1] / 1000) * sr)), rt = 1 - std::exp (-1 / ((v[3] / 1000) * sr)), hd = (v[2] / 1000) * sr, floor = dbg (v[4]);
            const int src = (int) v[5];
            const double ext = src > 0 && src <= 16 && e.trackLevels != nullptr ? e.trackLevels[src - 1] : -1;

            for (int i = 0; i < n; ++i)
            {
                const double a = ext >= 0 ? ext : absMax (L[i], R[i]);
                lv = a > lv ? a : lv * 0.9995;
                if (lv >= thr) { open = true; hold = hd; }
                else if (lv < thc) { if (hold > 0) hold -= 1; else open = false; }
                const double t = open ? 1 : floor;
                g += (t - g) * (t > g ? at : rt);
                L[i] = (float) (L[i] * g); R[i] = (float) (R[i] * g);
            }
        }

    private:
        double sr, g = 0, hold = 0, lv = 0;
        bool open = false;
    };

    //==============================================================================
    /** ECO DE CINTA. */
    class EchoFx  : public Effect
    {
    public:
        explicit EchoFx (double s)  : sr (s), N ((int) std::ceil (s * 2.3) + 8), bl ((size_t) N), br ((size_t) N) {}
        void clear() override       { zero (bl); zero (br); w = 0; d = -1; lp[0] = lp[1] = hp[0] = hp[1] = 0; env = ph1 = ph2 = rw = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext& e) override
        {
            const double tgt = clamp (v[0] > 0 ? (DLY_B[(int) v[0]] * 60) / e.bpm * sr : (v[1] / 1000) * sr, 16, N - sr * 0.05);
            if (d < 0) d = tgt;
            const double fb = v[2], wow = v[3], sat = v[4], lpc = 1 - std::exp ((-TAU * 700 * std::pow (22.0, v[5])) / sr), hpc = 1 - std::exp ((-TAU * 90) / sr);
            const double duck = v[6], nz = v[7] * 0.004, sg = 1 + sat * 3, sn = 1 / (1 + sat * 1.2), ea = 1 - std::exp (-1 / (0.005 * sr)), er = 1 - std::exp (-1 / (0.25 * sr));
            const Mix m (v[8]);

            for (int i = 0; i < n; ++i)
            {
                d += (tgt - d) * 0.00025;
                ph1 += 0.55 / sr; ph2 += 5.7 / sr; if (ph1 >= 1) ph1 -= 1; if (ph2 >= 1) ph2 -= 1;
                rw += (e.random() - 0.5) * 0.002; rw *= 0.9995;
                const double mod = 1 + wow * (0.006 * fsin (ph1) + 0.0012 * fsin (ph2) + 0.01 * rw);
                const double xl = L[i], xr = R[i];
                double yl = readBack (bl, N, w, d * mod), yr = readBack (br, N, w, d * 1.013 * mod);
                // Tono de la cinta: paso bajo + paso alto + saturación
                lp[0] += lpc * (yl - lp[0]); lp[1] += lpc * (yr - lp[1]);
                hp[0] += hpc * (lp[0] - hp[0]); hp[1] += hpc * (lp[1] - hp[1]);
                yl = ftanh ((lp[0] - hp[0]) * sg) * sn; yl += (e.random() - 0.5) * nz;
                yr = ftanh ((lp[1] - hp[1]) * sg) * sn; yr += (e.random() - 0.5) * nz;
                bl[(size_t) w] = (float) clamp (xl + yl * fb, -4, 4); br[(size_t) w] = (float) clamp (xr + yr * fb, -4, 4);
                if (++w >= N) w = 0;
                const double a = absMax (xl, xr); env += (a - env) * (a > env ? ea : er);
                const double dk = 1 - duck * jmin (1, env * 3);
                L[i] = (float) (xl * m.dry + yl * m.wet * dk); R[i] = (float) (xr * m.dry + yr * m.wet * dk);
            }
        }

    private:
        double sr;
        int N;
        Buffer bl, br;
        int w = 0;
        double d = -1, lp[2] {}, hp[2] {}, env = 0, ph1 = 0, ph2 = 0, rw = 0;
    };

    //==============================================================================
    /** ANCHURA: medio/lados, graves en mono, balance y ganancia. */
    class WidthFx  : public Effect
    {
    public:
        explicit WidthFx (double s)  : sr (s) {}
        void clear() override        { z = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const double w = v[0], b = v[2], g = dbg (v[3]);
            const bool mono = v[1] > 21;
            const double c = mono ? 1 - std::exp ((-TAU * v[1]) / sr) : 0, gl = g * (b > 0 ? 1 - b : 1), gr = g * (b < 0 ? 1 + b : 1);

            for (int i = 0; i < n; ++i)
            {
                const double m = ((double) L[i] + R[i]) * 0.5;
                double s = ((double) L[i] - R[i]) * 0.5;
                if (mono) { z += c * (s - z); s -= z; }
                s *= w;
                L[i] = (float) ((m + s) * gl); R[i] = (float) ((m - s) * gr);
            }
        }

    private:
        double sr, z = 0;
    };

    //==============================================================================
    double panShape (int s, double ph)
    {
        ph -= std::floor (ph);

        switch (s)
        {
            case 0:  return 0.5 + 0.5 * fsin (ph);
            case 1:  return ph < 0.5 ? ph * 2 : 2 - ph * 2;
            case 2:  return 0.5 + 0.5 * ftanh (fsin (ph) * 12);
            default: return 1 - ph;
        }
    }

    /** AUTOPANEO / TRÉMOLO. */
    class PanFx  : public Effect
    {
    public:
        explicit PanFx (double s)  : sr (s) {}
        void clear() override      { ph = 0; }

        void process (float* L, float* R, int n, const double* v, FxContext& e) override
        {
            const int sy = (int) v[0], sh = (int) v[2];
            const double amt = v[3], off = v[4];
            double ph0, inc;

            if (sy > 0)
            {
                const double per = LFO_B[sy] * 4, sp = e.spStep;
                inc = 1 / (sp * per);
                if (e.playing) ph0 = (e.t - e.runT) / sp / per;
                else           { ph0 = ph; ph += inc * n; }
            }
            else { inc = v[1] / sr; ph0 = ph; ph += inc * n; }

            if (ph > 1e6) ph -= std::floor (ph);

            for (int i = 0; i < n; ++i)
            {
                const double p = ph0 + inc * i, gl = 1 - amt * (1 - panShape (sh, p)), gr = 1 - amt * (1 - panShape (sh, p + off));
                L[i] = (float) (L[i] * gl); R[i] = (float) (R[i] * gr);
            }
        }

    private:
        double sr, ph = 0;
    };

    //==============================================================================
    /** SHIMMER: reverb de 8 líneas con transposición dentro del bucle. */
    class ShimmerFx  : public Effect
    {
    public:
        explicit ShimmerFx (double s)  : sr (s), b (8 * len0), pN ((int) std::ceil (s * 0.21)), pl ((size_t) pN), pr ((size_t) pN), ps (1 << 14) {}

        void clear() override
        {
            zero (b); zero (pl); zero (pr); ps.clear();
            w = 0; pw = 0; last = hp = 0; lk = -1;
            for (auto& x : z) x = 0;
        }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            static constexpr double times[] = { 29.7, 37.1, 41.1, 43.7, 53.3, 59.7, 67.7, 73.1 }, intervals[] = { 12, 7, 5, 19, -12 };
            const double sz = v[0], g = 0.55 + sz * 0.42, shim = v[1], ratio = std::pow (2.0, intervals[(int) v[2]] / 12), dp = 0.08 + (1 - v[3]) * 0.85, W = 0.09 * sr;
            const int pre = imin (pN - 1, iround ((v[4] / 1000) * sr));
            const Mix m (v[5]);

            if (sz != lk)
            {
                lk = sz;
                for (int k = 0; k < 8; ++k) len[k] = imin (len0 - 2, iround ((times[k] / 1000) * sr * (0.45 + sz * 1.1)));
            }

            double o[8];

            for (int i = 0; i < n; ++i)
            {
                pl[(size_t) pw] = L[i]; pr[(size_t) pw] = R[i];
                int rp = pw - pre; if (rp < 0) rp += pN;
                const double inl = pl[(size_t) rp], inr = pr[(size_t) rp];
                if (++pw >= pN) pw = 0;
                double sum = 0;
                for (int k = 0; k < 8; ++k) { const double y = b[(size_t) (k * len0 + ((w - len[k]) & LM))]; z[k] += dp * (y - z[k]); o[k] = z[k]; sum += z[k]; }
                const double h = sum * 0.25;
                // Transposición del eco del bucle
                hp += 0.02 * (last - hp);
                const double up = shim > 0 ? ps.run (last - hp, ratio, W) * shim : 0;
                for (int k = 0; k < 8; ++k) { const double q = (k & 1 ? inr : inl) * 0.35 + g * (o[k] - h) + up * 0.18; b[(size_t) (k * len0 + (w & LM))] = (float) (q > 4 ? 4 : q < -4 ? -4 : q); }
                last = h * 0.5;
                ++w;
                const double yl = (o[0] + o[2] + o[4] + o[6]) * 1.25, yr = (o[1] + o[3] + o[5] + o[7]) * 1.25;
                L[i] = (float) (L[i] * m.dry + yl * m.wet); R[i] = (float) (R[i] * m.dry + yr * m.wet);
            }

            if (w > 1000000000) w &= LM;
        }

    private:
        static constexpr int len0 = 8192, LM = len0 - 1;
        double sr;
        Buffer b;
        int pN;
        Buffer pl, pr;
        PitchShift ps;
        int64_t w = 0;
        int pw = 0, len[8] {};
        double z[8] {}, last = 0, hp = 0, lk = -1;
    };

    //==============================================================================
    /** TRANSITORIOS. */
    class TransientFx  : public Effect
    {
    public:
        explicit TransientFx (double s)  : sr (s) {}
        void clear() override            { ef = es = eh = 0; g = gt = 1; }

        void process (float* L, float* R, int n, const double* v, FxContext&) override
        {
            const auto k = [this] (double ms) { return 1 - std::exp (-1 / ((ms / 1000) * sr)); };
            const double sp = v[2], fa = k (0.4 + (1 - sp) * 2), sa = k (15 + (1 - sp) * 45), rel = k (60 + (1 - sp) * 120), hr = k (300 + (1 - sp) * 500), out = dbg (v[3]), att = v[0], sus = v[1];

            for (int i = 0; i < n; ++i)
            {
                const double a = absMax (L[i], R[i]) + 1e-9;
                ef += (a - ef) * (a > ef ? fa : rel);
                es += (a - es) * (a > es ? sa : rel);
                eh += (a - eh) * (a > eh ? fa : hr);

                if ((i & 3) == 0)
                {
                    const double tr = clamp (20 * std::log10 (ef / (es + 1e-9)), 0, 24), ta = clamp (20 * std::log10 (eh / (ef + 1e-9)), 0, 24);
                    gt = dbg (clamp (att * tr * 0.9 + sus * ta * 0.7, -18, 12));
                }

                g += (gt - g) * 0.05;
                L[i] = (float) (L[i] * (g * out)); R[i] = (float) (R[i] * (g * out));
            }
        }

    private:
        double sr, ef = 0, es = 0, eh = 0, g = 1, gt = 1;
    };
}

//==============================================================================
// MULTIBANDA: compresión hacia arriba y hacia abajo en 3 bandas
MultibandFx::MultibandFx (double sampleRate)  : sr (sampleRate)
{
    static constexpr double fc[] = { 120, 2500 };

    for (int j = 0; j < 2; ++j)
    {
        const double q = std::tan ((PI * fc[j]) / sr), a1 = 1 / (1 + q * (q + ROOT2));
        c[j * 4] = a1; c[j * 4 + 1] = q * a1; c[j * 4 + 2] = q * q * a1;
    }
}

void MultibandFx::clear()
{
    for (auto& x : s) x = 0;
    for (int b = 0; b < 3; ++b) { env[b] = 0; g[b] = gt[b] = 1; }
}

void MultibandFx::process (float* L, float* R, int n, const double* v, FxContext&)
{
    const double A1 = c[0], A2 = c[1], A3 = c[2], B1 = c[4], B2 = c[5], B3 = c[6];
    const double T = v[3], at = 1 - std::exp (-1 / (0.004 * T * sr)), rt = 1 - std::exp (-1 / (0.15 * T * sr)), amt = v[0], up = v[1], down = v[2];
    const double band[] = { dbg (v[4]), dbg (v[5]), dbg (v[6]) }, out = dbg (v[7]), mk = amt * down * 5;

    const auto soften = [] (double y)
    {
        return y > 1.5 || y < -1.5 ? (y > 0 ? 1 : -1) * (1.5 + ftanh (std::abs (y) - 1.5) * 0.5) : y;
    };

    for (int i = 0; i < n; ++i)
    {
        // Izquierda
        double x = L[i], v3 = x - s[1], v1 = A1 * s[0] + A2 * v3, v2 = s[1] + A2 * s[0] + A3 * v3; s[0] = 2 * v1 - s[0]; s[1] = 2 * v2 - s[1];
        const double loL = v2;
        double rest = x - loL;
        v3 = rest - s[3]; v1 = B1 * s[2] + B2 * v3; v2 = s[3] + B2 * s[2] + B3 * v3; s[2] = 2 * v1 - s[2]; s[3] = 2 * v2 - s[3];
        const double miL = v2, hiL = rest - v2;
        // Derecha
        x = R[i]; v3 = x - s[5]; v1 = A1 * s[4] + A2 * v3; v2 = s[5] + A2 * s[4] + A3 * v3; s[4] = 2 * v1 - s[4]; s[5] = 2 * v2 - s[5];
        const double loR = v2;
        rest = x - loR;
        v3 = rest - s[7]; v1 = B1 * s[6] + B2 * v3; v2 = s[7] + B2 * s[6] + B3 * v3; s[6] = 2 * v1 - s[6]; s[7] = 2 * v2 - s[7];
        const double miR = v2, hiR = rest - v2;
        // Seguidores por banda
        double a = absMax (loL, loR); env[0] += (a - env[0]) * (a > env[0] ? at : rt);
        a = absMax (miL, miR); env[1] += (a - env[1]) * (a > env[1] ? at : rt);
        a = absMax (hiL, hiR); env[2] += (a - env[2]) * (a > env[2] ? at : rt);

        if ((i & 7) == 0)
            for (int b = 0; b < 3; ++b)
            {
                const double lv = 20 * std::log10 (env[b] + 1e-9);
                double gd = 0;
                if (lv > -20) gd -= (lv + 20) * (1 - 1.0 / 8) * down;
                if (lv < -26 && lv > -72) gd += jmin (18, (-26 - lv) * 0.75) * up;
                gt[b] = dbg (gd * amt + mk) * band[b];
            }

        g[0] += (gt[0] - g[0]) * 0.01; g[1] += (gt[1] - g[1]) * 0.01; g[2] += (gt[2] - g[2]) * 0.01;
        L[i] = (float) soften ((loL * g[0] + miL * g[1] + hiL * g[2]) * out);
        R[i] = (float) soften ((loR * g[0] + miR * g[1] + hiR * g[2]) * out);
    }

    if (! (std::abs (s[0]) < 1e6)) for (auto& q : s) q = 0;
}

//==============================================================================
// CONGELAR
FreezeFx::FreezeFx (double sampleRate)  : fl (N + 1), fr (N + 1), sr (sampleRate), hl (N), hr (N) {}

void FreezeFx::clear()
{
    zero (fl); zero (fr); zero (hl); zero (hr);
    flen = 0; gc = 0; next = 0; g = 0; on = false; w = 0;
}

void FreezeFx::capture (double size)
{
    const int L = imin (N - 1, iround (size * 2.5));
    flen = L;

    for (int i = 0; i < L; ++i)
    {
        const auto j = (size_t) ((w - L + i) & M);
        fl[(size_t) i] = hl[j]; fr[(size_t) i] = hr[j];
    }

    gc = 0; next = 0;
}

void FreezeFx::process (float* L, float* R, int n, const double* v, FxContext& e)
{
    const double size = jmax (256, (v[1] / 1000) * sr), ratio = std::pow (2.0, v[3] / 12), mix = v[5], st = 1 / (0.015 * sr);
    const bool want = v[0] > 0.5;
    if (want && ! on) capture (size);
    on = want;
    const double gl = jsRound (size), wk = HN / gl, hop = gl / 4;

    for (int i = 0; i < n; ++i)
    {
        const double xl = L[i], xr = R[i];
        hl[(size_t) (w & M)] = L[i]; hr[(size_t) (w & M)] = R[i]; ++w;
        if (on) { if (g < 1) g = jmin (1, g + st); }
        else if (g > 0) g = jmax (0, g - st);
        if (g <= 0) continue;

        next -= 1;

        if (next <= 0 && flen > gl)
        {
            next = jsRound (hop);

            for (int ch = 0; ch < 2 && gc < 24; ++ch)
            {
                const double span = jmax (0, flen - gl * jmax (1, ratio) - 2);
                const int k = gc++;
                gp[k] = clamp (span * (1 - v[2] * e.random()), 0, span); ga[k] = 0; gn[k] = ch;
                e.random();   // el original calcula aquí un volumen que luego no usa: solo gasta un número de azar
            }
        }

        double yl = 0, yr = 0;

        for (int k = 0; k < gc;)
        {
            const int a = ga[k];
            const double win = grainWindow (a * wk) * 0.55, p = gp[k];
            const int ip = imin ((int) p, N - 1);
            const double f = p - ip;
            const auto& src = gn[k] ? fr : fl;
            const double s = src[(size_t) ip] + ((double) src[(size_t) ip + 1] - src[(size_t) ip]) * f;
            if (gn[k]) yr += s * win; else yl += s * win;
            gp[k] = p + ratio; ga[k] = a + 1;
            if (ga[k] >= gl) { const int j = --gc; gp[k] = gp[j]; ga[k] = ga[j]; gn[k] = gn[j]; }
            else ++k;
        }

        const double a = g * mix;
        L[i] = (float) (xl + (yl - xl) * a); R[i] = (float) (xr + (yr - xr) * a);
    }

    if (w > 1000000000) w &= M;
}

//==============================================================================
// VINILO
VinylFx::VinylFx (double sampleRate)  : sr (sampleRate), bl (N), br (N)
{
    const double g = std::tan ((PI * 3200) / sr), k = 1.2, a1 = 1 / (1 + g * (g + k));
    cc[0] = a1; cc[1] = g * a1; cc[2] = g * g * a1; cc[3] = k;
}

void VinylFx::clearDelay()  { zero (bl); zero (br); }

void VinylFx::clear()
{
    clearDelay();
    w = 0; ph = ph2 = 0;
    for (int i = 0; i < 2; ++i) ck[i] = nz[i] = lp[i] = hp[i] = lp2[i] = 0;
    for (auto& x : cs) x = 0;
}

void VinylFx::process (float* L, float* R, int n, const double* v, FxContext& e)
{
    const double crk = v[0], noise = v[1] * 0.03, wow = v[2], wear = v[3], radio = v[4];
    const Mix m (v[5]);
    const double pc = crk * crk * 0.0025, lpf = jmin (sr * 0.45, 18000 * std::pow (0.22, wear) * std::pow (0.14, radio)), lpc = 1 - std::exp ((-TAU * lpf) / sr);
    const double hpf = 20 + radio * 480 + wear * 40, hpc = 1 - std::exp ((-TAU * hpf) / sr), sg = 1 + wear * 2.5, sn = 1 / (1 + wear * 0.8);

    for (int i = 0; i < n; ++i)
    {
        ph += 0.52 / sr; if (ph >= 1) ph -= 1;
        ph2 += 7.1 / sr; if (ph2 >= 1) ph2 -= 1;
        const double d = 24 + wow * (sr * 0.0025) * (1 + fsin (ph)) + wow * sr * 0.00025 * fsin (ph2);
        bl[(size_t) w] = L[i]; br[(size_t) w] = R[i];
        double yl = readBack (bl, N, w, d), yr = readBack (br, N, w, d);
        if (++w >= N) w = 0;

        // Crujido: chasquidos breves pasados por una banda resonante
        for (int ch = 0; ch < 2; ++ch)
        {
            if (e.random() < pc)
            {
                const double sign = e.random() < 0.5 ? -1 : 1;
                ck[ch] = sign * (0.05 + std::pow (e.random(), 4) * 0.6) * crk;
            }

            const double x = ck[ch]; ck[ch] *= 0.55;
            double* const q = cs + ch * 2;
            const double v3 = x - q[1], v1 = cc[0] * q[0] + cc[1] * v3, v2 = q[1] + cc[1] * q[0] + cc[2] * v3; q[0] = 2 * v1 - q[0]; q[1] = 2 * v2 - q[1];
            const double click = cc[3] * v1 * 1.6 + x * 0.3;
            nz[ch] += 0.35 * ((e.random() - 0.5) - nz[ch]);
            if (ch) yr += click + nz[ch] * noise; else yl += click + nz[ch] * noise;
        }

        if (radio > 0) { const double mid = (yl + yr) * 0.5; yl += (mid - yl) * radio; yr += (mid - yr) * radio; }
        yl = ftanh (yl * sg) * sn; yr = ftanh (yr * sg) * sn;
        lp[0] += lpc * (yl - lp[0]); lp[1] += lpc * (yr - lp[1]);
        lp2[0] += lpc * (lp[0] - lp2[0]); lp2[1] += lpc * (lp[1] - lp2[1]);
        hp[0] += hpc * (lp2[0] - hp[0]); hp[1] += hpc * (lp2[1] - hp[1]);
        const double ol = (lp2[0] - hp[0]) * (1 + radio * 0.8), orr = (lp2[1] - hp[1]) * (1 + radio * 0.8);
        L[i] = (float) (L[i] * m.dry + ol * m.wet); R[i] = (float) (R[i] * m.dry + orr * m.wet);
    }
}

//==============================================================================
std::unique_ptr<Effect> createEffect (int kind, double sr)
{
    switch (kind)
    {
        case fxDrive:   return std::make_unique<DriveFx> (sr);
        case fxCrush:   return std::make_unique<CrushFx> (sr);
        case fxFilter:  return std::make_unique<FilterFx> (sr);
        case fxChorus:  return std::make_unique<ChorusFx> (sr);
        case fxPhaser:  return std::make_unique<PhaserFx> (sr);
        case fxDelay:   return std::make_unique<DelayFx> (sr);
        case fxReverb:  return std::make_unique<ReverbFx> (sr);
        case fxComp:    return std::make_unique<CompressorFx> (sr);
        case fxEq:      return std::make_unique<EqFx> (sr);
        case fxRepeat:  return std::make_unique<RepeatFx> (sr);
        case fxBody:    return std::make_unique<BodyFx> (sr);
        case fxShift:   return std::make_unique<ShiftFx> (sr);
        case fxGrain:   return std::make_unique<GrainDelayFx> (sr);
        case fxOtt:     return std::make_unique<MultibandFx> (sr);
        case fxGate:    return std::make_unique<GateFx> (sr);
        case fxEcho:    return std::make_unique<EchoFx> (sr);
        case fxFreeze:  return std::make_unique<FreezeFx> (sr);
        case fxWidth:   return std::make_unique<WidthFx> (sr);
        case fxVinyl:   return std::make_unique<VinylFx> (sr);
        case fxPan:     return std::make_unique<PanFx> (sr);
        case fxShimmer: return std::make_unique<ShimmerFx> (sr);
        case fxTrans:   return std::make_unique<TransientFx> (sr);
        default:        return {};
    }
}
}
