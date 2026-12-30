#include "OriginEngine.h"
#include "../Effects/FastMath.h"

#include <cstring>
#include <utility>

#if defined (_WIN32)
 // Solo estas dos, sin windows.h: trae macros con nombres corrientes (near, far, small…)
 extern "C" __declspec (dllimport) void* __stdcall VirtualAlloc (void*, size_t, unsigned long, unsigned long);
 extern "C" __declspec (dllimport) int __stdcall VirtualFree (void*, size_t, unsigned long);
#else
 #include <sys/mman.h>
#endif

namespace valley::origin2
{
namespace fast = valley::fx::fast;

namespace
{
    constexpr float voiceScale = 0.708f;        // una voz con un oscilador a 0 dB y Volume a 0: −12 dBFS eficaces
    constexpr double twoTo32 = 4294967296.0;
    constexpr float pi = 3.14159265f;

    float dbToGain (float db)                   { return db <= -59.95f ? 0.0f : fast::dbToGain (db); }
    float clamp (float x, float a, float b)     { return x < a ? a : (x > b ? b : x); }
    float smooth (float x)                      { return x * x * (3.0f - 2.0f * x); }

    /** tan (x) hasta 1,5: el corte del filtro, sin llamar a la biblioteca. */
    float fastTan (float x)
    {
        const float x2 = x * x;
        return x * (945.0f - x2 * (105.0f - x2)) / (945.0f - x2 * (420.0f - 15.0f * x2));
    }

    /** Un número al azar de −1 a 1 que depende solo de la semilla y del ciclo. */
    float dice (uint32_t seed, int64_t cycle)
    {
        uint32_t h = seed * 2654435761u ^ (uint32_t) (cycle * 1664525 + 1013904223);
        h ^= h >> 15; h *= 2246822519u; h ^= h >> 13; h *= 3266489917u; h ^= h >> 16;
        return (float) (h >> 8) * (2.0f / 16777216.0f) - 1.0f;
    }

    int choice (float v)                        { return (int) (v + 0.5f); }
    /** Un tope sin esquina: hasta top − knee no toca nada, y desde ahí llega a top doblando. */
    float upTo (float x, float top, float knee)
    {
        const float over = x - (top - knee);
        return over <= 0 ? x : (over >= 2.0f * knee ? top : x - over * over / (4.0f * knee));
    }
    float noteValue (int note)                  { return clamp ((float) (note - 60) / 60.0f, -1.0f, 1.0f); }
    /** Los trozos se calculan de cuatro en cuatro. */
    constexpr int up4 (int n)                   { return (n + 3) & ~3; }

    /** Los mandos que cambian el nivel de algo: van a su sitio en unos 10 ms, sin esquinas. */
    constexpr auto slowParams = []
    {
        constexpr int each[] = { oscPosition, oscLevel, oscPan, oscWidth, oscModAmount, oscWarpAmount, oscFold, partials, tilt, oddEven, focus }, 
                      common[] = { subLevel, flt (0, fltRes), flt (0, fltDrive), flt (0, fltMix), flt (0, fltMorph), flt (1, fltRes), flt (1, fltDrive), flt (1, fltMix), flt (1, fltMorph),
                                   satDrive, satBias, satTone, satDynamics, satMix, satOutput, satProtect, volume };
        std::array<int, std::size (each) * numOscs + std::size (common)> list {};
        size_t n = 0;
        for (int o = 0; o < numOscs; ++o) for (int i : each) list[n++] = osc (o, i);
        for (int i : common) list[n++] = i;
        return list;
    }();

    /** Lo que se gasta como mucho en todo lo que suena a la vez: 700 son un 34 % de un núcleo del servidor donde se mide, a 48 kHz (algo más en la CI de Windows).
        Con mucho unison o muchos granos caben menos voces, y se dice en la ventana. */
    constexpr float budget = 700.0f;
}

/** Si ese origen va a los dos lados del cero ahora mismo (un LFO, según su polaridad). El secuenciador, como Via, deja pasar lo que tenga por encima de cero. */
static bool goesBoth (int source, const float* p)
{
    return source >= fromLfo && source < fromEnv ? p[lfo (source - fromLfo, lfoPolarity)] < 0.5f : goesBothWays (source) && source != fromSeq;
}

//==============================================================================
bool Midi::read (const uint8_t* data, int size, int at, Midi& m)
{
    if (size < 2 || data[0] < 0x80 || data[0] >= 0xf0) return false;
    const int d1 = data[1] & 127, d2 = size > 2 ? data[2] & 127 : 0;
    m = { noteOn, at, (data[0] & 15) + 1, d1, (float) d2 / 127.0f };
    switch (data[0] & 0xf0)
    {
        case 0x90: if (d2 == 0) m.type = noteOff; return true;
        case 0x80: m.type = noteOff; return true;
        case 0xa0: m.type = notePress; return true;
        case 0xd0: m.type = press; m.value = (float) d1 / 127.0f; return true;
        case 0xe0: { const int w = d1 + (d2 << 7) - 8192; m.type = bend; m.value = (float) w / (w < 0 ? 8192.0f : 8191.0f); return true; }
        case 0xb0:
            switch (d1)
            {
                case 1:   m.type = wheel; return true;
                case 64:  m.type = sustain; return true;
                case 74:  m.type = slide; return true;
                case 120: m.type = allSoundOff; return true;
                case 123: m.type = allNotesOff; return true;
                default:  return false;
            }
        default: return false;
    }
}

//==============================================================================
float Envelope::bend (float t, float curve)
{
    const float a = curve * 0.09f;
    return std::abs (a) < 0.01f ? t : (1.0f - std::exp (-a * t)) / (1.0f - std::exp (-a));
}

float Envelope::unbend (float y, float curve)
{
    const float a = curve * 0.09f;
    return std::abs (a) < 0.01f ? y : -std::log (std::max (1.0e-6f, 1.0f - y * (1.0f - std::exp (-a)))) / a;
}

float Envelope::advance (float seconds, const float* p)
{
    const float sustainLevel = p[envSustain] * 0.01f;
    float left = seconds * 1000.0f;             // en ms, como los mandos
    if (stage == attack)
    {
        const float rest = (1.0f - time) * p[envAttack];
        if (left >= rest) { left -= rest; stage = decay; time = 0; level = 1; }
        else              { time += left / p[envAttack]; left = 0; level = bend (time, p[envAttackCurve]); }
    }
    if (stage == decay && left > 0)
    {
        time += left / p[envDecay];
        if (time >= 1) stage = sustain;
        else level = 1.0f + (sustainLevel - 1.0f) * bend (time, p[envDecayCurve]);
    }
    else if (stage == decay && time > 0) level = 1.0f + (sustainLevel - 1.0f) * bend (time, p[envDecayCurve]);
    if (stage == sustain) level = sustainLevel;
    if (stage == release)
    {
        time += left / p[envRelease];
        if (time >= 1) { stage = off; level = 0; time = 0; }
        else level = from * (1.0f - bend (time, p[envReleaseCurve]) * smooth (std::min (1.0f, time * std::max (1.0f, p[envRelease] / 1.5f))));    // 1,5 ms para empezar a bajar
    }
    return level;
}

//==============================================================================
void HalfBand::run (const float* older, const float* newer, float* out)
{
    // Dos cadenas de pasatodo a la vez: la de las muestras pares y la de las impares. Los números salen de la fórmula del filtro elíptico simétrico
    static const f4 c[5] = { { 0.02889567539f, 0.02889567539f, 0.1093429141f, 0.1093429141f }, { 0.225391803f, 0.225391803f, 0.35776087f, 0.35776087f },
                             { 0.4899183325f, 0.4899183325f, 0.6112737763f, 0.6112737763f }, { 0.7174068607f, 0.7174068607f, 0.8086885532f, 0.8086885532f },
                             { 0.8886500069f, 0.8886500069f, 0.9628586982f, 0.9628586982f } };
    f4 x (newer[0], newer[1], older[0], older[1]);
    for (int i = 0; i < 5; ++i)
    {
        const f4 y = c[i] * (x - memory[i + 1]) + memory[i];
        memory[i] = x;
        x = y;
    }
    memory[5] = x;
    float v[4];
    x.store (v);
    out[0] = 0.5f * (v[0] + v[2]);
    out[1] = 0.5f * (v[1] + v[3]);
}

void ShortHalfBand::run (const float* older, const float* newer, float* out)
{
    static const f4 c[2] = { { 0.04245470987f, 0.04245470987f, 0.1707398505f, 0.1707398505f }, { 0.3933198932f, 0.3933198932f, 0.7457135887f, 0.7457135887f } };
    f4 x (newer[0], newer[1], older[0], older[1]);
    for (int i = 0; i < 2; ++i)
    {
        const f4 y = c[i] * (x - memory[i + 1]) + memory[i];
        memory[i] = x;
        x = y;
    }
    memory[2] = x;
    float v[4];
    x.store (v);
    out[0] = 0.5f * (v[0] + v[2]);
    out[1] = 0.5f * (v[1] + v[3]);
}

//==============================================================================
void Engine::Lines::fit (size_t n)
{
    if (n == size) return;
   #if defined (_WIN32)
    if (data != nullptr) VirtualFree (data, 0, 0x8000 /* MEM_RELEASE */);
    data = n > 0 ? static_cast<float*> (VirtualAlloc (nullptr, n * sizeof (float), 0x3000 /* MEM_COMMIT | MEM_RESERVE */, 4 /* PAGE_READWRITE */)) : nullptr;
   #else
    if (data != nullptr) munmap (data, size * sizeof (float));
    void* const got = n > 0 ? mmap (nullptr, n * sizeof (float), PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0) : MAP_FAILED;
    data = got != MAP_FAILED ? static_cast<float*> (got) : nullptr;
   #endif
    size = data != nullptr ? n : 0;
}

void Engine::prepare (double sampleRate)
{
    rate = sampleRate;
    chainPlan = {};
    chainPlan.lineLength = (int) (rate * 2 * maxOver / lowestComb) + 8;
    chainPlan.tankLength = chainPlan.lineLength * mostStrings;
    combs.fit ((size_t) (chainPlan.tankLength * 2 * numFilters) * (voices.size() + 1));
    for (int d = 1; d < numDests; ++d)
        ranges[(size_t) d] = d == toPitch ? Range { -0.5f * pitchSpan, 0.5f * pitchSpan, 1.0f } : destParam (d) < 0 ? Range() : Range::of (params()[(size_t) destParam (d)]);
    rack.prepare (rate);
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v = {};
    nobody = {};
    size_t line = 0;
    for (size_t i = 0; combs.data != nullptr && i <= voices.size(); ++i)
        for (auto& l : (i < voices.size() ? voices[i] : nobody).lines) l.data = combs.data + 2 * (size_t) chainPlan.tankLength * line++;
    plans = {};
    was = {};
    settling.fill (0);
    plansPending = true;
    channels.fill ({});
    latest = {};
    for (size_t l = 0; l < freeLfos.size(); ++l) freeLfos[l] = { 0.0, (uint32_t) (l * 977 + 31) };
    numKeys = active = tail = 0;
    counter = 0;
    seeds = 1;
    lastPitch = 60;
    down.reset();
    first.reset();
    dcL = dcR = peak = 0;
    peakHold = 0;
    outGain = -1;                               // el primer volumen entra sin rampa
    for (auto* c : { &chainPlan.filters[0], &chainPlan.filters[1], &chainPlan.curve }) c->fade = 1;
    emptyBus();
    fresh = true;
    rack.reset();
    freeSeq = 0;
    followed.fill (0);
    follow = 0;
    clock = 0;
    lastSrc.fill (0);
    preGain = 1;
    fxPending = true;
    fxOffset.fill (0);
}

void Engine::emptyBus()
{
    high.fill (f4 (0.0f));
    straight.fill (f4 (0.0f));
    busL.fill (0);
    busR.fill (0);
}

void Engine::setOversampling (int factor)
{
    wantedOver = factor >= 4 ? 4 : 2;
    if (wantedOver == over) return;
    over = wantedOver;
    for (auto& v : voices) v.on = false;
    active = 0;
    down.reset();
    first.reset();
    emptyBus();
}

void Engine::setTable (int o, const Table* t)
{
    if (tables[(size_t) o] == t) return;
    tables[(size_t) o] = t;
}

//==============================================================================
float Engine::lfoWave (int shape, double phase)
{
    const auto t = (float) (phase - std::floor (phase));
    switch (shape)
    {
        case triangle: return t < 0.25f ? 4 * t : (t < 0.75f ? 2 - 4 * t : 4 * t - 4);
        case sawUp:    return 2 * t - 1;
        case sawDown:  return 1 - 2 * t;
        case square:   return t < 0.5f ? 1.0f : -1.0f;
        default:       return std::sin (2 * pi * t);
    }
}

float Engine::curvePlace (int l, double turns, int trigger) const
{
    const auto& c = curves[(size_t) l];
    // Con punto de bucle, la primera vuelta va entera, como una envolvente, y después repite desde ahí
    if (trigger == perNote && c.loop > 0 && c.loop < c.size - 1 && turns >= 1.0)
    {
        const double from = c.points[(size_t) c.loop].x, long_ = 1.0 - from;
        if (long_ > 1.0e-4) return (float) (from + std::fmod (turns - 1.0, long_));
    }
    return (float) (turns - std::floor (turns));
}

float Engine::lfoValue (int l, const LfoState& s, const float* p) const
{
    const bool once = choice (p[lfo (l, lfoTrigger)]) == oneShot;
    const double at = (once ? std::min (s.phase, 1.0 - 1.0e-9) : s.phase) + p[lfo (l, lfoPhase)] / 360.0;
    const int shape = choice (p[lfo (l, lfoShape)]);
    float v;
    if (shape == sampleHold || shape == smoothRandom)
    {
        const double cycle = std::floor (at);
        v = dice (s.seed, (int64_t) cycle);
        if (shape == smoothRandom) v += (dice (s.seed, (int64_t) cycle + 1) - v) * smooth ((float) (at - cycle));
    }
    else if (shape == drawn) v = curves[(size_t) l].at (curvePlace (l, at, choice (p[lfo (l, lfoTrigger)])));
    else v = lfoWave (shape, at);
    return p[lfo (l, lfoPolarity)] > 0.5f ? 0.5f + 0.5f * v : v;
}

double Engine::lfoRate (int l, const float* p, float offset) const
{
    if (p[lfo (l, lfoSync)] > 0.5f)
        return bpm / (60.0 * rate * beatLengths[choice (p[lfo (l, lfoBeats)])]) * (offset != 0.0f ? fast::exp2 (6.0f * offset) : 1.0f);
    const int d = toLfoRate + l;
    return (touched[(size_t) d] ? ranges[(size_t) d].from (base.knob[(size_t) d] + offset) : p[lfo (l, lfoHz)]) / rate;
}

double Engine::seqRate (const float* p) const    { return bpm / (60.0 * rate * beatLengths[choice (p[seqBeats])]); }

float Engine::seqValue (double place, const float* p)
{
    const int length = std::max (1, choice (p[seqLength]));
    const double pair = std::floor (place * 0.5), in = place - 2.0 * pair, split = 1.0 + 0.0066667 * p[seqSwing];       // al 100 %, dos tercios largos
    const bool second = in >= split;
    const auto inside = (float) (second ? (in - split) / (2.0 - split) : in / split);
    const auto step = (int64_t) (2.0 * pair) + (second ? 1 : 0);
    const auto of = [&] (int64_t s) { return 0.01f * p[seqStep0 + (int) (((s % length) + length) % length)]; };
    const float to = of (step), glide = std::max (0.02f, 0.01f * p[seqGlide]);         // nunca en seco: eso es un clic
    if (inside >= glide || step == 0) return to;
    const float from = of (step - 1);
    return from + (to - from) * smooth (inside / glide);
}

void Engine::pan (float amount, float gain, float& left, float& right)
{
    if (amount == 0.0f) { left = right = gain; return; }
    const float angle = (clamp (amount * 0.01f, -1.0f, 1.0f) + 1.0f) * 0.25f * pi;
    left = gain * 1.41421356f * std::cos (angle);
    right = gain * 1.41421356f * std::sin (angle);
}

//==============================================================================
Engine::Voice* Engine::newest()
{
    Voice* best = nullptr;
    for (int i = 0; i < numVoices; ++i)
        if (auto& v = voices[(size_t) i]; v.on && ! v.dying && (best == nullptr || v.order > best->order)) best = &v;
    return best;
}

/** Se apaga en 5 ms sin moverse de su sitio. */
void Engine::fadeOut (Voice& v)
{
    if (! v.on || v.dying) return;
    v.dying = true;
    v.held = v.sustained = false;
    v.kill = 1;
}

/** La voz se apaga en 5 ms en otro sitio, y el suyo queda libre. */
void Engine::steal (Voice& v)
{
    Voice* to = &voices[(size_t) numVoices];
    for (int i = numVoices; i < numVoices + numDying; ++i)
    {
        auto& d = voices[(size_t) i];
        if (! d.on) { to = &d; break; }
        if (d.kill < to->kill) to = &d;
    }
    if (! to->on) ++active;                     // la voz robada cuenta aparte de la que la sustituye
    const auto spare = to->lines;
    *to = v;
    v.lines = spare;
    fadeOut (*to);
    v.on = false;
    --active;
}

/** Un sitio para una nota nueva: libre, la más floja de las que se están soltando o la más antigua. Nunca la recién tocada. */
Engine::Voice* Engine::weakest()
{
    Voice *quiet = nullptr, *oldest = nullptr;
    for (int i = 0; i < numVoices; ++i)
    {
        auto& v = voices[(size_t) i];
        if (! v.on || v.dying) continue;
        if (v.envs[0].stage == Envelope::release && (quiet == nullptr || v.envs[0].level * v.velocity < quiet->envs[0].level * quiet->velocity)) quiet = &v;
        if (oldest == nullptr || v.order < oldest->order) oldest = &v;
    }
    return quiet != nullptr ? quiet : oldest;
}

float Engine::load() const
{
    float sum = 0;
    for (auto& v : voices) if (v.on && ! v.dying) sum += costOf (v.note);
    return sum;
}

Engine::Voice& Engine::allocate (int note, const float* p)
{
    const int most = (int) clamp (p[polyphony] + 0.5f, 1.0f, (float) numVoices);
    int sounding = 0;
    Voice* empty = nullptr;
    for (int i = 0; i < numVoices; ++i)
    {
        auto& v = voices[(size_t) i];
        if (! v.on) { empty = &v; continue; }
        if (v.dying) { if (empty == nullptr || (empty->on && v.kill < empty->kill)) empty = &v; continue; }
        ++sounding;
    }
    if (sounding < most && empty != nullptr && (sounding == 0 || load() + costOf (note) <= budget))
    {
        if (empty->on) steal (*empty);          // la que menos le quedaba por apagarse: acaba en otro sitio
        return *empty;
    }
    auto& chosen = *weakest();
    steal (chosen);
    return chosen;
}

void Engine::start (const Key& key, const float* p, bool gliding)
{
    if (plansPending) planOscillators (p);      // la primera nota puede llegar antes que el primer bloque
    auto& v = allocate (key.note, p);
    renew (v);
    v.on = v.held = true;
    v.note = key.note;
    v.channel = key.channel;
    v.velocity = key.velocity;
    v.order = ++counter;
    v.rng.s = (0x9e3779b9u ^ (++seeds * 2654435761u)) | 1u;
    for (int i = 0; i < 4; ++i) v.rng.uni();
    v.random = v.rng.bi();
    v.glideFrom = gliding ? lastPitch : key.note;
    v.glideTime = gliding && p[glide] > 0 ? 0.0f : 1.0f;
    v.pitch = v.glideTime < 1 ? v.glideFrom : key.note;
    for (size_t l = 0; l < v.lfos.size(); ++l) v.lfos[l] = { 0.0, (uint32_t) (seeds * 7919u + l * 104729u) };
    for (int e = 0; e < numEnvs; ++e) v.envs[(size_t) e].start (p[env (e, envAttackCurve)]);
    Rng own;
    own.seed (seeds * 6271u + 5u);
    for (auto& x : v.vary) x = 0.5f * (own.bi() + own.bi());
    for (auto& w : v.wander) { w.rng.seed ((uint32_t) (own.uni() * 1.0e6f)); w.advance (0); w.at = w.rng.uni(); }
    for (int o = 0; o < numOscs; ++o)
    {
        const auto& plan = plans[(size_t) o];
        const double turn = p[osc (o, oscPhase)] / 360.0 + p[osc (o, oscRandom)] * 0.01 * v.rng.uni() + 0.005 * p[variance] * v.vary[3] * (1 + o);
        // Con semilla, los mismos granos cada vez que se toca esa nota; con cero, otros
        const uint32_t grains = plan.seed > 0 ? (uint32_t) plan.seed * 7717u + (uint32_t) key.note * 131u + (uint32_t) o : seeds * 15485863u + (uint32_t) o;
        v.oscs[(size_t) o].start (plan, (uint32_t) (int64_t) ((turn - std::floor (turn)) * (twoTo32 - 1)), p[osc (o, oscRandom)] * 0.01f, seeds * 40503u + (uint32_t) o * 977u, grains);
    }
    v.subPhase = (uint32_t) (int64_t) (p[subPhase] / 360.0 * (twoTo32 - 1));
    v.subOn = p[subOn] > 0.5f ? 1.0f : 0.0f;
    v.subLoud = subHeard ? 1.0f : 0.0f;
    const bool inSeries = choice (p[filterLink]) == serial;
    for (int m = 0; m < numModSources; ++m)
        for (int w = 0; w < numWays; ++w) v.sent[(size_t) m][(size_t) w] = goes (m < numOscs ? plans[(size_t) m].route : choice (p[subRoute]), w, inSeries) ? 1.0f : 0.0f;
    for (int f = 0; f < numFilters; ++f) v.filterOn[(size_t) f] = p[flt (f, fltOn)] > 0.5f ? 1.0f : 0.0f;
    for (int f = 0; f < numFilters; ++f) v.hollow[(size_t) f] = choice (p[flt (f, fltModel)]) == combMinus ? 1.0f : 0.0f;
    v.serial = inSeries ? 1.0f : 0.0f;
    v.satOn = p[satOn] > 0.5f ? 1.0f : 0.0f;
    v.autoTrim = p[satAuto] > 0.5f ? 1.0f : 0.0f;
    v.warm = choice (p[satType]) == warmSat ? 1.0f : 0.0f;
    v.folding = choice (p[satType]) == foldSat ? 1.0f : 0.0f;
    ++active;
    lastPitch = key.note;
    latest = { key.velocity, noteValue (key.note), v.random, key.channel };
}

void Engine::release (Voice& v)
{
    v.held = v.sustained = false;
    for (auto& e : v.envs) e.stop();
}

void Engine::dropKey (int note, int channel)
{
    for (int i = 0; i < numKeys; ++i)
        if (keys[(size_t) i].note == note && keys[(size_t) i].channel == channel)
        {
            for (int j = i + 1; j < numKeys; ++j) keys[(size_t) j - 1] = keys[(size_t) j];
            --numKeys;
            return;
        }
}

void Engine::releaseKey (int note, int channel, const float* p)
{
    dropKey (note, channel);
    const bool pedal = channels[(size_t) channel].pedal;

    if (choice (p[mode]) != poly)
    {
        auto* v = newest();
        if (v == nullptr || ! v->held || v->note != note || v->channel != channel) return;
        if (numKeys > 0)
        {
            // Queda otra tecla puesta: se vuelve a ella
            const auto back = keys[(size_t) numKeys - 1];
            if (choice (p[mode]) == legato)
            {
                v->glideFrom = v->pitch;
                v->glideTime = p[glide] > 0 ? 0.0f : 1.0f;
                v->note = back.note;
                v->channel = back.channel;
                lastPitch = back.note;
            }
            else { lastPitch = v->pitch; fadeOut (*v); start (back, p, true); }
            return;
        }
        if (pedal) v->sustained = true; else release (*v);
        return;
    }

    for (int i = 0; i < numVoices; ++i)
        if (auto& v = voices[(size_t) i]; v.on && v.held && ! v.sustained && v.note == note && v.channel == channel)
        {
            if (pedal) v.sustained = true; else release (v);
        }
}

void Engine::handle (const Midi& m, const float* p)
{
    if (m.channel < 1 || m.channel > 16) return;
    auto& c = channels[(size_t) m.channel];
    switch (m.type)
    {
        case Midi::noteOn:
        {
            ++notes;
            const Key key { m.note, m.channel, m.value };
            dropKey (m.note, m.channel);
            const int how = choice (p[mode]);
            const bool overlap = numKeys > 0;
            if (numKeys < (int) keys.size()) keys[(size_t) numKeys++] = key;
            if (how == poly)
            {
                // La misma tecla otra vez (con el pedal puesto): la de antes se suelta
                for (int i = 0; i < numVoices; ++i)
                    if (auto& v = voices[(size_t) i]; v.on && v.held && v.note == m.note && v.channel == m.channel) release (v);
                start (key, p, counter > 0);
                break;
            }
            auto* v = newest();
            if (how == legato && v != nullptr && v->held && overlap)
            {
                v->glideFrom = v->pitch;
                v->glideTime = p[glide] > 0 ? 0.0f : 1.0f;
                v->note = m.note;
                v->channel = m.channel;
                v->sustained = false;
                latest.note = noteValue (m.note);
                latest.channel = m.channel;
                lastPitch = m.note;
                break;
            }
            if (v != nullptr) lastPitch = v->pitch;
            for (auto& x : voices) fadeOut (x);
            start (key, p, overlap);
            break;
        }
        case Midi::noteOff:     releaseKey (m.note, m.channel, p); break;
        case Midi::bend:        c.bend = m.value; break;
        case Midi::slide:       c.slide = m.value; break;
        case Midi::press:       c.press = m.value; break;
        case Midi::wheel:       c.wheel = m.value; break;
        case Midi::notePress:
            for (auto& v : voices) if (v.on && ! v.dying && v.note == m.note && v.channel == m.channel) v.press = m.value;
            break;
        case Midi::sustain:
            c.pedal = m.value >= 0.5f;
            if (! c.pedal) for (auto& v : voices) if (v.on && v.sustained && v.channel == m.channel) release (v);
            break;
        case Midi::allNotesOff:
            numKeys = 0;
            for (auto& v : voices) if (v.on && ! v.dying) release (v);
            break;
        case Midi::allSoundOff:
            numKeys = 0;
            for (auto& v : voices) fadeOut (v);
            break;
    }
}

//==============================================================================
void Engine::begin (const float* p, const Clock& clock_)
{
    bpm = clock_.bpm > 1 ? clock_.bpm : 120;
    numSlots = 0;
    touched.fill (false);
    used.fill (false);
    for (int r = 0; r < numRoutes; ++r)
    {
        const Slot s { choice (p[route (r, routeSource)]), choice (p[route (r, routeDest)]), choice (p[route (r, routeVia)]), p[route (r, routeAmount)] * 0.01f, p[route (r, routeCurve)],
                       goesBoth (choice (p[route (r, routeVia)]), p) };
        if (p[route (r, routeOn)] < 0.5f || s.source == noSource || s.dest == noDest || s.amount == 0.0f) continue;
        slots[(size_t) numSlots++] = s;
        used[(size_t) s.source] = used[(size_t) s.via] = touched[(size_t) s.dest] = true;
    }
    // Un LFO libre es de todas las notas: su Rate lo mueve lo que también es de todas (macros, controles MIDI y la última nota)
    freeOffset.fill (0);
    for (int i = 0; i < numSlots; ++i)
        if (const auto& s = slots[(size_t) i]; s.dest >= toLfoRate && s.dest < toVolume) freeOffset[(size_t) (s.dest - toLfoRate)] += push (s, [&] (int x) { return common (x, p); });

    planOscillators (p);

    const bool calm = fresh;                    // recién preparado, o en silencio: lo que cambie entra ya puesto
    if (fresh) for (int i : slowParams) lately[(size_t) i] = ahead[(size_t) i] = p[i];
    fresh = false;
    gliding = std::any_of (slowParams.begin(), slowParams.end(), [&] (int i) { return lately[(size_t) i] != p[i] || ahead[(size_t) i] != p[i]; });
    measure (p, base);

    for (int l = 0; l < numLfos; ++l) curveBoxes[(size_t) l].read (curves[(size_t) l], curvesSeen[(size_t) l]);
    for (int f = 0; f < numFilters; ++f) drawingBoxes[(size_t) f].read (drawings[(size_t) f], drawingsSeen[(size_t) f]);
    for (int l = 0; l < numLfos; ++l)
        if (clock_.playing && p[lfo (l, lfoSync)] > 0.5f)
        {
            freeLfos[(size_t) l].phase = clock_.beat / beatLengths[choice (p[lfo (l, lfoBeats)])];
            freeOffset[(size_t) l] = 0;         // con la canción, manda la canción
        }
    if (clock_.playing) freeSeq = clock_.beat / beatLengths[choice (p[seqBeats])];

    // Otro filtro u otra curva: suenan los dos mientras se cruzan
    const float leave = active > 0 && ! calm ? 0.0f : 1.0f;         // si no, una nota en la primera muestra de la canción empezaba con el filtro de antes
    for (int f = 0; f < numFilters; ++f)
        if (auto& c = chainPlan.filters[f]; choice (p[flt (f, fltModel)]) != c.now && (c.fade >= 1 || calm))
        {
            const int wanted = choice (p[flt (f, fltModel)]);
            if (isComb (wanted) && isComb (c.now)) { c.now = wanted; continue; }        // la misma línea: el signo y el largo se mueven poco a poco
            c = { wanted, c.now, leave, leave < 1 && usesLine (wanted) && usesLine (c.now) };
            for (auto& v : voices)
            {
                if (auto& line = v.lines[(size_t) f]; usesLine (wanted) && ! c.byTurns)
                {
                    line.empty();
                    line.owner = -1;
                    if (calm || v.fresh) line.eased = CombLine::always;      // la nota que empieza ahora entra entera
                }
                auto& poles = v.chain.poles[f];
                std::copy_n (poles[0], std::size (poles[0]), poles[1]);
                for (auto& x : poles[0]) x = {};
                // El que llega empieza donde ya están los mandos de esta voz
                auto& moves = v.moves.filters[f].model;
                moves[1] = moves[0];
                moves[0].used = 0;
                v.leaving[(size_t) f] = v.tuned[(size_t) f].morph;
                if (v.on && ! v.fresh) aimModel (wanted, v.tuned[(size_t) f], (float) (rate * 2 * over), moves[0], 0, 0, true, &drawings[(size_t) f]);
            }
        }
    if (auto& c = chainPlan.curve; choice (p[satType]) != c.now && (c.fade >= 1 || calm))
    {
        c = { choice (p[satType]), c.now, leave };
        for (auto& v : voices) std::copy_n (v.chain.bent[0], std::size (v.chain.bent[0]), v.chain.bent[1]);
    }
}

float Engine::common (int source, const float* p) const
{
    const auto& c = channels[(size_t) latest.channel];
    if (source >= fromMacro && source < fromVelocity) return p[macro0 + source - fromMacro] * 0.01f;
    switch (source)
    {
        case fromSeq:      return seqValue (freeSeq, p);
        case fromFollower: return follow;
        case fromVelocity: return latest.velocity;
        case fromNote:     return latest.note;
        case fromRandom:   return latest.random;
        case fromWheel:    return c.wheel;
        case fromPressure: return c.press;
        case fromSlide:    return c.slide;
        case fromBend:     return c.bend;
        default:           return 0;            // ENV y LFO son de cada nota
    }
}

/** El mapa de los osciladores: qué es cada uno, quién modula a quién y en qué orden se calculan. */
void Engine::planOscillators (const float* p)
{
    plansPending = false;
    // Un Solo en una fuente apagada no cuenta: lo callaría todo sin que se viera por qué
    bool anySolo = p[subSolo] > 0.5f && p[subOn] > 0.5f;
    for (int o = 0; o < numOscs; ++o) anySolo = anySolo || (p[osc (o, oscSolo)] > 0.5f && p[osc (o, oscOn)] > 0.5f);
    subHeard = ! anySolo || p[subSolo] > 0.5f;
    subFeeds = false;
    unsigned needs[numOscs] {}, asked[numOscs] {};
    bool feeds[numOscs] {}, leads[numOscs] {};
    for (int o = 0; o < numOscs; ++o)
    {
        auto& plan = plans[(size_t) o];
        OscPlan::Structure s;
        s.engine = choice (p[osc (o, oscEngine)]);
        s.modType = choice (p[osc (o, oscModType)]);
        s.modFrom = choice (p[osc (o, oscModSource)]);
        s.warp = choice (p[osc (o, oscWarp)]);
        // Un Ring con quien está apagado dejaría la nota muda: se queda como si no hubiera
        if (s.modType == ringMod && ! (p[s.modFrom < numOscs ? osc (s.modFrom, oscOn) : (int) subOn] > 0.5f)) s.modType = noMod;
        s.texture = s.engine == granular ? textures[(size_t) o] : nullptr;
        if (! (s == plan.shape)) { was[(size_t) o] = plan.shape; settling[(size_t) o] = (int) (0.03 * rate); }
        plan.shape = s;
        plan.unison = (int) clamp (p[osc (o, oscUnison)] + 0.5f, 1.0f, (float) maxUnison);
        plan.seed = choice (p[osc (o, grainSeed)]);
        plan.on = p[osc (o, oscOn)] > 0.5f;
        plan.heard = ! anySolo || p[osc (o, oscSolo)] > 0.5f;
        plan.freeze = p[osc (o, grainFreeze)] > 0.5f;
        plan.table = tables[(size_t) o];
        plan.route = choice (p[osc (o, oscRoute)]);
        // Mientras una voz se apaga para cambiar, sigue oyendo a quien la modulaba antes
        for (const auto* x : { &plan.shape, settling[(size_t) o] > 0 ? &was[(size_t) o] : nullptr })
        {
            if (x == nullptr || x->modType == noMod) continue;
            if (x->modType == syncMod) { if (x->modFrom < numOscs && x->modFrom != o) leads[x->modFrom] = true; }
            else if (x->modFrom >= numOscs) subFeeds = true;
            else
            {
                feeds[x->modFrom] = true;
                needs[o] |= 1u << x->modFrom;
                if (x == &plan.shape) asked[o] = 1u << x->modFrom;
            }
        }
    }

    // Quién alcanza a quién: el que se alcanza a sí mismo está en un círculo. En asked solo cuenta lo pedido, no lo que se está yendo
    const auto spread = [] (const unsigned* from, unsigned* to)
    {
        unsigned circles = 0;
        std::copy_n (from, (int) numOscs, to);
        for (int pass = 0; pass < numOscs; ++pass)
            for (int o = 0; o < numOscs; ++o)
                for (int s = 0; s < numOscs; ++s) if ((to[o] >> s) & 1u) to[o] |= from[s];
        for (int o = 0; o < numOscs; ++o) if ((to[o] >> o) & 1u) circles |= 1u << o;
        return circles;
    };
    unsigned reach[numOscs], ignored[numOscs];
    const unsigned round = spread (needs, reach), closed = spread (asked, ignored);
    numUpstream = numCircle = numDownstream = 0;
    unsigned done = 0;
    for (int part = 0; part < 2; ++part)
    {
        for (int pass = 0; pass < numOscs; ++pass)
            for (int o = 0; o < numOscs; ++o)
            {
                const unsigned bit = 1u << o;
                if ((done & bit) != 0 || (round & bit) != 0 || (needs[o] & ~done) != 0 || (part == 0 && (reach[o] & round) != 0)) continue;
                (part == 0 ? upstream[numUpstream++] : downstream[numDownstream++]) = o;
                done |= bit;
            }
        if (part == 0) for (int o = 0; o < numOscs; ++o) if ((round >> o) & 1u) { circle[numCircle++] = o; done |= 1u << o; }
    }

    // Lo que cuesta cada voz, según lo medido (medir_motor.py … tope). Los saltos de Sync se pagan por ciclo: cuanto más aguda la nota, más
    costFixed = 3;
    costPerHz = 0;
    for (int f = 0; f < numFilters; ++f)
        if (p[flt (f, fltOn)] > 0.5f)
        {
            costFixed += modelInfo (choice (p[flt (f, fltModel)])).cost + (p[flt (f, fltDrive)] > 0 || touched[(size_t) filterDest (f, toDrive)] ? 1.0f : 0.0f);
        }
    if (p[satOn] > 0.5f) costFixed += choice (p[satType]) == foldSat ? 6.9f : 2.6f;
    for (int o = 0; o < numOscs; ++o)
    {
        auto& plan = plans[(size_t) o];
        plan.feeds = feeds[o];
        plan.leads = leads[o];
        plan.circular = ((closed >> o) & 1u) != 0;
        if (! plan.on) continue;
        const int type = plan.shape.modType, warp = plan.shape.warp;
        const bool folding = p[osc (o, oscFold)] > 0, edges = type == syncMod || (warp == formantWarp && std::abs (p[osc (o, oscWarpAmount)]) < 9.0f);
        const float lines = (float) Oscillator::voicesFor (plan);
        const bool plain = type == noMod && warp == noWarp && ! folding;
        float each = plan.shape.engine == harmonic ? 1.2f + 0.075f * p[osc (o, partials)] + (plain ? 0.0f : 0.7f) : plain ? 1.35f : 1.7f;      // una tabla sola casi todo lo gasta en ir a por los datos
        if (plan.shape.engine == granular) each = 1.0f + 1.2f * std::min (0.9f * (float) maxGrains, p[osc (o, grainDensity)] * p[osc (o, grainSize)] * 0.001f);
        else
        {
            if (warp == bendWarp || warp == asymWarp)       each += 1.0f;
            if (type == syncMod || warp == formantWarp)     each += 0.8f;
            if (edges)
            {
                const int leader = type == syncMod && plan.shape.modFrom < numOscs ? plan.shape.modFrom : o;
                costPerHz += lines * (folding ? 2.4e-3f : 1.2e-3f) * std::exp2 (p[osc (leader, oscSemi)] / 12.0f);
            }
        }
        if (folding) each += 1.2f;
        costFixed += lines * each;
        if (plan.circular) costFixed += 12.0f + 3.0f * lines;
    }
    limit = (int) clamp (budget / costOf (newest() != nullptr ? newest()->note : 60), 1.0f, (float) numVoices);
    // Si con las notas puestas se pide más de lo que cabe, se van apagando de una en una
    if (active > 1 && load() > 1.1f * budget)
        if (auto* v = weakest(); v != nullptr && v != newest()) fadeOut (*v);
}

bool Engine::usesTexture (const Texture* t) const
{
    for (auto x : textures) if (x == t) return true;
    for (auto& v : voices) if (v.on) for (auto& w : v.oscs) if (w.reads (t)) return true;
    return false;
}

/** El paseo de Drift, de −1,4 a 1,4: cada punto es la diferencia entre dos tiradas seguidas, y al sumarlas se anulan. */
float Engine::Wander::advance (float seconds)
{
    at += seconds / length;
    if (at >= 1)
    {
        const float next = rng.bi();
        from = to;
        to = 0.7f * (next - before);
        before = next;
        at -= std::floor (at);
        length = 0.25f + 0.5f * rng.uni();
    }
    return from + (to - from) * smooth (at);
}

/** Un oscilador apagado del todo y que no manda en nadie: no se calcula. */
bool Engine::idle (const Voice& v, int o) const
{
    const auto& plan = plans[(size_t) o];
    return ! plan.on && ! plan.leads && v.oscs[(size_t) o].isOff();
}

void Engine::measure (const float* p, Base& b) const
{
    for (int d = 1; d < numDests; ++d)
        if (touched[(size_t) d]) b.knob[(size_t) d] = d == toPitch ? 0.5f : destParam (d) < 0 ? 0.0f : ranges[(size_t) d].to (p[destParam (d)]);
    for (int o = 0; o < numOscs; ++o)
    {
        auto& f = b.oscs[(size_t) o];
        f.ratio = std::exp2 ((p[osc (o, oscSemi)] + 0.01f * p[osc (o, oscFine)]) / 12.0f);
        f.position = p[osc (o, oscPosition)] * 0.01f;
        pan (p[osc (o, oscPan)], dbToGain (p[osc (o, oscLevel)]), f.left, f.right);
    }
    b.sub = 1.41421356f * dbToGain (p[subLevel]);
}

/** Dónde estarán los mandos lentos dentro de un rato. Dos pasos iguales de 2,5 ms, uno detrás de otro: con uno solo, la salida hace esquina y se oye.
    middle: el primer paso, para seguir desde ahí. */
void Engine::glideParams (float* now, float seconds, float* middle) const
{
    const float time = seconds / 0.0025f, left = std::exp (-time);
    for (int i : slowParams)
    {
        const float first = ahead[(size_t) i] - now[i], second = lately[(size_t) i] - now[i];
        if (first == 0.0f && second == 0.0f) { if (middle != nullptr) middle[i] = now[i]; continue; }
        const float a = first * left, b = (second + first * time) * left;
        const bool there = std::abs (a) < 1.0e-4f && std::abs (b) < 1.0e-4f;
        if (middle != nullptr) middle[i] = there ? now[i] : now[i] + a;
        if (! there) now[i] += b;
    }
}

void Engine::control (Voice& v, const float* p, int offset)
{
    if (v.fresh)
    {
        aim (v, p, offset - period, 0.0f, true);
        v.moves.amp.jump (0);
        v.fresh = false;
        if (outGain < 0) firstMove = v.offset[toVolume];
        if (fxPending) lastSrc = v.src;
    }
    ++v.ticks;
    aim (v, p, offset, (float) (period / rate), false);
}

/** Calcula los moduladores al final de este trozo y hacia dónde va cada cosa. */
void Engine::aim (Voice& v, const float* p, int offset, float seconds, bool jump)
{
    // Con algún mando en marcha, cada voz lo lee donde está justo en este momento
    std::array<float, numParams> moving;
    Base movingBase;
    if (gliding)
    {
        std::copy_n (p, numParams, moving.begin());
        glideParams (moving.data(), (float) (offset + period) / (float) rate);
        p = moving.data();
        measure (p, movingBase);
    }
    const Base& b = gliding ? movingBase : base;

    const auto& c = channels[(size_t) v.channel];
    const float perStep = 1.0f / (float) (period * over), slew = seconds / 0.010f;
    const auto go = [jump, perStep] (Ramp& r, float to) { if (jump) r.jump (to); else r.aim (to, perStep); };
    const auto towards = [slew] (float& x, bool on, float speed = 1.0f) { x = on ? std::min (1.0f, x + speed * slew) : std::max (0.0f, x - speed * slew); return smooth (x); };
    const float vary = 0.01f * p[variance];

    // ── Moduladores
    auto& src = v.src;
    for (int l = 0; l < numLfos; ++l)
    {
        auto& own = v.lfos[(size_t) l];
        const bool free = choice (p[lfo (l, lfoTrigger)]) == freeRunning;
        const double speed = lfoRate (l, p, free ? freeOffset[(size_t) l] : touched[(size_t) (toLfoRate + l)] ? v.offset[(size_t) (toLfoRate + l)] : 0.0f);
        if (free) own.phase = freeLfos[(size_t) l].phase + speed * (offset + period);
        else      own.phase += speed * rate * seconds;
        // Delay y Rise, por nota: mientras espera no se mueve (ni anda, si empieza con ella), y después entra poco a poco
        const float wait = p[lfo (l, lfoDelay)] * 0.001f, rise = p[lfo (l, lfoRise)] * 0.001f;
        float entered = 1;
        if (jump) own.age = 0;
        if (wait > 0 || rise > 0)
        {
            own.age += seconds;
            if (! free && own.age < wait) own.phase = 0;
            entered = own.age < wait ? 0.0f : rise > 0 ? std::min (1.0f, (own.age - wait) / rise) : 1.0f;
        }
        // Los que no mueven nada, solo en la nota que se dibuja
        if (used[(size_t) (fromLfo + l)] || v.order == counter)
        {
            const float x = entered * lfoValue (l, free ? LfoState { own.phase, freeLfos[(size_t) l].seed } : own, p), soft = p[lfo (l, lfoSmooth)];
            // Smooth: tarda en llegar hasta un cuarto de vuelta
            const float near = soft > 0 && ! jump ? 1.0f - fast::exp2 (-seconds * (float) (speed * rate) * 577.0f / soft) : 1.0f;
            src[(size_t) (fromLfo + l)] = own.value += near * (x - own.value);
        }
    }
    for (int e = 0; e < numEnvs; ++e)
    {
        const float* values = p + env (e, 0);
        float moved[envParams];
        const int first4 = toEnv + e * 4;
        if (touched[(size_t) first4] || touched[(size_t) first4 + 1] || touched[(size_t) first4 + 2] || touched[(size_t) first4 + 3])
        {
            for (int i = 0; i < envParams; ++i) moved[i] = i < 4 ? valueOf (first4 + i, values[i], v, b) : values[i];
            values = moved;
        }
        // Variance: cada nota entra un poco más deprisa o más despacio
        if (e == 0 && vary > 0)
        {
            if (values != moved) std::copy_n (values, (int) envParams, moved);
            moved[envAttack] = moved[envAttack] * fast::exp2 (1.6f * vary * v.vary[1]) + 6.0f * vary * std::max (0.0f, v.vary[1]);
            values = moved;
        }
        if (seconds > 0) v.envs[(size_t) e].advance (seconds, values);
        src[(size_t) (fromEnv + e)] = v.envs[(size_t) e].level;
    }
    for (int m = 0; m < numMacros; ++m) src[(size_t) (fromMacro + m)] = p[macro0 + m] * 0.01f;
    src[fromVelocity] = v.velocity;
    src[fromNote] = noteValue (v.note);
    src[fromWheel] = c.wheel;
    src[fromPressure] = std::max (c.press, v.press);
    src[fromSlide] = c.slide;
    src[fromBend] = c.bend;
    src[fromRandom] = v.random;
    if (used[fromSeq] || v.order == counter)
    {
        const double steps = seqRate (p);
        if (choice (p[seqTrigger]) == 1) v.seqPlace = freeSeq + steps * (offset + period);
        else                             v.seqPlace += jump ? 0.0 : steps * period;
        src[fromSeq] = seqValue (v.seqPlace, p);
    }
    src[fromFollower] = followed[(size_t) ((clock + (uint64_t) (int64_t) (offset - followLag)) & (followed.size() - 1))];

    if (numSlots > 0)
    {
        for (int d = 0; d < numDests; ++d) if (touched[(size_t) d]) v.offset[(size_t) d] = 0;
        for (int i = 0; i < numSlots; ++i) if (const auto& s = slots[(size_t) i]; ! isFxDest (s.dest)) v.offset[(size_t) s.dest] += push (s, [&src] (int x) { return src[(size_t) x]; });
    }

    // ── Afinación
    if (v.glideTime < 1)
    {
        v.glideTime = p[glide] > 0 ? std::min (1.0f, v.glideTime + seconds * 1000.0f / p[glide]) : 1.0f;
        v.pitch = v.glideFrom + (v.note - v.glideFrom) * v.glideTime;
    }
    else v.pitch = v.note;
    const double played = v.pitch + c.bend * p[bendRange] + p[transpose] + 0.01 * p[masterTune] + (touched[toPitch] ? v.offset[toPitch] * pitchSpan : 0.0f);
    const double hz = 440.0 * std::exp2 ((played - 69.0) / 12.0), toInc = twoTo32 / (rate * over);
    // Drift: cada oscilador de cada nota se pasea por su cuenta alrededor de su tono
    const float drifting = 0.01f * (touched[toDrift] ? valueOf (toDrift, 0, v, b) : p[drift]);
    float walk[numOscs + 1] {};
    if (drifting > 0) for (size_t i = 0; i < v.wander.size(); ++i) walk[i] = drifting * v.wander[i].advance (seconds);
    const auto tune = [&] (double f, uint32_t& inc, uint32_t& next, int32_t& turn)
    {
        inc = next;
        next = (uint32_t) std::min (0.45 * twoTo32, f * toInc);
        if (jump) inc = next;
        turn = (int32_t) (((int64_t) next - (int64_t) inc) / (period * over));
    };

    // ── Osciladores
    OscAim aims[numOscs];
    for (int o = 0; o < numOscs; ++o)
    {
        auto& a = aims[o];
        const auto& f = b.oscs[(size_t) o];
        const auto& plan = plans[(size_t) o];
        if (idle (v, o)) { a.inc = plan.leads ? std::min (0.45 * twoTo32, hz * f.ratio * toInc) : 0; continue; }
        const size_t i = (size_t) o;
        const auto at = [&] (int dest, int param) { return touched[(size_t) (dest + o)] ? valueOf (dest + o, 0, v, b) : p[osc (o, param)]; };
        float ratio = f.ratio;
        a.place = f.position;
        a.left = f.left;
        a.right = f.right;
        if (touched[toSemi + i] || touched[toFine + i])
            ratio = fast::exp2 ((valueOf (toSemi + o, p[osc (o, oscSemi)], v, b) + 0.01f * valueOf (toFine + o, p[osc (o, oscFine)], v, b)) / 12.0f);
        if (touched[toPosition + i]) a.place = 0.01f * valueOf (toPosition + o, 0, v, b);
        if (touched[toLevel + i] || touched[toPan + i])
            pan (valueOf (toPan + o, p[osc (o, oscPan)], v, b), dbToGain (valueOf (toLevel + o, p[osc (o, oscLevel)], v, b)), a.left, a.right);
        if (walk[o] != 0) ratio *= fast::exp2 (10.0f * walk[o] / 1200.0f);

        a.inc = std::min (0.45 * twoTo32, hz * ratio * toInc);
        a.highRate = (float) (rate * over);
        a.detune = at (toDetune, oscDetune);
        a.width = 0.01f * at (toWidth, oscWidth);
        a.mod = 0.01f * at (toModAmount, oscModAmount);
        a.warp = 0.01f * at (toWarp, oscWarpAmount);
        a.fold = 0.01f * at (toFold, oscFold);
        if (plans[i].shape.engine == granular || v.oscs[i].getEngine() == granular)
        {
            a.size = 0.001f * at (toGrainSize, grainSize);
            a.density = at (toDensity, grainDensity);
            a.jitter = 0.01f * p[osc (o, grainJitter)];
            a.spray = 0.001f * at (toSpray, grainSpray);
            a.pitch = at (toGrainPitch, grainPitch);
            a.shape = 0.01f * p[osc (o, grainShape)];
        }
        if (plans[i].shape.engine == harmonic || v.oscs[i].getEngine() == harmonic)         // también el que se está yendo
        {
            a.tilt = at (toTilt, tilt);
            a.odd = 0.01f * at (toOddEven, oddEven);
            a.focus = 0.01f * at (toFocus, focus);
            a.stretch = 0.01f * at (toStretch, stretch);
            a.partials = clamp (p[osc (o, partials)], 1.0f, (float) maxPartials);
        }
    }
    const int subShift = choice (p[subOctave]);
    const double subHz = hz * (subShift == 0 ? 0.25 : subShift == 1 ? 0.5 : 1.0);
    for (int o = 0; o < numOscs; ++o)
    {
        const auto& shape = plans[(size_t) o].shape;
        if (shape.modFrom != o && shape.modType == syncMod) aims[o].leader = shape.modFrom < numOscs ? aims[shape.modFrom].inc : subHz * toInc;
        if (idle (v, o)) continue;
        aims[o].modSpeed = (float) ((shape.modFrom < numOscs ? aims[shape.modFrom].inc : subHz * toInc) / twoTo32);
        v.oscs[(size_t) o].aim (plans[(size_t) o], aims[o], perStep, slew, jump);
    }
    const float subFade = towards (v.subOn, p[subOn] > 0.5f), subGain = touched[toSub] ? 1.41421356f * dbToGain (valueOf (toSub, 0, v, b)) : b.sub;
    go (v.sub, subFade * towards (v.subLoud, subHeard) * subGain * 0.3548f);
    go (v.subGiven, subFade);
    tune (subHz, v.subInc, v.subNextInc, v.subTurn);

    // ── Por dónde va cada fuente, y la potencia que llegará con eso a la saturación
    auto& m = v.moves;
    const bool inSeries = choice (p[filterLink]) == serial;
    float loud = 0;
    for (int from = 0; from < numModSources; ++from)
    {
        const bool isSub = from == modFromSub;
        const int way = isSub ? choice (p[subRoute]) : plans[(size_t) from].route;
        for (int w = 0; w < numWays; ++w) go (v.send[(size_t) from][(size_t) w], towards (v.sent[(size_t) from][(size_t) w], goes (way, w, inSeries)));
        if (way == direct) continue;
        if (isSub) { if (p[subOn] > 0.5f && subHeard) loud += 0.5f * Chain::usualPower * subGain * subGain; }
        else if (const auto& plan = plans[(size_t) from]; plan.on && plan.heard) loud += 0.5f * Chain::usualPower * (aims[from].left * aims[from].left + aims[from].right * aims[from].right);
    }
    v.expected = jump ? loud : v.expected + (loud - v.expected) * std::min (1.0f, slew);
    go (m.serial, towards (v.serial, inSeries));

    // ── Filtros
    for (int f = 0; f < numFilters; ++f)
    {
        auto& to = m.filters[f];
        const auto at = [&] (int param, int dest) { return valueOf (filterDest (f, dest), p[flt (f, param)], v, b); };
        const float cut = at (fltCutoff, toCutoff) + 0.01f * p[flt (f, fltKey)] * ((float) played - 60.0f) + at (fltEnv, toFilterEnv) * v.envs[1].level
                        + 0.5f * walk[numOscs] + 7.0f * vary * v.vary[2];
        const float cutHz = std::min (440.0f * fast::exp2 ((clamp (cut, 0.0f, 140.0f) - 69.0f) / 12.0f), 0.47f * (float) rate);
        const float res = 0.01f * at (fltRes, toRes), driveDb = at (fltDrive, toDrive);
        const float wet = towards (v.filterOn[(size_t) f], p[flt (f, fltOn)] > 0.5f) * 0.01f * at (fltMix, toFilterMix);
        const auto& models = chainPlan.filters[f];
        const auto inUse = [&models] (auto&& test) { return test (models.now) || (models.fade < 1 && test (models.before)); };
        const float feedback = Chain::ladderFeedback (res), highRate = (float) (rate * 2 * over), turn = pi * cutHz / highRate;
        const float morph = 0.01f * at (fltMorph, toFirstMorph);
        if (inUse (isFormant))
        {
            // El corte mueve la garganta entera: con él en 1 kHz, los formantes están donde en una voz
            const auto vowel = isFormant (models.now) ? Chain::vowel (models.now, morph) : Chain::vowel (models.before, v.leaving[(size_t) f]);
            const auto cutOf = [&] (float hz) { return fastTan (pi * std::min (hz * cutHz / Chain::vowelCentre, 0.47f * (float) rate) / highRate); };
            go (to.g, cutOf (vowel.hz[0]));
            for (int i = 0; i < 2; ++i) go (to.formants[i], cutOf (vowel.hz[i + 1]));
            for (int i = 0; i < 3; ++i) go (to.levels[i], vowel.level[i]);
            go (to.damping, Chain::formantDamping (res));
        }
        else
        {
            go (to.g, fastTan (isLadder (models.now) ? turn * Chain::ladderTuning (feedback, turn) : turn));
            go (to.damping, Chain::svfDamping (res));
        }
        if (inUse (isComb))
        {
            const float back = Chain::combFeedback (res), tone = Chain::combTone (isComb (models.now) ? morph : v.leaving[(size_t) f], highRate), other = towards (v.hollow[(size_t) f], models.now == combMinus, 0.3f);
            go (to.length, Chain::combLength (cutHz, highRate, tone, other));
            go (to.loop, back * (1.0f - 2.0f * other));
            go (to.tone, tone);
        }
        if (inUse ([] (int m) { return m == svfMorph; }))
        {
            float weights[3];
            Chain::morphed (models.now == svfMorph ? morph : v.leaving[(size_t) f], weights);
            for (int i = 0; i < 3; ++i) go (to.weight[i], weights[i]);
        }
        go (to.feedback, feedback);
        go (to.fat, isPushed (models.now) ? morph : models.fade < 1 && isPushed (models.before) ? to.fat.target : 0.0f);
        // Los modelos nuevos llevan sus propios mandos; mientras se cruzan, cada uno los suyos
        const auto follow = [&] (int bank, int model, const Tuning& t)
        {
            auto& mine = to.model[bank];
            if (modelInfo (model).kernel == Kernel::early && (! wasPlain (model) || to.fat.isZero())) { mine.used = 0; return; }
            if (mine.used == 0 && ! jump) aimModel (model, { v.tuned[(size_t) f].hz, v.tuned[(size_t) f].res, t.morph }, highRate, mine, 0, 0, true, &drawings[(size_t) f]);
            aimModel (model, t, highRate, mine, perStep, seconds, jump, &drawings[(size_t) f]);
        };
        const Tuning now { cutHz, res, morph };
        follow (0, models.now, now);
        if (models.fade < 1) follow (1, models.before, { cutHz, res, v.leaving[(size_t) f] });
        v.tuned[(size_t) f] = now;
        go (to.drive, fast::dbToGain (driveDb));
        go (to.wet, wet * fast::dbToGain (-12.0f * (1.0f - fast::exp2 (-driveDb / 8.0f))));      // más empuje, pero no más volumen
        go (to.dry, 1.0f - wet);
    }

    // ── Volumen
    if (v.dying) v.kill = std::max (0.0f, v.kill - seconds / 0.005f);
    const float byVelocity = (1.0f + 0.01f * p[velocity] * (v.velocity * v.velocity - 1.0f)) * (vary > 0 ? fast::dbToGain (3.0f * vary * v.vary[0]) : 1.0f);
    // Un ataque de 1 ms o más entra y acaba redondeado (0,4 ms); con el ataque a cero, el golpe sale en seco. Al soltar, siempre redondeado: cuanto
    // más corto el Release, más, que es cuando la esquina se oye
    const bool leaving = v.envs[0].stage == Envelope::release || v.envs[0].stage == Envelope::off;
    const float corner = leaving ? std::min (0.1f * p[env (0, envRelease)], 7.0f / p[env (0, envRelease)]) : 0.0f;
    const float lag = 1.0e-3f * std::max (corner, std::min (0.4f, 0.25f * p[env (0, envAttack)])), target = v.envs[0].level;
    v.level = lag > 1.0e-5f && seconds > 0 && std::abs (target - v.level) > 1.0e-4f ? target + (v.level - target) * std::exp (-seconds / lag) : target;
    aimSaturation (v, p, b, v.level * byVelocity, (float) hz, seconds, jump);
    go (m.amp, voiceScale * v.level * byVelocity * smooth (v.kill));
    v.ending = (v.envs[0].stage == Envelope::off && v.level <= 0) || v.kill <= 0;
}

/** La saturación de esta voz. volume: la envolvente con su velocidad (0–1). hz: la nota.

    Con Auto, el nivel no cambia al subir el Drive: se cuenta lo que la curva va a comprimir según la potencia que le llega. Dynamics decide de cuál se fía: a cero, de la
    que tendría que haber con esos osciladores, y entonces la saturación aplana; al 100 %, de la que hay, medida con calma, y entonces respeta lo que se mueva
    el filtro. Y hace que la nota sature más o menos según lo fuerte que suena: a cero, siempre lo mismo. */
void Engine::aimSaturation (Voice& v, const float* p, const Base& b, float volume, float hz, float seconds, bool jump)
{
    auto& to = v.moves.sat;
    const float slew = seconds / 0.010f, perStep = 1.0f / (float) (period * over);
    const auto go = [jump, perStep] (Ramp& r, float x) { if (jump) r.jump (x); else r.aim (x, perStep); };
    const auto towards = [slew] (float& x, bool on) { x = on ? std::min (1.0f, x + slew) : std::max (0.0f, x - slew); return smooth (x); };
    const int type = choice (p[satType]);
    const float on = towards (v.satOn, p[satOn] > 0.5f), automatic = towards (v.autoTrim, p[satAuto] > 0.5f), warm = towards (v.warm, type == warmSat), folding = towards (v.folding, type == foldSat);
    if (on <= 0)
    {
        go (to.amount, 0);
        go (to.output, 1);
        v.hot = 0;
        v.trimmed = v.reach = 0;
        return;
    }

    // La potencia de hace tres tramos: la de los siguientes puede no estar aún, según cómo caigan los bloques
    if (v.hot < 3) v.power = v.expected;
    else
    {
        const auto& h = v.heat[(size_t) ((v.ticks - 3) & 3)];
        const float mean = (h[0] + h[1]) / (float) (4 * period * over), within = std::min (0.05f, 0.003f + (float) v.hot * seconds);
        v.power += (mean - v.power) * std::min (1.0f, seconds / within);
    }
    ++v.hot;

    const auto at = [&] (int param, int dest) { return valueOf (dest, p[param], v, b); };
    const float follow = 0.01f * at (satDynamics, toSatDynamics), driveDb = at (satDrive, toSatDrive);
    const float power = fast::exp2 ((1.0f - follow) * fast::log2 (v.expected + 1.0e-9f) + follow * fast::log2 (v.power + 1.0e-9f));
    const float touch = follow > 0 ? fast::exp2 (follow * fast::log2 (std::max (1.0e-4f, volume))) : 1.0f;
    const float drive = fast::dbToGain (driveDb);
    float gain = Chain::satScale * drive * touch;
    // En lo agudo, el Fold no dobla tanto (desde La4, y nunca menos que con 29 dB): cada doblez trae agudos nuevos, y ya no cabrían
    if (folding > 0) gain += folding * (upTo (gain, std::max (14.7f, 31.0f * 440.0f / std::max (20.0f, hz)), 3.0f) - gain);
    const float matched = Chain::matched (folding, gain, power);
    const auto corner = [&] (float note) { return fastTan (pi * std::min (440.0f * fast::exp2 ((note - 69.0f) / 12.0f), 0.47f * (float) rate) / (float) (rate * 2 * over)); };
    go (to.gain, gain);
    const float bias = -(Chain::warmBias * warm + 0.01f * Chain::biasReach * at (satBias, toSatBias)) * std::sqrt (power / Chain::usualPower);       // hacia este lado, las sierras ganan cuerpo; hacia el otro, lo pierden
    go (to.bias, bias);
    go (to.still, (1.0f - folding) * Chain::bend (softSat, bias, gain, 0) + folding * Chain::bend (foldSat, bias, gain, 0));
    go (to.trim, drive + automatic * (matched - drive));
    go (to.amount, on * 0.01f * at (satMix, toSatMix));
    go (to.output, 1.0f + on * (fast::dbToGain (at (satOutput, toSatOutput)) - 1.0f));
    go (to.protect, corner (p[satProtect]));
    go (to.tone, corner (at (satTone, toSatTone)));
    v.trimmed = automatic * fast::gainToDb (matched / drive);
    v.reach = std::sqrt (v.power) * touch;
}

//==============================================================================
int Engine::onlyWay (const Voice& v, int source)
{
    int only = -1;
    for (int w = 0; w < numWays; ++w)
    {
        const auto& r = v.send[(size_t) source][(size_t) w];
        if (r.isZero()) continue;
        if (only >= 0 || r.start != 1 || r.target != 1) return -1;
        only = w;
    }
    return only;
}

/** Los tres osciladores en un trozo, cada uno cuando ya está lo que lo modula. signals: lo que da cada uno, con sus dos muestras anteriores delante. */
void Engine::oscillators (Voice& v, Lane& lane, int at, int count, int k, float (*signals)[Oscillator::room + 2], const Leader& sub)
{
    alignas (16) uint32_t phases[numOscs][Oscillator::room];
    Leader leaders[numModSources];
    leaders[modFromSub] = sub;
    for (int o = 0; o < numOscs; ++o) if (plans[(size_t) o].leads) leaders[o] = v.oscs[(size_t) o].lead (phases[o], count);

    const auto leaderOf = [&] (int o, int from) -> Leader
    {
        const int s = v.oscs[(size_t) o].follows();
        if (s < 0 || s == o || leaders[s].phase == nullptr) return {};
        return { leaders[s].phase + from, leaders[s].inc + (uint32_t) leaders[s].turn * (uint32_t) from, leaders[s].turn };
    };
    // Cada uno escribe donde va. Si va a dos sitios, o está cambiando de uno a otro, primero aparte
    alignas (16) float apart[numOscs][2][Oscillator::room];
    float* left[numOscs]; float* right[numOscs];
    for (int o = 0; o < numOscs; ++o)
    {
        const int w = onlyWay (v, o);
        if (w < 0) for (auto& x : apart[o]) std::fill (x, x + up4 (count), 0.0f);
        left[o] = w >= 0 ? lane.way[w][0] + at : apart[o][0];
        right[o] = w >= 0 ? lane.way[w][1] + at : apart[o][1];
    }
    const auto straight = [&] (int o)
    {
        const auto& plan = plans[(size_t) o];
        const int s = v.oscs[(size_t) o].listensTo();
        float* const tap = plan.feeds ? signals[o] + 2 : nullptr;
        if (! idle (v, o)) v.oscs[(size_t) o].render (plan, s >= 0 ? signals[s] + 2 : nullptr, leaderOf (o, 0), left[o], right[o], tap, count, k);
        else if (tap != nullptr) std::fill (tap, tap + count, 0.0f);
    };

    for (int i = 0; i < numUpstream; ++i) straight (upstream[i]);
    if (numCircle > 0)
    {
        // Primero va quien ya tiene lo que necesita. Si todos se esperan, el de la letra más baja, que oye al suyo con una muestra de retraso.
        // Se mira lo que hace esta voz ahora mismo y no lo pedido: así, al cerrarse o abrirse un círculo, el retraso cambia con el que cambia callado
        int order[numOscs] {}, place[numModSources] { -1, -1, -1, -1 };             // −1: ya está hecho
        unsigned waiting = 0;
        for (int i = 0; i < numCircle; ++i) waiting |= 1u << circle[i];
        for (int i = 0; i < numCircle; ++i)
        {
            int next = -1;
            for (int j = numCircle; --j >= 0;)
            {
                const int o = circle[j], s = v.oscs[(size_t) o].listensTo();
                if (((waiting >> o) & 1u) != 0 && (s < 0 || s == o || ((waiting >> s) & 1u) == 0)) next = o;
            }
            for (int j = numCircle; next < 0 && j-- > 0;) if ((waiting & (0u - waiting)) == 1u << circle[j]) next = circle[j];
            order[i] = next;
            place[next] = i;
            waiting &= ~(1u << next);
        }
        for (int n = 0; n < count; ++n)
            for (int i = 0; i < numCircle; ++i)
            {
                const int o = order[i], s = v.oscs[(size_t) o].listensTo();
                const auto& plan = plans[(size_t) o];
                float x = 0;
                if (s == o)      x = 0.5f * (signals[s][n + 1] + signals[s][n]);
                else if (s >= 0) x = signals[s][place[s] < i ? n + 2 : n + 1];
                float* const tap = plan.feeds ? signals[o] + 2 + n : nullptr;
                if (! idle (v, o)) v.oscs[(size_t) o].renderOne (plan, s >= 0 ? &x : nullptr, leaderOf (o, n), left[o][n], right[o][n], tap, k + n);
                else if (tap != nullptr) *tap = 0;
            }
    }
    for (int i = 0; i < numDownstream; ++i) straight (downstream[i]);

    for (int o = 0; o < numOscs; ++o)
    {
        if (idle (v, o)) continue;
        const bool aside = left[o] == apart[o][0];
        for (int w = 0; w < numWays; ++w)
        {
            const auto& send = v.send[(size_t) o][(size_t) w];
            if (send.isZero()) continue;
            lane.used[w] = true;
            for (int c = 0; aside && c < 2; ++c)
                for (int i = 0; i < count; i += 4) (f4::load (lane.way[w][c] + at + i) + send.at ((float) (k + i)) * f4::load (apart[o][c] + i)).store (lane.way[w][c] + at + i);
        }
    }
}

/** Las señales de una voz durante n muestras. */
void Engine::fill (Voice& v, Lane& lane, int n, const float* p)
{
    const int total = n * over;
    float signals[numModSources][Oscillator::room + 2];
    lane.numParts = 0;
    for (auto& u : lane.used) u = false;
    // Los osciladores escriben de cuatro en cuatro y pueden pasarse del final de su tramo: cada uno se limpia al llegar
    const auto clean = [&lane] (int from, int to) { for (auto& way : lane.way) for (auto& x : way) std::fill (x + from, x + to, 0.0f); };
    for (int done = 0; done < n;)
    {
        const int at = done * over;
        if (v.clock == 0)
        {
            if (v.ending) { v.on = false; --active; }
            if (! v.on)
            {
                clean (at, up4 (total));
                lane.parts[(size_t) lane.numParts++] = { at, total, 0, 0, ChainMoves::beside (v.moves) };
                return;
            }
            control (v, p, done);
        }
        const int m = std::min (n - done, period - v.clock), count = m * over, k = v.clock * over;
        lane.parts[(size_t) lane.numParts++] = { at, at + count, v.ticks, (float) k, v.moves };
        clean (at, at + up4 (count));

        // ── El sub, lo primero: también puede modular
        for (int s = 0; s < numModSources; ++s) std::copy_n (v.heard[(size_t) s].data(), 2, signals[s]);
        const bool subSounds = ! v.sub.isZero();
        uint32_t subPhases[Oscillator::room];
        const Leader subLead { subPhases, v.subInc, v.subTurn };
        alignas (16) float subWave[Oscillator::room];
        for (int i = 0; i < count; ++i)
        {
            const uint32_t phase = subPhases[i] = v.subPhase;
            v.subPhase += v.subInc;
            v.subInc += (uint32_t) v.subTurn;
            if (! subSounds && ! subFeeds) continue;
            // Seno por su serie, doblado hacia el primer cuarto (error por debajo de −140 dB)
            float x = (float) (int32_t) phase * (1.0f / 2147483648.0f);
            x = x > 0.5f ? 1.0f - x : (x < -0.5f ? -1.0f - x : x);
            const float x2 = x * x;
            const float y = x * (3.14159265f + x2 * (-5.16771278f + x2 * (2.55016404f + x2 * (-0.59926453f + x2 * (0.08214589f - x2 * 0.00737043f)))));
            if (subFeeds) signals[modFromSub][i + 2] = y * v.subGiven.one ((float) (k + i));
            subWave[i] = y * v.sub.one ((float) (k + i));
        }
        for (int w = 0; subSounds && w < numWays; ++w)
        {
            const auto& send = v.send[modFromSub][(size_t) w];
            if (send.isZero()) continue;
            lane.used[w] = true;
            for (auto& x : lane.way[w]) for (int i = 0; i < count; ++i) x[at + i] += send.one ((float) (k + i)) * subWave[i];
        }
        oscillators (v, lane, at, count, k, signals, subLead);
        for (int s = 0; s < numModSources; ++s)
            if (s == modFromSub ? subFeeds : plans[(size_t) s].feeds) std::copy_n (signals[s] + count, 2, v.heard[(size_t) s].data());

        v.clock = (v.clock + m) & (period - 1);
        done += m;
    }
}

//==============================================================================
void Engine::renderSegment (float* L, float* R, int n, const float* p)
{
    const int count = n * over;
    f4 *const top = high.data() + Chain::lowerFront, *const flat = straight.data() + Chain::lowerDelay;
    std::fill (top, top + 2 * count, f4 (0.0f));
    std::fill (flat, flat + count, f4 (0.0f));

    Voice* on[numVoices + numDying];
    int num = 0;
    for (auto& v : voices) if (v.on) on[num++] = &v;

    chainPlan.fadeStep = 1.0f / (float) (0.010 * rate * over * 2);
    chainPlan.network.prepare ((float) (rate * over * 2));
    chainPlan.softness = fastTan (pi * std::min (30000.0f, 0.4f * (float) (rate * over)) / (float) (rate * over * 2));
    for (int i = 0; i < num; i += 2)
    {
        Voice& a = *on[i];
        Voice& b = i + 1 < num ? *on[i + 1] : nobody;
        auto &la = lanes[0], &lb = lanes[1];
        fill (a, la, n, p);
        if (i + 1 < num) fill (b, lb, n, p);
        else
        {
            lb.parts[0] = { 0, count, 0, 0, ChainMoves::beside (a.moves) };
            lb.numParts = 1;
            for (auto& u : lb.used) u = false;
        }

        // Lo que entra directamente en el segundo filtro tarda unas muestras en salir del todo
        const auto input = [count] (Voice& v, const Lane& lane)
        {
            v.idleSecond = lane.used[toSecond] ? 0 : std::min (1000, v.idleSecond + count);
            const bool second = v.idleSecond < 16 + count;
            const auto of = [&] (bool used, int w, int c) { return used ? lane.way[w][c] : nullptr; };
            return Chain::Input { of (lane.used[toFirst], toFirst, 0), of (lane.used[toFirst], toFirst, 1), of (second, toSecond, 0), of (second, toSecond, 1) };
        };
        chain.load (chainPlan, a.chain, b.chain, input (a, la), input (b, lb), count);
        chain.setLines (a.lines.data(), b.lines.data());
        const bool direct_ = la.used[straightOut] || lb.used[straightOut];
        for (int at = 0, ia = 0, ib = 0; at < count;)
        {
            // Los tramos de cada voz empiezan cuando ella: se va de corte en corte
            const auto &pa = la.parts[(size_t) ia], &pb = lb.parts[(size_t) ib];
            const int to = std::min (pa.to, pb.to);
            const float ka = pa.k + (float) (at - pa.from), kb = pb.k + (float) (at - pb.from);
            auto &ha = a.heat[(size_t) (pa.tick & 3)], &hb = b.heat[(size_t) (pb.tick & 3)];
            if (ka == 0) ha = {};
            if (kb == 0) hb = {};
            f4 heat (ha[0], ha[1], hb[0], hb[1]);
            chain.run (chainPlan, pa.moves, ka, pb.moves, kb, 2 * at, 2 * to, top, heat);
            float h[4];
            heat.store (h);
            ha = { h[0], h[1] };
            hb = { h[2], h[3] };
            if (direct_)
                for (int j = at; j < to; ++j)
                {
                    const float x = pa.moves.amp.one (ka + (float) (j - at)), y = pb.moves.amp.one (kb + (float) (j - at));
                    const auto &da = la.way[straightOut], &db = lb.way[straightOut];
                    flat[j] += f4 (x * da[0][j], x * da[1][j], lb.used[straightOut] ? y * db[0][j] : 0.0f, lb.used[straightOut] ? y * db[1][j] : 0.0f);
                }
            if (to == pa.to) ++ia;
            if (to == pb.to) ++ib;
            at = to;
        }
        chain.store (chainPlan, a.chain, b.chain, count);
    }
    for (auto* c : { &chainPlan.filters[0], &chainPlan.filters[1], &chainPlan.curve }) c->fade = std::min (1.0f, c->fade + chainPlan.fadeStep * (float) (2 * count));

    // ── Bajar a la frecuencia de los osciladores y juntarlo con lo directo, que ha esperado lo mismo
    float *const outL = busL.data() + evenly, *const outR = busR.data() + evenly;
    for (int i = 0; i < count; ++i)
    {
        float v[4];
        (Chain::lower (top + 2 * i) + flat[i - Chain::lowerDelay]).store (v);
        outL[i] = v[0] + v[2];
        outR[i] = v[1] + v[3];
    }
    std::copy_n (top + 2 * count - Chain::lowerFront, (int) Chain::lowerFront, high.data());
    std::copy_n (flat + count - Chain::lowerDelay, (int) Chain::lowerDelay, straight.data());

    // ── Bajar a la frecuencia de la tarjeta, quitar la continua y el volumen
    if (gliding)
    {
        // Al final del trozo: por dónde van los mandos
        std::array<float, numParams> now;
        std::copy_n (p, numParams, now.begin());
        std::array<float, numParams> middle;
        glideParams (now.data(), (float) n / (float) rate, middle.data());
        for (int i : slowParams) { lately[(size_t) i] = now[(size_t) i]; ahead[(size_t) i] = middle[(size_t) i]; }
        if (touched[toVolume]) base.knob[toVolume] = ranges[toVolume].to (now[volume]);
        gliding = std::any_of (slowParams.begin(), slowParams.end(), [&] (int i) { return lately[(size_t) i] != p[i] || ahead[(size_t) i] != p[i]; });
        if (! gliding && touched[toVolume]) base.knob[toVolume] = ranges[toVolume].to (p[volume]);
    }
    if (outGain < 0) aimVolume (true);
    const auto dc = (float) (2.0 * pi * 5.0 / rate), release = (float) std::exp (-1.0 / (0.2 * rate));
    const float *l_ = outL, *r_ = outR;
    if (over == 4) { l_ -= evenly; r_ -= evenly; }
    float wetL[segment], wetR[segment];
    const float boost = 2.0f * dbToGain (p[followGain]), attack = 1.0f - std::exp (-1000.0f / (p[followAttack] * (float) rate)), fall = 1.0f - std::exp (-1000.0f / (p[followRelease] * (float) rate));
    for (int i = 0; i < n; ++i)
    {
        float out[2];
        if (over == 4)
        {
            const float w[4][2] = { { l_[i * 4], r_[i * 4] }, { l_[i * 4 + 1], r_[i * 4 + 1] }, { l_[i * 4 + 2], r_[i * 4 + 2] }, { l_[i * 4 + 3], r_[i * 4 + 3] } };
            float half[2][2];
            first.run (w[0], w[1], half[0]);
            first.run (w[2], w[3], half[1]);
            down.run (half[0], half[1], out);
        }
        else
        {
            const float older[] = { l_[i * 2], r_[i * 2] }, newer[] = { l_[i * 2 + 1], r_[i * 2 + 1] };
            down.run (older, newer, out);
        }
        preGain += preStep;
        dcL += dc * (out[0] - dcL);
        dcR += dc * (out[1] - dcR);
        wetL[i] = (out[0] - dcL) * preGain;
        wetR[i] = (out[1] - dcR) * preGain;
        const float heard = std::max (std::abs (wetL[i]), std::abs (wetR[i])) * boost;
        follow += (heard > follow ? attack : fall) * (heard - follow);
        followed[(size_t) ((clock + (uint64_t) i) & (followed.size() - 1))] = std::min (1.0f, follow);
    }
    if (std::exchange (fxPending, false)) { rack.wake(); aimFx (p, true); }
    rack.process (wetL, wetR, n, (int) (clock % Rack::grid), place);
    for (int i = 0; i < n; ++i)
    {
        outGain += outStep;
        const float l = wetL[i] * outGain, r = wetR[i] * outGain, m = std::max (std::abs (l), std::abs (r));
        // Hasta −1 dBFS sale tal cual. Por encima baja el volumen entero, sin deformar la onda, y no pasa de 0: recuerda el pico 25 ms y lo suelta en 200.
        // Un pico casi igual cuenta como el mismo: los de una nota tenida no caen siempre en la misma muestra
        if (m >= 0.98f * peak)  { peak = std::max (peak, m); peakHold = (int) (0.025 * rate); }
        else if (peakHold > 0)  --peakHold;
        else                    peak = std::max (peak * release, m);
        constexpr float knee = 0.891f;
        const float safe = peak <= knee ? 1.0f : (knee + (1.0f - knee) * fast::tanh ((peak - knee) / (1.0f - knee))) / peak;
        L[i] += l * safe;
        R[i] += r * safe;
    }
    std::copy_n (busL.data() + count, (int) evenly, busL.data());
    std::copy_n (busR.data() + count, (int) evenly, busR.data());

    for (int l = 0; l < numLfos; ++l) freeLfos[(size_t) l].phase += lfoRate (l, p, freeOffset[(size_t) l]) * n;
    freeSeq += seqRate (p) * n;
    clock += (uint64_t) n;
    if (clock % Rack::grid == 0)
    {
        aimVolume (false);
        aimFx (p);
    }
}

/** El mando del volumen va detrás de los efectos. Lo que lo mueve la matriz (un LFO que corta la nota), delante: así las colas siguen sonando. Los dos llegan a su sitio en el
    siguiente tramo de la rejilla, para que dé igual cómo se corten los bloques. */
void Engine::aimVolume (bool jump)
{
    const auto* lead = newest();
    const float loud = lately[volume], target = dbToGain (loud), moved = lead != nullptr && touched[toVolume] && target > 0 ? dbToGain (jump ? ranges[toVolume].from (base.knob[toVolume] + firstMove) : valueOf (toVolume, loud, *lead, base)) / target : 1.0f;
    if (jump) { outGain = target; preGain = moved; }
    outStep = (target - outGain) / (float) Rack::grid;
    preStep = (moved - preGain) / (float) Rack::grid;
}

/** Los efectos son uno para todas las notas. Lo que es de cada nota (sus ENV, sus LFO) lo pone la última; al acabar, las ENV quedan a cero y lo demás, donde estaba. */
void Engine::aimFx (const float* p, bool waking)
{
    std::copy_n (p + fx0, (int) numFxParams, fxNow.begin());
    bool any = false;
    for (int i = 0; i < numSlots; ++i) any = any || isFxDest (slots[(size_t) i].dest);
    if (any)
    {
        // Al despertar, lo que valía cada origen en la primera muestra de la nota (lo apunta control)
        if (waking) {}
        else if (const auto* lead = newest()) lastSrc = lead->src;
        else for (int s = 1; s < numSources; ++s)
        {
            if (s >= fromEnv && s < fromMacro) lastSrc[(size_t) s] = 0;
            else if (s >= fromMacro) lastSrc[(size_t) s] = common (s, p);
            else if (choice (p[lfo (s - fromLfo, lfoTrigger)]) == freeRunning) lastSrc[(size_t) s] = lfoValue (s - fromLfo, freeLfos[(size_t) (s - fromLfo)], p);
        }
        fxOffset.fill (0);
        for (int i = 0; i < numSlots; ++i)
            if (const auto& s = slots[(size_t) i]; isFxDest (s.dest)) fxOffset[(size_t) (s.dest - toFx)] += push (s, [this] (int x) { return lastSrc[(size_t) x]; });
        for (int d = toFx; d < toGuest; ++d)
            if (touched[(size_t) d])
            {
                const auto& range = ranges[(size_t) d];
                const int i = fxDestParams[d - toFx];
                fxNow[(size_t) i] = range.from (range.to (p[fx0 + i]) + fxOffset[(size_t) (d - toFx)]);
            }
    }
    else fxOffset.fill (0);
    rack.moveGuests (fxOffset.data() + (toGuest - toFx));
    rack.aim (fxNow.data(), bpm, false);
}

void Engine::render (float* L, float* R, int n, const float* p, const Clock& song)
{
    begin (p, song);
    for (auto& s : settling) s = std::max (0, s - n);
    if (wantedOver != over)
    {
        for (auto& v : voices) fadeOut (v);
        if (active == 0) setOversampling (wantedOver);
    }
    for (int done = 0; done < n;)
    {
        const int m = std::min (n - done, segment - (int) (clock % segment));        // los trozos, con la rejilla de los efectos
        if (active > 0) tail = (int) (0.4 * rate);          // lo que tarda en apagarse el filtro que quita la continua
        if (active > 0 || tail > 0 || ! rack.isSilent())
        {
            renderSegment (L + done, R + done, m, p);
            if (active == 0) tail = std::max (0, tail - m);
            if (tail < (int) (0.35 * rate) && rack.isSilent()) { peak = 0; peakHold = 0; }     // el techo tampoco se acuerda de lo de antes
        }
        else
        {
            for (int l = 0; l < numLfos; ++l) freeLfos[(size_t) l].phase += lfoRate (l, p, freeOffset[(size_t) l]) * m;
            outGain = -1;
            freeSeq += seqRate (p) * m;
            clock += (uint64_t) m;
            rack.settle();
            if (follow != 0) { follow = 0; followed.fill (0); }
            fxPending = true;
            fresh = true;                       // en silencio los mandos no van a ningún sitio: la nota que venga empieza donde estén
        }
        done += m;
        place += m;
    }
}

void Engine::publish (Display& d, const float* p) const
{
    const Voice* v = nullptr;
    uint32_t sounding[4] {};
    int count = 0;
    for (auto& x : voices)
        if (x.on && ! x.dying)
        {
            ++count;
            if (x.held) sounding[(x.note >> 5) & 3] |= 1u << (x.note & 31);
            if (v == nullptr || x.order > v->order) v = &x;
        }
    d.voices.store (count, std::memory_order_relaxed);
    d.limit.store (limit, std::memory_order_relaxed);
    for (int i = 0; i < 4; ++i) d.keys[i].store (sounding[i], std::memory_order_relaxed);
    for (int l = 0; l < numLfos; ++l)
    {
        const double phase = v != nullptr ? v->lfos[(size_t) l].phase : freeLfos[(size_t) l].phase;
        // En las dibujadas, el sitio de la forma por el que va; en las demás, la vuelta
        const bool once = choice (p[lfo (l, lfoTrigger)]) == oneShot;
        const double turns = once ? std::min (phase, 1.0 - 1.0e-9) : phase;
        d.lfoPhase[l].store (choice (p[lfo (l, lfoShape)]) == drawn ? curvePlace (l, turns + p[lfo (l, lfoPhase)] / 360.0, choice (p[lfo (l, lfoTrigger)])) : (float) (turns - std::floor (turns)), std::memory_order_relaxed);
        d.lfoValue[l].store (v != nullptr ? v->lfos[(size_t) l].value : 0.0f, std::memory_order_relaxed);
    }
    for (int e = 0; e < numEnvs; ++e)
    {
        d.envStage[e].store (v != nullptr ? v->envs[(size_t) e].stage : -1, std::memory_order_relaxed);
        d.envLevel[e].store (v != nullptr ? v->envs[(size_t) e].level : 0.0f, std::memory_order_relaxed);
        d.envTime[e].store (v != nullptr ? v->envs[(size_t) e].time : 0.0f, std::memory_order_relaxed);
    }
    for (int i = 0; i < numDests; ++i) d.offset[i].store (v != nullptr && touched[(size_t) i] ? v->offset[(size_t) i] : 0.0f, std::memory_order_relaxed);
    if (v != nullptr)
    {
        for (int o = 0; o < numOscs; ++o)
        {
            const auto& w = v->oscs[(size_t) o];
            d.position[o].store (w.getPlace(), std::memory_order_relaxed);
            if (plans[(size_t) o].shape.engine == granular)
                for (int i = 0; i < maxGrains; ++i)
                {
                    float place = 0, size = 0;
                    w.getGrain (i, place, size);
                    d.grains[o][i].place.store (place, std::memory_order_relaxed);
                    d.grains[o][i].size.store (size, std::memory_order_relaxed);
                }
        }
        for (int f = 0; f < numFilters; ++f) d.cutoff[f].store (std::atan (v->moves.filters[f].g.target) * (float) (rate * over * 2) / pi, std::memory_order_relaxed);
        d.satTrim.store (v->trimmed, std::memory_order_relaxed);
        d.satLevel.store (v->reach, std::memory_order_relaxed);
    }
    d.seqPlace.store ((float) std::fmod (v != nullptr ? v->seqPlace : freeSeq, 65536.0), std::memory_order_relaxed);
    d.seqValue.store (v != nullptr ? v->src[fromSeq] : 0.0f, std::memory_order_relaxed);
    d.follower.store (std::min (1.0f, follow), std::memory_order_relaxed);
    for (int i = toFx; i < numDests; ++i) d.offset[i].store (touched[(size_t) i] ? fxOffset[(size_t) (i - toFx)] : 0.0f, std::memory_order_relaxed);
    rack.publish (d.fx);
    d.bend.store (channels[1].bend, std::memory_order_relaxed);
    d.wheel.store (channels[1].wheel, std::memory_order_relaxed);
    d.notes.store (notes, std::memory_order_relaxed);
    d.frame.fetch_add (1, std::memory_order_release);
}
}
