#include "OriginEngine.h"
#include "../Effects/FastMath.h"

#include <complex>
#include <cstring>

namespace valley::origin2
{
namespace fast = valley::fx::fast;

namespace
{
    constexpr float voiceScale = 0.708f;        // una voz con un oscilador a 0 dB y Volume a 0: −12 dBFS eficaces
    constexpr float headroom = 0.6f;            // a qué nivel entra la señal en lo que satura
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
    float noteValue (int note)                  { return clamp ((float) (note - 60) / 60.0f, -1.0f, 1.0f); }
    /** Los trozos se calculan de cuatro en cuatro. */
    constexpr int up4 (int n)                   { return (n + 3) & ~3; }

    // Q del SVF: de 0,707 a 25. k del ladder: a 4 autooscila; la mitad del mando queda para lo que pasa cerca
    float svfDamping (float res)                { return 1.41421356f * fast::exp2 (-5.14f * res); }
    float ladderFeedback (float res)            { const float a = 1.0f - res; return 4.15f * (1.0f - a * std::sqrt (a)); }

    /** Cuánto de la entrada y de cada etapa del ladder sale. */
    const float* ladderTaps (int model)
    {
        static constexpr float low24[] = { 0, 0, 0, 0, 1 }, low12[] = { 0, 0, 1, 0, 0 }, band12[] = { 0, 2, -2, 0, 0 }, high24[] = { 1, -4, 6, -4, 1 };
        return model == ladderLow12 ? low12 : model == ladderBand12 ? band12 : model == ladderHigh24 ? high24 : low24;
    }
    constexpr bool isLadder (int model)         { return model <= ladderHigh24; }

    /** Los mandos que cambian el nivel de algo: van a su sitio en unos 10 ms, sin esquinas. */
    constexpr auto slowParams = []
    {
        constexpr int each[] = { oscPosition, oscLevel, oscPan, oscWidth, oscModAmount, oscWarpAmount, oscFold, partials, tilt, oddEven, focus }, common[] = { subLevel, filterRes, filterDrive, filterMix, volume };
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
void Engine::prepare (double sampleRate)
{
    rate = sampleRate;
    for (int d = 1; d < numDests; ++d)
        ranges[(size_t) d] = d == toPitch ? Range { -0.5f * pitchSpan, 0.5f * pitchSpan, 1.0f } : Range::of (params()[(size_t) destParam (d)]);
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v = {};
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
    modelFade = 1;
    fresh = true;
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

float Engine::lfoValue (int l, const LfoState& s, const float* p) const
{
    const double at = s.phase + p[lfo (l, lfoPhase)] / 360.0;
    const int shape = choice (p[lfo (l, lfoShape)]);
    float v;
    if (shape == sampleHold || shape == smoothRandom)
    {
        const double cycle = std::floor (at);
        v = dice (s.seed, (int64_t) cycle);
        if (shape == smoothRandom) v += (dice (s.seed, (int64_t) cycle + 1) - v) * smooth ((float) (at - cycle));
    }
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
    *to = v;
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
    v = {};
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
    v.filterOn = p[filterOn] > 0.5f ? 1.0f : 0.0f;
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
void Engine::begin (const float* p, const Clock& clock)
{
    bpm = clock.bpm > 1 ? clock.bpm : 120;
    numSlots = 0;
    touched.fill (false);
    used.fill (false);
    for (int r = 0; r < numRoutes; ++r)
    {
        const Slot s { choice (p[route (r, routeSource)]), choice (p[route (r, routeDest)]), p[route (r, routeAmount)] * 0.01f };
        if (p[route (r, routeOn)] < 0.5f || s.source == noSource || s.dest == noDest || s.amount == 0.0f) continue;
        slots[(size_t) numSlots++] = s;
        used[(size_t) s.source] = touched[(size_t) s.dest] = true;
    }
    // Un LFO libre es de todas las notas: su Rate lo mueve lo que también es de todas (macros, controles MIDI y la última nota)
    freeOffset.fill (0);
    for (int i = 0; i < numSlots; ++i)
        if (const auto& s = slots[(size_t) i]; s.dest >= toLfoRate && s.dest < toVolume) freeOffset[(size_t) (s.dest - toLfoRate)] += common (s.source, p) * s.amount;

    planOscillators (p);

    const bool calm = fresh;                    // recién preparado, o en silencio: lo que cambie entra ya puesto
    if (fresh) for (int i : slowParams) lately[(size_t) i] = ahead[(size_t) i] = p[i];
    fresh = false;
    gliding = std::any_of (slowParams.begin(), slowParams.end(), [&] (int i) { return lately[(size_t) i] != p[i] || ahead[(size_t) i] != p[i]; });
    measure (p, base);

    for (int l = 0; l < numLfos; ++l)
        if (clock.playing && p[lfo (l, lfoSync)] > 0.5f)
        {
            freeLfos[(size_t) l].phase = clock.beat / beatLengths[choice (p[lfo (l, lfoBeats)])];
            freeOffset[(size_t) l] = 0;         // con la canción, manda la canción
        }

    if (const int wanted = choice (p[filterModel]); wanted != model && (modelFade >= 1 || calm))
    {
        oldModel = model;
        model = wanted;
        modelFade = active > 0 && ! calm ? 0.0f : 1.0f;             // si no, una nota en la primera muestra de la canción empezaba con el filtro de antes
        for (auto& v : voices) { v.filters[1] = v.filters[0]; v.filters[0] = {}; }
    }
}

float Engine::common (int source, const float* p) const
{
    const auto& c = channels[(size_t) latest.channel];
    if (source >= fromMacro && source < fromVelocity) return p[macro0 + source - fromMacro] * 0.01f;
    switch (source)
    {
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
    costFixed = 5;
    costPerHz = 0;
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
        if (touched[(size_t) d]) b.knob[(size_t) d] = d == toPitch ? 0.5f : ranges[(size_t) d].to (p[destParam (d)]);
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
        v.amp.jump (0);
        v.fresh = false;
    }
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
    const auto towards = [slew] (float& x, bool on) { x = on ? std::min (1.0f, x + slew) : std::max (0.0f, x - slew); return smooth (x); };
    const float vary = 0.01f * p[variance];

    // ── Moduladores
    float src[numSources];
    for (int l = 0; l < numLfos; ++l)
    {
        auto& own = v.lfos[(size_t) l];
        const bool free = choice (p[lfo (l, lfoTrigger)]) == freeRunning;
        const double speed = lfoRate (l, p, free ? freeOffset[(size_t) l] : touched[(size_t) (toLfoRate + l)] ? v.offset[(size_t) (toLfoRate + l)] : 0.0f);
        if (free) own.phase = freeLfos[(size_t) l].phase + speed * (offset + period);
        else      own.phase += speed * rate * seconds;
        // Los que no mueven nada, solo en la nota que se dibuja
        if (used[(size_t) (fromLfo + l)] || v.order == counter)
            src[fromLfo + l] = own.value = lfoValue (l, free ? LfoState { own.phase, freeLfos[(size_t) l].seed } : own, p);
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
        src[fromEnv + e] = v.envs[(size_t) e].level;
    }
    for (int m = 0; m < numMacros; ++m) src[fromMacro + m] = p[macro0 + m] * 0.01f;
    src[fromVelocity] = v.velocity;
    src[fromNote] = noteValue (v.note);
    src[fromWheel] = c.wheel;
    src[fromPressure] = std::max (c.press, v.press);
    src[fromSlide] = c.slide;
    src[fromBend] = c.bend;
    src[fromRandom] = v.random;

    if (numSlots > 0)
    {
        for (int d = 0; d < numDests; ++d) if (touched[(size_t) d]) v.offset[(size_t) d] = 0;
        for (int i = 0; i < numSlots; ++i) v.offset[(size_t) slots[(size_t) i].dest] += src[slots[(size_t) i].source] * slots[(size_t) i].amount;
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
    const float subFade = towards (v.subOn, p[subOn] > 0.5f);
    go (v.sub, subFade * towards (v.subLoud, subHeard) * (touched[toSub] ? 1.41421356f * dbToGain (valueOf (toSub, 0, v, b)) : b.sub) * 0.3548f);
    go (v.subGiven, subFade);
    tune (subHz, v.subInc, v.subNextInc, v.subTurn);

    // ── Filtro
    const float cut = valueOf (toCutoff, p[filterCutoff], v, b) + 0.01f * p[filterKey] * ((float) played - 60.0f) + valueOf (toFilterEnv, p[filterEnv], v, b) * v.envs[1].level
                    + 0.5f * walk[numOscs] + 7.0f * vary * v.vary[2];
    const float cutHz = std::min (440.0f * fast::exp2 ((clamp (cut, 0.0f, 140.0f) - 69.0f) / 12.0f), 0.47f * (float) rate);
    const float res = 0.01f * valueOf (toRes, p[filterRes], v, b), driveDb = valueOf (toDrive, p[filterDrive], v, b);
    const float wet = towards (v.filterOn, p[filterOn] > 0.5f) * 0.01f * valueOf (toFilterMix, p[filterMix], v, b);
    const float feedback = ladderFeedback (res);
    const float turn = pi * cutHz / (float) (rate * over);
    // Autooscilando, la saturación baja el tono (un 0,86 % en graves, nada a 8 kHz): se le devuelve, y con Key Track al 100 % se puede tocar
    const float inTune = isLadder (model) && feedback > 4.0f ? 1.0f + (feedback - 4.0f) * (0.0767f * fast::exp2 (-7.6f * turn) - 0.0193f) : 1.0f;
    go (v.g, fastTan (turn * inTune));
    go (v.feedback, feedback);
    go (v.damping, svfDamping (res));
    go (v.drive, fast::dbToGain (driveDb));
    go (v.wet, wet * fast::dbToGain (-12.0f * (1.0f - fast::exp2 (-driveDb / 8.0f))));      // más empuje, pero no más volumen
    go (v.dry, 1.0f - wet);

    // ── Volumen
    if (v.dying) v.kill = std::max (0.0f, v.kill - seconds / 0.005f);
    const float byVelocity = (1.0f + 0.01f * p[velocity] * (v.velocity * v.velocity - 1.0f)) * (vary > 0 ? fast::dbToGain (3.0f * vary * v.vary[0]) : 1.0f);
    // Un ataque de 1 ms o más entra y acaba redondeado (0,4 ms); con el ataque a cero, el golpe sale en seco. Al soltar, siempre redondeado: cuanto
    // más corto el Release, más, que es cuando la esquina se oye
    const bool leaving = v.envs[0].stage == Envelope::release || v.envs[0].stage == Envelope::off;
    const float corner = leaving ? std::min (0.1f * p[env (0, envRelease)], 7.0f / p[env (0, envRelease)]) : 0.0f;
    const float lag = 1.0e-3f * std::max (corner, std::min (0.4f, 0.25f * p[env (0, envAttack)])), target = v.envs[0].level;
    v.level = lag > 1.0e-5f && seconds > 0 && std::abs (target - v.level) > 1.0e-4f ? target + (v.level - target) * std::exp (-seconds / lag) : target;
    go (v.amp, voiceScale * v.level * byVelocity * smooth (v.kill));
    v.ending = (v.envs[0].stage == Envelope::off && v.level <= 0) || v.kill <= 0;
}

//==============================================================================
void Engine::silence (Lane& lane, int from, int to) const
{
    for (auto* x : { lane.L, lane.R, lane.directL, lane.directR, lane.amp, lane.wet, lane.feedback }) std::fill (x + from, x + to, 0.0f);
    for (auto* x : { lane.g, lane.damping, lane.drive, lane.dry }) std::fill (x + from, x + to, 1.0f);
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
    const auto straight = [&] (int o)
    {
        const auto& plan = plans[(size_t) o];
        const bool toFilter = plan.route == throughFilter;
        const int s = v.oscs[(size_t) o].listensTo();
        float* const tap = plan.feeds ? signals[o] + 2 : nullptr;
        if (! idle (v, o)) v.oscs[(size_t) o].render (plan, s >= 0 ? signals[s] + 2 : nullptr, leaderOf (o, 0), (toFilter ? lane.L : lane.directL) + at, (toFilter ? lane.R : lane.directR) + at, tap, count, k);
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
                const bool toFilter = plan.route == throughFilter;
                float* const tap = plan.feeds ? signals[o] + 2 + n : nullptr;
                if (! idle (v, o)) v.oscs[(size_t) o].renderOne (plan, s >= 0 ? &x : nullptr, leaderOf (o, n), (toFilter ? lane.L : lane.directL)[at + n], (toFilter ? lane.R : lane.directR)[at + n], tap, k + n);
                else if (tap != nullptr) *tap = 0;
            }
    }
    for (int i = 0; i < numDownstream; ++i) straight (downstream[i]);
}

/** Las señales de una voz durante n muestras. */
void Engine::fill (Voice& v, Lane& lane, int n, const float* p)
{
    const int total = n * over;
    float signals[numModSources][Oscillator::room + 2];
    for (int done = 0; done < n;)
    {
        const int at = done * over;
        if (v.clock == 0)
        {
            if (v.ending) { v.on = false; --active; }
            if (! v.on)
            {
                silence (lane, at, up4 (total));
                return;
            }
            control (v, p, done);
        }
        const int m = std::min (n - done, period - v.clock), count = m * over, k = v.clock * over;
        for (auto* x : { lane.L, lane.R, lane.directL, lane.directR }) std::fill (x + at, x + at + up4 (count), 0.0f);

        // ── El sub, lo primero: también puede modular
        for (int s = 0; s < numModSources; ++s) std::copy_n (v.heard[(size_t) s].data(), 2, signals[s]);
        const bool subSounds = ! v.sub.isZero();
        uint32_t subPhases[Oscillator::room];
        const Leader subLead { subPhases, v.subInc, v.subTurn };
        const bool subFiltered = choice (p[subRoute]) == throughFilter;
        float *l = (subFiltered ? lane.L : lane.directL) + at, *r = (subFiltered ? lane.R : lane.directR) + at;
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
            const float s = y * v.sub.one ((float) (k + i));
            l[i] += s;
            r[i] += s;
        }
        oscillators (v, lane, at, count, k, signals, subLead);
        for (int s = 0; s < numModSources; ++s)
            if (s == modFromSub ? subFeeds : plans[(size_t) s].feeds) std::copy_n (signals[s] + count, 2, v.heard[(size_t) s].data());

        for (int i = 0; i < count; i += 4)
        {
            const auto t = (float) (k + i);
            v.g.at (t).store (lane.g + at + i);
            v.feedback.at (t).store (lane.feedback + at + i);
            v.damping.at (t).store (lane.damping + at + i);
            v.drive.at (t).store (lane.drive + at + i);
            v.wet.at (t).store (lane.wet + at + i);
            v.dry.at (t).store (lane.dry + at + i);
            v.amp.at (t).store (lane.amp + at + i);
        }
        v.clock = (v.clock + m) & (period - 1);
        done += m;
    }
}

//==============================================================================
namespace
{
    f4 pair (const float (&a)[2], const float (&b)[2])          { return { a[0], a[1], b[0], b[1] }; }
    void split (f4 x, float (&a)[2], float (&b)[2])             { float v[4]; x.store (v); a[0] = v[0]; a[1] = v[1]; b[0] = v[2]; b[1] = v[3]; }

    /** El Drive: satura la entrada con la media de la curva entre dos muestras seguidas, que quita casi todo el aliasing y cuesta una raíz más. Para x/√(1+⅔x²)
        esa media sale exacta y sin divisiones entre cero: (x₁+x₀) / (√(1+⅔x₁²) + √(1+⅔x₀²)). A 0 dB no toca nada; desde 6 dB, todo pasa por ella. */
    struct Push
    {
        f4 last, root;
        explicit Push (f4 x) : last (x), root (sqrt (f4 (1.0f) + f4 (2.0f / 3.0f) * x * x)) {}
        f4 operator() (f4 x, f4 drive)
        {
            const f4 one (1.0f), in = x * drive * f4 (headroom), next = sqrt (one + f4 (2.0f / 3.0f) * in * in);
            const f4 pushed = (in + last) / (next + root);
            last = in;
            root = next;
            return in + min (one, drive - one) * (pushed - in);
        }
    };
}

/** Ladder de cuatro etapas, cada una con su saturación y la realimentación sin retardo (por eso autooscila afinado). Dos voces a la vez.
    Cada etapa satura según su salida anterior: con eso queda un sistema lineal en cada muestra, que se resuelve de una vez. */
void Engine::ladder (Voice::Filter& a, Voice::Filter& b, Lane& la, Lane& lb, const float* taps, int count)
{
    f4 s1 = pair (a.s[0], b.s[0]), s2 = pair (a.s[1], b.s[1]), s3 = pair (a.s[2], b.s[2]), s4 = pair (a.s[3], b.s[3]);
    f4 y0 = pair (a.y[0], b.y[0]), y1 = pair (a.y[1], b.y[1]), y2 = pair (a.y[2], b.y[2]), y3 = pair (a.y[3], b.y[3]), y4 = pair (a.y[4], b.y[4]);
    Push push (pair (a.x, b.x));
    const f4 one (1.0f), c (2.0f / 3.0f), t0 (taps[0] / headroom), t1 (taps[1] / headroom), t2 (taps[2] / headroom), t3 (taps[3] / headroom), t4 (taps[4] / headroom);

    for (int i = 0; i < count; i += 4)
    {
        f4 x[4] = { f4::load (la.L + i), f4::load (la.R + i), f4::load (lb.L + i), f4::load (lb.R + i) }, out[4];
        turn4 (x[0], x[1], x[2], x[3]);
        for (int j = 0; j < 4; ++j)
        {
            if (i + j >= count) { out[j] = f4 (0.0f); continue; }
            const int at = i + j;
            const f4 g (la.g[at], la.g[at], lb.g[at], lb.g[at]), d (la.drive[at], la.drive[at], lb.drive[at], lb.drive[at]);
            const f4 k (la.feedback[at], la.feedback[at], lb.feedback[at], lb.feedback[at]);
            // Al subir la resonancia un ladder pierde graves: se le devuelve la mitad
            const f4 in = push (x[j], d) * (one + f4 (0.5f) * k);
            const f4 r0 = sqrt (one + c * y0 * y0), r1 = sqrt (one + c * y1 * y1), r2 = sqrt (one + c * y2 * y2), r3 = sqrt (one + c * y3 * y3), r4 = sqrt (one + c * y4 * y4);
            const f4 p1 = one / (r1 + g), p2 = one / (r2 + g), p3 = one / (r3 + g), p4 = one / (r4 + g);
            const f4 rest = p4 * (s4 + g * p3 * (s3 + g * p2 * (s2 + g * p1 * s1))), gain = (g * p1) * (g * p2) * (g * p3) * (g * p4), kr = k * r4;
            const f4 z0 = (in - kr * rest) / (r0 + kr * gain);
            const f4 z1 = p1 * (s1 + g * z0), z2 = p2 * (s2 + g * z1), z3 = p3 * (s3 + g * z2), z4 = p4 * (s4 + g * z3), g2 = g + g;
            s1 += g2 * (z0 - z1);
            s2 += g2 * (z1 - z2);
            s3 += g2 * (z2 - z3);
            s4 += g2 * (z3 - z4);
            y0 = r0 * z0; y1 = r1 * z1; y2 = r2 * z2; y3 = r3 * z3; y4 = r4 * z4;
            out[j] = t0 * y0 + t1 * y1 + t2 * y2 + t3 * y3 + t4 * y4;
        }
        turn4 (out[0], out[1], out[2], out[3]);
        out[0].store (la.outL + i);
        out[1].store (la.outR + i);
        out[2].store (lb.outL + i);
        out[3].store (lb.outR + i);
    }

    split (s1, a.s[0], b.s[0]); split (s2, a.s[1], b.s[1]); split (s3, a.s[2], b.s[2]); split (s4, a.s[3], b.s[3]);
    split (push.last, a.x, b.x);
    split (y0, a.y[0], b.y[0]); split (y1, a.y[1], b.y[1]); split (y2, a.y[2], b.y[2]); split (y3, a.y[3], b.y[3]); split (y4, a.y[4], b.y[4]);
}

/** Filtro de variables de estado (el de Auto Filter), limpio: solo satura la entrada, y solo si se le da Drive. */
void Engine::svf (Voice::Filter& a, Voice::Filter& b, Lane& la, Lane& lb, int which, int count)
{
    f4 s1 = pair (a.s[0], b.s[0]), s2 = pair (a.s[1], b.s[1]), s3 = pair (a.s[2], b.s[2]), s4 = pair (a.s[3], b.s[3]);
    Push push (pair (a.x, b.x));
    const f4 one (1.0f), two (2.0f);
    const bool twice = which == svfLow24 || which == svfHigh24, low = which == svfLow12 || which == svfLow24, high = which == svfHigh12 || which == svfHigh24;

    for (int i = 0; i < count; i += 4)
    {
        f4 x[4] = { f4::load (la.L + i), f4::load (la.R + i), f4::load (lb.L + i), f4::load (lb.R + i) }, out[4];
        turn4 (x[0], x[1], x[2], x[3]);
        for (int j = 0; j < 4; ++j)
        {
            if (i + j >= count) { out[j] = f4 (0.0f); continue; }
            const int at = i + j;
            const f4 g (la.g[at], la.g[at], lb.g[at], lb.g[at]), d (la.drive[at], la.drive[at], lb.drive[at], lb.drive[at]);
            const f4 k (la.damping[at], la.damping[at], lb.damping[at], lb.damping[at]);
            f4 v = push (x[j], d) * f4 (1.0f / headroom);

            const auto section = [&] (f4 in, f4 damping, f4& m1, f4& m2)
            {
                const f4 a1 = one / (one + g * (g + damping)), a2 = g * a1, a3 = g * a2, v3 = in - m2;
                const f4 band = a1 * m1 + a2 * v3, bottom = m2 + a2 * m1 + a3 * v3;
                m1 = two * band - m1;
                m2 = two * bottom - m2;
                return std::pair<f4, f4> { band, bottom };
            };
            if (twice)
            {
                // Dos secciones: con la resonancia a cero, un Butterworth de cuarto orden
                const auto [b1, l1] = section (v, f4 (1.84776f), s3, s4);
                v = low ? l1 : v - f4 (1.84776f) * b1 - l1;
                const f4 k2 = max (f4 (0.04f), k * f4 (0.5412f));
                const auto [b2, l2] = section (v, k2, s1, s2);
                out[j] = low ? l2 : v - k2 * b2 - l2;
            }
            else
            {
                const auto [band, bottom] = section (v, k, s1, s2);
                out[j] = low ? bottom : high ? v - k * band - bottom : which == svfNotch ? v - k * band : band * sqrt (f4 (1.41421356f) * k);
            }
        }
        turn4 (out[0], out[1], out[2], out[3]);
        out[0].store (la.outL + i);
        out[1].store (la.outR + i);
        out[2].store (lb.outL + i);
        out[3].store (lb.outR + i);
    }
    split (push.last, a.x, b.x);
    split (s1, a.s[0], b.s[0]); split (s2, a.s[1], b.s[1]); split (s3, a.s[2], b.s[2]); split (s4, a.s[3], b.s[3]);
}

void Engine::runFilter (int which, int slot, Voice& a, Voice& b, Lane& la, Lane& lb, int count)
{
    if (isLadder (which)) ladder (a.filters[slot], b.filters[slot], la, lb, ladderTaps (which), count);
    else                  svf (a.filters[slot], b.filters[slot], la, lb, which, count);
}

float Engine::filterGain (int which, float hz, float cutoffHz, float res, float mix)
{
    using C = std::complex<float>;
    const C s (0.0f, hz / std::max (1.0f, cutoffHz));
    C h;
    if (isLadder (which))
    {
        const float k = ladderFeedback (res);
        const float* taps = ladderTaps (which);
        const C p = 1.0f / (1.0f + s);
        const C u = (1.0f + 0.5f * k) / (1.0f + k * p * p * p * p);
        h = u * (taps[0] + p * (taps[1] + p * (taps[2] + p * (taps[3] + p * taps[4]))));
    }
    else
    {
        const float k = svfDamping (res);
        const auto top = [&s] (float damping) { return 1.0f / (s * s + damping * s + 1.0f); };
        const float k2 = std::max (0.04f, k * 0.5412f);
        switch (which)
        {
            case svfLow24:  h = top (1.84776f) * top (k2); break;
            case svfBand12: h = s * top (k) * std::sqrt (1.41421356f * k); break;
            case svfHigh12: h = s * s * top (k); break;
            case svfHigh24: h = s * s * top (1.84776f) * s * s * top (k2); break;
            case svfNotch:  h = (s * s + 1.0f) * top (k); break;
            default:        h = top (k); break;
        }
    }
    h = h * mix + (1.0f - mix);
    return 20.0f * std::log10 (std::abs (h) + 1.0e-6f);
}

//==============================================================================
void Engine::renderSegment (float* L, float* R, int n, const float* p)
{
    const int count = n * over;
    std::fill (busL.begin(), busL.begin() + up4 (count), 0.0f);
    std::fill (busR.begin(), busR.begin() + up4 (count), 0.0f);

    Voice* on[numVoices + numDying];
    int num = 0;
    for (auto& v : voices) if (v.on) on[num++] = &v;

    const float fadeStep = 1.0f / (float) (0.010 * rate * over);
    for (int i = 0; i < num; i += 2)
    {
        Voice& a = *on[i];
        Voice& b = i + 1 < num ? *on[i + 1] : nobody;
        auto &la = lanes[0], &lb = lanes[1];
        fill (a, la, n, p);
        if (i + 1 < num) fill (b, lb, n, p);
        else silence (lb, 0, up4 (count));

        if (modelFade < 1)
        {
            // Cambio de filtro: suenan los dos y se cruzan
            float held[2][2][Lane::size];
            runFilter (oldModel, 1, a, b, la, lb, count);
            for (int v = 0; v < 2; ++v)
            {
                std::copy_n (lanes[(size_t) v].outL, count, held[v][0]);
                std::copy_n (lanes[(size_t) v].outR, count, held[v][1]);
            }
            runFilter (model, 0, a, b, la, lb, count);
            for (int v = 0; v < 2; ++v)
                for (int j = 0; j < count; ++j)
                {
                    const float t = smooth (std::min (1.0f, modelFade + fadeStep * (float) j));
                    auto& lane = lanes[(size_t) v];
                    lane.outL[j] = held[v][0][j] + t * (lane.outL[j] - held[v][0][j]);
                    lane.outR[j] = held[v][1][j] + t * (lane.outR[j] - held[v][1][j]);
                }
        }
        else runFilter (model, 0, a, b, la, lb, count);

        for (int v = 0; v < (i + 1 < num ? 2 : 1); ++v)
        {
            const auto& lane = lanes[(size_t) v];
            for (int j = 0; j < count; j += 4)
            {
                const f4 wet = f4::load (lane.wet + j), dry = f4::load (lane.dry + j), amp = f4::load (lane.amp + j);
                (f4::load (busL.data() + j) + amp * (wet * f4::load (lane.outL + j) + dry * f4::load (lane.L + j) + f4::load (lane.directL + j))).store (busL.data() + j);
                (f4::load (busR.data() + j) + amp * (wet * f4::load (lane.outR + j) + dry * f4::load (lane.R + j) + f4::load (lane.directR + j))).store (busR.data() + j);
            }
        }
    }
    if (modelFade < 1) modelFade = std::min (1.0f, modelFade + fadeStep * (float) count);

    // ── Bajar a la frecuencia de la tarjeta, quitar la continua y el volumen
    auto* lead = newest();
    float loud = p[volume];
    if (gliding)
    {
        // Al final del trozo: por dónde van los mandos
        std::array<float, numParams> now;
        std::copy_n (p, numParams, now.begin());
        std::array<float, numParams> middle;
        glideParams (now.data(), (float) n / (float) rate, middle.data());
        for (int i : slowParams) { lately[(size_t) i] = now[(size_t) i]; ahead[(size_t) i] = middle[(size_t) i]; }
        loud = now[volume];
        if (touched[toVolume]) base.knob[toVolume] = ranges[toVolume].to (loud);
        gliding = std::any_of (slowParams.begin(), slowParams.end(), [&] (int i) { return lately[(size_t) i] != p[i] || ahead[(size_t) i] != p[i]; });
        if (! gliding && touched[toVolume]) base.knob[toVolume] = ranges[toVolume].to (p[volume]);
    }
    const float target = dbToGain (lead != nullptr ? valueOf (toVolume, loud, *lead, base) : loud);
    if (outGain < 0) outGain = target;
    const float step = (target - outGain) / (float) n;
    const auto dc = (float) (2.0 * pi * 5.0 / rate), release = (float) std::exp (-1.0 / (0.2 * rate));
    for (int i = 0; i < n; ++i)
    {
        float out[2];
        if (over == 4)
        {
            const float w[4][2] = { { busL[(size_t) i * 4], busR[(size_t) i * 4] }, { busL[(size_t) i * 4 + 1], busR[(size_t) i * 4 + 1] },
                                    { busL[(size_t) i * 4 + 2], busR[(size_t) i * 4 + 2] }, { busL[(size_t) i * 4 + 3], busR[(size_t) i * 4 + 3] } };
            float half[2][2];
            first.run (w[0], w[1], half[0]);
            first.run (w[2], w[3], half[1]);
            down.run (half[0], half[1], out);
        }
        else
        {
            const float older[] = { busL[(size_t) i * 2], busR[(size_t) i * 2] }, newer[] = { busL[(size_t) i * 2 + 1], busR[(size_t) i * 2 + 1] };
            down.run (older, newer, out);
        }
        outGain += step;
        dcL += dc * (out[0] - dcL);
        dcR += dc * (out[1] - dcR);
        const float l = (out[0] - dcL) * outGain, r = (out[1] - dcR) * outGain, m = std::max (std::abs (l), std::abs (r));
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
    outGain = target;

    for (int l = 0; l < numLfos; ++l) freeLfos[(size_t) l].phase += lfoRate (l, p, freeOffset[(size_t) l]) * n;
}

void Engine::render (float* L, float* R, int n, const float* p, const Clock& clock)
{
    begin (p, clock);
    for (auto& s : settling) s = std::max (0, s - n);
    if (wantedOver != over)
    {
        for (auto& v : voices) fadeOut (v);
        if (active == 0) setOversampling (wantedOver);
    }
    for (int done = 0; done < n;)
    {
        const int m = std::min (n - done, segment);
        if (active > 0) tail = (int) (0.4 * rate);          // lo que tarda en apagarse el filtro que quita la continua
        if (active > 0 || tail > 0)
        {
            renderSegment (L + done, R + done, m, p);
            if (active == 0) tail -= m;
            if (tail < (int) (0.35 * rate)) { peak = 0; peakHold = 0; }     // el techo tampoco se acuerda de lo de antes
        }
        else
        {
            for (int l = 0; l < numLfos; ++l) freeLfos[(size_t) l].phase += lfoRate (l, p, freeOffset[(size_t) l]) * m;
            outGain = -1;
            fresh = true;                       // en silencio los mandos no van a ningún sitio: la nota que venga empieza donde estén
        }
        done += m;
    }
}

void Engine::publish (Display& d) const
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
        d.lfoPhase[l].store ((float) (phase - std::floor (phase)), std::memory_order_relaxed);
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
        d.cutoff.store (std::atan (v->g.target) * (float) (rate * over) / pi, std::memory_order_relaxed);
    }
    d.bend.store (channels[1].bend, std::memory_order_relaxed);
    d.wheel.store (channels[1].wheel, std::memory_order_relaxed);
    d.notes.store (notes, std::memory_order_relaxed);
    d.frame.fetch_add (1, std::memory_order_release);
}
}
