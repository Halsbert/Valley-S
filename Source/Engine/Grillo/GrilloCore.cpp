#include "GrilloCore.h"

namespace valley::grillo
{
//==============================================================================
double pNorm (const Param& p, double v)
{
    if (std::isnan (v))
        v = p.def;

    if (p.curve == Curve::exp)
        return clamp ((std::log (jmax (v, p.min)) - p.lmin) / p.lr, 0, 1);

    return p.max == p.min ? 0 : clamp ((v - p.min) / (p.max - p.min), 0, 1);
}

double pDen (const Param& p, double n)
{
    n = n < 0 ? 0 : n > 1 ? 1 : n;

    if (p.curve == Curve::exp)
        return std::exp (p.lmin + n * p.lr);

    const double v = p.min + n * (p.max - p.min);
    return p.curve == Curve::lin ? v : jsRound (v);
}

int ParamList::indexOf (std::string_view id) const
{
    for (int i = 0; i < n; ++i)
        if (id == p[i].id)
            return i;

    return -1;
}

//==============================================================================
WaveTables::WaveTables()
{
    for (int i = 0; i <= SIN_N; ++i)
        sine[i] = (float) std::sin ((TAU * i) / SIN_N);

    for (int i = 0; i <= HN + 1; ++i)
        hann[i] = i > HN ? 0.0f : (float) (0.5 - 0.5 * std::cos ((TAU * i) / HN));

    for (int l = 0; l < WT_LV; ++l)
        for (int i = 0; i < WT_S; ++i)
            defaultWave[l * WT_S + i] = (float) std::sin ((TAU * i) / WT_S);

    for (int k = 0; k < 32; ++k)
        defaultPartials[k] = (float) (1.0 / (k + 1));
}

const WaveTables tables;

int mipLevel (double f, double sr)
{
    const double h = (0.45 * sr) / jmax (1, f);
    return h >= 512 ? 0 : (int) clamp (std::ceil (std::log2 (512 / h)), 0, WT_LV - 1);
}

//==============================================================================
static double curveShape (double f, double c)
{
    if (c > 0) return std::pow (f, 1 + c * 4);
    if (c < 0) return 1 - std::pow (1 - f, 1 - c * 4);
    return f;
}

static double segmentValue (const Point& a, const Point& b, double x)
{
    if (a.c >= 2)
        return a.y;

    const double sp = b.x - a.x;
    double f = sp > 1e-9 ? (x - a.x) / sp : 1;
    f = f < 0 ? 0 : f > 1 ? 1 : f;
    return a.y + (b.y - a.y) * curveShape (f, a.c);
}

double pointsValue (const Point* pts, int n, double x)
{
    if (n == 0) return 0;
    if (n == 1) return pts[0].y;

    int j = 0;
    while (j < n - 2 && pts[j + 1].x <= x) ++j;
    return segmentValue (pts[j], pts[j + 1], x);
}

void shapeTable (const Point* pts, int n, float* t)
{
    if (n < 2)
    {
        for (int i = 0; i <= SHP_N; ++i)
            t[i] = n == 1 ? (float) pts[0].y : 0.0f;

        return;
    }

    int j = 0;

    for (int i = 0; i <= SHP_N; ++i)
    {
        const double x = (double) i / SHP_N;
        while (j < n - 2 && pts[j + 1].x <= x) ++j;
        t[i] = (float) segmentValue (pts[j], pts[j + 1], x);
    }
}

double laneValue (const Point* pts, int n, double len, double x)
{
    if (n == 0) return -1;
    if (n == 1) return pts[0].y;

    x = std::fmod (std::fmod (x, len) + len, len);
    int i = n - 1;

    for (int j = 0; j < n; ++j)
        if (pts[j].x > x) { i = j - 1; break; }

    const Point *a, *b;
    double ta, tb;

    if (i < 0)            { a = &pts[n - 1]; b = &pts[0]; ta = a->x - len; tb = b->x; }
    else if (i == n - 1)  { a = &pts[n - 1]; b = &pts[0]; ta = a->x; tb = b->x + len; }
    else                  { a = &pts[i]; b = &pts[i + 1]; ta = a->x; tb = b->x; }

    if (a->c >= 2)
        return a->y;

    const double f = tb > ta ? (x - ta) / (tb - ta) : 0;
    return a->y + (b->y - a->y) * curveShape (f, a->c);
}

bool conditionOk (int c, int64_t cyc)
{
    switch (c)
    {
        case 1:  return cyc % 2 == 0;
        case 2:  return cyc % 2 == 1;
        case 3:  return cyc % 3 == 0;
        case 4:  return cyc % 3 == 1;
        case 5:  return cyc % 3 == 2;
        case 6:  return cyc % 4 == 0;
        case 7:  return cyc % 4 == 1;
        case 8:  return cyc % 4 == 2;
        case 9:  return cyc % 4 == 3;
        case 10: return cyc == 0;
        case 11: return cyc > 0;
        default: return true;
    }
}
}
