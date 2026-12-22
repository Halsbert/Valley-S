#include "GrilloFilters.h"

namespace valley::grillo
{
namespace
{
    enum Algorithm { SVF = 1, OP, LAD, FR, EQ, COMB, PH, APF, REV, RING, SH, FORM, BREJ, SCR, WSP, DJ, DIF, COMBS, COMB2, DPK };

    constexpr int combLen = 4096, bigLen = 32768, reverbLine = 16384;
    constexpr double formantAmp[] = { 1, 0.55, 0.3 };

    /** Salida de un SVF como combinación de entrada, banda (v1) y bajo (v2). */
    void svfOut (int md, double k, double res, double vr, double* o, bool two)
    {
        switch (md)
        {
            case 0: o[0] = 0; o[1] = 0; o[2] = 1; return;
            case 1: o[0] = 0; o[1] = k; o[2] = 0; return;
            case 2: o[0] = 1; o[1] = -k; o[2] = -1; return;
            case 3: o[0] = 1; o[1] = -k; o[2] = 0; return;
            case 4: o[0] = 1; o[1] = (two ? 0.3 + res * 1.5 : 0.5 + res * 6.5) * k; o[2] = 0; return;
            case 5: o[0] = 1; o[1] = 0; o[2] = vr * 2; return;
            case 6:
            {
                const double r = std::pow (2.0, (vr - 0.5) * 4), nz = 1 / jmax (1, r * r);
                o[0] = nz; o[1] = (r * 0.25 - k) * nz; o[2] = (r * r - 1) * nz;
                return;
            }
            default: return;
        }
    }

    void svfMix (const FilterType& T, double k, double res, double vr, double* o)
    {
        const bool two = T.order == 2;

        if (T.numMx == 0) { svfOut (T.mode, k, res, vr, o, two); return; }

        const int n = T.numMx - 1;
        const double p = vr * n;
        const int j = imin (n - 1, (int) std::floor (p));
        const double f = p - j;
        double t[6] {};
        svfOut (T.mx[j], k, res, 0, t, two);
        svfOut (T.mx[j + 1], k, res, 0, t + 3, two);
        for (int i = 0; i < 3; ++i) o[i] = t[i] + (t[3 + i] - t[i]) * f;
    }

    inline float limit4 (double v)  { return (float) (v > 4 ? 4 : v < -4 ? -4 : v); }

    /** Posición de lectura d muestras por detrás de w en un búfer circular de N. */
    inline double behind (int w, double d, int N)
    {
        double p = w - d;
        if (p < 0) { p += N; if (p >= N) p = 0; }   // un negativo diminuto se redondea a N al sumarle N
        return p;
    }
}

//==============================================================================
FilterMemory::FilterMemory (int numCores)
    : data (static_cast<float*> (std::calloc ((size_t) imax (1, numCores) * floatsPerCore, sizeof (float))))
{
    if (data == nullptr)
        throw std::bad_alloc();
}

//==============================================================================
int FilterCore::memoryInUse() const
{
    switch (T->alg)
    {
        case COMB: case COMBS: case COMB2: case APF:  return bufLen;
        case REV:                                     return 4 * reverbLine;
        default:                                      return 0;
    }
}

void FilterCore::clearMemory()
{
    // Al cambiar de tipo, lo que dejó escrito el anterior puede ser más largo: se limpia todo lo usado
    if (dirty)
        std::memset (mem, 0, FilterMemory::floatsPerCore * sizeof (float));

    dirty = false;
}

void FilterCore::reset()
{
    std::memset (s, 0, sizeof (s));
    std::memset (ap, 0, sizeof (ap));

    if (dirty)
    {
        const int n = memoryInUse();

        if (n > 0)
        {
            std::memset (mem, 0, (size_t) n * sizeof (float));
            dirty = false;
        }
    }

    ph = 0; ph2 = 0; hold = 0;
}

void FilterCore::copyFrom (const FilterCore& o)
{
    T = o.T; typeIndex = o.typeIndex; q0 = o.q0; q1 = o.q1; q2 = o.q2; q3 = o.q3; q4 = o.q4;
    fat = o.fat; resN = o.resN; varN = o.varN;
    std::memcpy (s, o.s, sizeof (s));
    std::memcpy (c, o.c, sizeof (c));
    std::memcpy (ap, o.ap, sizeof (ap));

    if (o.bufLen > 0) { bufLen = o.bufLen; bw = o.bw; }
    rw = o.rw;

    if (const int n = o.memoryInUse(); n > 0 && (o.dirty || dirty))
    {
        std::memcpy (mem, o.mem, (size_t) n * sizeof (float));
        dirty = true;
    }

    ph = o.ph; ph2 = o.ph2; hold = o.hold;
}

void FilterCore::needBuffer (int n)
{
    if (bufLen < n)
    {
        clearMemory();
        bufLen = n;
        bw = 0;
    }
}

/** Coeficientes TPT de un SVF → c[i..i+3] = a1, a2, a3, k */
void FilterCore::svfK (double fc, double k, int i)
{
    const double g = std::tan ((PI * (fc < 8 ? 8 : fc > sr * 0.47 ? sr * 0.47 : fc)) / sr), a1 = 1 / (1 + g * (g + k));
    c[i] = a1; c[i + 1] = g * a1; c[i + 2] = g * g * a1; c[i + 3] = k;
}

//==============================================================================
void FilterCore::set (int ti, double fc, double res, double vr, double cn, double drv)
{
    if (ti != typeIndex)
    {
        clearMemory();
        bw = 0; rw = 0;                         // el original sigue por donde iba el tipo anterior, que puede caer fuera
        typeIndex = ti;
        T = &filterTypes[ti >= 0 && ti < numFilterTypes ? ti : 0];
        reset();
        q0 = NAN; phv = NAN;
    }

    if (fc == q0 && res == q1 && vr == q2 && cn == q3 && drv == q4)
        return;

    q0 = fc; q1 = res; q2 = vr; q3 = cn; q4 = drv;
    const double ny = sr * 0.45;
    fc = fc < 10 ? 10 : fc > ny ? ny : fc;
    res = res < 0 ? 0 : res > 1 ? 1 : res;
    vr = vr < 0 ? 0 : vr > 1 ? 1 : vr;
    resN = res; varN = vr; fat = 0;

    switch (T->alg)
    {
        case SVF:
        {
            if (T->fat) fat = vr * 0.35;

            if (T->order == 2)
            {
                const double k1 = T->numMx > 0 ? 2 - 1.2 * res : 1.848, k2 = T->numMx > 0 ? 2 - 1.97 * res : 0.765 - 0.735 * res;
                svfK (fc, k1, 0);  svfMix (*T, k1, res, vr, c + 4);
                svfK (fc, k2, 8);  svfMix (*T, k2, res, vr, c + 12);
            }
            else
            {
                const double k = T->mode == 5 ? 2 - 1.6 * res : 2 - 1.97 * res;
                svfK (fc, k, 0);   svfMix (*T, k, res, vr, c + 4);
            }

            if (T->onePole) c[16] = 1 - std::exp ((-TAU * fc) / sr);
            break;
        }

        case OP:
        {
            const double g = std::tan ((PI * fc) / sr);
            c[0] = g / (1 + g);
            if (T->numMx > 0) { c[1] = 1 - vr; c[2] = vr; }
            else              { c[1] = T->mode == 0 ? 1 : 0; c[2] = T->mode == 2 ? 1 : 0; fat = vr; }
            break;
        }

        case LAD:
        {
            static constexpr double maxK[] = { 4.1, 3.95, 4.4, 5.2, 4.7, 4.3, 4.0, 4.0 };
            const int v = T->variant;
            const double top = sr * 0.42, gg = std::tan ((PI * jmin (fc, top)) / sr);
            c[0] = gg / (1 + gg);

            if (v == 4) { const double g2 = std::tan ((PI * jmin (fc * 1.3, top)) / sr); c[2] = g2 / (1 + g2); }
            else c[2] = c[0];

            const double k = res * maxK[v];
            c[1] = k;

            if (v == 3) { const double gh = std::tan ((PI * jmin (fc * (0.04 + vr * 0.7), top)) / sr); c[3] = gh / (1 + gh); }

            for (int q = 8; q <= 12; ++q) c[q] = 0;

            if (v == 6 || v == 7)
            {
                int m0 = 8, m1 = 7;
                double f = vr;
                if (v == 6) { const double p = vr * 14; m0 = imin (13, (int) std::floor (p)); m1 = m0 + 1; f = p - m0; }
                for (int q = 0; q < 5; ++q) c[8 + q] = expanderModes[m0][q] + (expanderModes[m1][q] - expanderModes[m0][q]) * f;
            }
            else c[8 + T->tap] = 1;

            const double fatL = v == 1 || v == 3 || v >= 6 ? 0 : vr;
            c[13] = v == 1 ? 1 + k * vr : v == 3 ? 1 : v >= 6 ? 1 + k * 0.3 : 1 + k * (0.3 + 0.6 * vr);
            c[14] = 1 + fatL * 2.5;
            c[15] = v == 5 ? 1.8 : 1;
            break;
        }

        case FR:
            svfK (fc, 2 - 1.95 * res, 0);
            svfK (jmin (ny, fc * 1.65), 2 - 1.85 * vr, 4);
            break;

        case EQ:
        {
            const double A2 = std::pow (10.0, ((vr - 0.5) * 48) / 20);
            const bool peak = T->eqMode == 2;

            if (T->order == 1 && ! peak)
            {
                const double g = std::tan ((PI * fc) / sr);
                c[0] = g / (1 + g); c[1] = A2;
            }
            else
            {
                const double A = std::sqrt (A2), Q = peak ? 0.4 + res * 7.6 : 0.4 + res * 1.6, w = (TAU * fc) / sr, cs = std::cos (w), al = std::sin (w) / (2 * Q);
                double b0, b1, b2, a0, a1, a2;

                if (peak)
                {
                    b0 = 1 + al * A; b1 = -2 * cs; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cs; a2 = 1 - al / A;
                }
                else if (T->eqMode == 1)
                {
                    const double s2 = 2 * std::sqrt (A) * al;
                    b0 = A * (A + 1 - (A - 1) * cs + s2); b1 = 2 * A * (A - 1 - (A + 1) * cs); b2 = A * (A + 1 - (A - 1) * cs - s2);
                    a0 = A + 1 + (A - 1) * cs + s2; a1 = -2 * (A - 1 + (A + 1) * cs); a2 = A + 1 + (A - 1) * cs - s2;
                }
                else
                {
                    const double s2 = 2 * std::sqrt (A) * al;
                    b0 = A * (A + 1 + (A - 1) * cs + s2); b1 = -2 * A * (A - 1 + (A + 1) * cs); b2 = A * (A + 1 + (A - 1) * cs - s2);
                    a0 = A + 1 - (A - 1) * cs + s2; a1 = 2 * (A - 1 - (A + 1) * cs); a2 = A + 1 - (A - 1) * cs - s2;
                }

                c[2] = b0 / a0; c[3] = b1 / a0; c[4] = b2 / a0; c[5] = a1 / a0; c[6] = a2 / a0;
            }
            break;
        }

        case COMB:
        {
            needBuffer (combLen);
            const double g = res * (T->dist ? 0.97 : 0.985) * T->sign;
            c[0] = clamp (sr / fc, 2, bufLen - 4);
            c[1] = g;
            c[4] = T->dist ? 0.7 : 1 - vr * 0.92;
            c[5] = std::pow (1 - std::abs (g), T->feedForward ? 0.5 : 0.6);
            const double f2 = 60 * std::pow (300.0, vr);
            if (T->loopFilter) svfK (jmin (ny, f2), T->loopFilter == 1 ? 1.2 : 0.8, 8);
            if (T->post)       svfK (jmin (ny, f2), T->post == 2 ? 0.7 : 1.1, 12);
            break;
        }

        case COMBS:
            needBuffer (bigLen);
            c[0] = clamp (sr / fc, 2, 8192 / 2.05);
            c[1] = res * 0.97; c[4] = 1 - vr * 0.9; c[5] = std::pow (1 - res * 0.97, 0.6);
            break;

        case COMB2:
        {
            needBuffer (bigLen);
            const double H = 16380;
            c[0] = clamp (sr / fc, 2, H);
            c[5] = clamp (c[0] * std::pow (2.0, (vr - 0.5) * 4), 2, H);
            c[1] = res * 0.96; c[4] = 1 - 0.25 * vr; c[6] = std::pow (1 - res * 0.96, 0.6);
            break;
        }

        case PH:
        {
            const int N = T->stages;

            if (vr != phv)
            {
                phv = vr;
                for (int i = 0; i < N; ++i) phr[i] = std::pow (2.0, ((double) i / (N - 1) - 0.5) * 4 * vr);
            }

            const double pk = PI / sr;

            for (int i = 0; i < N; ++i)
            {
                const double f = fc * phr[i], t = std::tan (pk * (f < ny ? f : ny));
                c[i] = (t - 1) / (t + 1);
            }

            c[60] = res * 0.95 * T->sign;
            if (T->post) svfK (jmin (ny, T->post == 1 ? fc * 2 : fc * 0.5), 1.4, 56);
            break;
        }

        case APF:
        {
            needBuffer (bigLen);
            const double D = clamp (sr / fc, 4, 4000);
            c[0] = D; c[1] = 0.3 + res * 0.6; c[2] = 2 + jsRound (vr * 6);
            for (int j = 0; j < 8; ++j) c[8 + j] = jmax (2, jmin (4094, jsRound (D * std::pow (0.74, j))));
            break;
        }

        case DIF:
            svfK (fc, 2 - 1.9 * res, 0);
            c[4] = 1 + jsRound (vr * 15);
            break;

        case REV:
        {
            static constexpr double R[] = { 1, 1.31, 1.71, 2.13 };
            const double D = clamp ((4 * sr) / fc, 8, 3900);
            for (int i = 0; i < 4; ++i) c[i] = jsRound (D * R[i]);
            c[4] = 0.35 + res * 0.62; c[5] = 1 - vr * 0.9;
            break;
        }

        case RING:
            c[0] = fc / sr; c[1] = jmin (0.49, (fc * (1 + vr * 3)) / sr);
            c[2] = 1 - std::exp ((-TAU * jmin (ny, 20000 * std::pow (0.02, res))) / sr);
            c[3] = 1 + vr * 10; c[4] = ftanh (c[3]);
            break;

        case SH:
            c[0] = fc / sr;
            svfK (jmin (ny, fc * (0.5 + (1 - vr) * 6)), 2 - 1.9 * res, 4);
            break;

        case FORM:
        {
            const auto& set = formants[T->set];
            double pos, sh;
            if (T->alt) { pos = vr * 4; sh = std::pow (2.0, (cn - 0.5) * 2.5); }
            else        { pos = clamp (cn, 0, 1) * 4; sh = std::pow (2.0, (vr - 0.5) * 1.5); }

            const int i0 = imin (3, (int) std::floor (pos));
            const double fr = pos - i0, kq = 1 / (4 + res * 22);
            for (int f = 0; f < 3; ++f)
                svfK (jmin (ny, (set[i0][f] + (set[i0 + 1][f] - set[i0][f]) * fr) * sh), kq * (f ? 1.3 : 1), f * 4);
            break;
        }

        case BREJ:
        {
            const double w = std::pow (2.0, 0.2 + vr * 3), k = 1.9 - 1.4 * res;
            svfK (fc / std::sqrt (w), k, 0);
            svfK (jmin (ny, fc * std::sqrt (w)), k, 4);
            break;
        }

        case SCR:
            svfK (fc, 2 - 1.97 * res, 0);
            c[4] = vr * 1.25; c[5] = 1 + drv * 6;
            break;

        case WSP:
            svfK (fc, 2 - 1.97 * res, 0);
            break;

        case DJ:
        {
            const bool lp = cn < 0.5;
            const double f = 20 * std::pow (1000.0, (lp ? cn : cn - 0.5) * 2);
            svfK (jmin (ny, f), 1.414 - res * 1.1, 0);
            c[4] = lp ? 0 : 1; c[5] = std::abs (cn - 0.5) < 0.004 ? 1 : 0;
            break;
        }

        case DPK:
        {
            const double k = 2 - 1.9 * res;
            svfK (fc, k, 0);
            svfK (jmin (ny, fc * std::pow (2.0, vr * 4)), k, 4);
            c[8] = 0.5 + res * 6;
            break;
        }

        default: break;
    }
}

//==============================================================================
void FilterCore::run (float* x, int i0, int i1)
{
    if (i1 <= i0)
        return;

    switch (T->alg)
    {
        case SVF:
        {
            const double A1 = c[0], A2 = c[1], A3 = c[2], X1 = c[4], V1 = c[5], W1 = c[6];
            const double B1 = c[8], B2 = c[9], B3 = c[10], X2 = c[12], V2 = c[13], W2 = c[14];
            const double op = T->onePole ? c[16] : 0, mk = 1 + fat, ft = fat;
            const bool two = T->order == 2, hp1 = T->mode == 2;
            double a = s[0], b = s[1], a2 = s[2], b2 = s[3], o1 = s[4];

            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i];
                double v3 = xx - b, v1 = A1 * a + A2 * v3, v2 = b + A2 * a + A3 * v3;
                a = 2 * v1 - a; b = 2 * v2 - b;
                if (ft > 0) a = a / (1 + ft * (a < 0 ? -a : a));
                double y = X1 * xx + V1 * v1 + W1 * v2;

                if (two)
                {
                    v3 = y - b2; v1 = B1 * a2 + B2 * v3; v2 = b2 + B2 * a2 + B3 * v3;
                    a2 = 2 * v1 - a2; b2 = 2 * v2 - b2;
                    if (ft > 0) a2 = a2 / (1 + ft * (a2 < 0 ? -a2 : a2));
                    y = X2 * y + V2 * v1 + W2 * v2;
                }

                if (op != 0) { o1 += op * (y - o1); y = hp1 ? y - o1 : o1; }
                x[i] = (float) (y * mk);
            }

            s[0] = a; s[1] = b; s[2] = a2; s[3] = b2; s[4] = o1;
            break;
        }

        case OP:
        {
            const double G = c[0], wl = c[1], wh = c[2], gF = 1 + fat * 2, nF = 1 / std::sqrt (gF);
            const bool sat = fat > 0;
            double z = s[0];

            for (int i = i0; i < i1; ++i)
            {
                const double xx = sat ? ftanh (x[i] * gF) * nF : (double) x[i], v = (xx - z) * G, lp = v + z;
                z = lp + v;
                x[i] = (float) (wl * lp + wh * (xx - lp));
            }

            s[0] = z;
            break;
        }

        case LAD:
        {
            const int v = T->variant;
            const double G = c[0], G2 = c[2], k = c[1], H = c[3], e0 = c[8], e1 = c[9], e2 = c[10], e3 = c[11], e4 = c[12], comp = c[13], fs = c[14], pre = c[15];
            const double g1 = 1 - G, g2 = 1 - G2, G4 = G * G * G2 * G2, cA = G * G2 * G2 * g1, cB = G2 * G2 * g1, cC = G2 * g2, den = 1 / (1 + k * G4), ifs = 1 / fs;
            double s1 = s[0], s2 = s[1], s3 = s[2], s4 = s[3], hz = s[4];

            for (int i = i0; i < i1; ++i)
            {
                double fb = cA * s1 + cB * s2 + cC * s3 + g2 * s4;
                if (v == 3) { const double hv = (fb - hz) * H, hl = hv + hz; hz = hl + hv; fb -= hl; }
                double u = (x[i] * pre - k * fb) * den;
                u = v == 1 ? ftanh (u * 0.25) * 4 : ftanh (u * fs) * ifs;
                double w = (u - s1) * G, y1 = w + s1; s1 = y1 + w;
                if (v == 2 || v == 4) y1 = ftanh (y1);
                w = (y1 - s2) * G; double y2 = w + s2; s2 = y2 + w;
                if (v == 2) y2 = ftanh (y2);
                w = (y2 - s3) * G2; double y3 = w + s3; s3 = y3 + w;
                if (v == 2 || v == 4) y3 = ftanh (y3);
                w = (y3 - s4) * G2; const double y4 = w + s4; s4 = y4 + w;
                double y = (e0 * u + e1 * y1 + e2 * y2 + e3 * y3 + e4 * y4) * comp;
                if (v == 5) y = ftanh (y * 1.3) * 0.8;
                x[i] = (float) y;
            }

            s[0] = s1; s[1] = s2; s[2] = s3; s[3] = s4; s[4] = hz;
            break;
        }

        case FR:
        {
            double a = s[0], b = s[1], a2 = s[2], b2 = s[3];
            const double A1 = c[0], A2 = c[1], A3 = c[2], B1 = c[4], B2 = c[5], B3 = c[6], g = 1 + resN * 0.3;

            for (int i = i0; i < i1; ++i)
            {
                double v3 = x[i] - b, v1 = A1 * a + A2 * v3, v2 = b + A2 * a + A3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
                const double m = ftanh (v2 * 1.6) * 0.7;
                v3 = m - b2; v1 = B1 * a2 + B2 * v3; v2 = b2 + B2 * a2 + B3 * v3; a2 = 2 * v1 - a2; b2 = 2 * v2 - b2;
                x[i] = (float) (v2 * g);
            }

            s[0] = a; s[1] = b; s[2] = a2; s[3] = b2;
            break;
        }

        case EQ:
        {
            if (T->order == 1 && T->eqMode != 2)
            {
                const double G = c[0], A = c[1];
                const bool hs = T->eqMode == 3;
                double z = s[0];

                for (int i = i0; i < i1; ++i)
                {
                    const double xx = x[i], v = (xx - z) * G, lp = v + z;
                    z = lp + v;
                    x[i] = (float) (hs ? lp + (xx - lp) * A : xx - lp + lp * A);
                }

                s[0] = z;
            }
            else
            {
                const double b0 = c[2], b1 = c[3], b2 = c[4], a1 = c[5], a2 = c[6];
                double x1 = s[0], x2 = s[1], y1 = s[2], y2 = s[3];

                for (int i = i0; i < i1; ++i)
                {
                    const double xx = x[i], y = b0 * xx + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
                    x2 = x1; x1 = xx; y2 = y1; y1 = y; x[i] = (float) y;
                }

                s[0] = x1; s[1] = x2; s[2] = y1; s[3] = y2;
            }
            break;
        }

        case COMB:
        {
            float* const B = mem;
            const int N = bufLen, lf = T->loopFilter, post = T->post, dist = T->dist;
            const bool ff = T->feedForward != 0;
            const double D = c[0], g = c[1], damp = c[4], nrm = c[5], sg = T->sign;
            const double L1 = c[8], L2 = c[9], L3 = c[10], LK = c[11], P1 = c[12], P2 = c[13], P3 = c[14], PK = c[15];
            int w = bw;
            double z = s[0], a = s[1], b = s[2], pa = s[3], pb = s[4];
            dirty = true;

            for (int i = i0; i < i1; ++i)
            {
                const double rp = behind (w, D, N);
                const int ri = (int) rp;
                const double rf = rp - ri, r0 = B[ri], r = r0 + (B[ri + 1 < N ? ri + 1 : 0] - r0) * rf;
                double fb;

                if (lf) { const double v3 = r - b, v1 = L1 * a + L2 * v3, v2 = b + L2 * a + L3 * v3; a = 2 * v1 - a; b = 2 * v2 - b; fb = lf == 1 ? v2 : LK * v1; }
                else    { z += damp * (r - z); fb = z; }

                if (dist == 1) fb = ftanh (fb * 2.2) * 0.75;
                else if (dist == 2) fb = std::sin (fb * 2.6) * 0.7;

                const double xx = x[i], wv = xx + g * fb;
                B[w] = limit4 (wv);
                if (++w >= N) w = 0;
                double y = ff ? 0.5 * (xx + sg * r * nrm) : wv * nrm;

                if (post) { const double v3 = y - pb, v1 = P1 * pa + P2 * v3, v2 = pb + P2 * pa + P3 * v3; pa = 2 * v1 - pa; pb = 2 * v2 - pb; y = post == 1 ? v2 : PK * v1 * 1.5; }
                x[i] = (float) y;
            }

            bw = w; s[0] = z; s[1] = a; s[2] = b; s[3] = pa; s[4] = pb;
            break;
        }

        case COMBS:
        {
            constexpr int Q = 8192;
            static constexpr double ratio[] = { 1, 1.26, 1.5, 2.01 };
            const double D = c[0], g = c[1], damp = c[4], nrm = c[5] * 0.5, dry = 1 - resN * 0.5;
            int w = bw;
            dirty = true;

            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i];
                double y = 0;

                for (int j = 0; j < 4; ++j)
                {
                    float* const B = mem + j * Q;
                    const double rp = behind (w, D * ratio[j], Q);
                    const int ri = (int) rp;
                    const double rf = rp - ri, r0 = B[ri], r = r0 + (B[ri + 1 < Q ? ri + 1 : 0] - r0) * rf;
                    s[j] += damp * (r - s[j]);
                    const double fb = g * s[j];
                    B[w] = limit4 (xx + fb);
                    y += fb;
                }

                if (++w >= Q) w = 0;
                x[i] = (float) (xx * dry + y * nrm);
            }

            bw = w;
            break;
        }

        case COMB2:
        {
            constexpr int H = 16384;
            float* const B = mem;
            const double D1 = c[0], D2 = c[5], g = c[1], damp = c[4], nrm = c[6];
            int w = bw;
            double z1 = s[0], z2 = s[1];
            dirty = true;

            for (int i = i0; i < i1; ++i)
            {
                double rp = behind (w, D1, H);
                int ri = (int) rp; double rf = rp - ri;
                const double r1 = B[ri] + ((double) B[ri + 1 < H ? ri + 1 : 0] - B[ri]) * rf;
                z1 += damp * (r1 - z1); const double y1 = x[i] + g * z1; B[w] = limit4 (y1);
                rp = behind (w, D2, H);
                ri = (int) rp; rf = rp - ri;
                const double r2 = B[H + ri] + ((double) B[H + (ri + 1 < H ? ri + 1 : 0)] - B[H + ri]) * rf;
                z2 += damp * (r2 - z2); const double y2 = y1 * nrm + g * z2; B[H + w] = limit4 (y2);
                if (++w >= H) w = 0;
                x[i] = (float) (y2 * nrm);
            }

            bw = w; s[0] = z1; s[1] = z2;
            break;
        }

        case PH:
        {
            const int N = T->stages, post = T->post;
            const double fb = c[60], sg = T->sign, P1 = c[56], P2 = c[57], P3 = c[58], PK = c[59];
            double last = s[0], a = s[1], b = s[2];

            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i];
                double u = xx + fb * last;
                for (int j = 0; j < N; ++j) { const double cj = c[j], y = cj * u + ap[j]; ap[j] = u - cj * y; u = y; }
                last = u;
                double y = 0.5 * (xx + sg * u);
                if (post) { const double v3 = y - b, v1 = P1 * a + P2 * v3, v2 = b + P2 * a + P3 * v3; a = 2 * v1 - a; b = 2 * v2 - b; y = post == 1 ? v2 : y - PK * v1 - v2; }
                x[i] = (float) y;
            }

            s[0] = last; s[1] = a; s[2] = b;
            break;
        }

        case APF:
        {
            constexpr int Q = 4096;
            const double g = c[1];
            const int n = (int) c[2];
            int d[8];
            for (int j = 0; j < 8; ++j) d[j] = (int) c[8 + j];
            int w = bw;
            dirty = true;

            for (int i = i0; i < i1; ++i)
            {
                double u = x[i];

                for (int j = 0; j < n; ++j)
                {
                    float* const B = mem + j * Q;
                    int rp = w - d[j]; if (rp < 0) rp += Q;
                    const double dl = B[rp], v = u + g * dl;
                    B[w] = limit4 (v); u = dl - g * v;
                }

                if (++w >= Q) w = 0;
                x[i] = (float) u;
            }

            bw = w;
            break;
        }

        case DIF:
        {
            const int n = (int) c[4];
            const double A1 = c[0], A2 = c[1], A3 = c[2], K2 = c[3] * 2;

            for (int i = i0; i < i1; ++i)
            {
                double u = x[i];

                for (int j = 0; j < n; ++j)
                {
                    const double p0 = ap[j * 2], p1 = ap[j * 2 + 1], v3 = u - p1, v1 = A1 * p0 + A2 * v3, v2 = p1 + A2 * p0 + A3 * v3;
                    ap[j * 2] = 2 * v1 - p0; ap[j * 2 + 1] = 2 * v2 - p1; u -= K2 * v1;
                }

                x[i] = (float) u;
            }
            break;
        }

        case REV:
        {
            constexpr int M = reverbLine - 1;
            float *const R0 = mem, *const R1 = mem + reverbLine, *const R2 = mem + 2 * reverbLine, *const R3 = mem + 3 * reverbLine;
            const double g = c[4], dp = c[5];
            const int d0 = (int) c[0], d1 = (int) c[1], d2 = (int) c[2], d3 = (int) c[3];
            int w = rw;
            dirty = true;

            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i] * 0.5, r0 = R0[(w - d0) & M], r1 = R1[(w - d1) & M], r2 = R2[(w - d2) & M], r3 = R3[(w - d3) & M];
                s[0] += dp * (r0 - s[0]); s[1] += dp * (r1 - s[1]); s[2] += dp * (r2 - s[2]); s[3] += dp * (r3 - s[3]);
                const double h = (s[0] + s[1] + s[2] + s[3]) * 0.5;
                R0[w] = limit4 (xx + g * (s[0] - h));
                R1[w] = limit4 (xx + g * (s[1] - h));
                R2[w] = limit4 (xx + g * (s[2] - h));
                R3[w] = limit4 (xx + g * (s[3] - h));
                w = (w + 1) & M;
                x[i] = (float) ((r0 + r1 + r2 + r3) * 0.45);
            }

            rw = w;
            break;
        }

        case RING:
        {
            const bool two = T->rings == 2;
            const double sh = c[3], ns = c[4], lc = c[2], i1c = c[0], i2c = c[1];
            double p = ph, p2 = ph2, z = s[0];

            for (int i = i0; i < i1; ++i)
            {
                double m = fsin (p);
                if (! two) { if (sh > 1.01) m = ftanh (m * sh) / ns; }
                else m *= fsin (p2);
                p += i1c; if (p >= 1) p -= 1;
                p2 += i2c; if (p2 >= 1) p2 -= 1;
                z += lc * (x[i] * m - z);
                x[i] = (float) z;
            }

            ph = p; ph2 = p2; s[0] = z;
            break;
        }

        case SH:
        {
            const double inc = c[0], A1 = c[4], A2 = c[5], A3 = c[6];
            const bool dif = T->residue == 1;
            double p = ph, hd = hold, a = s[0], b = s[1];

            for (int i = i0; i < i1; ++i)
            {
                p += inc; if (p >= 1) { p -= std::floor (p); hd = x[i]; }
                const double v3 = hd - b, v1 = A1 * a + A2 * v3, v2 = b + A2 * a + A3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
                x[i] = (float) (dif ? x[i] - v2 : v2);
            }

            ph = p; hold = hd; s[0] = a; s[1] = b;
            break;
        }

        case FORM:
        {
            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i];
                double y = 0;

                for (int f = 0; f < 3; ++f)
                {
                    const double* const k = c + f * 4;
                    double* const q = s + f * 2;
                    const double z0 = q[0], z1 = q[1], v3 = xx - z1, v1 = k[0] * z0 + k[1] * v3, v2 = z1 + k[1] * z0 + k[2] * v3;
                    q[0] = 2 * v1 - z0; q[1] = 2 * v2 - z1; y += k[3] * v1 * formantAmp[f];
                }

                x[i] = (float) (y * 2.2);
            }
            break;
        }

        case BREJ:
        {
            double a = s[0], b = s[1], a2 = s[2], b2 = s[3];
            const double A1 = c[0], A2 = c[1], A3 = c[2], B1 = c[4], B2 = c[5], B3 = c[6], K2 = c[7];

            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i];
                double v3 = xx - b, v1 = A1 * a + A2 * v3, v2 = b + A2 * a + A3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
                const double lp = v2;
                v3 = xx - b2; v1 = B1 * a2 + B2 * v3; v2 = b2 + B2 * a2 + B3 * v3; a2 = 2 * v1 - a2; b2 = 2 * v2 - b2;
                x[i] = (float) (lp + (xx - K2 * v1 - v2));
            }

            s[0] = a; s[1] = b; s[2] = a2; s[3] = b2;
            break;
        }

        case SCR:
        {
            double a = s[0], b = s[1], yp = s[2];
            const double A1 = c[0], A2 = c[1], A3 = c[2], K = c[3], fb = c[4], dg = c[5];
            const bool bp = T->mode == 1;

            for (int i = i0; i < i1; ++i)
            {
                const double u = ftanh ((x[i] + fb * yp) * dg);
                const double v3 = u - b, v1 = A1 * a + A2 * v3, v2 = b + A2 * a + A3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
                double y = bp ? K * v1 * 1.5 : v2;
                y = y > 2 ? 2 : y < -2 ? -2 : y;
                yp = y;
                x[i] = (float) (y * 0.7);
            }

            s[0] = a; s[1] = b; s[2] = yp;
            break;
        }

        case WSP:
        {
            double a = s[0], b = s[1];
            const double A1 = c[0], A2 = c[1], A3 = c[2], K = c[3], m = varN;

            for (int i = i0; i < i1; ++i)
            {
                const double xx = ftanh (x[i] * 1.8);
                const double v3 = xx - b, v1 = A1 * a + A2 * v3, v2 = b + A2 * a + A3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
                a = a > 1.2 ? 1.2 + (a - 1.2) * 0.1 : a < -1.2 ? -1.2 + (a + 1.2) * 0.1 : a;
                const double hp = xx - K * v1 - v2, nt = xx - K * v1;
                x[i] = (float) ((m < 0.5 ? v2 + (nt - v2) * m * 2 : nt + (hp - nt) * (m - 0.5) * 2) * 0.8);
            }

            s[0] = a; s[1] = b;
            break;
        }

        case DJ:
        {
            if (c[5] != 0) break;

            double a = s[0], b = s[1], a2 = s[2], b2 = s[3];
            const double A1 = c[0], A2 = c[1], A3 = c[2], K = c[3], m = varN;
            const bool hp = c[4] != 0;

            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i];
                double v3 = xx - b, v1 = A1 * a + A2 * v3, v2 = b + A2 * a + A3 * v3; a = 2 * v1 - a; b = 2 * v2 - b;
                const double y1 = hp ? xx - K * v1 - v2 : v2;
                v3 = y1 - b2; v1 = A1 * a2 + A2 * v3; v2 = b2 + A2 * a2 + A3 * v3; a2 = 2 * v1 - a2; b2 = 2 * v2 - b2;
                const double y2 = hp ? y1 - K * v1 - v2 : v2;
                x[i] = (float) (y1 + (y2 - y1) * m);
            }

            s[0] = a; s[1] = b; s[2] = a2; s[3] = b2;
            break;
        }

        case DPK:
        {
            double a = s[0], b = s[1], a2 = s[2], b2 = s[3];
            const double G = c[8], K1 = c[3], K2 = c[7];
            const bool nt = T->notch != 0;

            for (int i = i0; i < i1; ++i)
            {
                const double xx = x[i];
                double v3 = xx - b, v1 = c[0] * a + c[1] * v3, v2 = b + c[1] * a + c[2] * v3; a = 2 * v1 - a; b = 2 * v2 - b;

                if (nt)
                {
                    const double y1 = xx - K1 * v1;
                    v3 = y1 - b2; v1 = c[4] * a2 + c[5] * v3; v2 = b2 + c[5] * a2 + c[6] * v3; a2 = 2 * v1 - a2; b2 = 2 * v2 - b2;
                    x[i] = (float) (y1 - K2 * v1);
                }
                else
                {
                    const double p1 = K1 * v1;
                    v3 = xx - b2; v1 = c[4] * a2 + c[5] * v3; v2 = b2 + c[5] * a2 + c[6] * v3; a2 = 2 * v1 - a2; b2 = 2 * v2 - b2;
                    x[i] = (float) (xx + G * 0.5 * (p1 + K2 * v1));
                }
            }

            s[0] = a; s[1] = b; s[2] = a2; s[3] = b2;
            break;
        }

        default: break;
    }

    // Red de seguridad: nunca deja pasar un desbocamiento
    const double yl = x[i1 - 1];

    if (! (yl > -1e4 && yl < 1e4) || ! (s[0] > -1e6 && s[0] < 1e6) || ! (s[1] > -1e6 && s[1] < 1e6) || ! (s[3] > -1e6 && s[3] < 1e6))
    {
        reset();
        for (int i = i0; i < i1; ++i) x[i] = 0;
    }
}

//==============================================================================
void StereoFilter::run (float* bL, float* bR, int i0, int i1, double drv, double mix, double lvl, bool mono)
{
    const double pan = aPan;
    const bool dry = mix < 0.999, split = pan > 0.001 || pan < -0.001;

    if (split) mono = false;

    if (dry)
        for (int i = i0; i < i1; ++i) { dL[i] = bL[i]; dR[i] = bR[i]; }

    if (drv > 0.001)
    {
        const double dg = 1 + drv * drv * 24, dn = 1 / (1 + drv * 1.5);

        for (int i = i0; i < i1; ++i)
        {
            bL[i] = (float) (ftanh (bL[i] * dg) * dn);
            if (! mono) bR[i] = (float) (ftanh (bR[i] * dg) * dn);
        }
    }

    if (mono)
    {
        L.set (aType, aFc, aRes, aVar, aPos, aDrive);
        L.run (bL, i0, i1);
        for (int i = i0; i < i1; ++i) bR[i] = bL[i];
        wasMono = true;
    }
    else
    {
        if (wasMono) { R.copyFrom (L); wasMono = false; }

        if (split)
        {
            const double sp = std::pow (2.0, pan * 1.5), dc = pan * 0.15, cn = aPos;
            L.set (aType, aFc / sp, aRes, aVar, cn - dc < 0 ? 0 : cn - dc, aDrive);
            R.set (aType, aFc * sp, aRes, aVar, cn + dc > 1 ? 1 : cn + dc, aDrive);
        }
        else
        {
            L.set (aType, aFc, aRes, aVar, aPos, aDrive);
            R.set (aType, aFc, aRes, aVar, aPos, aDrive);
        }

        L.run (bL, i0, i1);
        R.run (bR, i0, i1);
    }

    if (dry || lvl != 1)
    {
        const double w = lvl * mix, d = dry ? 1 - mix : 0;
        for (int i = i0; i < i1; ++i) { bL[i] = (float) (dL[i] * d + bL[i] * w); bR[i] = (float) (dR[i] * d + bR[i] * w); }
    }
}
}
