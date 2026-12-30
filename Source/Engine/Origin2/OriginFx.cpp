#include "OriginFx.h"
#include "../Effects/FastMath.h"

namespace valley::origin2
{
namespace fast = valley::fx::fast;

namespace
{
    constexpr float pi = 3.14159265f, butter = 1.41421356f;
    float clamp (float x, float a, float b)     { return x < a ? a : (x > b ? b : x); }
    float smooth (float x)                      { return x * x * (3.0f - 2.0f * x); }
    /** Lo que da vueltas no puede crecer sin fin: hasta `top` pasa tal cual, y de ahí al doble se dobla. */
    float held (float x, float top)             { const float a = std::abs (x) / top; return a <= 1.0f ? x : (x < 0 ? -top : top) * (2.0f - 1.0f / a); }
    int choice (float v)                        { return (int) (v + 0.5f); }
    float dbToGain (float db)                   { return db <= -59.95f ? 0.0f : fast::dbToGain (db); }

    /** Los mandos que no se eligen de uno en uno van a su sitio en unos 8 ms: también lo que les suma la matriz al cambiar de nota. */
    bool steps (int p)
    {
        return p == drvType || p == dlyMode || p == dlySync || p == dlyBeats || p == phaStages || p == fxTails || (p >= fxSlot && p < fxParallel)
               || std::find (std::begin (fxOnParam), std::end (fxOnParam), p) != std::end (fxOnParam);
    }

    /** Lo que miden las líneas de la reverb y sus difusores, en ms con Size al 50 %. Ninguna es múltiplo de otra. */
    constexpr float lineMs[] = { 29.71f, 34.13f, 38.37f, 43.09f, 47.63f, 53.87f, 59.29f, 66.41f };
    constexpr float diffuseMs[2][4] = { { 4.77f, 3.59f, 12.73f, 9.31f }, { 5.03f, 3.37f, 13.11f, 8.89f } };
    constexpr float foldReach = 3.0f, bendReach = 12.0f;        // cuánto puede moverse la curva de Drive de una muestra a la siguiente
    constexpr float wander = 0.22f;             // ms que se mueven las líneas: quita el eco metálico
}

//==============================================================================
void Buffer::fit (int n)
{
    int wanted = 16;
    while (wanted < n) wanted *= 2;
    if (wanted == size) return;
    std::free (data);
    data = static_cast<float*> (std::calloc ((size_t) wanted, sizeof (float)));
    size = data != nullptr ? wanted : 0;
}

float Line::read (float back) const
{
    const int whole = (int) back;
    const float t = back - (float) whole, a = tap (whole - 1), b = tap (whole), c = tap (whole + 1), d = tap (whole + 2);
    return b + 0.5f * t * ((c - a) + t * ((2.0f * a - 5.0f * b + 4.0f * c - d) + t * (3.0f * (b - c) + d - a)));
}

void GuestList::fit()
{
    for (size_t i = 0; i < guests.size(); ++i) if (latency[i] > 0) for (auto& l : dry[i]) l.memory.fit (latency[i] + 1);
    if (const int n = late(); n > 0) for (auto& way : lane) for (auto& l : way) l.memory.fit (n + 1);
}

float Rack::low2 (Pole2& s, int c, float x, float g, float k)
{
    const float a = 1.0f / (1.0f + g * (g + k)), v = x - s.low[c], b = a * (s.band[c] + g * v), l = s.low[c] + g * b;
    s.band[c] = 2.0f * b - s.band[c];
    s.low[c] = 2.0f * l - s.low[c];
    return l;
}

float Rack::high2 (Pole2& s, int c, float x, float g, float k)
{
    const float a = 1.0f / (1.0f + g * (g + k)), v = x - s.low[c], b = a * (s.band[c] + g * v), l = s.low[c] + g * b;
    s.band[c] = 2.0f * b - s.band[c];
    s.low[c] = 2.0f * l - s.low[c];
    return x - k * b - l;
}

float Rack::corner (float note) const           { return std::tan (pi * std::min (pitchToHz (note), 0.45f * (float) rate) / (float) rate); }

/** Para ir al cuádruple y volver: fase lineal y a −80 dB desde 25 y 28 kHz (con la tarjeta a 48). A la curva le llega lo de hasta 17 kHz: por encima, las imágenes de lo que entra se
    mezclarían con ello y saldrían notas que no son. Cada mitad retrasa 60 y 58 muestras de las altas; con las dos
    de la curva, 120: 30 justas. */
Rack::Taps::Taps()
{
    const auto bessel = [] (double x) { double sum = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); sum += t; } return sum; };
    const auto design = [&] (int n, double middle, auto&& put)
    {
        std::vector<double> h ((size_t) n);
        double sum = 0;
        for (int i = 0; i < n; ++i)
        {
            const double t = i - 0.5 * (n - 1), f = 2.0 * middle / 192.0, x = 3.141592653589793 * t, r = 2.0 * t / (n - 1);
            sum += h[(size_t) i] = (t == 0 ? f : std::sin (x * f) / x) * bessel (7.86 * std::sqrt (std::max (0.0, 1.0 - r * r)));
        }
        for (int i = 0; i < n; ++i) put (i, (float) (h[(size_t) i] / sum));
    };
    for (auto& phase : up) for (auto& x : phase) x = 0;
    for (auto& x : down) x = 0;
    // up: por fases, de la muestra más vieja a la más nueva
    design (upTaps, 21.0, [this] (int i, float v) { up[i % phases][perPhase - 1 - i / phases] = v * (float) phases; });
    design (downTaps, 24.0, [this] (int i, float v) { down[124 - i] = v; });
}

const Rack::Taps& Rack::taps()                  { static const Taps t; return t; }

//==============================================================================
void Rack::prepare (double sampleRate)
{
    rate = sampleRate;
    taps();
    for (auto& l : cho.line) l.memory.fit ((int) (0.05 * rate) + 8);
    for (auto& l : dly.line) l.memory.fit ((int) (longestDelay * rate) + 64);
    longestReverb = 0;
    for (int i = 0; i < numLines; ++i)
    {
        const int n = (int) (lineMs[i] * 2.05 * 0.001 * rate) + 64;
        rev.line[i].memory.fit (n);
        longestReverb = std::max (longestReverb, n);
    }
    for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) rev.diffuse[c][i].memory.fit ((int) (diffuseMs[c][i] * 1.6 * 0.001 * rate) + 8);
    for (auto& l : rev.wait) l.memory.fit ((int) (0.26 * rate) + 8);
    reset();
}

void Rack::clear (int kind)
{
    switch (kind)
    {
        case fxDrive:     { const auto t = drv.type; const auto clean = drv.cleanAt; float kept[2][latency]; std::copy_n (&drv.clean[0][0], 2 * latency, &kept[0][0]); drv = {}; drv.type = drv.before = t; drv.cleanAt = clean; std::copy_n (&kept[0][0], 2 * latency, &drv.clean[0][0]); break; }
        case fxEq:        for (auto& b : bands) for (int c = 0; c < 2; ++c) b.ic1[c] = b.ic2[c] = 0; break;
        case fxMultiband: mb = {}; break;
        case fxChorus:    for (auto& l : cho.line) l.empty(); cho.back[0] = cho.back[1] = 0; cho.keep.clear(); break;
        case fxPhaser:    for (auto& s : pha.stage) for (auto& x : s) x = 0; pha.back[0] = pha.back[1] = 0; pha.keep.clear(); break;
        case fxDelay:     for (auto& l : dly.line) l.empty(); dly.low.clear(); dly.high.clear(); dly.mono.clear(); dly.still = 1 << 30; dly.time = -1; break;
        case fxReverb:    for (auto& l : rev.line) l.empty(); for (auto& l : rev.wait) l.empty(); for (auto& d : rev.diffuse) for (auto& l : d) l.empty(); for (auto& x : rev.damp) x = 0; rev.low.clear(); rev.mono.clear(); rev.still = 1 << 30; rev.size = -1; break;
        default:
            if (auto* g = guestOf (kind))
            {
                auto& i = ins[(size_t) (kind - fxInsert)];
                if (i.cut || i.still < 1 << 30) g->restart();
                i = {};
            }
            break;
    }
}

void Rack::reset()
{
    for (int k = 0; k < numFx; ++k) { clear (k); sleeping[(size_t) k] = true; onState[(size_t) k] = 0; peakIn[k] = peakOut[k] = 0; on[(size_t) k].jump (0); feed[(size_t) k].jump (0); heard[(size_t) k].jump (0); }
    for (auto& d : drv.clean) for (auto& x : d) x = 0;
    for (auto& d : waiting) for (auto& x : d) x = 0;
    waitingAt = 0;
    cho.phase = pha.phase = rev.phase = 0;
    swap = 1;
    laneBState = 0;
    laneB.jump (0);
    enterBState = 0;
    enterB.jump (0);
    asleep = fresh = true;
    quiet = 1 << 30;
    if (guests != nullptr) { for (auto& way : guests->dry) for (auto& l : way) l.empty(); for (auto& way : guests->lane) for (auto& l : way) l.empty(); }
    hushState = 1;
    hush.jump (1);
    hushed = false;
    refill = 0;
}

/** El relevo de los de fuera. Los que siguen en su sitio, siguen como estaban. */
void Rack::changeGuests()
{
    if (guests != nullptr) for (int t = 0; t < numGuestKnobs; ++t) if (std::exchange (given[(size_t) t], 0.0f) != 0) guests->move (t, 0);
    for (int i = 0; i < numInserts; ++i)
    {
        const auto k = (size_t) (fxInsert + i);
        auto* next = wantedGuests != nullptr ? wantedGuests->guests[(size_t) i] : nullptr;
        if (next == guestOf ((int) k)) continue;
        sleeping[k] = true;
        onState[k] = peakIn[k] = peakOut[k] = 0;
        on[k].jump (0);
        feed[k].jump (0);
        heard[k].jump (0);
        ins[(size_t) i] = {};
    }
    guests = wantedGuests;
}

std::array<int, numFx> Rack::orderOf (const float* p)
{
    std::array<int, numFx> list {};
    unsigned used = 0;
    int n = 0;
    for (int s = 0; s < numFx; ++s)
        if (const int k = std::clamp (choice (p[fxSlot + s]), 0, numFx - 1); ((used >> k) & 1u) == 0) { used |= 1u << k; list[(size_t) n++] = k; }
    for (int k = 0; k < numFx; ++k) if (((used >> k) & 1u) == 0) list[(size_t) n++] = k;
    return list;
}

float Rack::matched (int type, float gain, float power)
{
    const float k = type == foldDrive ? 0.6f : type == hardDrive ? 0.9f : 1.2f;
    return std::sqrt (1.0f + k * gain * gain * power);
}

float Rack::bend (int type, float x, float gain)
{
    const float u = gain * x;
    switch (type)
    {
        case hardDrive:    return clamp (u, -1.0f, 1.0f) / gain;
        case foldDrive:    return std::sin (u) / gain;
        case tubeDrive:    { const float b = 0.35f, y = u + b; return (y / std::sqrt (1.0f + y * y) - b / std::sqrt (1.0f + b * b)) / gain; }
        default:           return u / std::sqrt (1.0f + u * u) / gain;
    }
}

float Rack::eqGain (const float* p, float hz, double sampleRate)
{
    const float w = std::tan (pi * std::min (hz, 0.49f * (float) sampleRate) / (float) sampleRate);
    float db = 0;
    const auto g = [&] (float note) { return std::tan (pi * std::min (pitchToHz (note), 0.45f * (float) sampleRate) / (float) sampleRate); };
    // |H| de un SVF: num / den, con s = j·w/g
    const auto add = [&] (float g0, float k, float m0, float m1, float m2)
    {
        const float x = w / g0, re = 1.0f - x * x, im = k * x, nr = m0 * re + m2, ni = m0 * im + m1 * x;
        db += 10.0f * std::log10 ((nr * nr + ni * ni + 1.0e-12f) / (re * re + im * im + 1.0e-12f));
    };
    if (p[eqCut] > lowestCutoff + 0.01f) add (g (p[eqCut]), butter, 1, -butter, -1);
    const auto low = std::pow (10.0f, p[eqLowGain] / 40.0f), high = std::pow (10.0f, p[eqHighGain] / 40.0f);
    add (g (p[eqLowHz]) / std::sqrt (low), butter, 1, butter * (low - 1), low * low - 1);
    for (auto [f, a, q] : { std::array { eqOneHz, eqOneGain, eqOneQ }, { eqTwoHz, eqTwoGain, eqTwoQ } })
    {
        const float A = std::pow (10.0f, p[a] / 40.0f), k = 1.0f / (p[q] * A);
        add (g (p[f]), k, 1, k * (A * A - 1), 0);
    }
    add (g (p[eqHighHz]) * std::sqrt (high), butter, high * high, butter * (1 - high) * high, 1 - high * high);
    return db;
}

//==============================================================================
void Rack::aim (const float* p, double bpm, bool jump)
{
    jump = jump || fresh;
    fresh = false;
    const float seconds = (float) grid / (float) rate, near = 1.0f - std::exp (-seconds / 0.008f), slew = seconds / 0.014f;
    for (int i = 0; i < numFxParams; ++i) now[(size_t) i] = jump || steps (i) || std::abs (p[i] - now[(size_t) i]) < 1.0e-5f ? p[i] : now[(size_t) i] + near * (p[i] - now[(size_t) i]);
    bool first = jump;                          // lo de un efecto que acaba de encenderse entra ya en su sitio: antes no había nada
    const auto go = [&first] (Ramp2& r, float to) { if (first) r.jump (to); else r.aim (to); };
    const auto step = [slew, jump] (float& x, bool up) { x = jump ? (up ? 1.0f : 0.0f) : clamp (x + (up ? slew : -slew), 0.0f, 1.0f); return smooth (x); };
    const float* v = now.data();

    // ── Sitios y caminos. Para cambiar algo de sitio, todo se aparta 14 ms (suena lo que entra), se cambia y vuelve
    wantedOrder = orderOf (v);
    for (int k = 0; k < numFx; ++k) wantedLanes[(size_t) k] = choice (v[fxLane + k]) == 1 ? 1 : 0;
    const auto inPlace = [this] { return wantedGuests == guests && wantedOrder == order && wantedLanes == lanes; };
    const auto delays = [] (const GuestList* g) { return g != nullptr && g->late() > 0; };
    const bool late = delays (guests) || delays (wantedGuests);
    if (! inPlace() && (jump || asleep || (swap <= 0 && (! late || hushState <= 0))))
    {
        const bool other = wantedLanes[fxDrive] != lanes[fxDrive];
        order = wantedOrder;
        lanes = wantedLanes;
        // Con todo apartado, las dos esperas llevan lo mismo: lo que entra
        if (other && ! jump) for (int c = 0; c < 2; ++c) for (int i = 0; i < latency; ++i) std::swap (waiting[c][(waitingAt + i) % latency], drv.clean[c][(drv.cleanAt + i) % latency]);
        if (wantedGuests != guests) changeGuests();
        if (delays (guests))
        {
            for (auto& way : guests->dry) for (auto& l : way) l.empty();
            for (auto& way : guests->lane) for (auto& l : way) l.empty();
            refill = jump || asleep ? 0 : guests->late() + latency + grid;
        }
    }
    const float apart = step (swap, inPlace());
    // Hasta que las esperas vuelven a llevar sonido, callado
    if (late || hushed)
    {
        go (hush, step (hushState, ! late || (inPlace() && refill <= 0)));
        hushed = hushState < 1 || hush.start != 1 || hush.step != 0;
        refill = std::max (0, refill - grid);
    }
    if (guests != nullptr)
        for (int t = 0; t < numGuestKnobs; ++t)
            if (const float x = pushed[(size_t) t]; x != 0 || given[(size_t) t] != 0) { guests->move (t, x); given[(size_t) t] = x; }
    const float tailsNow = step (tailsState, v[fxTails] > 0.5f);
    bool anyB = false, ringing = false;
    for (int k = 0; k < numFx; ++k)
    {
        const bool wanted = v[fxOnParam[k]] > 0.5f && (k < fxInsert || guestOf (k) != nullptr);
        anyB = anyB || (wanted && lanes[(size_t) k] == 1);
        ringing = ringing || (hasTail (k) && ! sleeping[(size_t) k] && lanes[(size_t) k] == 1);
        woke[(size_t) k] = jump || (wanted && sleeping[(size_t) k]);
        if (wanted && sleeping[(size_t) k]) { clear (k); sleeping[(size_t) k] = false; }
        const float own = step (onState[(size_t) k], wanted);
        go (on[(size_t) k], own * apart);
        go (feed[(size_t) k], own);
        go (heard[(size_t) k], apart * (own + (1.0f - own) * tailsNow));
    }
    // Al apagar lo último del carril B deja de entrar sonido, y lo que ya estaba dando vueltas acaba de salir
    go (enterB, step (enterBState, anyB));
    go (laneB, step (laneBState, anyB || ringing) * apart * dbToGain (v[fxParallel]));
    go (tails, tailsNow);
    go (keepG, corner (v[fxMono]));

    const auto awake = [this, &first] (int k) { first = woke[(size_t) k]; return ! sleeping[(size_t) k]; };
    const auto bpmNow = (float) std::max (20.0, bpm);
    if (awake (fxDrive))
    {
        if (const int t = choice (v[drvType]); t != drv.type && (drv.fade >= 1 || first)) { drv.before = drv.type; drv.type = t; drv.fade = first ? 1.0f : 0.0f; std::copy_n (&drv.means[0][0], 4, &drv.oldMeans[0][0]); }
        const float turned = smooth (drv.fade);
        // Con lo muy brillante no se aprieta tanto: cada vuelta más trae agudos nuevos, y ya no cabrían
        const auto both = [&] (float x, float y) { return x + turned * (y - x); };
        const auto reach = [] (int type) { return type == foldDrive ? foldReach : bendReach; };
        const float most = both (reach (drv.before), reach (drv.type)) / std::sqrt (drv.slope + 1.0e-9f), asked = dbToGain (v[drvAmount]), over_ = asked / most;
        const float gain = asked / std::cbrt (1.0f + over_ * over_ * over_), trim = both (matched (drv.before, gain, drv.power), matched (drv.type, gain, drv.power));
        drv.trimDb = fast::gainToDb (trim / gain);
        go (drvGain, gain);
        go (drvTrim, trim);
        go (drvLowG, corner (v[drvLow]));
        go (drvToneG, corner (v[drvTone]));
        go (drvMixR, 0.01f * v[drvMix]);
        go (drvOut, dbToGain (v[drvOutput]));
    }
    if (awake (fxEq))
    {
        const auto band = [&] (int i, float g, float k, float m0, float m1, float m2) { auto& b = bands[(size_t) i]; go (b.g, g); go (b.k, k); go (b.m0, m0); go (b.m1, m1); go (b.m2, m2); };
        // El corte de graves, abajo del todo, no hace nada; al moverlo entra en 14 ms
        const float cut = first ? (cutState = v[eqCut] > lowestCutoff + 0.01f ? 1.0f : 0.0f) : step (cutState, v[eqCut] > lowestCutoff + 0.01f);
        band (0, corner (v[eqCut]), butter, 1, -butter * cut, -cut);
        const float low = fast::exp2 (v[eqLowGain] * (0.5f * fast::log2PerDb)), high = fast::exp2 (v[eqHighGain] * (0.5f * fast::log2PerDb));
        band (1, corner (v[eqLowHz]) / std::sqrt (low), butter, 1, butter * (low - 1), low * low - 1);
        for (int i = 0; i < 2; ++i)
        {
            const int o = i * (eqTwoHz - eqOneHz);
            const float A = fast::exp2 (v[eqOneGain + o] * (0.5f * fast::log2PerDb)), k = 1.0f / (v[eqOneQ + o] * A);
            band (2 + i, corner (v[eqOneHz + o]), k, 1, k * (A * A - 1), 0);
        }
        band (4, corner (v[eqHighHz]) * std::sqrt (high), butter, high * high, butter * (1 - high) * high, 1 - high * high);
    }
    if (awake (fxMultiband))
    {
        go (mbLowG, corner (v[mbLowHz]));
        go (mbHighG, corner (v[mbHighHz]));
        go (mbDownR, 0.01f * v[mbDown]);
        go (mbUpR, 0.01f * v[mbUp]);
        go (mbMixR, 0.01f * v[mbMix]);
        const float time = 0.01f * v[mbTime];
        static constexpr float attack[] = { 0.030f, 0.012f, 0.005f }, release[] = { 0.220f, 0.140f, 0.090f };
        for (int b = 0; b < 3; ++b) { go (mbOut[b], dbToGain (v[mbLowGain + b])); mbAttack[b] = lag (attack[b] * time); mbRelease[b] = lag (release[b] * time); }
    }
    if (awake (fxChorus))
    {
        cho.phase += v[choRate] * seconds;
        cho.phase -= std::floor (cho.phase);
        const float base = v[choDelay] * 0.001f * (float) rate, depth = 0.01f * v[choDepth] * std::min (0.9f * base, 0.006f * (float) rate), spread = 0.0025f * v[choWidth];
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 3; ++i) go (choTime[c][i], std::max (4.0f, base * (1.0f + 0.17f * (float) i) + depth * std::sin (2 * pi * ((float) cho.phase + (float) i / 3.0f + (c == 1 ? spread : 0.0f)))));
        go (choBack, 0.01f * v[choFeedback]);
        go (choMixR, 0.01f * v[choMix]);
    }
    if (awake (fxPhaser))
    {
        static constexpr int counts[] = { 4, 6, 8, 12 };
        if (const int n = counts[std::clamp (choice (v[phaStages]), 0, 3)]; n != pha.stages && (pha.fade >= 1 || first)) { pha.before = pha.stages; pha.stages = n; pha.fade = first ? 1.0f : 0.0f; }
        pha.phase += v[phaRate] * seconds;
        pha.phase -= std::floor (pha.phase);
        for (int c = 0; c < 2; ++c)
        {
            const float t = corner (v[phaCentre] + 0.30f * v[phaDepth] * std::sin (2 * pi * ((float) pha.phase + (c == 1 ? 0.005f * v[phaWidth] : 0.0f))));
            go (phaA[c], (t - 1.0f) / (t + 1.0f));
        }
        go (phaBack, 0.01f * v[phaFeedback]);
        go (phaMixR, 0.01f * v[phaMix]);
    }
    // Hasta el 50 %, lo que entra se queda entero; desde ahí, baja
    const auto dryOf = [] (float mix) { return std::min (1.0f, 2.0f - 0.02f * mix); };
    const auto wetOf = [] (float mix) { return std::min (1.0f, 0.02f * mix); };
    if (awake (fxDelay))
    {
        const double wanted = std::clamp ((v[dlySync] > 0.5f ? beatLengths[choice (v[dlyBeats])] * 60.0 / bpmNow : 0.001 * v[dlyTime]), 0.001, longestDelay) * rate;
        // Al cambiar el tiempo, la cinta corre o frena hasta llegar: arranca y para sin tirones, y nunca a más de cuatro veces su paso
        if (first || dly.time < 0) { dly.time = wanted; dly.speed = 0; }
        else
        {
            const double pull = 1.0 - std::exp (-seconds / 0.03);
            dly.speed += pull * (std::clamp ((wanted - dly.time) * seconds / 0.12, -4.0 * grid, 4.0 * grid) - dly.speed);
            dly.time = std::clamp (dly.time + dly.speed, 0.001 * rate, longestDelay * rate);
            if (std::abs (wanted - dly.time) < 0.005 && std::abs (dly.speed) < 0.002) { dly.time = wanted; dly.speed = 0; }
        }
        go (dlyTimeR, (float) dly.time);
        go (dlyBack, 0.0098f * v[dlyFeedback]);
        go (dlyLowG, corner (v[dlyLow]));
        go (dlyHighG, corner (v[dlyHigh]));
        go (dlyDry, dryOf (v[dlyMix]));
        go (dlyWet, wetOf (v[dlyMix]));
        go (dlyPing, choice (v[dlyMode]) == 1 ? 1.0f : 0.0f);
    }
    if (awake (fxReverb))
    {
        const float size = fast::exp2 (0.02f * v[revSize] - 1.0f);                  // de la mitad al doble
        rev.size = first || rev.size < 0 ? size : rev.size + (size - rev.size) * (1.0f - std::exp (-seconds / 0.15f));
        rev.phase += 0.61 * seconds;
        if (rev.phase >= 1000.0) rev.phase -= 1000.0;
        const float decay = 0.001f * v[revDecay], perMs = 0.001f * (float) rate;
        for (int i = 0; i < numLines; ++i)
        {
            const float ms = lineMs[i] * rev.size + wander * std::sin (2 * pi * (float) std::fmod (rev.phase * (0.7 + 0.13 * i), 1.0));
            go (revLength[i], ms * perMs);
            go (revGain[i], std::min (0.9995f, fast::exp2 (-9.96578f * lineMs[i] * rev.size * 0.001f / decay)));     // −60 dB en Decay
        }
        for (int c = 0; c < 2; ++c) for (int i = 0; i < 4; ++i) go (revDiffuse[c][i], std::max (4.0f, diffuseMs[c][i] * (0.6f + 0.4f * rev.size) * perMs));
        go (revDampR, 1.0f - std::exp (-2.0f * pi * std::min (pitchToHz (v[revDamp]), 0.45f * (float) rate) / (float) rate));
        go (revLowG, corner (v[revLow]));
        go (revWidthR, 0.01f * v[revWidth]);
        go (revDry, dryOf (v[revMix]));
        go (revWet, wetOf (v[revMix]));
        go (revPreR, std::max (2.0f, v[revPre] * perMs));
    }
    for (int i = 0; i < numInserts; ++i) if (awake (fxInsert + i)) go (insMixR[(size_t) i], 0.01f * v[insMix + i]);
}

//==============================================================================
void Rack::process (float* L, float* R, int n, int at, int place)
{
    float loudest = 0;
    placeNow = place;
    for (int i = 0; i < n; ++i) loudest = std::max (loudest, std::max (std::abs (L[i]), std::abs (R[i])));
    float bl[grid], br[grid];
    const int late = guests != nullptr ? guests->late() : 0;
    // El B también anda si Drive está en él, o si hay que esperar a alguno de fuera, aunque no suene: sus esperas tienen que llevar lo último
    const bool other = ! laneB.isZero() || lanes[fxDrive] == 1 || late > 0;
    if (other) for (int i = 0; i < n; ++i) { const float g = enterB.at ((float) (at + i)); bl[i] = g * L[i]; br[i] = g * R[i]; }
    lane (0, L, R, n, at);
    if (other)
    {
        lane (1, bl, br, n, at);
        for (int i = 0; i < n; ++i) { const float g = laneB.at ((float) (at + i)); L[i] += g * bl[i]; R[i] += g * br[i]; }
    }
    if (hushed) for (int i = 0; i < n; ++i) { const float g = hush.at ((float) (at + i)); L[i] *= g; R[i] *= g; }
    for (int i = 0; i < n; ++i) loudest = std::max (loudest, std::max (std::abs (L[i]), std::abs (R[i])));

    bool tail = (! sleeping[fxDelay] && dly.still < (int) dly.time + 2 * grid) || (! sleeping[fxReverb] && rev.still < longestReverb + (int) (0.26 * rate)) || refill > 0;
    for (int i = 0; guests != nullptr && i < numInserts; ++i)
        if (const auto* g = guests->guests[(size_t) i]; g != nullptr && ! sleeping[(size_t) (fxInsert + i)]) tail = tail || ins[(size_t) i].still < g->rest() + guests->latency[(size_t) i];
    quiet = loudest > 1.0e-5f || tail ? 0 : std::min (1 << 30, quiet + n);
    asleep = quiet > (int) (0.1 * rate) + late;
}

/** Un camino entero. El que no lleva a Drive espera al principio lo que el otro tarda en él. */
void Rack::lane (int which, float* L, float* R, int n, int at)
{
    if (lanes[fxDrive] != which)
    {
        if (which == 0 || ! laneB.isZero() || (guests != nullptr && guests->late() > 0))
        {
            // Solo hay una espera: con Drive en A, la usa B, y al revés
            for (int i = 0; i < n; ++i)
            {
                std::swap (L[i], waiting[0][waitingAt]);
                std::swap (R[i], waiting[1][waitingAt]);
                if (++waitingAt >= latency) waitingAt = 0;
            }
        }
    }
    for (int k : order) if (lanes[(size_t) k] == which) play (k, L, R, n, at);

    // Y al final, a los de fuera que van por el otro
    if (guests == nullptr) return;
    int wait = 0;
    for (int i = 0; i < numInserts; ++i) if (lanes[(size_t) (fxInsert + i)] != which) wait += guests->latency[(size_t) i];
    if (wait > 0) { auto& hold = guests->lane[(size_t) which]; for (int i = 0; i < n; ++i) { L[i] = hold[0].swap (L[i], wait); R[i] = hold[1].swap (R[i], wait); } }
}

/** Un efecto, con su encendido de 14 ms y sus medidores. */
void Rack::play (int k, float* L, float* R, int n, int at)
{
    const auto& gate = on[(size_t) k];
    const float fall = fast::exp2 (-(float) n / (0.12f * (float) rate));
    const auto peak = [&] { float m = 0; for (int i = 0; i < n; ++i) m = std::max (m, std::max (std::abs (L[i]), std::abs (R[i]))); return m; };
    if (sleeping[(size_t) k] || (gate.isZero() && ! hasTail (k)))
    {
        if (! sleeping[(size_t) k] && gate.isZero() && onState[(size_t) k] <= 0) sleeping[(size_t) k] = true;
        if (k == fxDrive)
            for (int i = 0; i < n; ++i)         // apagado, espera lo mismo
            {
                std::swap (L[i], drv.clean[0][drv.cleanAt]);
                std::swap (R[i], drv.clean[1][drv.cleanAt]);
                if (++drv.cleanAt >= latency) drv.cleanAt = 0;
            }
        if (k >= fxInsert && guests != nullptr)
            if (const int late = guests->latency[(size_t) (k - fxInsert)]; late > 0)
            {
                auto& dry = guests->dry[(size_t) (k - fxInsert)];
                for (int i = 0; i < n; ++i) { L[i] = dry[0].swap (L[i], late); R[i] = dry[1].swap (R[i], late); }
            }
        peakIn[k] = peakOut[k] = 0;
        return;
    }
    peakIn[k] = std::max (peakIn[k] * fall, peak());
    switch (k)
    {
        case fxDrive:     drive (L, R, n, at); break;
        case fxEq:        eq (L, R, n, at); break;
        case fxMultiband: multiband (L, R, n, at); break;
        case fxChorus:    chorus (L, R, n, at); break;
        case fxPhaser:    phaser (L, R, n, at); break;
        case fxDelay:     delay (L, R, n, at); break;
        case fxReverb:    reverb (L, R, n, at); break;
        default:          insert (k - fxInsert, L, R, n, at); break;
    }
    peakOut[k] = std::max (peakOut[k] * fall, peak());
}

//==============================================================================
/** La curva, en cuatro muestras altas. Entre cada dos se saca la de en medio (cúbica) y, en cada medio paso, la media exacta de la curva; de esas, cuatro seguidas pesan 1-3-3-1: como
    ir ocho veces más deprisa. Son dos muestras altas de retraso, justas. x[−3] a x[3]. */
void Rack::shape (int type, const float* x, float* y, float gain, float gainStep, float* means)
{
    const auto mean = [type] (float G, float a, float b)
    {
        switch (type)
        {
            case hardDrive:
            {
                const auto area = [] (float u) { const float s = std::abs (u); return s < 1.0f ? 0.5f * u * u : s - 0.5f; };
                const float u = G * a, v = G * b;
                return std::abs (v - u) > 1.0e-3f ? (area (v) - area (u)) / (G * (v - u)) : clamp (0.5f * (u + v), -1.0f, 1.0f) / G;
            }
            case foldDrive:
            {
                const float c = 0.5f * G * (a + b), d = 0.5f * G * (b - a);
                return std::sin (c) * (std::abs (d) > 1.0e-3f ? std::sin (d) / d : 1.0f) / G;
            }
            default:
            {
                const float off = type == tubeDrive ? 0.35f : 0.0f, u = G * a + off, v = G * b + off;
                return ((u + v) / (std::sqrt (1.0f + u * u) + std::sqrt (1.0f + v * v)) - off / std::sqrt (1.0f + off * off)) / G;
            }
        }
    };
    for (int i = 0; i < 4; ++i)
    {
        const float G = gain + gainStep * (float) i, u = x[i - 2], w = x[i - 1], middle = 0.0625f * (9.0f * (u + w) - x[i - 3] - x[i]);
        const float c = mean (G, u, middle), d = mean (G, middle, w);
        y[i] = 0.125f * (means[0] + 3.0f * (means[1] + c) + d);
        means[0] = c;
        means[1] = d;
    }
}

/** Como la saturación de las voces: sale lo limpio más lo que añade la curva, y eso, solo entre Protect y Tone. */
void Rack::drive (float* L, float* R, int n, int at)
{
    const auto& t = taps();
    float* ch[] = { L, R };
    const float slow = lag (0.08f);
    for (int i = 0; i < n; ++i)
    {
        const float k = (float) (at + i), gain = drvGain.at (k), gainStep = 0.25f * drvGain.step, trim = drvTrim.at (k), low = drvLowG.at (k), tone = drvToneG.at (k), mix = drvMixR.at (k) * on[fxDrive].at (k),
                    out = 1.0f + on[fxDrive].at (k) * (drvOut.at (k) - 1.0f), fade = smooth (drv.fade);
        for (int c = 0; c < 2; ++c)
        {
            // Historias dobles: lo último, siempre seguido
            drv.in[c][drv.at] = drv.in[c][drv.at + 32] = ch[c][i];
            const float* const past = drv.in[c] + drv.at + 1;
            float line[7] { drv.past[c][0], drv.past[c][1], drv.past[c][2] }, y[4];
            float* const x = line + 3;
            for (int f = 0; f < phases; ++f)
            {
                f4 sum (0.0f);
                for (int j = 0; j < perPhase; j += 4) sum += f4::load (past + j) * f4::load (t.up[f] + j);
                float s[4];
                sum.store (s);
                x[f] = s[0] + s[1] + s[2] + s[3];
            }
            if (drv.fade < 1)
            {
                float old[4];
                shape (drv.before, x, old, gain, gainStep, drv.oldMeans[c]);
                shape (drv.type, x, y, gain, gainStep, drv.means[c]);
                for (int j = 0; j < 4; ++j) y[j] = old[j] + fade * (y[j] - old[j]);
            }
            else shape (drv.type, x, y, gain, gainStep, drv.means[c]);
            for (int j = 0; j < 3; ++j) drv.past[c][j] = x[j + 1];
            for (int j = 0; j < 4; ++j) drv.high[c][drv.highAt + j] = drv.high[c][drv.highAt + 128 + j] = y[j];
            const float* const heard = drv.high[c] + drv.highAt + 4;
            f4 sum (0.0f);
            for (int j = 0; j < 128; j += 4) sum += f4::load (heard + j) * f4::load (t.down + j);
            float s[4];
            sum.store (s);
            const float bent = s[0] + s[1] + s[2] + s[3];
            float clean = ch[c][i];
            std::swap (clean, drv.clean[c][drv.cleanAt]);
            const float added = low2 (drv.tone, c, high2 (drv.low, c, trim * bent - clean, low, butter), tone, butter);
            ch[c][i] = out * (clean + mix * added);
            const float move = clean - drv.before1[c];
            drv.before1[c] = clean;
            drv.power += 0.5f * slow * (clean * clean - drv.power);
            drv.slope += 0.5f * slow * (move * move - drv.slope);
        }
        drv.at = (drv.at + 1) & 31;
        drv.highAt = (drv.highAt + 4) & 127;
        if (++drv.cleanAt >= latency) drv.cleanAt = 0;
        drv.fade = std::min (1.0f, drv.fade + 100.0f / (float) rate);
    }
}

void Rack::eq (float* L, float* R, int n, int at)
{
    float* ch[] = { L, R };
    const auto& gate = on[fxEq];
    float dry[2][grid];
    std::copy_n (L, n, dry[0]);
    std::copy_n (R, n, dry[1]);
    for (auto& b : bands)
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < n; ++i)
            {
                const float k = (float) (at + i), g = b.g.at (k), damp = b.k.at (k), a1 = 1.0f / (1.0f + g * (g + damp)), a2 = g * a1, x = ch[c][i], v3 = x - b.ic2[c];
                const float v1 = a1 * b.ic1[c] + a2 * v3, v2 = b.ic2[c] + a2 * b.ic1[c] + g * a2 * v3;
                b.ic1[c] = 2.0f * v1 - b.ic1[c];
                b.ic2[c] = 2.0f * v2 - b.ic2[c];
                ch[c][i] = b.m0.at (k) * x + b.m1.at (k) * v1 + b.m2.at (k) * v2;
            }
    for (int c = 0; c < 2; ++c) for (int i = 0; i < n; ++i) ch[c][i] = dry[c][i] + gate.at ((float) (at + i)) * (ch[c][i] - dry[c][i]);
}

/** Tres bandas con cruces de cuarto orden, cada una con su compresor: por encima de un nivel baja (Down) y por debajo sube (Up). El Mix se hace con las bandas sin tocar, que
    tienen la misma fase: no hay filtro peine. */
void Rack::multiband (float* L, float* R, int n, int at)
{
    float* ch[] = { L, R };
    static constexpr int every = 8;             // cada cuántas muestras se mira cuánto toca bajar o subir (la rejilla es múltiplo)
    const float move = 1.0f - std::exp (-(float) every / (0.003f * (float) rate));
    static constexpr float over[] = { -20.0f, -22.0f, -28.0f }, under[] = { -34.0f, -38.0f, -44.0f };
    // Dos polos, con la división ya hecha: v es lo medio (sin el amortiguamiento) y l lo grave
    struct Out { float v, l; };
    const auto pole = [] (Pole2& s, int c, float x, float g, float a) -> Out
    {
        const float v = x - s.low[c], b = a * (s.band[c] + g * v), l = s.low[c] + g * b;
        s.band[c] = 2.0f * b - s.band[c];
        s.low[c] = 2.0f * l - s.low[c];
        return { b, l };
    };
    const auto low = [&pole] (Pole2& s, int c, float x, float g, float a) { return pole (s, c, x, g, a).l; };
    const auto high = [&pole] (Pole2& s, int c, float x, float g, float a) { const auto o = pole (s, c, x, g, a); return x - butter * o.v - o.l; };
    for (int i = 0; i < n; ++i)
    {
        const float k = (float) (at + i), gl = mbLowG.at (k), gh = mbHighG.at (k), mix = mbMixR.at (k), gate = on[fxMultiband].at (k);
        const float al = 1.0f / (1.0f + gl * (gl + butter)), ah = 1.0f / (1.0f + gh * (gh + butter));
        if ((at + i) % every == 0)
        {
            const float down = mbDownR.at (k), up = mbUpR.at (k);
            for (int b = 0; b < 3; ++b)
            {
                const float db = 0.5f * fast::gainToDb (mb.level[b] + 1.0e-12f);
                float target = 0;
                if (db > over[b])       target = -down * 0.8f * (db - over[b]);
                else if (db < under[b]) target = up * std::min (18.0f, 0.6f * (under[b] - db)) * clamp ((db + 75.0f) / 15.0f, 0.0f, 1.0f);     // lo que ya casi es silencio no sube
                mb.gain[b] += move * (target - mb.gain[b]);
                mb.step[b] = (fast::dbToGain (mb.gain[b]) - mb.now[b]) / (float) every;
            }
        }
        float part[3][2];
        for (int c = 0; c < 2; ++c)
        {
            const float x = ch[c][i];
            const float bottom = low (mb.lowB, c, low (mb.lowA, c, x, gl, al), gl, al), rest = high (mb.restB, c, high (mb.restA, c, x, gl, al), gl, al);
            part[1][c] = low (mb.midB, c, low (mb.midA, c, rest, gh, ah), gh, ah);
            part[2][c] = high (mb.highB, c, high (mb.highA, c, rest, gh, ah), gh, ah);
            part[0][c] = bottom - 2.0f * butter * pole (mb.around, c, bottom, gh, ah).v;            // lo grave da la misma vuelta de fase que lo que ha pasado por el segundo cruce
        }
        float plain[2] {}, wet[2] {};
        for (int b = 0; b < 3; ++b)
        {
            const float loud = 0.5f * (part[b][0] * part[b][0] + part[b][1] * part[b][1]);
            mb.level[b] += (loud > mb.level[b] ? mbAttack[b] : mbRelease[b]) * (loud - mb.level[b]);
            mb.now[b] += mb.step[b];
            const float g = mb.now[b] * mbOut[b].at (k);
            for (int c = 0; c < 2; ++c) { plain[c] += part[b][c]; wet[c] += g * part[b][c]; }
        }
        for (int c = 0; c < 2; ++c) { const float y = plain[c] + mix * (wet[c] - plain[c]); ch[c][i] += gate * (y - ch[c][i]); }
    }
}

void Rack::chorus (float* L, float* R, int n, int at)
{
    float* ch[] = { L, R };
    for (int i = 0; i < n; ++i)
    {
        const float k = (float) (at + i), back = choBack.at (k), amount = choMixR.at (k) * on[fxChorus].at (k), enter = feed[fxChorus].at (k), keep = keepG.at (k);
        for (int c = 0; c < 2; ++c)
        {
            const float x = ch[c][i];
            float sum = 0;
            for (const auto& t : choTime[c]) sum += cho.line[c].read (t.at (k));
            const float first = cho.back[c];
            cho.back[c] = 0.57735f * sum;
            cho.line[c].push (enter * x + held (back * first, 2.0f));
            // Solo toca lo que hay por encima de Mono Below: el grave sale como entra
            ch[c][i] = x + amount * above (cho.keep, c, cho.back[c] - x, keep);
        }
    }
}

void Rack::phaser (float* L, float* R, int n, int at)
{
    float* ch[] = { L, R };
    for (int i = 0; i < n; ++i)
    {
        const float k = (float) (at + i), back = phaBack.at (k), amount = phaMixR.at (k) * on[fxPhaser].at (k), keep = keepG.at (k), fade = smooth (pha.fade);
        for (int c = 0; c < 2; ++c)
        {
            const float x = ch[c][i], a = phaA[c].at (k);
            float s = x + back * pha.back[c], now_ = 0, before = 0;
            for (int j = 0; j < 12; ++j)
            {
                const float y = a * s + pha.stage[c][j];
                pha.stage[c][j] = s - a * y;
                s = y;
                if (j + 1 == pha.stages) now_ = s;
                if (j + 1 == pha.before) before = s;
            }
            const float y = pha.fade < 1 ? before + fade * (now_ - before) : now_;
            pha.back[c] = held (y, 2.0f);
            ch[c][i] = x + amount * above (pha.keep, c, y - x, keep);
        }
        pha.fade = std::min (1.0f, pha.fade + 100.0f / (float) rate);
    }
}

void Rack::delay (float* L, float* R, int n, int at)
{
    const auto& gate = on[fxDelay];
    for (int i = 0; i < n; ++i)
    {
        const float k = (float) (at + i), back = dlyBack.at (k), low = dlyLowG.at (k), high = dlyHighG.at (k), time = dlyTimeR.at (k), ping = dlyPing.at (k), open = gate.at (k), enter = feed[fxDelay].at (k);
        float y[2];
        for (int c = 0; c < 2; ++c) y[c] = low2 (dly.high, c, high2 (dly.low, c, dly.line[c].read (std::max (3.0f, time)), low, butter), high, butter);
        const float xl = enter * L[i], xr = enter * R[i], mid = 0.5f * (xl + xr);
        // En ping-pong entra en mono por la izquierda y rebota
        float in[2] { xl + ping * (mid - xl) + back * (y[0] + ping * (y[1] - y[0])), xr * (1.0f - ping) + back * (y[1] + ping * (y[0] - y[1])) };
        for (int c = 0; c < 2; ++c) { in[c] = held (in[c], 1.0f); dly.line[c].push (in[c]); }
        dly.still = std::max (std::abs (in[0]), std::abs (in[1])) > 1.0e-5f ? 0 : std::min (1 << 30, dly.still + 1);
        const float wet = dlyWet.at (k) * heard[fxDelay].at (k), dry = 1.0f + open * (dlyDry.at (k) - 1.0f);
        const float m = 0.5f * (y[0] + y[1]), s = above (dly.mono, 0, 0.5f * (y[0] - y[1]), keepG.at (k));         // los ecos graves, al centro
        L[i] = dry * L[i] + wet * (m + s);
        R[i] = dry * R[i] + wet * (m - s);
    }
    if (gate.isZero() && onState[fxDelay] <= 0 && (tails.isZero() || dly.still > (int) dly.time + 2 * grid)) sleeping[fxDelay] = true;
}

/** Ocho líneas que se mezclan entre ellas (matriz de Householder), con cuatro difusores por lado delante. Cada una pierde lo que toca para llegar a −60 dB en Decay, y agudos en cada vuelta. */
void Rack::reverb (float* L, float* R, int n, int at)
{
    const auto& gate = on[fxReverb];
    static constexpr float signs[2][numLines] = { { 1, -1, 1, 1, -1, 1, -1, -1 }, { 1, 1, -1, 1, 1, -1, -1, 1 } };
    for (int i = 0; i < n; ++i)
    {
        const float k = (float) (at + i), open = gate.at (k), enter = feed[fxReverb].at (k), damp = revDampR.at (k);
        float d[2] { enter * L[i], enter * R[i] };
        for (int c = 0; c < 2; ++c) { rev.wait[c].push (d[c]); d[c] = rev.wait[c].read (revPreR.at (k)); }
        for (int c = 0; c < 2; ++c)
            for (int j = 0; j < 4; ++j)
            {
                auto& line = rev.diffuse[c][j];
                const float g = j < 2 ? 0.70f : 0.58f, y = line.read (revDiffuse[c][j].at (k)), v = d[c] - g * y;
                line.push (v);
                d[c] = y + g * v;
            }
        float x[numLines], sum = 0, loudest = 0;
        for (int j = 0; j < numLines; ++j)
        {
            const float y = rev.line[j].read (revLength[j].at (k));
            rev.damp[j] += damp * (y - rev.damp[j]);
            x[j] = revGain[j].at (k) * rev.damp[j];
            sum += x[j];
        }
        sum *= 2.0f / numLines;
        float out[2] {};
        for (int j = 0; j < numLines; ++j)
        {
            const float push = x[j] - sum + 0.35f * d[j & 1];
            rev.line[j].push (push);
            loudest = std::max (loudest, std::abs (push));
            for (int c = 0; c < 2; ++c) out[c] += signs[c][j] * x[j];
        }
        rev.still = loudest > 1.0e-5f ? 0 : std::min (1 << 30, rev.still + 1);
        for (int c = 0; c < 2; ++c) out[c] = high2 (rev.low, c, out[c], revLowG.at (k), butter);
        const float m = 0.5f * (out[0] + out[1]), s = above (rev.mono, 0, 0.5f * revWidthR.at (k) * (out[0] - out[1]), keepG.at (k));
        const float wet = revWet.at (k) * heard[fxReverb].at (k), dry = 1.0f + open * (revDry.at (k) - 1.0f);
        L[i] = dry * L[i] + wet * (m + s);
        R[i] = dry * R[i] + wet * (m - s);
    }
    if (gate.isZero() && onState[fxReverb] <= 0 && (tails.isZero() || rev.still > longestReverb + (int) (0.26 * rate))) sleeping[fxReverb] = true;
}

/** Uno de fuera. Lo limpio espera lo mismo que tarda él: encenderlo, apagarlo o mezclarlo no mueve la nota ni quita graves. */
void Rack::insert (int i, float* L, float* R, int n, int at)
{
    const auto k = (size_t) (fxInsert + i);
    auto* guest = guestOf ((int) k);
    if (guest == nullptr) { sleeping[k] = true; return; }
    const int late = guests->latency[(size_t) i];
    auto& dry = guests->dry[(size_t) i];
    auto& state = ins[(size_t) i];
    float l[grid], r[grid], loudest = 0, sum = 0;
    for (int j = 0; j < n; ++j) { const float enter = feed[k].at ((float) (at + j)); l[j] = enter * L[j]; r[j] = enter * R[j]; loudest = std::max (loudest, std::max (std::abs (l[j]), std::abs (r[j]))); }
    guest->process (l, r, n, placeNow);
    for (int j = 0; j < n; ++j) sum += l[j] + r[j];
    // Lo de fuera no es de fiar: un número roto dejaría mudo para siempre lo que va detrás
    if (! std::isfinite (sum)) { for (int j = 0; j < n; ++j) l[j] = r[j] = 0; guest->restart(); }
    for (int j = 0; j < n; ++j)
    {
        const float t = (float) (at + j), mix = insMixR[(size_t) i].at (t), clean = 1.0f - on[k].at (t) * mix, wet = mix * heard[k].at (t);
        const float a = clamp (l[j], -32.0f, 32.0f), b = clamp (r[j], -32.0f, 32.0f);
        loudest = std::max (loudest, std::max (std::abs (a), std::abs (b)));
        const float x = late > 0 ? dry[0].swap (L[j], late) : L[j], y = late > 0 ? dry[1].swap (R[j], late) : R[j];
        L[j] = clean * x + wet * a;
        R[j] = clean * y + wet * b;
    }
    state.still = loudest > 1.0e-5f ? 0 : std::min (1 << 30, state.still + n);
    if (on[k].isZero() && onState[k] <= 0 && (tails.isZero() || state.still > guest->rest() + late))
    {
        sleeping[k] = true;
        state.cut = state.still <= guest->rest() + late;
        if (! state.cut) state.still = 1 << 30;         // ya no lleva nada dentro
    }
}

void Rack::publish (FxView& v) const
{
    const auto put = [] (std::atomic<float>& a, float x) { a.store (x, std::memory_order_relaxed); };
    for (int k = 0; k < numFx; ++k) { put (v.before[k], asleep ? 0.0f : peakIn[k]); put (v.after[k], asleep ? 0.0f : peakOut[k]); }
    for (int b = 0; b < 3; ++b) put (v.bands[b], sleeping[fxMultiband] || asleep ? 0.0f : mb.gain[b]);
    put (v.turn[0], (float) cho.phase);
    put (v.turn[1], (float) pha.phase);
    put (v.trim, sleeping[fxDrive] ? 0.0f : drv.trimDb);
    put (v.delaySeconds, dly.time > 0 ? (float) (dly.time / rate) : 0.0f);
}
}
