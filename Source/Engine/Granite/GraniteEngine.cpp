#include "GraniteEngine.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace valley::granite
{
namespace
{
    constexpr double pi = 3.14159265358979323846, twoPi = 2.0 * pi;
    constexpr int tick = 16;                    // cada cuántas muestras se mira la modulación (con LFO en Ratio, cada 4)

    float clamp01 (float x)                     { return x < 0.0f ? 0.0f : x > 1.0f ? 1.0f : x; }
    float gainOf (float db)                     { return db <= -59.9f ? 0.0f : std::pow (10.0f, db * 0.05f); }
    double wrap (double x)                      { return x - std::floor (x); }

    /** Los mandos que van en octavas, de 0 a 1. */
    constexpr double sizeLow = 0.002, sizeHigh = 2.0, sizeLeast = 0.0005, cutLow = 20.0, cutHigh = 20000.0, rateLow = 0.01, rateHigh = 20.0;
}

//==============================================================================
std::unique_ptr<Sound> Sound::make (const std::vector<float>& left, const std::vector<float>& right, double sr)
{
    if (left.empty() || ! (sr > 0))
        return {};

    auto s = std::make_unique<Sound>();
    s->stereo = right.size() == left.size();
    s->length = (int) left.size();
    s->sampleRate = sr;

    float peak = 0.0f;
    for (auto* c : { &left, &right })
        for (float x : *c)
            if (std::isfinite (x)) peak = std::max (peak, std::abs (x));
    const float gain = peak > 1.0e-7f ? 1.0f / peak : 1.0f;

    // Paso bajo de fase lineal a media banda (Kaiser), para cada octava
    constexpr int half = 23;
    float kernel[2 * half + 1];
    {
        const auto bessel = [] (double x) { double sum = 1, term = 1; for (int k = 1; k < 24; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; } return sum; };
        double total = 0;
        for (int i = -half; i <= half; ++i)
        {
            const double x = pi * 0.46 * i, u = (double) i / (half + 1);
            kernel[i + half] = (float) ((i == 0 ? 1.0 : std::sin (x) / x) * bessel (8.0 * std::sqrt (1.0 - u * u)));
            total += kernel[i + half];
        }
        for (auto& k : kernel) k = (float) (k / total);
    }

    for (int c = 0; c < (s->stereo ? 2 : 1); ++c)
    {
        const auto& from = c == 0 ? left : right;
        auto& first = s->levels[0].data[c];
        first.assign ((size_t) s->length + 2 * pad, 0.0f);
        for (int i = 0; i < s->length; ++i)
            first[(size_t) (i + pad)] = std::isfinite (from[(size_t) i]) ? from[(size_t) i] * gain : 0.0f;
        s->levels[0].length = s->length;

        for (int l = 1; l < numLevels; ++l)
        {
            const auto& before = s->levels[(size_t) l - 1];
            auto& now = s->levels[(size_t) l];
            now.length = (before.length + 1) / 2;
            now.data[c].assign ((size_t) now.length + 2 * pad, 0.0f);
            const float* in = before.data[c].data() + pad;
            for (int i = 0; i < now.length; ++i)
            {
                float sum = 0.0f;
                for (int k = std::max (-half, -2 * i); k <= half && 2 * i + k < before.length; ++k)
                    sum += in[2 * i + k] * kernel[k + half];
                now.data[c][(size_t) (i + pad)] = sum;
            }
        }
    }

    return s;
}

//==============================================================================
// Los parámetros comparten nombre con cosas de aquí: dentro del motor, p[…] siempre es el valor de un mando
float Engine::window (int mode, float shape, float t, float length)
{
    if (t <= 0.0f || t >= 1.0f) return 0.0f;

    if (mode == cloud)
        return 0.5f - 0.5f * std::cos ((float) twoPi * t);

    if (mode == loop)
    {
        // El fundido, como parte de lo que dura el grano (el siguiente entra mientras este sale)
        const float fade = std::max (clamp01 (shape), std::min (1.0f, 24.0f / length)), edge = fade / (1.0f + fade);
        const float x = std::min (t, 1.0f - t) / edge;
        return x >= 1.0f ? 1.0f : 0.5f - 0.5f * std::cos ((float) pi * x);
    }

    // Classic: de golpe seco con caída, a redonda en el centro, a subida con corte
    const float lean = clamp01 (std::abs (shape - 0.5f) * 2.0f);
    if (shape > 0.5f) t = 1.0f - t;
    const float peak = std::max (0.5f * (1.0f - lean), std::min (0.5f, 32.0f / length));
    if (t < peak) return 0.5f - 0.5f * std::cos ((float) pi * t / peak);
    const float u = (t - peak) / (1.0f - peak), round = 0.5f + 0.5f * std::cos ((float) pi * u);
    if (lean <= 0.0f) return round;
    constexpr float floor = 0.0067379f;
    return round + lean * ((std::exp (-5.0f * u) - floor) / (1.0f - floor) - round);
}

float Engine::lfoWave (int type, double phase)
{
    const auto p = (float) wrap (phase);
    switch (type)
    {
        case sine:      return std::sin ((float) twoPi * p);
        case triangle:  return p < 0.25f ? 4.0f * p : p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f;
        case up:        return p;
        case down:      return 1.0f - p;
        case rect:      return p < 0.5f ? 1.0f : -1.0f;
        default:        return 0.0f;
    }
}

float Engine::Envelope::advance (double seconds, double a, double d, float s, double r)
{
    constexpr float floor = 0.0183156f;                 // e^-4: las caídas llegan justo a su sitio en su tiempo
    const auto fall = [] (double t) { return ((float) std::exp (-4.0 * t) - floor) / (1.0f - floor); };

    for (int guard = 0; guard < 4 && stage >= 0; ++guard)
    {
        if (stage == 2) { value = s; return value; }
        const double length = std::max (1.0e-5, stage == 0 ? a : stage == 1 ? d : r);
        time += seconds / length;
        if (time < 1.0)
        {
            value = stage == 0 ? from + (1.0f - from) * (float) time : stage == 1 ? s + (1.0f - s) * fall (time) : from * fall (time);
            return value;
        }
        seconds = (time - 1.0) * length;
        time = 0;
        if (stage == 3) { stage = -1; value = 0; return 0; }
        value = stage == 0 ? 1.0f : s;
        ++stage;
    }
    return value;
}

//==============================================================================
void Engine::prepare (double sr)
{
    rate = sr > 0 ? sr : 48000;
    for (size_t i = 0; i < hann.size(); ++i)
        hann[i] = (float) (0.5 - 0.5 * std::cos (twoPi * (double) i / 1024.0));
    reset();
}

void Engine::reset()
{
    for (auto& v : voices) v = {};
    channels = {};
    numKeys = active = 0;
    counter = clock = 0;
    seeds = 1;
}

void Engine::setSound (const Sound* s)
{
    if (s == sound) return;
    sound = s;
    for (auto& v : voices)
    {
        for (auto& g : v.grains) g.on = false;
        v.numGrains = 0;
        v.wait[0] = v.wait[1] = 0;
    }
}

//==============================================================================
void Engine::handle (const Midi& m, const float* p)
{
    auto& c = channels[(size_t) std::clamp (m.channel, 1, 16)];

    switch (m.type)
    {
        case Midi::noteOn:
        {
            const Key k { m.note, m.channel, m.value };
            // Hold: con todas las teclas sueltas, una nota nueva borra las que se mantenían
            if (numKeys == 0)
                for (auto& v : voices)
                    if (v.on && v.latched) { v.latched = false; release (v); }

            const bool overlapping = numKeys > 0;
            for (int i = 0; i < numKeys; ++i)
                if (keys[(size_t) i].note == k.note && keys[(size_t) i].channel == k.channel)
                {
                    std::copy (keys.begin() + i + 1, keys.begin() + numKeys, keys.begin() + i);
                    --numKeys;
                    break;
                }
            if (numKeys == (int) keys.size()) { std::copy (keys.begin() + 1, keys.end(), keys.begin()); --numKeys; }
            keys[(size_t) numKeys++] = k;
            start (k, p, overlapping);
            break;
        }

        case Midi::noteOff:         noteOff (m.note, m.channel, p); break;
        case Midi::bend:            c.bend = m.value;  each (m.channel, [&] (Voice& v) { v.target[notePB] = m.value; }); break;
        case Midi::slide:           c.slide = m.value; each (m.channel, [&] (Voice& v) { v.target[slide] = m.value; }); break;
        case Midi::press:           c.press = m.value; each (m.channel, [&] (Voice& v) { v.target[press] = m.value; }); break;
        case Midi::wheel:           for (auto& one : channels) one.wheel = m.value; break;
        case Midi::notePress:
            each (m.channel, [&] (Voice& v) { if (v.held && v.note == m.note) v.target[press] = m.value; });
            break;

        case Midi::sustain:
            c.pedal = m.value >= 0.5f;
            if (! c.pedal)
                for (auto& v : voices)
                    if (v.on && v.sustained && v.channel == m.channel) { v.sustained = false; release (v); }
            break;

        case Midi::allNotesOff:
            numKeys = 0;
            for (auto& v : voices)
                if (v.on) { v.held = v.sustained = v.latched = false; release (v); }
            break;

        case Midi::allSoundOff:
            numKeys = 0;
            for (auto& v : voices) if (v.on) v.dying = true;
            break;
    }
}

/** Las voces a las que les llega lo que se mueve en un canal: en los de MPE, solo las que se siguen tocando. */
template <typename Fn> void Engine::each (int channel, Fn&& fn)
{
    for (auto& v : voices)
        if (v.on && v.channel == channel && (channel == 1 || v.held || v.sustained || v.latched)) fn (v);
}

void Engine::release (Voice& v)
{
    v.held = false;
    v.amp.release();
    v.second.release();
}

void Engine::noteOff (int note, int channel, const float* p)
{
    for (int i = 0; i < numKeys; ++i)
        if (keys[(size_t) i].note == note && keys[(size_t) i].channel == channel)
        {
            std::copy (keys.begin() + i + 1, keys.begin() + numKeys, keys.begin() + i);
            --numKeys;
            break;
        }

    for (auto& v : voices)
    {
        if (! v.on || v.dying || ! v.held || v.note != note || v.channel != channel) continue;

        // En Mono, al soltar se vuelve a la última tecla que sigue pulsada
        if (p[mono] >= 0.5f && numKeys > 0) { start (keys[(size_t) numKeys - 1], p, true); return; }

        v.held = false;
        if (p[hold] >= 0.5f) v.latched = true;
        else if (channels[(size_t) std::clamp (channel, 1, 16)].pedal) v.sustained = true;
        else release (v);
    }
}

void Engine::start (const Key& k, const float* p, bool legato)
{
    const bool one = p[mono] >= 0.5f;
    Voice* chosen = nullptr;

    if (one)
    {
        for (auto& v : voices)
            if (v.on && ! v.dying)
            {
                if (chosen == nullptr && legato && (v.held || v.sustained)) chosen = &v;
                else v.dying = true;
            }

        if (chosen != nullptr)
        {
            // Notas ligadas: la misma voz se va a la nueva nota, con todas sus modulaciones, en el tiempo de Glide
            chosen->note = k.note;
            chosen->channel = k.channel;
            chosen->held = true;
            chosen->target[key] = (float) k.note;
            chosen->target[vel] = k.velocity;
            chosen->target[rnd] = chosen->rng.bi();
            return;
        }
    }
    else
    {
        // Con ocho sonando se quita una: la que menos suena de las que ya se han soltado; si no hay, la más antigua
        int sounding = 0;
        Voice* oldest = nullptr;
        for (auto& v : voices)
        {
            if (! v.on || v.dying) continue;
            ++sounding;
            const auto worse = [&] (const Voice& a, const Voice& b)
            {
                const bool freeA = a.amp.stage == 3, freeB = b.amp.stage == 3;
                return freeA != freeB ? freeA : freeA ? a.amp.value < b.amp.value : a.order < b.order;
            };
            if (oldest == nullptr || worse (v, *oldest)) oldest = &v;
        }
        if (sounding >= numVoices) oldest->dying = true;
    }

    for (auto& v : voices)
        if (! v.on) { chosen = &v; break; }
    if (chosen == nullptr)                              // todas ocupadas apagándose: la que menos le queda
        chosen = &*std::min_element (voices.begin(), voices.end(), [] (const Voice& a, const Voice& b) { return (a.dying ? a.kill : 2.0f) < (b.dying ? b.kill : 2.0f); });

    auto& v = *chosen;
    v = {};
    v.on = v.held = true;
    v.note = k.note;
    v.channel = k.channel;
    v.order = ++counter;
    v.rng.s = 0x9e3779b9u * (uint32_t) (seeds++) | 1u;
    for (int i = 0; i < 4; ++i) v.rng.uni();
    v.source[key] = v.target[key] = (float) k.note;
    v.source[vel] = v.target[vel] = k.velocity;
    v.source[rnd] = v.target[rnd] = v.rng.bi();
    const auto& c = channels[(size_t) std::clamp (k.channel, 1, 16)];
    v.source[notePB] = v.target[notePB] = c.bend;
    v.source[slide] = v.target[slide] = c.slide;
    v.source[press] = v.target[press] = c.press;
    v.amp.start();
    v.second.start();
    v.lfoPhase = p[lfoPhaseMode] < 0.5f ? v.rng.uni() : p[lfoPhase] / 360.0;        // Free: cada nota, por donde caiga
    for (int i = 0; i < 2; ++i) { v.held1[i] = v.rng.bi(); v.held2[i] = v.rng.bi(); }
}

//==============================================================================
/** Las modulaciones de una voz para las próximas n muestras, y los granos que empiezan en ellas. */
void Engine::controlVoice (Voice& v, int n, const float* p, double bpm)
{
    const double seconds = n / rate;
    auto& s = v.source;

    // Las teclas y lo que se mueve en ellas, hacia su valor: en 5 ms, o en el tiempo de Glide si Mono está puesto
    const bool gliding = p[mono] >= 0.5f;
    const float quick = (float) (1.0 - std::exp (-seconds / 0.005)), slow = gliding ? (float) (1.0 - std::exp (-seconds * 4.0 / std::max (0.0005, (double) p[glide] * 0.001))) : 1.0f;
    for (int i : { notePB, slide, press }) s[(size_t) i] += (v.target[(size_t) i] - s[(size_t) i]) * std::min (quick, slow);
    for (int i : { key, vel, rnd }) s[(size_t) i] += (v.target[(size_t) i] - s[(size_t) i]) * slow;

    const float octaves = (s[key] - 60.0f) / 12.0f;
    const auto timeOf = [&] (int index, float follow) { return p[index] * 0.001 * std::exp2 (-octaves * follow * 0.01); };
    s[env1] = v.amp.advance (seconds, timeOf (env1A, p[env1Key]), timeOf (env1D, p[env1Key]), gainOf (p[env1S]), timeOf (env1R, p[env1Key]));
    s[env2] = v.second.advance (seconds, timeOf (env2A, p[env2Key]), timeOf (env2D, p[env2Key]), gainOf (p[env2S]), timeOf (env2R, p[env2Key]));
    if (v.amp.stage < 0) { v.on = false; return; }

    // Lo que suman las fuentes a un mando, en partes de su recorrido (100 = todo)
    const auto amount = [&] (int m, int src) { const int i = modIndex (m, src); return i < 0 ? 0.0f : p[i]; };
    static constexpr int own[] = { vel, notePB, slide, press, env1, env2, rnd };
    const auto sum = [&] (int m) { float x = 0; for (int src : own) if (const float a = amount (m, src); a != 0.0f) x += a * s[(size_t) src]; return x * 0.01f; };

    // El LFO: su velocidad y su cantidad también se modulan
    {
        const float turns = sum (lfoFreq) * (float) std::log2 (rateHigh / rateLow) + octaves * amount (lfoFreq, key) * 0.01f;
        const int mode = (int) (p[lfoMode] + 0.5f);
        double hz = mode == note ? bpm / 60.0 / noteBeats[std::clamp ((int) (p[lfoNote] + 0.5f), 0, numNotes - 1)]
                  : mode == ratio ? 440.0 * std::exp2 ((s[key] - 69.0) / 12.0) * p[lfoRatio] : p[lfoFreq];
        hz = std::min (hz * std::exp2 (turns), rate * 0.25);
        const double before = v.lfoPhase, moved = hz * seconds;
        v.lfoPhase += moved;
        const int type = (int) (p[lfoShape] + 0.5f);
        const double offset = p[lfoStereo] / 360.0;
        const float quant = p[lfoQuant] * 0.01f;
        float level = clamp01 (p[lfoAmt] * 0.01f + sum (lfoAmt) + octaves * 0.2f * amount (lfoAmt, key) * 0.01f);
        if (p[lfoModWheel] >= 0.5f) level *= channels[1].wheel;

        for (int i = 0; i < 2; ++i)
        {
            const double from = before + (i == 1 ? offset : 0.0), to = from + moved;
            float x;
            if (type < sampleHold) x = lfoWave (type, to);
            else
            {
                // Al azar: los dos lados comparten valores con Stereo a 0 y se separan según crece
                const float apart = p[lfoStereo] / 180.0f;
                if (i == 0 ? std::floor (to) != std::floor (from) : std::floor (before + moved) != std::floor (before))
                {
                    v.held1[i] = v.held2[i];
                    v.held2[i] = i == 0 ? v.rng.bi() : v.held2[0] * (1.0f - 2.0f * std::min (apart, 0.5f)) + (apart > 0.0f ? v.rng.bi() * 2.0f * std::min (apart, 0.5f) : 0.0f);
                }
                const auto t = (float) wrap (before + moved);
                if (type == sampleHold) x = v.held2[i];
                else if (type == randomWalk) x = v.held1[i] + (v.held2[i] - v.held1[i]) * t;                                    // Rand: de valor en valor
                else { const float t2 = t * t * (3.0f - 2.0f * t); v.walk[i] += ((v.held1[i] + (v.held2[i] - v.held1[i]) * t2) - v.walk[i]) * (float) (1.0 - std::exp (-moved * 6.0)); x = v.walk[i]; }     // Move: a la deriva
            }
            if (quant > 0.001f) x = std::clamp (std::round (x / quant) * quant, -1.0f, 1.0f);
            v.lfoOut[i] = x * level;
        }
        s[lfo] = v.lfoOut[0];
    }

    // Cada lado, con su LFO: el estéreo sale de ahí y de Spread
    std::array<double, numMains> now[2];
    const float spreadNow = std::max (0.0f, p[spread] + sum (spread) * 12.0f + amount (spread, lfo) * 0.12f * v.lfoOut[0]);
    const float wanted = p[scan] + sum (scan) + amount (scan, lfo) * 0.01f * v.lfoOut[0];
    const double follow = p[modIndex (scan, key)] >= 0.5f ? std::exp2 (octaves) : 1.0;
    const double length = sound != nullptr ? sound->seconds() : 1.0, reach = p[scanDistance] * 0.01 * length;
    const double scanned = v.scan;                      // al empezar el trozo; cada grano suma lo que tarde en salir
    v.scanSpeed = wanted * follow;
    v.scan += v.scanSpeed * seconds;
    if (p[scanLoop] >= 0.5f) { if (reach > 0) v.scan = wrap (v.scan / reach) * reach; else v.scan = 0; }
    else v.scan = std::clamp (v.scan, 0.0, reach);

    float gains[2];
    for (int i = 0; i < 2; ++i)
    {
        const float wave = v.lfoOut[i];
        auto& o = now[i];
        o[position] = p[position] * 0.01f + sum (position) + octaves * 0.2f * amount (position, key) * 0.01f + amount (position, lfo) * 0.01f * wave + scanned / length;
        o[grainSize] = std::clamp (p[grainSize] * 0.001 * std::exp2 ((sum (grainSize) + amount (grainSize, lfo) * 0.01f * wave) * std::log2 (sizeHigh / sizeLow) - octaves * amount (grainSize, key) * 0.01f), sizeLeast, sizeHigh);
        o[shape] = clamp01 (p[shape] * 0.01f + sum (shape) + amount (shape, lfo) * 0.01f * wave);
        o[variation] = clamp01 (p[variation] * 0.01f + sum (variation) + octaves * 0.2f * amount (variation, key) * 0.01f + amount (variation, lfo) * 0.01f * wave);
        o[transpose] = p[transpose] + p[tune] + octaves * 12.0f * amount (transpose, key) * 0.01f + amount (transpose, notePB) * s[notePB] + amount (transpose, press) * s[press]
                     + amount (transpose, env2) * s[env2] + amount (transpose, rnd) * s[rnd] + amount (transpose, lfo) * wave + spreadNow * (i == 0 ? -0.5f : 0.5f);
        v.speed[i] = std::exp2 (std::clamp (o[transpose], -96.0, 96.0) / 12.0) * (sound != nullptr ? sound->sampleRate / rate : 1.0);

        // Volumen: Vel y LFO en dB; Key, 100 = 6 dB por octava; Slide y Press, 100 = desde el silencio
        const auto gate = [&] (int src) { const float a = std::clamp (amount (volume, src) * 0.01f, -1.0f, 1.0f); return a >= 0 ? 1.0f - a * (1.0f - s[(size_t) src]) : 1.0f + a * s[(size_t) src]; };
        const float db = p[volume] - amount (volume, vel) * (1.0f - s[vel]) + octaves * 0.06f * amount (volume, key) + amount (volume, lfo) * wave;
        gains[i] = p[volume] <= -59.9f ? 0.0f : gainOf (std::min (db, 24.0f)) * gate (slide) * gate (press) * s[env1];

        if (p[fltOn] >= 0.5f)
        {
            const double turns = (sum (fltFreq) + amount (fltFreq, lfo) * 0.01f * wave) * std::log2 (cutHigh / cutLow) + octaves * amount (fltFreq, key) * 0.01f;
            const double cut = std::clamp (p[fltFreq] * std::exp2 (turns), cutLow, std::min (cutHigh, rate * 0.45));
            if (i == 0) v.cutoff = (float) cut;
            const int type = (int) (p[fltType] + 0.5f);
            const bool fixed = type == lpHp || type == lpNotch;         // en estos dos, Res solo toca el filtro principal
            for (int k = 0; k < 2; ++k)
            {
                auto& f = v.coefficients[i][k];
                const double hz = k == 0 ? cut : std::clamp (cut * std::exp2 (p[fltWidth] / 12.0), cutLow, rate * 0.45);
                f.g = (float) std::tan (pi * hz / rate);
                f.k = k == 1 && fixed ? 1.0f : 1.0f / std::max (0.3f, p[fltRes]);
                f.a1 = 1.0f / (1.0f + f.g * (f.g + f.k));
                f.a2 = f.g * f.a1;
                f.a3 = f.g * f.a2;
            }
        }
    }

    if (v.dying)
    {
        v.kill -= (float) (seconds / 0.004);            // la voz que se quita se apaga en 4 ms
        if (v.kill <= 0.0f) { v.on = false; return; }
        for (auto& g : gains) g *= v.kill;
    }
    for (int i = 0; i < 2; ++i) v.step[i] = (gains[i] - v.gain[i]) / (float) n;

    v.place = (float) wrap (now[0][position]);

    // Los granos que tocan ahora
    if (sound == nullptr) return;
    for (int i = 0; i < 2; ++i)
        for (int guard = 0; v.wait[i] < n && guard < 8; ++guard)
        {
            startGrain (v, i, p, now[i], (int) v.wait[i]);
        }
    for (auto& w : v.wait) w -= n;
}

void Engine::startGrain (Voice& v, int i, const float* p, const std::array<double, numMains>& now, int lateness)
{
    const int mode = (int) (p[grainMode] + 0.5f);
    const auto amount = (float) now[variation];
    // Sin Spread, los dos lados llevan el mismo azar: la imagen no se mueve
    const bool shared = mode != cloud && p[spread] <= 0.0001f && v.wait[0] == v.wait[1];
    Rng& rng = v.rng;
    const Rng before = rng;
    const float a = rng.uni(), b = rng.bi(), c = rng.bi(), d = rng.bi(), e = rng.uni(), f = rng.uni(), h = rng.uni();
    if (shared && i == 0) rng = before;                 // el derecho sacará los mismos números

    double size = now[grainSize] * std::exp2 (2.0 * amount * p[sizeVariation] * 0.01 * b);
    size = std::clamp (size, sizeLeast, sizeHigh) * rate;

    Grain* g = nullptr;
    for (auto& each : v.grains)
        if (! each.on) { g = &each; break; }

    const float dense = std::max (1.0f, std::round (p[density]));
    double period = size * 0.5, total = size;
    float gain = 1.0f;
    if (mode == loop)
    {
        period = size;
        total = size * (1.0 + std::max (now[shape], std::min (1.0, 24.0 / size)));
    }
    else if (mode == cloud)
    {
        // Sin sincronizar: cada uno sale cuando toca, más o menos la mitad
        period = size / dense * (0.5 + f);
        gain = std::min (1.0f, std::sqrt (2.0f / dense));
    }

    if (g != nullptr)
    {
        *g = {};
        g->on = true;
        ++v.numGrains;
        g->channel = i;
        g->length = std::max (8, (int) std::lround (total));
        g->shape = mode == loop ? (float) (total / size - 1.0) : (float) now[shape];
        g->gain = gain * gainOf (-std::abs (p[volumeVariation]) * amount * (p[volumeVariation] < 0 ? e : 0.5f - 0.5f * d));
        g->detune = mode == cloud ? std::exp2 (std::max (0.0f, p[pitchVariation]) * amount * c / 12.0) : 1.0;
        g->backwards = mode == loop && h < p[reverse] * 0.01f;
        g->age = -lateness;

        const double speed = v.speed[i] * g->detune, seconds = sound->seconds();
        const double from = wrap (now[position] + (p[posVariation] * 0.001 * amount * a + v.scanSpeed * lateness / rate) / seconds);
        g->from = (float) from;
        g->position = from * sound->length;
        g->size = (float) (total * speed / sound->length);
        if (g->backwards) g->position += total * speed;
        g->level = std::clamp ((int) std::floor (std::log2 (std::max (1.0, speed * 1.02))), 0, Sound::numLevels - 1);
    }
    v.wait[i] += std::max (8.0, period);
}

void Engine::renderVoice (Voice& v, float* L, float* R, int n, const float* p)
{
    float out[2][tick] {};
    const int mode = (int) (p[grainMode] + 0.5f);

    if (sound != nullptr)
        for (auto& g : v.grains)
        {
            if (! g.on) continue;
            const auto& level = sound->levels[(size_t) g.level];
            const float* data = level.data[sound->stereo ? g.channel : 0].data() + Sound::pad;
            const double scale = 1.0 / (1 << g.level), speed = v.speed[g.channel] * g.detune * scale * (g.backwards ? -1.0 : 1.0), size = level.length;
            double at = g.position * scale;
            float* to = out[g.channel];
            const float inverse = 1.0f / (float) g.length;
            // La ventana, en línea recta entre el principio y el final del trozo (Cloud: de una tabla)
            int i = 0;
            if (g.age < 0) { i = std::min (n, -g.age); g.age += i; }
            const int last = std::min (n, i + g.length - g.age);
            if (last > i)
            {
                const auto shapeAt = [&] (int age)
                {
                    const float t = (float) age * inverse;
                    if (mode == cloud) { const float x = std::min (1.0f, t) * 1024.0f; const int k = std::min (1023, (int) x); return hann[(size_t) k] + (hann[(size_t) k + 1] - hann[(size_t) k]) * (x - (float) k); }
                    return window (mode, g.shape, t, (float) g.length);
                };
                float w = shapeAt (g.age) * g.gain;
                const float grow = (shapeAt (g.age + last - i) * g.gain - w) / (float) (last - i);
                for (int k = i; k < last; ++k)
                {
                    // Al llegar al final se vuelve al principio
                    while (at >= size) at -= size;
                    while (at < 0) at += size;
                    const int x = (int) at;
                    const auto t = (float) (at - x);
                    const float y0 = data[x - 1], y1 = data[x], y2 = data[x + 1], y3 = data[x + 2];
                    const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                    to[k] += (((c3 * t + c2) * t + c1) * t + y1) * w;
                    w += grow;
                    at += speed;
                }
                g.age += last - i;
                g.position = at / scale;
            }
            if (g.age >= g.length) { g.on = false; --v.numGrains; }
        }

    const bool filtering = p[fltOn] >= 0.5f;
    const int type = (int) (p[fltType] + 0.5f);
    float* dest[] = { L, R };
    for (int i = 0; i < 2; ++i)
    {
        float* x = out[i];
        if (filtering)
        {
            // 0 paso bajo, 1 paso alto, 2 notch, −1 nada
            static constexpr int kinds[numFilterTypes][2] = { { 0, -1 }, { 0, 0 }, { 0, 1 }, { 0, 2 }, { 2, -1 }, { 2, 2 }, { 1, 2 }, { 1, -1 }, { 1, 1 } };
            for (int k = 0; k < 2; ++k)
            {
                const int kind = kinds[std::clamp (type, 0, numFilterTypes - 1)][k];
                if (kind < 0) continue;
                const auto c = v.coefficients[i][k];
                auto f = v.filters[i][k];
                for (int m = 0; m < n; ++m)
                {
                    const float v3 = x[m] - f.b, v1 = c.a1 * f.a + c.a2 * v3, v2 = f.b + c.a2 * f.a + c.a3 * v3;
                    f.a = 2.0f * v1 - f.a;
                    f.b = 2.0f * v2 - f.b;
                    x[m] = kind == 0 ? v2 : kind == 1 ? x[m] - c.k * v1 - v2 : x[m] - c.k * v1;
                }
                v.filters[i][k] = f;
            }
        }
        float g = v.gain[i];
        for (int m = 0; m < n; ++m) { g += v.step[i]; dest[i][m] += x[m] * g; }
        v.gain[i] = g;
    }
}

void Engine::render (float* L, float* R, int n, const float* p, double bpm)
{
    const int step = (int) (p[lfoMode] + 0.5f) == ratio ? 4 : tick;
    active = 0;
    for (auto& v : voices)
    {
        if (! v.on) continue;
        if (v.latched && p[hold] < 0.5f) { v.latched = false; release (v); }
        if (p[fltOn] < 0.5f) for (auto& side : v.filters) for (auto& f : side) f = {};
        // Los trozos van con el reloj del motor, no con los bloques de la tarjeta: suena igual con cualquier búfer
        for (int done = 0; done < n;)
        {
            if (v.left <= 0)
            {
                v.left = step - (int) ((clock + (uint64_t) done) % (uint64_t) step);
                controlVoice (v, v.left, p, bpm);
                if (! v.on) break;
            }
            const int m = std::min (v.left, n - done);
            renderVoice (v, L + done, R + done, m, p);
            v.left -= m;
            done += m;
        }
        active += v.on ? 1 : 0;
    }
    clock += (uint64_t) n;
}

void Engine::publish (Display& d) const
{
    constexpr auto relaxed = std::memory_order_relaxed;
    const Voice* last = nullptr;
    int grains = 0, sounding = 0;
    for (auto& v : voices)
    {
        if (! v.on || v.dying) continue;
        ++sounding;
        if (last == nullptr || v.order > last->order) last = &v;
        if (sound == nullptr) continue;
        for (auto& g : v.grains)
        {
            if (! g.on || g.age < 0 || grains >= Display::maxGrains) continue;
            auto& o = d.grains[(size_t) grains++];
            o.start.store (g.from, relaxed);
            o.end.store (g.from + g.size, relaxed);
            const float t = (float) g.age / (float) g.length;
            o.phase.store (g.backwards ? 1.0f - t : t, relaxed);
            o.level.store (std::min (1.0f, g.gain * v.source[env1]), relaxed);
            o.channel.store (g.channel, relaxed);
        }
    }
    d.numGrains.store (grains, relaxed);
    d.numVoices.store (sounding, relaxed);
    d.stage1.store (last != nullptr ? last->amp.stage : -1, relaxed);
    d.stage2.store (last != nullptr ? last->second.stage : -1, relaxed);
    if (last != nullptr)
    {
        d.position.store (last->place, relaxed);
        d.env1.store (last->amp.value, relaxed);
        d.env2.store (last->second.value, relaxed);
        d.time1.store ((float) last->amp.time, relaxed);
        d.time2.store ((float) last->second.time, relaxed);
        d.lfoPhase.store ((float) wrap (last->lfoPhase), relaxed);
        d.lfoLeft.store (last->lfoOut[0], relaxed);
        d.lfoRight.store (last->lfoOut[1], relaxed);
        d.cutoff.store (last->cutoff, relaxed);
    }
    d.frame.fetch_add (1, std::memory_order_release);
}
}
