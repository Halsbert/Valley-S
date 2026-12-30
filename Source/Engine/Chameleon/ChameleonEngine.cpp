#include "ChameleonEngine.h"
#include "Engine/Origin2/OriginSimd.h"

#include <algorithm>
#include <cmath>
#include <memory>
#include <utility>

namespace valley::chameleon
{
using origin2::f4;

namespace
{
    constexpr double pi = 3.14159265358979323846;
    constexpr float quiet = 3.0e-5f;                                // −90 dB: por debajo, una envolvente ha acabado
    constexpr int endFade = 64, startFade = 32;                     // muestras: los cortes de una muestra a medias no chasquean

    float eased (float t)                   { return 0.5f - 0.5f * std::cos ((float) pi * std::clamp (t, 0.0f, 1.0f)); }
    float decibels (float dB)               { return std::pow (10.0f, dB * 0.05f); }
    float unit (uint32_t& s)                { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) (s >> 8) * (1.0f / 16777216.0f); }
    float hashed (int64_t cycle, uint32_t seed)
    {
        uint64_t x = (uint64_t) cycle * 0x9e3779b97f4a7c15ull + seed * 0xbf58476d1ce4e5b9ull;
        x ^= x >> 30; x *= 0xbf58476d1ce4e5b9ull; x ^= x >> 27; x *= 0x94d049bb133111ebull; x ^= x >> 31;
        return (float) (x >> 40) * (2.0f / 16777216.0f) - 1.0f;
    }

    /** Los pesos del interpolador: 32 puntos, 1024 pasos entre muestra y muestra, y siete cortes, de no quitar nada a quitar la octava de arriba. */
    struct Kernels
    {
        static constexpr int taps = Engine::numTaps, phases = 1024, cuts = 7;
        std::vector<float> data;
        const float* row (int cut, int phase) const     { return data.data() + (size_t) ((cut * (phases + 1) + phase) * taps); }

        Kernels()  : data ((size_t) (cuts * (phases + 1) * taps))
        {
            const auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
            constexpr double beta = 8.6;
            for (int c = 0; c < cuts; ++c)
            {
                const double cut = c == 0 ? 1.0 : 0.95 * std::exp2 (-c / 6.0);
                for (int p = 0; p <= phases; ++p)
                {
                    float* to = data.data() + (size_t) ((c * (phases + 1) + p) * taps);
                    double sum = 0, w[taps];
                    for (int i = 0; i < taps; ++i)
                    {
                        const double x = (i - (taps / 2 - 1)) - (double) p / phases, u = x / (taps / 2), a = pi * cut * x;
                        w[i] = std::abs (u) >= 1 ? 0 : cut * (std::abs (a) < 1e-9 ? 1 : std::sin (a) / a) * bessel (beta * std::sqrt (1 - u * u)) / bessel (beta);
                        sum += w[i];
                    }
                    for (int i = 0; i < taps; ++i) to[i] = (float) (w[i] / sum);
                }
                // Justo en una muestra y sin quitar nada, sale ella misma
                if (c == 0)
                    for (int p : { 0, phases })
                        for (int i = 0; i < taps; ++i) data[(size_t) (p * taps + i)] = i == taps / 2 - 1 + (p == phases ? 1 : 0) ? 1.0f : 0.0f;
            }
        }
        /** El peso a esa distancia del punto, en muestras. */
        float at (int cut, double x) const
        {
            const int i = (int) std::ceil (x) + taps / 2 - 1;
            if (i < 0 || i >= taps) return 0;
            const float phase = (float) (std::ceil (x) - x) * phases;
            const int p = std::min (phases - 1, (int) phase);
            return row (cut, p)[i] + (row (cut, p + 1)[i] - row (cut, p)[i]) * (phase - (float) p);
        }
        static const Kernels& get()                     { static const Kernels k; return k; }
    };

    f4 four (const float* p)                { return f4::load (p); }
    f4 four (const int16_t* p)
    {
       #if VALLEY_ORIGIN_SSE
        const __m128i x = _mm_loadl_epi64 ((const __m128i*) p);
        return _mm_mul_ps (_mm_cvtepi32_ps (_mm_srai_epi32 (_mm_unpacklo_epi16 (x, x), 16)), _mm_set1_ps (1.0f / 32768.0f));
       #else
        constexpr float s = 1.0f / 32768.0f;
        return { p[0] * s, p[1] * s, p[2] * s, p[3] * s };
       #endif
    }
    float addUp (f4 x)                      { float v[4]; x.store (v); return (v[0] + v[2]) + (v[1] + v[3]); }

    template <class T> void weigh (const T* l, const T* r, const float* a, const float* b, float part, float& outL, float& outR)
    {
        f4 sumL (0.0f), sumR (0.0f);
        const f4 p (part);
        for (int i = 0; i < Engine::numTaps; i += 4)
        {
            const f4 w0 = f4::load (a + i), w = w0 + (f4::load (b + i) - w0) * p;
            sumL += four (l + i) * w;
            if (r != nullptr) sumR += four (r + i) * w;
        }
        outL = addUp (sumL);
        outR = r != nullptr ? addUp (sumR) : outL;
    }

    /** Qué versión de la muestra se lee, y con qué corte, para avanzar step muestras cada vez. */
    void choose (const Sample& s, double step, int& level, int& cut)
    {
        step = std::abs (step);
        level = 0;
        while (step > 2.0 && level < (int) s.levels.size() - 1) { step *= 0.5; ++level; }
        cut = step <= 1.0001 ? 0 : std::min (Kernels::cuts - 1, (int) std::ceil (6.0 * std::log2 (step) - 1.0e-3));
    }

    struct Fold { bool low = false, high = false; int start = 0, end = 0; };        // el bucle, para lo que se lee a sus dos lados

    /** Un punto de la muestra. Cerca de los bordes de un bucle sin cruce, lo de más allá es el otro lado del bucle: así un bucle de un solo ciclo no chasquea. */
    void take (const Sample& s, double position, int level, int cut, const Fold* fold, float& l, float& r)
    {
        const auto& k = Kernels::get();
        const auto& from = s.levels[(size_t) level];
        const double scale = (double) (1 << level), p = position / scale;
        const double whole = std::floor (p);
        const int at = (int) whole;
        const float phase = (float) (p - whole) * (float) Kernels::phases;
        const int row = std::min (Kernels::phases - 1, (int) phase);
        const float *a = k.row (cut, row), *b = k.row (cut, row + 1), part = phase - (float) row;

        if (fold != nullptr && ((fold->high && (at + Engine::numTaps / 2 + 1) * scale >= fold->end) || (fold->low && (at - Engine::numTaps / 2) * scale < fold->start)))
        {
            // Siempre desde la original: las versiones a mitad de frecuencia no saben que al final le sigue el principio
            const auto& whole_ = s.levels[0];
            const double size = fold->end - fold->start, reach = Engine::numTaps / 2 * scale;
            const auto get = [&] (int c, int j) { return j < 0 || j >= whole_.length ? 0.0f : s.narrow ? (float) whole_.narrow[c][(size_t) (j + Sample::pad)] * (1.0f / 32768.0f) : whole_.wide[c][(size_t) (j + Sample::pad)]; };
            double sum[2] {};
            for (int i = (int) std::floor (position - reach) + 1; i < position + reach; ++i)
            {
                double t = i;
                if (fold->high && t >= fold->end)   t = fold->start + std::fmod (t - fold->start, size);
                if (fold->low && t < fold->start)   t = fold->end - 1 - std::fmod (fold->start - 1 - t, size);
                const float w = k.at (cut, (i - position) / scale);
                sum[0] += w * get (0, (int) t);
                if (s.stereo) sum[1] += w * get (1, (int) t);
            }
            l = (float) (sum[0] / scale);
            r = s.stereo ? (float) (sum[1] / scale) : l;
            return;
        }

        // Hay 16 ceros a cada lado; más allá, nada
        const int first = at - (Engine::numTaps / 2 - 1) + Sample::pad;
        if (first < 0 || first + Engine::numTaps > from.length + 2 * Sample::pad) { l = r = 0; return; }
        if (s.narrow) weigh (from.narrow[0].data() + first, s.stereo ? from.narrow[1].data() + first : nullptr, a, b, part, l, r);
        else          weigh (from.wide[0].data() + first, s.stereo ? from.wide[1].data() + first : nullptr, a, b, part, l, r);
    }

    // ── Filtro: uno o dos SVF de retardo cero, y su salida como mezcla de { entrada, banda, grave }
    float quality (float res)               { return 0.70710678f * std::pow (35.3553f, std::clamp (res, 0.0f, 1.0f)); }         // de 0,707 a 25
    struct Mix { float m[2][3]; float k[2]; bool two; };
    Mix mixOf (int type, float res)
    {
        const float q = quality (res);
        Mix x {};
        x.two = type == low24 || type == high24;
        // De dos etapas: sin resonancia, un Butterworth de cuarto orden
        x.k[0] = 1.0f / (x.two ? std::max (1.30656f, q * 1.30656f / 0.70710678f * (1.0f - res) + q * res) : type == band12 || type == notch12 ? std::max (0.5f, q) : q);
        x.k[1] = x.two ? 1.0f / 0.5411961f : 1.0f;
        const auto set = [&] (int stage, float a, float b, float c) { x.m[stage][0] = a; x.m[stage][1] = b; x.m[stage][2] = c; };
        set (1, 1, 0, 0);
        switch (type)
        {
            case low12:     set (0, 0, 0, 1); break;
            case low24:     set (0, 0, 0, 1); set (1, 0, 0, 1); break;
            case band12:    set (0, 0, x.k[0], 0); break;
            case high12:    set (0, 1, -x.k[0], -1); break;
            case high24:    set (0, 1, -x.k[0], -1); set (1, 1, -x.k[1], -1); break;
            default:        set (0, 1, -x.k[0], 0); break;
        }
        return x;
    }
}

float Engine::filterGain (int type, float hz, float cutoffHz, float res)
{
    const Mix x = mixOf (type, res);
    const float w = hz / std::max (1.0f, cutoffHz);
    float gain = 1;
    for (int s = 0; s < (x.two ? 2 : 1); ++s)
    {
        // De { 1, banda, grave } = { 1, jw / D, 1 / D }, D = 1 − w² + jwk
        const float re = 1 - w * w, im = w * x.k[s], d = re * re + im * im;
        const float a = x.m[s][0] * re + x.m[s][2], b = x.m[s][0] * im + x.m[s][1] * w;
        gain *= std::sqrt ((a * a + b * b) / std::max (1.0e-12f, d));
    }
    return 20.0f * std::log10 (std::max (1.0e-6f, gain));
}

float Engine::lfoWave (int shape, double phase)
{
    const float t = (float) (phase - std::floor (phase));
    switch (shape)
    {
        case sine:      return std::sin (2.0f * (float) pi * t);
        case triangle:  return t < 0.25f ? 4 * t : t < 0.75f ? 2 - 4 * t : 4 * t - 4;
        case sawUp:     return 2 * t - 1;
        case sawDown:   return 1 - 2 * t;
        case square:    return t < 0.5f ? 1.0f : -1.0f;
        default:        return 0;
    }
}

namespace
{
    /** Las formas con azar, con una cifra por vuelta. */
    float waveAt (int shape, double cycles, uint32_t seed)
    {
        if (shape != hold && shape != wander) return Engine::lfoWave (shape, cycles + 1.0e-9);
        cycles += 1.0e-9;                                                 // un compás justo no cae a un lado o a otro según el redondeo
        const double whole = std::floor (cycles);
        const float a = hashed ((int64_t) whole, seed);
        if (shape == hold) return a;
        const float t = (float) (cycles - whole), b = hashed ((int64_t) whole + 1, seed);
        return a + (b - a) * (0.5f - 0.5f * std::cos ((float) pi * t));
    }
}

float Engine::read (const Sample& s, int channel, double position, double step)
{
    int level, cut;
    choose (s, step, level, cut);
    float l, r;
    take (s, position, level, cut, nullptr, l, r);
    return channel == 0 ? l : r;
}

//==============================================================================
Engine::Engine()                            { Kernels::get(); expression.fill (1.0f); }

void Engine::prepare (double sampleRate)
{
    rate = sampleRate > 0 ? sampleRate : 48000.0;
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) { stop (v); v = {}; }
    numHeld = 0;
    down.fill (false);
    sounding.fill (false);
    pedal.fill (false);
    notePress.fill (0.0f);
    press.fill (0.0f);
    bend.fill (0.0f);
    clock = 0;
    inChunk = 0;
    elapsed = 0;
    rng = 0x2545f491;
    lastNote = -1;
    beatNow = 0;
    outGoal = -1;
    peak = 0;
    for (int i = 0; i < numLfos; ++i) { freePhase[i] = 0; freeTo[i] = 0; }
    if (map != nullptr) switchNow = map->switches.start;
    if (map != nullptr) std::fill (map->turns.begin(), map->turns.end(), 0u);
}

int Engine::getNumVoices() const            { return (int) std::count_if (voices.begin(), voices.end(), [] (const Voice& v) { return v.on; }); }
bool Engine::isSilent() const               { return std::none_of (voices.begin(), voices.end(), [] (const Voice& v) { return v.on; }); }

void Engine::stop (Voice& v)
{
    if (v.on && v.sample != nullptr) v.sample->inUse.fetch_sub (1);
    v.on = false;
    v.sample = nullptr;
}

void Engine::silence (Voice& v, float seconds)
{
    const float step = 1.0f / std::max (1.0f, seconds * (float) rate);
    v.fadeStep = std::max (v.fadeStep, step);
}

namespace
{
    float gainOf (const Zone& z, int key, float velocity, float amount)
    {
        const int vel = std::clamp ((int) std::lround (velocity * 127.0f), 1, 127);
        const float a = std::clamp (amount * z.velTrack * 0.01f, -1.0f, 1.0f), square = velocity * velocity;
        float g = decibels (z.gain) * (a >= 0 ? 1.0f - a + a * square : 1.0f + a * square);
        const auto rise = [&g] (int at, int from, int to) { if (to > from && at < to) g *= std::sqrt (std::clamp ((float) (at - from + 1) / (float) (to - from + 1), 0.0f, 1.0f)); };
        if (z.fadeLowVel > 0)   rise (vel, z.lowVel, z.fadeLowVel);
        if (z.fadeHighVel > 0)  rise (-vel, -z.highVel, -z.fadeHighVel);
        if (z.fadeLowKey > 0)   rise (key, z.lowKey, z.fadeLowKey);
        if (z.fadeHighKey > 0)  rise (-key, -z.highKey, -z.fadeHighKey);
        return g;
    }
}

void Engine::setMap (const Map* m)
{
    // La articulación puesta se queda, si el mapa nuevo también la tiene
    if (m != nullptr && ! std::any_of (m->zones.begin(), m->zones.end(), [this] (const Zone& z) { return z.switchKey >= 0 && z.switchKey == switchNow; })) switchNow = m->switches.start;
    map = m;
    for (auto& v : voices)
    {
        if (! v.on || v.index < 0) continue;
        const bool same = m != nullptr && v.index < (int) m->zones.size() && m->zones[(size_t) v.index].sample >= 0
                            && m->samples[(size_t) m->zones[(size_t) v.index].sample].get() == v.sample;
        if (! same) { v.index = -1; continue; }
        const auto before = v.zone;
        v.zone = m->zones[(size_t) v.index];
        v.alike = m->blend[(size_t) v.index];
        if (v.zone.trigger == Trigger::release) v.zone.oneShot = true;
        if (v.zone.oneShot) v.zone.loop = Loop::off;
        if (before.gain != v.zone.gain) v.gain *= decibels (v.zone.gain - before.gain);
        if (before.reverse != v.zone.reverse) v.direction = v.zone.reverse ? -1 : 1;
        v.natural = v.zone.reverse ? v.zone.start == 0 : v.zone.end >= v.sample->length;
        if (v.over) continue;

        // Lo que ha cambiado puede haber dejado fuera el sitio por donde va: si da vueltas, sigue dentro del bucle nuevo; si no, se calla. Sin chasquido, leyendo aún lo de antes
        const int fade = (int) (0.008 * rate);
        const auto& z = v.zone;
        if (z.loop != Loop::off && ! v.passed && (v.direction > 0 ? v.position >= z.loopEnd : v.position < z.loopStart))
        {
            const double size = z.loopEnd - z.loopStart;
            auto& next_ = split (v, fade);
            next_.position = v.direction > 0 ? z.loopStart + std::fmod (v.position - z.loopStart, size) : z.loopEnd - 1 - std::fmod (z.loopEnd - 1 - v.position, size);
            next_.looped = true;
            v.zone = before;
        }
        else if ((z.start != before.start || z.end != before.end) && (z.loop == Loop::off || v.passed) && (v.direction > 0 ? z.end - v.position : v.position - z.start) < endFade * std::max (1.0, std::abs (v.step)))
        {
            v.zone = before;
            v.natural = true;
            silence (v, (float) (fade / rate));
        }
    }
}

/** La voz se parte en dos: la de siempre se va y su copia llega. A la que se le cambie el sitio, sin que se note. */
Engine::Voice& Engine::split (Voice& v, int length)
{
    auto& w = *freeVoice();
    v.fade *= crossing (v);
    w = v;
    w.sample->inUse.fetch_add (1);
    v.leaving = true;
    w.leaving = false;
    v.crossLeft = v.crossLength = w.crossLeft = w.crossLength = std::max (1, length);
    v.alikeNext = w.alikeNext = 0;
    return w;
}

//==============================================================================
void Engine::setEnvelope (Envelope& e, float a, float h, float d, float s, float r, double sr) const
{
    const auto samples = [sr] (float ms) { return std::max (1.0f, (float) (ms * 0.001 * sr)); };
    const auto fall = [&] (float ms) { return std::exp (-6.907755f / samples (ms)); };          // baja 60 dB en ese tiempo
    e.rise = 1.0f / samples (a);
    e.held = (int) (std::max (0.0f, h) * 0.001f * (float) sr);
    e.fall = fall (std::max (1.0f, d));
    e.goal = std::clamp (s, 0.0f, 1.0f);
    e.drop = fall (std::max (3.0f, r));
}

float Engine::next (Envelope& e)
{
    switch (e.stage)
    {
        case Envelope::attack:
            e.level += e.rise;
            if (e.level >= 1.0f) { e.level = 1.0f; e.stage = e.held > 0 ? Envelope::hold : Envelope::decay; }
            break;
        case Envelope::hold:
            if (--e.held <= 0) e.stage = Envelope::decay;
            break;
        case Envelope::decay:
            e.level = e.goal + (e.level - e.goal) * e.fall;
            if (e.goal < quiet && e.level < quiet) { e.level = 0; e.stage = Envelope::off; }
            break;
        case Envelope::release:
            e.level *= e.drop;
            if (e.level < quiet) { e.level = 0; e.stage = Envelope::off; }
            break;
        case Envelope::off: break;
    }
    return e.level;
}

void Engine::leave (Envelope& e) const      { if (e.stage != Envelope::off) e.stage = Envelope::release; }

/** Las tres envolventes de una voz con los mandos de ahora. En las que ya suenan cambia lo que les queda por hacer. */
void Engine::shape (Voice& v, const float* p) const
{
    const auto& z = v.zone;
    const auto& made = map != nullptr && z.trigger != Trigger::release ? map->made : Made {};
    setEnvelope (v.amp, Made::time (z.attack, p[ampA], made.attack), Made::time (z.hold, p[ampH], made.hold), Made::time (z.decay, p[ampD], made.decay),
                 Made::level (z.sustain, p[ampS] * 0.01f, made.sustain), Made::time (z.release, p[ampR], made.release), rate);
    setEnvelope (v.filter, p[fltA], 0, p[fltD], p[fltS] * 0.01f, p[fltR], rate);
    setEnvelope (v.mod, p[modA], 0, p[modD], p[modS] * 0.01f, p[modR], rate);
}

//==============================================================================
Engine::Voice* Engine::freeVoice()
{
    Voice* best = nullptr;
    for (auto& v : voices)
    {
        if (! v.on) return &v;
        if (v.fadeStep > 0 && (best == nullptr || best->fadeStep <= 0 || v.fade < best->fade)) best = &v;
        else if (best == nullptr || (best->fadeStep <= 0 && v.age < best->age)) best = &v;
    }
    stop (*best);
    return best;
}

/** Lo que suena una voz por estar cruzándose con otra. */
float Engine::crossing (const Voice& v) const
{
    if (v.crossLeft <= 0) return v.leaving ? 0.0f : 1.0f;
    const float t = eased (1.0f - (float) v.crossLeft / (float) v.crossLength), a = 1.0f - t;
    return (v.leaving ? a : t) / std::sqrt (a * a + t * t + 2.0f * v.alikeNext * a * t);
}

/** Si a la muestra le queda sonido para una nota ligada más: porque da vueltas o porque aún faltan dos segundos. */
bool Engine::lasts (const Voice& v, int note) const
{
    const auto& z = v.zone;
    if (z.loop != Loop::off && ! v.passed) return true;
    const double step = std::abs (v.step) * std::exp2 ((note - v.pitch) * z.keyTrack / 1200.0);
    return (v.direction > 0 ? z.end - v.position : v.position - z.start) > 2.0 * rate * step;
}

/** Una nota ligada en otra muestra: entra por donde ya ha acabado el ataque, con las envolventes y los LFO por donde iban los de la voz de antes. Si las dos se deslizan juntas,
    además se busca, dentro de un ciclo, dónde sus ondas coinciden: así el cruce no hace ni un hueco ni un bulto. */
void Engine::join (Voice& v, Tie& tie)
{
    const auto& o = *tie.from;
    const auto& z = v.zone;
    const auto follow = [] (Envelope& e, const Envelope& was) { e.stage = was.stage; e.level = was.level; e.held = std::min (e.held, was.held); };
    follow (v.amp, o.amp);
    follow (v.filter, o.filter);
    follow (v.mod, o.mod);
    for (int l = 0; l < numLfos; ++l) v.lfoPhase[l] = o.lfoPhase[l];
    v.lfoTime = o.lfoTime;
    v.crossLeft = v.crossLength = tie.length;

    const double size = z.end - z.start, room = 0.05 * v.sample->rate;
    const double most = z.loop != Loop::off ? std::max (0.0, (double) z.loopEnd - 1 - z.start) : std::max (0.0, size - room);
    if (z.reverse) return;                                          // del revés, el ataque está al final
    v.position = std::max (v.position, std::floor (z.start + std::min (most, std::max (0.0, (double) v.sample->settled - z.start) * (1.0 - tie.attack))));
    v.natural = z.end >= v.sample->length;
    v.entering = 0;
    if (! tie.slides || o.over || o.sample == nullptr) return;

    // Lo que dura un ciclo de la nota de la que viene, en muestras de cada una
    const double hz = 440.0 * std::exp2 ((o.pitch - 69.0) / 12.0);
    const double stepNew = std::exp2 (((v.pitch - z.root) * z.keyTrack * 0.01 + z.tune * 0.01) / 12.0) * v.sample->rate / rate, period = rate / hz * stepNew;
    if (! (period > 8) || v.position + 3.5 * period * 2 > (z.loop != Loop::off ? z.loopEnd : z.end)) return;
    constexpr int points = 96, tries = 24;
    const double gap = 2.0 * rate / hz / points;                    // dos ciclos
    float was[points];
    double energy = 0;
    for (int i = 0; i < points; ++i)
    {
        const int at = (int) (o.position + o.direction * i * gap * std::abs (o.step));
        was[i] = o.sample->at (0, at) + (o.sample->stereo ? o.sample->at (1, at) : 0.0f);
        energy += (double) was[i] * was[i];
    }
    const auto alike = [&] (double from)
    {
        double ab = 0, bb = 0;
        for (int i = 0; i < points; ++i)
        {
            const int at = (int) (from + i * gap * stepNew);
            const double b = v.sample->at (0, at) + (v.sample->stereo ? v.sample->at (1, at) : 0.0f);
            ab += was[i] * b;
            bb += b * b;
        }
        return bb > 0 && energy > 0 ? ab / std::sqrt (bb * energy) : 0.0;
    };
    double best = -2, where = v.position;
    for (int k = 0; k < tries; ++k) if (const double a = alike (v.position + period * k / tries); a > best) { best = a; where = v.position + period * k / tries; }
    for (double near : { -0.5, 0.5 }) if (const double at = where + near * period / tries, a = alike (at); at >= z.start && a > best) { best = a; where = at; }
    v.position = std::floor (where);
    tie.alike = std::max (tie.alike, (float) std::clamp (best, 0.0, 1.0));
}

int Engine::startLayers (int note, int channel, float velocity, Trigger why, float glideFrom, const float* p, Tie* tie)
{
    if (map == nullptr || note < 0 || note > 127) return 0;
    const int vel = std::clamp ((int) std::lround (velocity * 127.0f), 1, 127);
    const float chance = unit (rng), random = 2.0f * unit (rng) - 1.0f;
    const uint32_t seed = rng | 1u;
    const int limit = std::clamp ((int) std::lround (p[Param::voices]), 1, maxVoices);
    ++clock;
    int started = 0;

    for (int i = map->firstOf[(size_t) note]; i < map->firstOf[(size_t) note + 1] && started < maxLayers; ++i)
    {
        const int index = map->byKey[(size_t) i];
        const auto& z = map->zones[(size_t) index];
        if (z.switchKey >= 0 && z.switchKey != switchNow) continue;
        if (z.trigger != why || vel < z.lowVel || vel > z.highVel || chance < z.lowRandom || (chance >= z.highRandom && z.highRandom < 1.0f)) continue;
        if (z.seqLength > 1 && (int) (map->turns[(size_t) index]++ % (unsigned) z.seqLength) != z.seqPosition - 1) continue;

        // Los que se callan al tocar este grupo (un charles abierto y uno cerrado)
        if (z.group != 0)
            for (auto& v : voices)
                if (v.on && v.zone.offBy == z.group && v.age != clock && ! v.leaving) silence (v, 0.006f);

        // Sitio: primero lo que ya se está soltando, lo más flojo; si no, lo más antiguo. Nunca lo de esta misma nota
        for (;;)
        {
            int busy = 0;
            Voice* worst = nullptr;
            const auto rank = [] (const Voice& v) { return v.released ? (double) (v.amp.level * v.gain) - 1.0e6 : (double) v.age; };
            for (auto& v : voices)
                if (v.stays())
                {
                    ++busy;
                    if (v.age != clock && (worst == nullptr || rank (v) < rank (*worst))) worst = &v;
                }
            if (busy < limit || worst == nullptr) break;
            silence (*worst, 0.005f);
        }
        if (started == 0 && why == Trigger::attack) lastZone = index;
        begin (index, note, channel, velocity, why, glideFrom, p, random, seed, tie);
        ++started;
    }
    return started;
}

/** Una voz con esa zona, suene o no en esa tecla. */
void Engine::begin (int index, int note, int channel, float velocity, Trigger why, float glideFrom, const float* p, float random, uint32_t seed, Tie* tie)
{
    const auto& z = map->zones[(size_t) index];
    const auto* s = map->samples[(size_t) z.sample].get();
    auto& v = *freeVoice();
    v = {};
    v.on = true;
    v.sample = s;
    s->inUse.fetch_add (1);
    v.zone = z;
    v.index = index;
    v.alike = map->blend[(size_t) index];
    v.note = note;
    v.channel = channel;
    v.age = clock;
    v.velocity = velocity;
    v.random = random;
    v.rng = seed;
    v.gain = gainOf (z, note, velocity, p[velAmount] * 0.01f);
    if (why == Trigger::release && z.fall > 0) v.gain *= decibels (-z.fall * (float) ((double) (elapsed - struckAt[(size_t) (note + 128 * (channel - 1))]) / rate));
    v.pitchGoal = (float) note;
    v.pitch = glideFrom >= 0 ? glideFrom : v.pitchGoal;
    if (why == Trigger::release) v.zone.oneShot = true;
    if (v.zone.oneShot && (v.zone.loop == Loop::forward || v.zone.loop == Loop::alternate || v.zone.loop == Loop::sustain)) v.zone.loop = Loop::off;

    shape (v, p);
    for (auto* e : { &v.amp, &v.filter, &v.mod }) { e->stage = Envelope::attack; e->level = 0; }

    for (int l = 0; l < numLfos; ++l) v.lfoPhase[l] = p[lfo (l, lfoPhase)] / 360.0;

    // Dónde empieza: el principio de la zona y lo que mueva Start, por el mando o por la matriz
    float move = p[Param::start] * 0.01f;
    for (int r = 0; r < numRoutes; ++r)
        if ((int) std::lround (p[route (r, routeDest)]) == toStart)
        {
            const auto source = [&] (int which) -> float
            {
                switch (which)
                {
                    case fromVelocity:  return velocity;
                    case fromKey:       return (float) (note - 60) / 60.0f;
                    case fromRandom:    return 0.5f + 0.5f * random;
                    case fromWheel:     return wheel[(size_t) channel];
                    case fromBend:      return bend[(size_t) channel];
                    case fromPressure:  return press[(size_t) channel];
                    case fromSlide:     return slide[(size_t) channel];
                    case fromExpression: return expression[(size_t) channel];
                    case fromLfo1: case fromLfo2:
                        return freeTo[which - fromLfo1];
                    default:            return 0;
                }
            };
            const int via = (int) std::lround (p[route (r, routeVia)]);
            move += p[route (r, routeAmount)] * 0.01f * source ((int) std::lround (p[route (r, routeSource)])) * (via == noSource ? 1.0f : source (via));
        }
    const double size = z.end - z.start, skipped = std::clamp ((double) move, 0.0, 0.999) * size;
    v.direction = z.reverse ? -1 : 1;
    v.position = z.reverse ? z.end - 1 - skipped : z.start + std::floor (skipped);
    v.natural = z.reverse ? z.start == 0 : z.end >= s->length;
    const bool midway = z.reverse ? v.position < s->length - 1 : v.position > 0;
    v.entering = midway ? startFade : 0;
    if (tie != nullptr && why == Trigger::attack) join (v, *tie);

    control (v, p, 0, true);
    if (inChunk > 0) control (v, p, chunk - inChunk, false);         // si no, lo hace ya el tramo que empieza
}

/** Escuchar una zona sola, en su nota, aunque sea una toma que ahora no toca o de otra articulación. Va por su canal: no liga con nada ni calla a nadie. */
void Engine::tryZone (int index, float velocity, const float* p)
{
    for (auto& v : voices) if (v.on && v.channel == trying) silence (v, 0.006f);
    if (map == nullptr || index < 0 || index >= (int) map->zones.size() || map->zones[(size_t) index].sample < 0) return;
    const auto& z = map->zones[(size_t) index];
    ++clock;
    ++strikes;
    lastNote = std::clamp (z.root, z.lowKey, std::max (z.lowKey, z.highKey));
    lastVelocity = velocity;
    lastZone = index;
    begin (index, lastNote, trying, velocity, Trigger::attack, -1, p, 0, rng | 1u, nullptr);
}

void Engine::noteOn (int note, int channel, float velocity, const float* p)
{
    const auto id = (size_t) (note + 128 * (channel - 1));
    if (down[id]) noteOff (note, channel, p);
    if (map != nullptr && note >= map->switches.low && note <= map->switches.high && map->switches.low >= 0
         && std::any_of (map->zones.begin(), map->zones.end(), [note] (const Zone& z) { return z.switchKey == note; })) switchNow = note;
    const bool others = std::any_of (down.begin(), down.end(), [] (bool b) { return b; });
    const int mode = (int) std::lround (p[voiceMode]);
    down[id] = sounding[id] = true;
    struck[id] = velocity;
    struckAt[id] = elapsed;
    ++strikes;
    lastNote = note;
    lastVelocity = velocity;

    // Si el pedal aguantaba esta misma nota, la de antes se apaga como al volver a dar a una cuerda
    if (pedal[(size_t) channel - 1])
        for (auto& v : voices)
            if (v.on && v.note == note && v.channel == channel && ! v.zone.oneShot) silence (v, 0.12f);

    float from = -1;
    Tie tie;
    if (mode != poly)
    {
        if (numHeld < (int) stack.size()) stack[(size_t) numHeld++] = { note, channel, velocity };
        const Voice* newest = nullptr;
        for (auto& v : voices)
            if (v.stays() && ! v.zone.oneShot && v.channel != trying && (newest == nullptr || v.age > newest->age)) newest = &v;
        if (newest != nullptr && p[glide] > 0.5f) from = newest->pitch;

        if (mode == legato && others && newest != nullptr && ! newest->released)
        {
            // Si la nota nueva cae en las mismas zonas, la muestra sigue y solo cambia de tono
            const int vel = std::clamp ((int) std::lround (velocity * 127.0f), 1, 127);
            const auto age = newest->age;
            bool fits = true;
            for (auto& v : voices) if (v.stays() && v.age == age) fits = fits && v.index >= 0 && v.zone.plays (note, vel) && lasts (v, note);
            if (fits)
            {
                for (auto& v : voices)
                    if (v.stays() && v.age == age) { v.note = note; v.channel = channel; v.pitchGoal = (float) note; if (p[glide] <= 0.5f) v.pitch = v.pitchGoal; }
                return;
            }
            // Cae en otra muestra, o a esta se le acaba el sonido: se cruzan las dos, y la nueva entra ya sin su ataque
            tie = { newest, std::max (32, (int) (p[legatoTime] * 0.001 * rate)), std::clamp (p[legatoAttack] * 0.01f, 0.0f, 1.0f), from >= 0, 0 };
        }
        else for (auto& v : voices) if (v.on && ! v.zone.oneShot && ! v.leaving) silence (v, 0.006f);
    }

    const auto last_ = clock;                                       // las de antes de esta nota
    int began = startLayers (note, channel, velocity, Trigger::attack, from, p, tie.from != nullptr ? &tie : nullptr);
    began += startLayers (note, channel, velocity, others ? Trigger::legato : Trigger::first, from, p);
    if (tie.from == nullptr) return;
    for (auto& v : voices)
    {
        if (! v.on || v.zone.oneShot || v.leaving) continue;
        if (v.age > last_) { if (v.crossLeft > 0) v.alikeNext = tie.alike; continue; }
        if (began == 0) { silence (v, 0.012f); continue; }
        v.fade *= crossing (v);
        v.leaving = true;
        v.crossLeft = v.crossLength = tie.length;
        v.alikeNext = tie.alike;
        if (tie.slides) v.pitchGoal = (float) note;
    }
}

void Engine::releaseVoices (int note, int channel, const float* p)
{
    sounding[(size_t) (note + 128 * (channel - 1))] = false;
    for (auto& v : voices)
        if (v.on && ! v.released && ! v.leaving && v.note == note && v.channel == channel && ! v.zone.oneShot)
        {
            v.released = true;
            for (auto* e : { &v.amp, &v.filter, &v.mod }) leave (*e);
        }
    startLayers (note, channel, struck[(size_t) (note + 128 * (channel - 1))], Trigger::release, -1, p);
}

void Engine::noteOff (int note, int channel, const float* p)
{
    const auto id = (size_t) (note + 128 * (channel - 1));
    if (! down[id]) return;
    down[id] = false;

    if ((int) std::lround (p[voiceMode]) != poly)
    {
        const bool top = numHeld > 0 && stack[(size_t) numHeld - 1].note == note && stack[(size_t) numHeld - 1].channel == channel;
        int kept = 0;
        for (int i = 0; i < numHeld; ++i)
            if (stack[(size_t) i].note != note || stack[(size_t) i].channel != channel) stack[(size_t) kept++] = stack[(size_t) i];
        numHeld = kept;
        if (top && numHeld > 0)
        {
            // Se vuelve a la que seguía pulsada
            const auto back = stack[(size_t) --numHeld];
            const auto was = (size_t) (back.note + 128 * (back.channel - 1));
            const int note2 = lastNote; const float vel2 = lastVelocity;
            down[was] = false;
            down[id] = true;                                        // para que cuente como ligada
            noteOn (back.note, back.channel, back.velocity, p);
            down[id] = sounding[id] = false;
            lastNote = note2; lastVelocity = vel2; --strikes;
            return;
        }
        if (! top && kept > 0) { sounding[id] = false; return; }
    }

    if (! pedal[(size_t) channel - 1]) releaseVoices (note, channel, p);
}

void Engine::handle (const Midi& m, const float* p)
{
    const int channel = std::clamp (m.channel, 1, 16);
    if (m.type == Midi::tryZone) { tryZone (m.note, std::clamp (m.value, 0.0f, 1.0f), p); return; }
    if (m.type == Midi::stopTrying)
    {
        for (auto& v : voices)
            if (v.on && v.channel == trying && ! v.released) { v.released = true; for (auto* e : { &v.amp, &v.filter, &v.mod }) leave (*e); }
        return;
    }
    if (m.note < 0 || m.note > 127) return;
    switch (m.type)
    {
        case Midi::noteOn:      noteOn (m.note, channel, std::clamp (m.value, 0.0f, 1.0f), p); break;
        case Midi::noteOff:     noteOff (m.note, channel, p); break;
        case Midi::bend:        bend[(size_t) channel] = m.value; break;
        case Midi::slide:       slide[(size_t) channel] = m.value; break;
        case Midi::press:       press[(size_t) channel] = m.value; break;
        case Midi::notePress:   notePress[(size_t) m.note] = m.value; break;
        case Midi::wheel:       wheel[(size_t) channel] = m.value; break;
        case Midi::expression:  expression[(size_t) channel] = m.value; break;
        case Midi::sustain:
        {
            const bool on = m.value >= 0.5f;
            if (std::exchange (pedal[(size_t) channel - 1], on) && ! on)
                for (int n = 0; n < 128; ++n)
                    if (const auto id = (size_t) (n + 128 * (channel - 1)); sounding[id] && ! down[id]) releaseVoices (n, channel, p);
            break;
        }
        case Midi::allNotesOff:
            numHeld = 0;
            pedal.fill (false);
            down.fill (false);
            sounding.fill (false);
            for (auto& v : voices)
                if (v.on && ! v.released)
                {
                    v.released = true;
                    for (auto* e : { &v.amp, &v.filter, &v.mod }) leave (*e);
                }
            break;
        case Midi::tryZone: case Midi::stopTrying: break;           // ya vistos
        case Midi::allSoundOff:
            numHeld = 0;
            pedal.fill (false);
            down.fill (false);
            sounding.fill (false);
            for (auto& v : voices) if (v.on) silence (v, 0.005f);
            break;
    }
}

//==============================================================================
/** Una vez por tramo: los LFO que van por libre. */
void Engine::tick (const float* p)
{
    const double beats = chunk / rate * transport.bpm / 60.0;
    for (int l = 0; l < numLfos; ++l)
    {
        const int shape = (int) std::lround (p[lfo (l, lfoShape)]);
        const bool sync = p[lfo (l, lfoSync)] > 0.5f;
        const double length = noteBeats[std::clamp ((int) std::lround (p[lfo (l, lfoNote)]), 0, (int) std::size (noteBeats) - 1)];
        // Por libre no hay nota: de la matriz, solo lo que es de todo el teclado
        float octaves = 0;
        for (int r = 0; r < numRoutes; ++r)
            if ((int) std::lround (p[route (r, routeDest)]) == toLfoRate1 + l)
            {
                const auto source = [&] (int which) { return which == fromWheel ? wheel[1] : which == fromBend ? bend[1] : which == fromPressure ? press[1] : which == fromSlide ? slide[1] : which == fromExpression ? expression[1] : 0.0f; };
                const int via = (int) std::lround (p[route (r, routeVia)]);
                octaves += rateReach * p[route (r, routeAmount)] * 0.01f * source ((int) std::lround (p[route (r, routeSource)])) * (via == noSource ? 1.0f : source (via));
            }
        if (sync && transport.playing)  freePhase[l] = (beatNow + beats) / length;
        else if (sync)                  freePhase[l] += beats / length;
        else                            freePhase[l] += p[lfo (l, lfoRate)] * std::exp2 (octaves) * chunk / rate;
        freeTo[l] = waveAt (shape, freePhase[l] + p[lfo (l, lfoPhase)] / 360.0, (uint32_t) (77 + l));
    }
    beatNow += beats;

    // Si se ha movido una envolvente, lo que ya suena también le hace caso
    static constexpr int shapes[] = { ampA, ampH, ampD, ampS, ampR, fltA, fltD, fltS, fltR, modA, modD, modS, modR };
    bool moved = false;
    for (size_t i = 0; i < seenShape.size(); ++i) if (std::exchange (seenShape[i], p[shapes[i]]) != p[shapes[i]]) moved = true;
    if (moved) for (auto& v : voices) if (v.on && ! v.over) { const int amp = v.amp.held, filter = v.filter.held, mod = v.mod.held; shape (v, p); v.amp.held = std::min (amp, v.amp.held); v.filter.held = filter; v.mod.held = mod; }
}

/** Dónde estará la voz al acabar el tramo (left muestras más allá). Con left 0, dónde está ahora mismo. */
void Engine::control (Voice& v, const float* p, int left, bool first)
{
    const auto& z = v.zone;
    const float seconds = (float) left / (float) rate;

    for (int i = 0; i < left; ++i) { next (v.filter); next (v.mod); }

    float source[numSources] {};
    source[fromVelocity] = v.velocity;
    source[fromKey] = (float) (v.note - 60) / 60.0f;
    source[fromRandom] = v.random;
    source[fromWheel] = wheel[(size_t) v.channel];
    source[fromBend] = bend[(size_t) v.channel];
    source[fromPressure] = std::max (press[(size_t) v.channel], notePress[(size_t) v.note]);
    source[fromSlide] = slide[(size_t) v.channel];
    source[fromExpression] = expression[(size_t) v.channel];
    source[fromFilterEnv] = v.filter.level;
    source[fromModEnv] = v.mod.level;

    struct Route { int source, dest, via; float amount; } routes[numRoutes];
    for (int r = 0; r < numRoutes; ++r)
        routes[r] = { std::clamp ((int) std::lround (p[route (r, routeSource)]), 0, numSources - 1), std::clamp ((int) std::lround (p[route (r, routeDest)]), 0, numDests - 1),
                      std::clamp ((int) std::lround (p[route (r, routeVia)]), 0, numSources - 1), p[route (r, routeAmount)] * 0.01f };
    const auto sum = [&] (int dest)
    {
        float s = 0;
        for (auto& r : routes) if (r.dest == dest) s += r.amount * source[r.source] * (r.via == noSource ? 1.0f : source[r.via]);
        return s;
    };

    v.lfoTime += seconds;
    for (int l = 0; l < numLfos; ++l)
    {
        const float fadeIn = p[lfo (l, lfoFade)] * 0.001f, in = fadeIn > 0.001f ? std::min (1.0f, (float) v.lfoTime / fadeIn) : 1.0f;
        float now = freeTo[l];
        if (p[lfo (l, lfoTrigger)] > 0.5f)
        {
            if (left > 0)
            {
                const double length = noteBeats[std::clamp ((int) std::lround (p[lfo (l, lfoNote)]), 0, (int) std::size (noteBeats) - 1)];
                const double hz = p[lfo (l, lfoSync)] > 0.5f ? transport.bpm / 60.0 / length : p[lfo (l, lfoRate)] * std::exp2 (rateReach * sum (toLfoRate1 + l));
                v.lfoPhase[l] += hz * seconds;
            }
            now = waveAt ((int) std::lround (p[lfo (l, lfoShape)]), v.lfoPhase[l], v.rng + (uint32_t) l * 7919u);
        }
        source[fromLfo1 + l] = v.lfoValue[l] = now * in;
    }

    // El tono
    if (left > 0 && v.pitch != v.pitchGoal)
    {
        const float time = p[glide] * 0.001f;
        v.pitch = time < 0.001f || std::abs (v.pitchGoal - v.pitch) < 0.002f ? v.pitchGoal : v.pitch + (v.pitchGoal - v.pitch) * (1.0f - std::exp (-4.6f * seconds / time));
    }
    const double semitones = (v.pitch - z.root) * z.keyTrack * 0.01 + (z.tune + p[tune]) * 0.01 + std::lround (p[transpose]) + bend[(size_t) v.channel] * p[bendRange] + pitchReach * sum (toPitch);
    const double step = std::exp2 (std::clamp (semitones, -96.0, 96.0) / 12.0) * v.sample->rate / rate;

    // El nivel de cada lado
    const float side = std::clamp ((z.pan + p[pan]) * 0.01f + sum (toPan), -1.0f, 1.0f), angle = 0.25f * (float) pi * (1.0f + side);
    const float level = v.gain * (float) decibels (volumeReach * sum (toVolume));
    const float left_ = level * (side == 0 ? 1.0f : 1.41421356f * std::cos (angle)), right_ = level * (side == 0 ? 1.0f : 1.41421356f * std::sin (angle));

    // El filtro
    const bool wanted = p[filterOn] > 0.5f;
    const float hz = std::clamp (p[cutoff] * std::exp2 ((cutoffReach * (p[filterEnv] * 0.01f * v.filter.level + sum (toCutoff)) + (float) (v.note - 60) * p[filterKey] * 0.01f
                                                          - (1.0f - v.velocity) * 48.0f * p[filterVel] * 0.01f) / 12.0f), 16.0f, std::min (20000.0f, 0.49f * (float) rate));
    const Mix mix = mixOf (std::clamp ((int) std::lround (p[filterType]), 0, numFilterTypes - 1), std::clamp (p[resonance] * 0.01f + sum (toResonance), 0.0f, 1.0f));
    float goal[Voice::numSmooth];
    goal[0] = (float) std::tan (pi * hz / rate);
    goal[1] = mix.k[0];
    goal[2] = mix.k[1];
    for (int s = 0; s < 2; ++s)
        for (int i = 0; i < 3; ++i) goal[3 + 3 * s + i] = wanted ? mix.m[s][i] : i == 0 ? 1.0f : 0.0f;      // apagado: lo que entra, sale
    goal[9] = left_;
    goal[10] = right_;

    // Encender el filtro o cambiar de tipo, en 10 ms
    const int kind = wanted ? (int) std::lround (p[filterType]) : -1;
    if (first) v.kind = kind;
    else if (kind != v.kind) { v.kind = kind; v.turn = std::max (1, (int) (0.01 * rate / chunk)); }
    if (v.turn > 0 && left > 0)
    {
        for (int i = 3; i < 9; ++i) goal[i] = v.goal[i] + (goal[i] - v.goal[i]) / (float) v.turn;
        --v.turn;
    }

    if (first)
    {
        v.step = v.stepGoal = step;
        for (int i = 0; i < Voice::numSmooth; ++i) v.smooth[i] = v.goal[i] = goal[i];
        return;
    }
    v.step = v.stepGoal;
    v.stepMove = left > 0 ? (step - v.step) / left : 0;
    v.stepGoal = step;
    for (int i = 0; i < Voice::numSmooth; ++i)
    {
        v.smooth[i] = v.goal[i];
        v.goal[i] = goal[i];
        v.move[i] = left > 0 ? (goal[i] - v.smooth[i]) / (float) left : 0;
    }
    const auto passes = [&v] (int s) { return v.smooth[3 + 3 * s] == 1 && v.goal[3 + 3 * s] == 1 && v.smooth[4 + 3 * s] == 0 && v.goal[4 + 3 * s] == 0 && v.smooth[5 + 3 * s] == 0 && v.goal[5 + 3 * s] == 0; };
    for (int s = 0; s < 2; ++s)
    {
        v.stage[s] = ! passes (s);
        if (! v.stage[s]) for (auto& c : v.state[s]) c[0] = c[1] = 0;
    }
    choose (*v.sample, std::max (std::abs (v.step), std::abs (v.stepGoal)), v.level, v.cut);
    if (wanted) seenCutoff = hz;
}

//==============================================================================
/** Las siguientes n muestras tal como salen de la muestra. */
void Engine::fetch (Voice& v, float* L, float* R, int n)
{
    const auto& z = v.zone;
    const auto& s = *v.sample;
    const int size = z.loopEnd - z.loopStart;

    if (v.over) { std::fill (L, L + n, 0.0f); std::fill (R, R + n, 0.0f); return; }
    for (int i = 0; i < n; ++i)
    {
        const double at = v.position;
        float l = 0, r = 0;
        const bool crosses = z.crossfade > 0 && ! v.passed;
        const double into = ! crosses ? -1 : v.direction > 0 ? at - (z.loopEnd - z.crossfade) : z.loopStart + z.crossfade - at;     // cuánto se ha metido en el cruce
        if (z.loop == Loop::sustain && v.released && into < 0) v.passed = true;
        const bool loops = z.loop != Loop::off && ! v.passed;

        if (loops && z.loop != Loop::alternate && z.crossfade == 0)
        {
            const Fold fold { v.direction < 0 || v.looped, v.direction > 0 || v.looped, z.loopStart, z.loopEnd };
            take (s, at, v.level, v.cut, &fold, l, r);
        }
        else take (s, at, v.level, v.cut, nullptr, l, r);

        if (loops && into > 0)
        {
            float l2, r2;
            take (s, v.direction > 0 ? at - size : at + size, v.level, v.cut, nullptr, l2, r2);
            const float t = std::min (1.0f, (float) (into / z.crossfade)), a = 1.0f - t, k = 1.0f / std::sqrt (a * a + t * t + 2.0f * v.alike * a * t);
            l = (l * a + l2 * t) * k;
            r = (r * a + r2 * t) * k;
        }

        if (v.entering > 0)
        {
            const float g = eased (1.0f - (float) v.entering / (float) startFade);
            l *= g; r *= g;
            v.entering -= 1;
        }

        v.position += v.direction * v.step;
        v.step += v.stepMove;

        if (loops)
        {
            if (z.loop == Loop::alternate)
            {
                if (v.direction > 0 && v.position >= z.loopEnd - 1)  { v.position = std::max ((double) z.loopStart, 2.0 * (z.loopEnd - 1) - v.position); v.direction = -1; v.looped = true; }
                else if (v.direction < 0 && v.position < z.loopStart) { v.position = std::min ((double) z.loopEnd - 1, 2.0 * z.loopStart - v.position); v.direction = 1; v.looped = true; }
            }
            else if (v.direction > 0 && v.position >= z.loopEnd) { v.position = z.loopStart + std::fmod (v.position - z.loopStart, (double) size); v.looped = true; }
            else if (v.direction < 0 && v.position < z.loopStart) { v.position = z.loopEnd - std::fmod (z.loopEnd - v.position, (double) size); v.looped = true; }
        }
        else
        {
            const double rest = (v.direction > 0 ? z.end - at : at - z.start + 1) / std::max (1.0e-6, std::abs (v.step));
            if (! v.natural && rest < endFade) { const float g = eased ((float) (rest / endFade)); l *= g; r *= g; }
            if (rest <= 1.0) { v.over = true; v.ended = i; }
        }
        L[i] = l;
        R[i] = r;
        if (v.over)
        {
            for (int j = i + 1; j < n; ++j) L[j] = R[j] = 0;
            break;
        }
    }
}

void Engine::renderVoice (Voice& v, float* L, float* R, int n)
{
    alignas (16) float x[2][chunk];
    fetch (v, x[0], x[1], n);

    if (v.stage[0] || v.stage[1])
    {
        const int channels = v.sample->stereo ? 2 : 1;
        for (int c = 0; c < channels; ++c)
        {
            float w[9];
            std::copy (v.smooth, v.smooth + 9, w);
            for (int i = 0; i < n; ++i)
            {
                float y = x[c][i];
                for (int s = 0; s < 2; ++s)
                {
                    if (! v.stage[s]) continue;
                    auto& m = v.state[s][c];
                    const float g = w[0], k = w[1 + s], a1 = 1.0f / (1.0f + g * (g + k)), a2 = g * a1, a3 = g * a2;
                    const float v3 = y - m[1], v1 = a1 * m[0] + a2 * v3, v2 = m[1] + a2 * m[0] + a3 * v3;
                    m[0] = 2.0f * v1 - m[0];
                    m[1] = 2.0f * v2 - m[1];
                    y = w[3 + 3 * s] * y + w[4 + 3 * s] * v1 + w[5 + 3 * s] * v2;
                }
                x[c][i] = y;
                for (int j = 0; j < 9; ++j) w[j] += v.move[j];
            }
        }
        if (channels == 1) std::copy (x[0], x[0] + n, x[1]);
    }

    // El cruce con la voz de la que viene, o con la que llega
    if (v.crossLeft > 0 || v.leaving)
        for (int i = 0; i < n; ++i)
        {
            const float g = crossing (v);
            x[0][i] *= g;
            x[1][i] *= g;
            if (v.crossLeft > 0) --v.crossLeft;
        }

    float a = v.smooth[9], b = v.smooth[10];
    for (int i = 0; i < n; ++i)
    {
        if (i == v.ended)
        {
            // Se acaba la muestra: lo que aún resuena en el filtro se apaga en 15 ms
            v.amp.stage = v.stage[0] || v.stage[1] ? Envelope::release : Envelope::off;
            v.amp.drop = std::exp (-6.907755f / (0.015f * (float) rate));
            v.released = true;
            v.ended = -1;
            if (v.amp.stage == Envelope::off) { L[i] += x[0][i] * v.amp.level * v.fade * a; R[i] += x[1][i] * v.amp.level * v.fade * b; break; }
        }
        const float e = next (v.amp) * v.fade;
        if (v.fadeStep > 0) v.fade = std::max (0.0f, v.fade - v.fadeStep);
        L[i] += x[0][i] * e * a;
        R[i] += x[1][i] * e * b;
        a += v.move[9];
        b += v.move[10];
    }
    for (int i = 0; i < Voice::numSmooth; ++i) v.smooth[i] += v.move[i] * (float) n;
    if (v.amp.stage == Envelope::off || v.fade <= 0 || (v.leaving && v.crossLeft <= 0)) stop (v);
}

void Engine::render (float* L, float* R, int n, const float* p, const Transport& t)
{
    transport = t;
    if (t.playing && inChunk == 0) beatNow = t.beat;
    for (int done = 0; done < n;)
    {
        if (inChunk == 0)
        {
            if (t.playing) beatNow = t.beat + done / rate * t.bpm / 60.0;
            tick (p);
            const float goal = p[volume] <= -59.9f ? 0.0f : decibels (p[volume]);
            out = outGoal < 0 ? goal : outGoal;
            outMove = (goal - out) / (float) chunk;
            outGoal = goal;
            for (auto& v : voices) if (v.on) control (v, p, chunk, false);
        }
        const int m = std::min (n - done, chunk - inChunk);
        for (auto& v : voices) if (v.on) renderVoice (v, L + done, R + done, m);
        for (int i = 0; i < m; ++i)
        {
            L[done + i] *= out;
            R[done + i] *= out;
            out += outMove;
        }
        for (int i = 0; i < m; ++i) peak = std::max (peak, std::max (std::abs (L[done + i]), std::abs (R[done + i])));
        done += m;
        inChunk = (inChunk + m) % chunk;
        elapsed += m;
    }
}

void Engine::publish (Display& d)
{
    constexpr auto relaxed = std::memory_order_relaxed;
    int i = 0, sounds = 0;
    const Voice* newest = nullptr;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        ++sounds;
        if (newest == nullptr || v.age > newest->age) newest = &v;
        if (i >= Display::maxHeads) continue;
        d.heads[(size_t) i].zone.store (v.index, relaxed);
        d.heads[(size_t) i].position.store ((float) v.position, relaxed);
        d.heads[(size_t) i++].level.store (v.amp.level * v.fade, relaxed);
    }
    for (; i < Display::maxHeads; ++i) d.heads[(size_t) i].zone.store (-1, relaxed);
    d.numVoices.store (sounds, relaxed);
    d.lastNote.store (lastNote, relaxed);
    d.lastZone.store (lastZone, relaxed);
    d.lastVelocity.store (lastVelocity, relaxed);
    d.strikes.store (strikes, relaxed);
    d.switchNow.store (switchNow, relaxed);
    d.wheel.store (*std::max_element (wheel.begin(), wheel.end()), relaxed);
    d.cutoff.store (newest != nullptr ? seenCutoff : 0.0f, relaxed);
    for (int l = 0; l < numLfos; ++l) d.lfo[l].store (newest != nullptr ? newest->lfoValue[l] : freeTo[l], relaxed);
    d.peak.store (std::max (peak, d.peak.load (relaxed) * 0.9f), relaxed);
    peak = 0;
    uint64_t keys[2] {};
    for (size_t k = 0; k < down.size(); ++k) if (down[k]) keys[(k & 127) >> 6] |= 1ull << (k & 63);
    d.keys[0].store (keys[0], relaxed);
    d.keys[1].store (keys[1], relaxed);
}
}
