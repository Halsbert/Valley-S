// Prueba del motor de Chameleon, sin Valley: ver Tests/Chameleon/README.md
#include "Engine/Chameleon/ChameleonEngine.h"
#include "Engine/Chameleon/ChameleonImport.h"
#include "Engine/Chameleon/ChameleonSfz.h"
#include "Engine/Chameleon/ChameleonSf2.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <complex>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <functional>
#include <random>

#if defined (VALLEY_RTSAN)
extern "C" void __rtsan_realtime_enter();
extern "C" void __rtsan_realtime_exit();
struct RealTime { RealTime() { __rtsan_realtime_enter(); } ~RealTime() { __rtsan_realtime_exit(); } };
#else
struct RealTime { RealTime() {} };
#endif

using namespace valley::chameleon;

namespace
{
constexpr double pi = 3.14159265358979323846;
int wrong = 0;

void say (bool ok, const char* format, ...)
{
    char text[600];
    va_list a;
    va_start (a, format);
    std::vsnprintf (text, sizeof (text), format, a);
    va_end (a);
    std::printf ("  %s  %s\n", ok ? "OK  " : "FALLO", text);
    if (! ok) ++wrong;
}

using Audio = std::vector<float>;
struct Out { Audio L, R; };
struct Event { int at; Midi m; };

std::array<float, numParams> plain()
{
    std::array<float, numParams> p {};
    p[voices] = 32; p[bendRange] = 2; p[velAmount] = 100; p[cutoff] = 20000; p[ampS] = 100; p[ampR] = 50; p[fltS] = p[modS] = 100; p[ampD] = p[fltD] = p[modD] = 300; p[fltR] = p[modR] = 100; p[legatoTime] = 60;
    for (int l = 0; l < numLfos; ++l) { p[lfo (l, lfoRate)] = 2; p[lfo (l, lfoNote)] = 8; }
    return p;
}

std::shared_ptr<const Sample> sampleOf (int n, double rate, const std::function<double (double)>& f, int levels = 5, bool sixteen = false, const std::function<double (double)>& other = {})
{
    Audio l ((size_t) n), r;
    for (int i = 0; i < n; ++i) l[(size_t) i] = (float) f (i);
    if (other) { r.resize ((size_t) n); for (int i = 0; i < n; ++i) r[(size_t) i] = (float) other (i); }
    return Sample::make (l, r, rate, sixteen, levels);
}
std::shared_ptr<const Map> mapOf (std::shared_ptr<const Sample> s, Zone z = {})
{
    z.sample = 0;
    return Map::make ({ s }, { z });
}
Event on (int at, int note, float v = 1, int ch = 1)    { return { at, { Midi::noteOn, 0, ch, note, v } }; }
Event off (int at, int note, int ch = 1)                { return { at, { Midi::noteOff, 0, ch, note, 0 } }; }

Out play (Engine& e, std::vector<Event> events, int n, const std::array<float, numParams>& p, const std::function<int()>& block = [] { return 512; }, Transport t = {})
{
    Out o { Audio ((size_t) n), Audio ((size_t) n) };
    size_t next = 0;
    double beat = t.beat;
    for (int done = 0; done < n;)
    {
        const int m = std::min (n - done, block());
        for (int i = 0; i < m;)
        {
            const RealTime guard;                           // con RealtimeSanitizer, avisa si aquí se pide memoria o se espera
            while (next < events.size() && events[next].at <= done + i) e.handle (events[next++].m, p.data());
            const int until = next < events.size() ? std::min (m, events[next].at - done) : m;
            t.beat = beat + (done + i) / 48000.0 * t.bpm / 60;
            e.render (o.L.data() + done + i, o.R.data() + done + i, until - i, p.data(), t);
            i = until;
        }
        done += m;
    }
    return o;
}
Out once (std::shared_ptr<const Map> m, std::vector<Event> events, int n, const std::array<float, numParams>& p, double rate = 48000)
{
    auto e = std::make_unique<Engine>();
    e->setMap (m.get());
    e->prepare (rate);
    auto o = play (*e, std::move (events), n, p);
    e->reset();
    return o;
}
double rms (const Audio& x, int from, int to)   { double s = 0; for (int i = from; i < to; ++i) s += (double) x[(size_t) i] * x[(size_t) i]; return std::sqrt (s / (to - from)); }
double dB (double x)                            { return 20 * std::log10 (std::max (1e-12, x)); }

/** Quita un seno de esa frecuencia: cuánto había, y cuánto queda. */
std::pair<double, double> fit (const Audio& x, int from, int to, double hz, double rate)
{
    double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0;
    for (int i = from; i < to; ++i) { const double w = 2 * pi * hz / rate * (i - from), s = std::sin (w), c = std::cos (w); ss += s * s; sc += s * c; cc += c * c; xs += x[(size_t) i] * s; xc += x[(size_t) i] * c; }
    const double d = ss * cc - sc * sc, a = (xs * cc - xc * sc) / d, b = (xc * ss - xs * sc) / d;
    double left = 0;
    for (int i = from; i < to; ++i) { const double w = 2 * pi * hz / rate * (i - from), v = x[(size_t) i] - a * std::sin (w) - b * std::cos (w); left += v * v; }
    return { std::sqrt (a * a + b * b), std::sqrt (left / (to - from)) };
}
/** La frecuencia exacta, por la fase que gana entre dos trozos. */
double frequency (const Audio& x, int from, int size, double near, double rate)
{
    const auto phase = [&] (int at) { std::complex<double> s; for (int i = 0; i < size; ++i) s += (double) x[(size_t) (at + i)] * (0.5 - 0.5 * std::cos (2 * pi * i / size)) * std::polar (1.0, -2 * pi * near / rate * (at + i)); return std::arg (s); };
    const int apart = size / 2;
    double turn = phase (from + apart) - phase (from);
    while (turn > pi) turn -= 2 * pi;
    while (turn < -pi) turn += 2 * pi;
    return near + turn / (2 * pi) * rate / apart;
}
/** Lo más que salta la segunda diferencia: un chasquido se ve aquí mucho antes que en el nivel. */
double jump (const Audio& x, int from, int to)  { double m = 0; for (int i = std::max (2, from); i < to; ++i) m = std::max (m, std::abs ((double) x[(size_t) i] - 2.0 * x[(size_t) i - 1] + x[(size_t) i - 2])); return m; }

//==============================================================================
void reading()
{
    std::puts ("· Leer la muestra");
    std::mt19937 rng (5);
    std::uniform_real_distribution<float> u (-0.9f, 0.9f);
    Audio l (20000), r (20000);
    for (auto* c : { &l, &r }) for (auto& v : *c) v = u (rng);
    auto s = Sample::make (l, r, 48000, false, 3);
    auto p = plain();
    const auto o = once (mapOf (s), { on (100, 60) }, 20300, p);
    bool same = true;
    for (int i = 0; i < 20000; ++i) same = same && o.L[(size_t) (i + 100)] == l[(size_t) i] && o.R[(size_t) (i + 100)] == r[(size_t) i];
    say (same && rms (o.L, 20110, 20300) == 0, "en su nota y a su frecuencia, sale igual, muestra a muestra, y luego calla");

    // Afinación y ruido de interpolar, en 24 y en 16 bits
    double worstCents = 0, worstNoise = -200, worst16 = -200;
    for (int move : { -24, -13, -7, -1, 1, 5, 7, 11, 12, 13, 19, 24, 31, 36 })
        for (bool sixteen : { false, true })
        {
            const double hz = 600;
            const int size = (int) (48000 * 0.8 * std::max (1.0, std::exp2 (move / 12.0)));
            auto tone = sampleOf (size, 44100, [&] (double i) { return 0.5 * std::sin (2 * pi * hz * i / 44100); }, 6, sixteen);
            const auto x = once (mapOf (tone), { on (0, 60 + move) }, 34000, p);
            const double goal = hz * std::exp2 (move / 12.0), got = frequency (x.L, 4000, 16000, goal, 48000), noise = dB (fit (x.L, 4000, 28000, goal, 48000).second / 0.3536);
            worstCents = std::max (worstCents, std::abs (1200 * std::log2 (got / goal)));
            if (std::getenv ("VER")) std::printf ("        %+d %s %.1f\n", move, sixteen ? "16" : "24", noise);
            (sixteen ? worst16 : worstNoise) = std::max (sixteen ? worst16 : worstNoise, noise);
        }
    say (worstCents < 0.01, "de −24 a +36 semitonos, la nota sale a menos de %.4f cents", worstCents);
    say (worstNoise < -92, "y lo que no es la nota queda en %.1f dB (24 bits) y en %.1f (16 bits)", worstNoise, worst16);

    // Lo que no cabe al subir, no chilla
    double alias = -200;
    for (auto [hz, move] : { std::pair { 15500.0, 12 }, { 19000.0, 7 }, { 9000.0, 24 }, { 5500.0, 31 }, { 17500.0, 12 } })
    {
        auto tone = sampleOf (90000 * (1 << (move / 12)), 48000, [hz = hz] (double i) { return 0.5 * std::sin (2 * pi * hz * i / 48000); }, 6);
        const auto x = once (mapOf (tone), { on (0, 60 + move) }, 40000, p);
        if (std::getenv ("VER")) std::printf ("        %.0f %+d %.1f\n", hz, move, dB (rms (x.L, 8000, 32000) / 0.3536));
        alias = std::max (alias, dB (rms (x.L, 8000, 32000) / 0.3536));
    }
    say (alias < -60, "lo que se pasaría de la mitad de la frecuencia al subir queda por debajo de %.1f dB", alias);

    double flat = 0;
    for (double hz : { 50.0, 1000.0, 5000.0, 10000.0, 15000.0 })
        for (int move : { -12, -5, 3, 6 })
        {
            if (hz * std::exp2 (move / 12.0) > 18000) continue;
            auto tone = sampleOf (90000, 48000, [&] (double i) { return 0.5 * std::sin (2 * pi * hz * i / 48000); }, 3);
            const auto x = once (mapOf (tone), { on (0, 60 + move) }, 40000, p);
            flat = std::max (flat, std::abs (dB (fit (x.L, 8000, 32000, hz * std::exp2 (move / 12.0), 48000).first / 0.5)));
        }
    say (flat < 0.6, "y los agudos que caben se quedan como estaban (lo peor, %.2f dB)", flat);
}

void loops()
{
    std::puts ("· Bucles");
    auto p = plain();
    // Un solo ciclo que acaba justo al final del archivo
    double worst = -200;
    for (int move : { -12, 0, 4, 12, 17 })
    {
        auto cycle = sampleOf (100, 48000, [] (double i) { return 0.5 * std::sin (2 * pi * i / 100) + 0.2 * std::sin (2 * pi * 3 * i / 100); }, 4);
        Zone z; z.loop = Loop::forward;
        const auto x = once (mapOf (cycle, z), { on (0, 60 + move) }, 40000, p);
        Audio rest = x.L;
        const double hz = 480 * std::exp2 (move / 12.0);
        for (int h : { 1, 3 })
        {
            double ss = 0, sc = 0, cc = 0, xs = 0, xc = 0;
            for (int i = 8000; i < 32000; ++i) { const double w = 2 * pi * hz * h / 48000 * i, a = std::sin (w), b = std::cos (w); ss += a * a; sc += a * b; cc += b * b; xs += rest[(size_t) i] * a; xc += rest[(size_t) i] * b; }
            const double d = ss * cc - sc * sc, a = (xs * cc - xc * sc) / d, b = (xc * ss - xs * sc) / d;
            for (int i = 8000; i < 32000; ++i) { const double w = 2 * pi * hz * h / 48000 * i; rest[(size_t) i] -= (float) (a * std::sin (w) + b * std::cos (w)); }
        }
        worst = std::max (worst, dB (rest.size() ? rms (rest, 8000, 32000) / 0.38 : 0));
    }
    say (worst < -60, "un bucle de un solo ciclo no añade nada: %.1f dB", worst);

    // Ruido con cruce: el nivel no baja en la costura; un tono seguido, tampoco sube
    std::mt19937 rng (3);
    std::uniform_real_distribution<double> u (-0.5, 0.5);
    std::vector<double> noise (60000);
    for (auto& v : noise) v = u (rng);
    Zone z; z.loop = Loop::forward; z.loopStart = 20000; z.loopEnd = 40000; z.crossfade = 12000;
    auto n = sampleOf (60000, 48000, [&] (double i) { return noise[(size_t) i]; }, 2);
    const auto x = once (mapOf (n, z), { on (0, 60) }, 100000, p);
    double low = 100, high = -100;
    for (int i = 2000; i + 3000 < 98000; i += 1500) { const double v = dB (rms (x.L, i, i + 3000) / 0.2887); low = std::min (low, v); high = std::max (high, v); }
    say (low > -0.6 && high < 0.6, "con cruce, un ruido no cambia de nivel en la costura (de %.2f a %+.2f dB)", low, high);
    auto tone = sampleOf (60000, 48000, [] (double i) { return 0.5 * std::sin (2 * pi * 480 * i / 48000); }, 2);
    const auto y = once (mapOf (tone, z), { on (0, 60) }, 100000, p);
    say (dB (fit (y.L, 2000, 98000, 480, 48000).second) < -80, "y un tono que encaja sigue igual al dar la vuelta (%.1f dB)", dB (fit (y.L, 2000, 98000, 480, 48000).second));

    // Ida y vuelta
    Zone back = z; back.loop = Loop::alternate; back.crossfade = 0;
    auto ramp = sampleOf (60000, 48000, [] (double i) { return i / 60000; }, 1);
    const auto w = once (mapOf (ramp, back), { on (0, 60) }, 90000, p);
    const auto v = [&] (int i) { return w.L[(size_t) i] * 60000; };
    say (std::abs (v (39990) - 39990) < 1 && std::abs (v (50000) - 29998) < 3 && std::abs (v (70000) - 30002) < 4, "ida y vuelta: a la ida, a la vuelta y otra vez");

    // Sustain: al soltar, sigue hasta el final
    Zone hold = z; hold.loop = Loop::sustain; hold.crossfade = 0;
    auto q = p; q[ampR] = 20000;
    const auto s = once (mapOf (ramp, hold), { on (0, 60), off (70000, 60) }, 120000, q);
    const double top = *std::max_element (s.L.begin(), s.L.begin() + 69000), after = *std::max_element (s.L.begin() + 70000, s.L.end());
    say (top < 40010.0 / 60000 && after > 0.75, "Sustain: el bucle dura lo que la nota, y al soltar suena el final (%.2f y %.2f)", top, after);

    Zone r; r.reverse = true;
    const auto t = once (mapOf (ramp, r), { on (0, 60) }, 61000, p);
    say (std::abs (t.L[1000] * 60000 - 58999) < 1 && std::abs (t.L[59000] * 60000 - 999) < 1, "del revés, empieza por el final");
    Zone rl = z; rl.reverse = true; rl.crossfade = 8000;
    const auto rv = once (mapOf (tone, rl), { on (0, 60) }, 100000, p);
    say (dB (fit (rv.L, 2000, 98000, 480, 48000).second) < -80, "y del revés también da la vuelta sin que se note (%.1f dB)", dB (fit (rv.L, 2000, 98000, 480, 48000).second));

    // Un trozo de en medio no chasquea ni al empezar ni al acabar
    auto deep = sampleOf (60000, 48000, [] (double i) { return 0.5 * std::cos (2 * pi * 60 * i / 48000); }, 1);
    Zone part; part.start = 16000; part.end = 33600;
    const auto c = once (mapOf (deep, part), { on (500, 60) }, 30000, p);
    say (jump (c.L, 480, 30000) < 0.02 && rms (c.L, 18200, 30000) == 0, "un trozo de en medio entra y acaba sin chasquido (%.4f)", jump (c.L, 480, 30000));
}

void zones()
{
    std::puts ("· Zonas");
    auto p = plain();
    p[velAmount] = 0;
    const auto level = [] (double v) { return sampleOf (48000, 48000, [v] (double) { return v; }, 1); };
    std::vector<std::shared_ptr<const Sample>> five { level (0.1), level (0.2), level (0.3), level (0.4), level (0.5) };
    const auto one = [] (int s, int lowKey, int highKey, int lowVel = 1, int highVel = 127) { Zone z; z.sample = s; z.lowKey = lowKey; z.highKey = highKey; z.lowVel = lowVel; z.highVel = highVel; z.keyTrack = 0; return z; };
    const auto heard = [&] (std::shared_ptr<const Map> m, std::vector<Event> e, int at) { return (double) once (m, std::move (e), at + 100, p).L[(size_t) at]; };

    auto m = Map::make (five, { one (0, 0, 59), one (1, 60, 127, 1, 63), one (2, 60, 127, 64, 127) });
    say (std::abs (heard (m, { on (0, 59) }, 500) - 0.1) < 1e-6 && std::abs (heard (m, { on (0, 60, 0.3f) }, 500) - 0.2) < 1e-6 && std::abs (heard (m, { on (0, 100, 0.9f) }, 500) - 0.3) < 1e-6,
         "cada tecla y cada fuerza, su muestra");
    auto low = one (3, 0, 127, 1, 100), high = one (4, 0, 127, 40, 127);
    low.fadeHighVel = 40; high.fadeLowVel = 100;
    const auto x = Map::make ({ level (0.5), level (0.5), level (0.5), level (0.5), level (0.5) }, { low, high });
    double least = 9, most = 0;
    for (int v = 5; v < 127; v += 3)
    {
        auto e = std::make_unique<Engine>();
        e->setMap (x.get()); e->prepare (48000);
        const auto o = play (*e, { on (0, 60, (float) v / 127.0f) }, 400, p);
        // Con la misma muestra se suman derechas; lo que tiene que ser fijo es la potencia
        const double at = o.L[300];
        least = std::min (least, at); most = std::max (most, at);
        e->reset();
    }
    say (least > 0.48 && most < 0.72, "el cruce entre dos capas no deja hueco (de %.3f a %.3f)", least, most);

    auto takes = std::vector<Zone> { one (0, 0, 127), one (1, 0, 127), one (2, 0, 127) };
    for (int i = 0; i < 3; ++i) { takes[(size_t) i].seqPosition = i + 1; takes[(size_t) i].seqLength = 3; }
    m = Map::make (five, takes);
    {
        std::vector<Event> e;
        for (int i = 0; i < 7; ++i) { e.push_back (on (i * 4000, 60 + i)); e.push_back (off (i * 4000 + 1000, 60 + i)); }
        auto q = p; q[ampR] = 3;
        const auto o = once (m, e, 28000, q);
        std::string order;
        for (int i = 0; i < 7; ++i) order += (char) ('0' + std::lround (o.L[(size_t) (i * 4000 + 500)] * 10));
        say (order == "1231231", "tomas alternas: %s", order.c_str());
    }
    auto open = one (0, 46, 46), closed = one (1, 42, 42);
    open.oneShot = closed.oneShot = true; open.group = 1; closed.group = 1; open.offBy = closed.offBy = 1;
    m = Map::make (five, { open, closed });
    say (std::abs (heard (m, { on (0, 46), off (100, 46), on (5000, 42) }, 6000) - 0.2) < 1e-6 && std::abs (heard (m, { on (0, 46), off (100, 46) }, 6000) - 0.1) < 1e-6, "un charles cerrado calla al abierto, y un one-shot no se suelta");

    auto up = one (4, 0, 127); up.trigger = Trigger::release;
    m = Map::make (five, { one (0, 0, 127), up });
    auto q = p; q[ampR] = 3;
    const auto o = once (m, { on (0, 60), off (4000, 60) }, 8000, q);
    say (std::abs (o.L[3000] - 0.1) < 1e-6 && std::abs (o.L[5000] - 0.5) < 1e-4, "un sonido de soltar suena al soltar");
    up.fall = 24;
    m = Map::make (five, { one (0, 0, 127), up });
    say (std::abs (dB (once (m, { on (0, 60), off (24000, 60) }, 28000, q).L[26000] / 0.5) + 12) < 0.1, "y más flojo cuanto más se ha aguantado la nota");
    const auto ped = once (Map::make (five, { one (0, 0, 127), [&] { auto x = up; x.fall = 0; return x; }() }), { { 0, { Midi::sustain, 0, 1, 0, 1 } }, on (10, 60), off (1000, 60), { 4000, { Midi::sustain, 0, 1, 0, 0 } } }, 8000, q);
    say (std::abs (ped.L[3000] - 0.1) < 1e-6 && std::abs (ped.L[5000] - 0.5) < 1e-4, "con el pedal, al levantarlo");

    p[velAmount] = 100;
    const double soft = heard (mapOf (level (0.5)), { on (0, 60, 0.5f) }, 500), hard = heard (mapOf (level (0.5)), { on (0, 60, 1) }, 500);
    say (std::abs (dB (soft / hard) + 12.04) < 0.1, "a media fuerza, %.1f dB", dB (soft / hard));
}

void shaping()
{
    std::puts ("· Envolventes, filtro, LFO y matriz");
    auto p = plain();
    auto flat = sampleOf (480000, 48000, [] (double) { return 0.5; }, 1);
    Zone z; z.keyTrack = 0;
    auto m = mapOf (flat, z);
    p[ampA] = 100; p[ampH] = 50; p[ampD] = 400; p[ampS] = 25; p[ampR] = 500;
    const auto x = once (m, { on (0, 60), off (48000, 60) }, 96000, p);
    say (std::abs (x.L[2400] - 0.25) < 0.002 && std::abs (x.L[6000] - 0.5) < 0.001 && std::abs (x.L[47000] - 0.125) < 0.001 && std::abs (dB (x.L[48000 + 12000] / 0.125) + 30) < 0.3 && rms (x.L, 90000, 96000) == 0,
         "A 100, H 50, D 400, S 25 y R 500 ms, donde tocan");
    say (jump (x.L, 10, 96000) < 0.0006, "y sin escalones (%.5f)", jump (x.L, 10, 96000));

    // El filtro, medido con senos, contra la curva que se dibuja
    double worst = 0;
    p = plain();
    p[filterOn] = 1;
    for (int type = 0; type < numFilterTypes; ++type)
        for (float res : { 0.0f, 50.0f })
            for (double hz : { 200.0, 900.0, 1000.0, 1300.0, 5000.0 })
            {
                p[filterType] = (float) type; p[resonance] = res; p[cutoff] = 1000;
                auto tone = sampleOf (60000, 48000, [&] (double i) { return 0.05 * std::sin (2 * pi * hz * i / 48000); }, 1);
                Zone k;
                const auto o = once (mapOf (tone, k), { on (0, 60) }, 50000, p);
                const double got = dB (fit (o.L, 20000, 44000, hz, 48000).first / 0.05), goal = Engine::filterGain (type, (float) (std::tan (pi * hz / 48000) / std::tan (pi * 1000 / 48000) * 1000), 1000, res * 0.01f);
                if (goal > -50) worst = std::max (worst, std::abs (got - goal));
            }
    say (worst < 0.05, "los seis filtros dan lo que se dibuja (lo peor, %.3f dB)", worst);

    // Encenderlo o cambiar de tipo con la nota puesta no chasquea
    auto deep = sampleOf (200000, 48000, [] (double i) { return 0.5 * std::sin (2 * pi * 80 * i / 48000); }, 1);
    auto dm = mapOf (deep);
    auto e = std::make_unique<Engine>();
    e->setMap (dm.get()); e->prepare (48000);
    p = plain(); p[cutoff] = 700;
    Out all;
    for (int part = 0; part < 14; ++part)
    {
        p[filterOn] = part % 7 != 0 ? 1.0f : 0.0f;
        p[filterType] = (float) (part % numFilterTypes);
        const auto o = play (*e, part == 0 ? std::vector<Event> { on (0, 60) } : std::vector<Event> {}, 5000, p);
        all.L.insert (all.L.end(), o.L.begin(), o.L.end());
    }
    e->reset();
    say (jump (all.L, 100, 70000) < 0.012, "encenderlo y cambiar de tipo en una nota puesta no chasquea (%.4f)", jump (all.L, 100, 70000));

    // Vibrato por la rueda
    p = plain();
    p[route (0, routeSource)] = fromLfo1; p[route (0, routeDest)] = toPitch; p[route (0, routeAmount)] = 100.0f / 24; p[route (0, routeVia)] = fromWheel;
    p[lfo (0, lfoShape)] = square; p[lfo (0, lfoRate)] = 1; p[lfo (0, lfoTrigger)] = 1;
    auto tone = sampleOf (300000, 48000, [] (double i) { return 0.5 * std::sin (2 * pi * 500 * i / 48000); }, 2);
    const auto still = once (mapOf (tone), { on (0, 60) }, 60000, p), moved = once (mapOf (tone), { { 0, { Midi::wheel, 0, 1, 0, 1 } }, on (0, 60) }, 60000, p);
    const double a = frequency (moved.L, 4000, 12000, 500 * std::exp2 (1 / 12.0), 48000), b = frequency (moved.L, 28000, 12000, 500 * std::exp2 (-1 / 12.0), 48000);
    say (dB (fit (still.L, 2000, 50000, 500, 48000).second) < -80 && std::abs (1200 * std::log2 (a / 500) - 100) < 0.5 && std::abs (1200 * std::log2 (b / 500) + 100) < 0.5, "LFO a Pitch por la rueda: quieto sin ella, ±1 semitono a fondo");

    // Glide y Legato
    p = plain();
    p[voiceMode] = legato; p[glide] = 200;
    e->setMap (nullptr);
    auto tm = mapOf (tone);
    e->setMap (tm.get()); e->prepare (48000);
    auto o = play (*e, { on (0, 60), on (20000, 72) }, 60000, p);
    const int sounds = e->getNumVoices();
    const auto back = play (*e, { off (0, 72) }, 40000, p);
    say (sounds == 1 && std::abs (frequency (o.L, 42000, 8000, 1000, 48000) - 1000) < 0.3 && std::abs (frequency (back.L, 28000, 8000, 500, 48000) - 500) < 0.3 && jump (o.L, 19900, 60000) < 0.011,
         "Legato: una sola voz que se desliza a la nota nueva y vuelve a la que seguía pulsada");
    play (*e, { off (0, 60) }, 20000, p);
    p[voiceMode] = mono;
    o = play (*e, { on (0, 60), on (20000, 72) }, 40000, p);
    say (e->getNumVoices() == 1 && std::abs (frequency (o.L, 32000, 5000, 1000, 48000) - 1000) < 2, "Mono: la nueva calla a la anterior");
    e->reset();
}

/** Lo más que baja y lo más que sube el nivel, en ventanas de size, respecto a lo que hay antes. */
std::pair<double, double> swing (const Audio& x, int from, int to, int size, double usual)
{
    double low = 1e9, high = -1e9;
    for (int i = from; i + size <= to; i += size / 4) { const double v = dB (rms (x, i, i + size) / usual); low = std::min (low, v); high = std::max (high, v); }
    return { low, high };
}

/** Ligar notas que caen en muestras distintas, y que lo que ya suena haga caso a lo que se mueve. */
void tying()
{
    std::puts ("· Ligar notas y mover lo que suena");
    std::mt19937 rng (5);
    // Un instrumento de arco de mentira: 120 ms de ataque con ruido y luego una nota quieta. Cada tecla de do, la suya, con otro timbre y otra fase
    const auto bow = [&rng] (double hz, double second, double turn, int n)
    {
        std::vector<double> noise ((size_t) n);
        for (int i = 0; i < std::min (n, 5000); ++i) noise[(size_t) i] = ((double) rng() / 4294967296.0 - 0.5) * 0.8 * std::exp (-i / 1200.0);
        return sampleOf (n, 48000, [=] (double i)
        {
            const double w = 2 * pi * hz * i / 48000 + turn;
            return std::min (1.0, i / 5760) * (0.3 * std::sin (w) + second * std::sin (2 * w + 1) + 0.03 * std::sin (3 * w)) + noise[(size_t) i];
        }, 3);
    };
    const double low = 440 * std::exp2 ((48 - 69) / 12.0), high = 440 * std::exp2 ((60 - 69) / 12.0);
    auto a = bow (low, 0.10, 0.4, 200000), b = bow (high, 0.06, 2.7, 200000);
    Zone za; za.sample = 0; za.root = 48; za.lowKey = 0; za.highKey = 53;
    Zone zb; zb.sample = 1; zb.root = 60; zb.lowKey = 54; zb.highKey = 127;
    auto m = Map::make ({ a, b }, { za, zb });
    say (a->settled > 5000 && a->settled < 9000, "el ataque de una nota de arco acaba a los %.0f ms", a->settled / 48.0);
    const auto hiss = [] (const Audio& x, int from, int to) { double s = 0; for (int i = from; i < to; ++i) { const double v = x[(size_t) i] - 2.0 * x[(size_t) i - 1] + x[(size_t) i - 2]; s += v * v; } return std::sqrt (s / (to - from)); };

    auto p = plain();
    p[velAmount] = 0; p[ampR] = 100;
    p[voiceMode] = legato;
    for (float slide : { 0.0f, 90.0f })
    {
        p[glide] = slide;
        auto e = std::make_unique<Engine>();
        e->setMap (m.get()); e->prepare (48000);
        const auto o = play (*e, { on (0, 48), on (40000, 60) }, 100000, p);
        const int sounds = e->getNumVoices();
        const auto [down, up] = swing (o.L, 39000, 50000, 960, rms (o.L, 30000, 39000));
        const double calm = hiss (o.L, 60000, 90000), burst = hiss (o.L, 40000, 44000);
        say (sounds == 1 && std::abs (frequency (o.L, 70000, 20000, high, 48000) - high) < 0.05 && jump (o.L, 39900, 60000) < 1.3 * jump (o.L, 60000, 100000) + 1e-4,
             "Legato entre dos muestras%s: acaba en su nota y sin chasquido (%.4f)", slide > 0 ? " con Glide" : "", jump (o.L, 39900, 60000));
        say (down > -2.2 && up < 1.6, "y sin huecos ni bultos en el cruce (de %.1f a %+.1f dB)", down, up);
        say (dB (burst / calm) < 3, "y sin el ruido del ataque (%.1f dB sobre lo quieto)", dB (burst / calm));
        const auto back = play (*e, { off (0, 60) }, 60000, p);
        const auto [down2, up2] = swing (back.L, 0, 9000, 960, rms (o.L, 80000, 100000));
        say (std::abs (frequency (back.L, 30000, 20000, low, 48000) - low) < 0.05 && down2 > -2.2 && up2 < 1.6 && jump (back.L, 2, 12000) < 1.3 * jump (o.L, 60000, 100000) + 1e-4, "y al soltarla vuelve igual a la de antes (de %.1f a %+.1f dB)", down2, up2);
        e->reset();
    }
    // Con el ataque entero, el ruido vuelve: el mando hace algo. Y en Mono, siempre está
    p[glide] = 0;
    p[legatoAttack] = 100;
    auto whole = once (m, { on (0, 48), on (40000, 60) }, 60000, p);
    p[legatoAttack] = 0;
    auto skipped = once (m, { on (0, 48), on (40000, 60) }, 60000, p);
    say (dB (hiss (whole.L, 40100, 43000) / hiss (skipped.L, 40100, 43000)) > 6, "con Attack al 100 %% se oye el ataque de la nueva (%+.0f dB de ruido)", dB (hiss (whole.L, 40100, 43000) / hiss (skipped.L, 40100, 43000)));

    // Una frase larga con una muestra corta, sin bucle: no se queda muda. Y un pasaje rápido, con cruces encima de otros
    auto brief = bow (high, 0.06, 0, 60000);
    auto bm = mapOf (brief);
    std::vector<Event> phrase, run;
    const int notes[] = { 60, 62, 64, 65, 67, 65, 64, 62 };
    for (int i = 0; i < 16; ++i) { phrase.push_back (on (24000 * i, notes[i % 8])); if (i > 0) phrase.push_back (off (24000 * i + 300, notes[(i - 1) % 8])); }
    for (int i = 0; i < 40; ++i) { run.push_back (on (2400 * i, 48 + (i * 7) % 24)); if (i > 0) run.push_back (off (2400 * i + 200, 48 + ((i - 1) * 7) % 24)); }
    p[glide] = 30;
    const auto line = once (bm, phrase, 24000 * 16, p);
    const auto [thin, thick] = swing (line.L, 6000, 24000 * 16, 1920, rms (line.L, 12000, 23000));
    say (thin > -3 && thick < 2, "una muestra de 1,25 s aguanta una frase ligada de 8 s sin callarse (de %.1f a %+.1f dB)", thin, thick);
    auto e = std::make_unique<Engine>();
    e->setMap (m.get()); e->prepare (48000);
    const auto fast = play (*e, run, 2400 * 40, p);
    int most = 0;
    { auto f = std::make_unique<Engine>(); f->setMap (m.get()); f->prepare (48000); size_t k = 0; for (int i = 0; i < 40; ++i) { std::vector<Event> now; while (k < run.size() && run[k].at < 2400 * (i + 1)) { now.push_back ({ run[k].at - 2400 * i, run[k].m }); ++k; } play (*f, now, 2400, p); most = std::max (most, f->getNumVoices()); } f->reset(); }
    say (jump (fast.L, 6000, 96000) < 1.6 * jump (once (m, { on (0, 71) }, 60000, p).L, 20000, 60000) + 2e-3 && most <= 4, "y un pasaje de 20 notas por segundo no chasquea (%.4f) ni junta voces (%d)", jump (fast.L, 6000, 96000), most);
    e->reset();

    // ── Escuchar una zona sola, aunque sea la segunda toma y de otra fuerza, y sin que se entere la nota que ya suena
    {
        Zone first = za, second = zb;
        first.lowKey = 0; first.highKey = 127; first.seqLength = 2; first.seqPosition = 1;
        second.lowKey = 0; second.highKey = 127; second.seqLength = 2; second.seqPosition = 2; second.lowVel = 100;
        auto tm = Map::make ({ a, b }, { first, second });
        auto t = std::make_unique<Engine>();
        t->setMap (tm.get()); t->prepare (48000);
        p[glide] = 0;
        const auto o = play (*t, { on (0, 48, 0.5f), { 40000, { Midi::tryZone, 0, 1, 1, 0.8f } }, { 70000, { Midi::stopTrying, 0, 1, 0, 0 } } }, 100000, p);
        Display d;
        t->publish (d);
        // La de abajo tiene su segundo armónico justo ahí: se mira lo que cambia
        const double before = fit (o.L, 20000, 38000, high, 48000).first, during = fit (o.L, 50000, 68000, high, 48000).first, after = fit (o.L, 90000, 99000, high, 48000).first;
        say (std::abs (during - before) > 0.1 && std::abs (after / before - 1) < 0.02 && std::abs (fit (o.L, 90000, 99000, low, 48000).first / fit (o.L, 20000, 38000, low, 48000).first - 1) < 0.02 && d.lastZone.load() == 1,
             "una zona se escucha sola, en su nota y sin tocar lo que suena (%.2f, %.2f y %.2f)", before, during, after);
        t->reset();
    }

    // ── Las zonas que traen su envolvente siguen a los mandos
    auto flat = sampleOf (480000, 48000, [] (double) { return 0.5; }, 1);
    Zone z; z.keyTrack = 0; z.sample = 0;
    std::vector<Zone> own (5, z);
    for (int i = 0; i < 5; ++i) { own[(size_t) i].lowKey = own[(size_t) i].highKey = 60 + i; if (i > 0) own[(size_t) i].release = 500; }
    own[1].release = 1000; own[2].attack = 100;
    auto filled = own;
    const auto made = Made::take (filled, { 0, 0, 1000, 1, 120 });
    say (made.release == 500 && made.attack == 0 && made.decay == -1 && filled[0].release == 120 && filled[0].attack == 0, "al abrirlo, los mandos se ponen donde suena como lo hicieron (Attack %.0f ms, Release %.0f)", made.attack, made.release);
    const auto fall = [&] (int key, float knob, Made how)           // cuánto tarda en bajar 60 dB
    {
        auto q = plain();
        q[ampR] = knob; q[ampA] = 0;
        const auto o = once (Map::make ({ flat }, filled, {}, how), { on (0, key), off (4800, key) }, 480000, q);
        int i = 4800;
        while (i < 479000 && std::abs (o.L[(size_t) i]) > 0.0005) ++i;
        return (i - 4800) / 48.0;
    };
    say (std::abs (fall (63, 500, made) - 500) < 15 && std::abs (fall (61, 500, made) - 1000) < 30 && std::abs (fall (60, 500, made) - 120) < 6, "así, cada zona suelta en lo suyo (%.0f, %.0f y %.0f ms)", fall (63, 500, made), fall (61, 500, made), fall (60, 500, made));
    say (std::abs (fall (63, 1000, made) - 1000) < 30 && std::abs (fall (61, 1000, made) - 2000) < 60 && std::abs (fall (63, 50, made) - 50) < 5, "y al mover Release se mueven todas (%.0f, %.0f y %.0f ms)", fall (63, 1000, made), fall (61, 1000, made), fall (63, 50, made));
    say (std::abs (fall (63, 50, {}) - 500) < 15, "un proyecto de antes suena como sonaba (%.0f ms)", fall (63, 50, {}));
    auto q = plain();
    q[ampA] = 100;
    const auto rise = once (Map::make ({ flat }, filled, {}, made), { on (0, 63) }, 12000, q);
    say (std::abs (rise.L[2400] - 0.25) < 0.003, "Attack también, aunque la zona empezara en cero (%.2f a la mitad)", rise.L[2400]);

    // ── Lo que ya suena
    auto live = std::make_unique<Engine>();
    auto fm = Map::make ({ flat }, { z });
    live->setMap (fm.get()); live->prepare (48000);
    q = plain(); q[ampD] = 50;
    play (*live, { on (0, 60) }, 9600, q);
    q[ampS] = 30;
    const auto lower = play (*live, {}, 24000, q);
    q[ampR] = 1500;
    const auto gone = play (*live, { off (0, 60) }, 48000, q);
    say (std::abs (lower.L[23000] - 0.15) < 0.002 && std::abs (dB (gone.L[36000] / 0.15) + 30) < 1, "Sustain y Release se oyen en la nota que ya estaba puesta (%.2f; %.0f dB a la mitad)", lower.L[23000], dB (gone.L[36000] / 0.15));
    live->reset();

    auto calm = sampleOf (400000, 48000, [] (double i) { return 0.4 * std::sin (2 * pi * 110 * i / 48000); }, 1);
    Zone c; c.sample = 0; c.root = 60;
    auto c1 = Map::make ({ calm }, { c });
    c.end = 30000; auto c2 = Map::make ({ calm }, { c });
    c.end = 0; c.loop = Loop::forward; c.loopStart = 20000; c.loopEnd = 90000; auto c3 = Map::make ({ calm }, { c });
    c.loopEnd = 20000 + (int) std::lround (48000 / 110.0 * 40); auto c4 = Map::make ({ calm }, { c });
    live->setMap (c1.get()); live->prepare (48000);
    Audio all;
    const auto more = [&] (std::vector<Event> ev, int n) { const auto o = play (*live, std::move (ev), n, plain()); all.insert (all.end(), o.L.begin(), o.L.end()); };
    more ({ on (0, 60) }, 48000);
    live->setMap (c2.get());
    more ({}, 9600);
    say (live->isSilent() && jump (all, 100, 57000) < 0.003, "acortar el final por detrás de por donde va la calla, sin chasquido (%.4f)", jump (all, 100, 57000));
    live->setMap (c3.get());
    all.clear();
    more ({ on (0, 60) }, 70000);
    live->setMap (c4.get());
    more ({}, 60000);
    say (live->getNumVoices() == 1 && jump (all, 100, 129000) < 0.003 && rms (all, 72000, 129000) > 0.25, "y mover el bucle la deja dando vueltas en el nuevo, sin chasquido (%.4f)", jump (all, 100, 129000));
    live->reset();
    say (calm->inUse.load() == 0 && a->inUse.load() == 0 && b->inUse.load() == 0 && brief->inUse.load() == 0 && flat->inUse.load() == 0, "y ninguna muestra se queda cogida");
}

void robust()
{
    std::puts ("· Voces y azar");
    std::mt19937 rng (11);
    const auto r = [&rng] (int n) { return (int) (rng() % (unsigned) n); };
    auto deep = sampleOf (400000, 48000, [] (double i) { return 0.05 * std::sin (2 * pi * 100 * i / 48000); }, 4);
    auto p = plain();
    p[voices] = 8;
    p[velAmount] = 0;
    {
        Zone z; z.keyTrack = 0;
        auto m = mapOf (deep, z);
        std::vector<Event> e;
        for (int i = 0; i < 40; ++i) e.push_back (on (4801 * i, 30 + i));
        auto en = std::make_unique<Engine>();
        en->setMap (m.get()); en->prepare (48000);
        const auto o = play (*en, e, 210000, p);
        say (en->getNumVoices() == 8 && jump (o.L, 100, 210000) < 0.004, "a 8 voces, robarlas no chasquea (%.4f)", jump (o.L, 100, 210000));
        en->reset();
        say (deep->inUse.load() == 0, "y al acabar nadie tiene cogida la muestra");
    }

    // Todo al azar: igual con cualquier bloque, sin infinitos, y sin dejar nada cogido
    std::vector<std::shared_ptr<const Sample>> samples;
    for (int i = 0; i < 6; ++i)
    {
        std::vector<double> n ((size_t) (300 + r (40000)));
        for (auto& v : n) v = (r (2001) - 1000) * 0.0004;
        samples.push_back (sampleOf ((int) n.size(), i % 2 ? 44100 : 96000, [&] (double k) { return n[(size_t) k]; }, 1 + r (5), i % 3 == 0, i % 2 ? std::function<double (double)> ([&] (double k) { return -n[(size_t) k]; }) : std::function<double (double)>()));
    }
    int different = 0, bad = 0, silent = 0;
    for (int turn = 0; turn < 120; ++turn)
    {
        std::vector<Zone> zs;
        for (int i = 0; i < 12; ++i)
        {
            Zone z;
            z.sample = r (8) - 1; z.lowKey = r (70); z.highKey = z.lowKey + r (80); z.root = r (128); z.lowVel = r (90); z.highVel = z.lowVel + r (60);
            z.start = r (3) ? 0 : r (30000); z.end = r (3) ? 0 : r (50000); z.loop = (Loop) r (4); z.loopStart = r (20000); z.loopEnd = r (2) ? 0 : r (50000); z.crossfade = r (2) ? 0 : r (20000);
            z.reverse = r (4) == 0; z.oneShot = r (4) == 0; z.group = r (3); z.offBy = r (3); z.seqLength = 1 + r (3); z.seqPosition = 1 + r (3); z.trigger = (Trigger) (r (3) ? 0 : r (4));
            z.tune = (float) (r (200) - 100); z.pan = (float) (r (200) - 100); z.gain = (float) (r (20) - 14); z.keyTrack = r (4) ? 100.0f : (float) (r (400) - 200);
            z.fadeLowVel = r (3) ? 0 : r (127); z.fadeHighVel = r (3) ? 0 : r (127); z.fadeLowKey = r (4) ? 0 : r (127); z.fadeHighKey = r (4) ? 0 : r (127);
            if (r (3) == 0) { z.attack = (float) r (200); z.release = (float) r (300); }
            zs.push_back (z);
        }
        const Made made { (float) (r (4) - 1) * 40, -1, -1, r (2) ? 0.8f : -1.0f, (float) (r (3) - 1) * 90 };
        auto m = Map::make (samples, zs, {}, made);
        auto q = plain();
        q[legatoTime] = (float) (5 + r (400)); q[legatoAttack] = (float) r (101);
        q[voiceMode] = (float) r (3); q[glide] = (float) r (300); q[voices] = (float) (1 + r (64)); q[start] = (float) (r (3) ? 0 : r (100)); q[transpose] = (float) (r (49) - 24); q[tune] = (float) (r (200) - 100);
        q[filterOn] = (float) r (2); q[filterType] = (float) r (numFilterTypes); q[cutoff] = (float) (20 + r (19000)); q[resonance] = (float) r (101); q[filterEnv] = (float) (r (200) - 100); q[filterKey] = (float) (r (400) - 200);
        for (int i : { (int) ampA, (int) ampD, (int) ampR, (int) fltA, (int) fltD, (int) modA, (int) modD }) q[(size_t) i] = (float) r (400);
        q[ampS] = (float) r (101); q[fltS] = (float) r (101);
        for (int l = 0; l < numLfos; ++l) { q[lfo (l, lfoShape)] = (float) r (numLfoShapes); q[lfo (l, lfoRate)] = 0.1f * (float) r (300); q[lfo (l, lfoSync)] = (float) r (2); q[lfo (l, lfoNote)] = (float) r (17); q[lfo (l, lfoTrigger)] = (float) r (2); q[lfo (l, lfoFade)] = (float) r (500); }
        for (int k = 0; k < numRoutes; ++k) { q[route (k, routeSource)] = (float) r (numSources); q[route (k, routeDest)] = (float) r (numDests); q[route (k, routeAmount)] = (float) (r (200) - 100); q[route (k, routeVia)] = (float) (r (2) ? 0 : r (numSources)); }
        std::vector<Event> ev;
        int at = 0;
        for (int i = 0; i < 50; ++i)
        {
            at += r (1500);
            const int what = r (12);
            if (what < 6) ev.push_back (on (at, r (128), (float) (1 + r (127)) / 127.0f, 1 + r (2)));
            else if (what < 9) ev.push_back (off (at, r (128), 1 + r (2)));
            else ev.push_back ({ at, { (Midi::Type) (Midi::bend + r (7)), 0, 1 + r (2), r (128), (float) r (128) / 127.0f } });
        }
        Out first;
        for (int way = 0; way < 2; ++way)
        {
            auto en = std::make_unique<Engine>();
            en->setMap (m.get()); en->prepare (48000);
            std::mt19937 own (99);
            Transport t; t.playing = turn % 2; t.bpm = 97;
            const auto o = play (*en, ev, at + 9000, q, way == 0 ? std::function<int()> ([] { return 512; }) : std::function<int()> ([&own] { return 1 + (int) (own() % 700); }), t);
            for (float v : o.L) if (! std::isfinite (v) || std::abs (v) > 60) { ++bad; break; }
            if (way == 0) { first = o; if (rms (o.L, 0, (int) o.L.size()) == 0) ++silent; }
            else
            {
                double most = 0;
                for (size_t i = 0; i < o.L.size(); ++i) most = std::max (most, (double) std::abs (o.L[i] - first.L[i]));
                if (most > 2e-4)
                {
                    ++different;
                    size_t at = 0;
                    while (std::abs (o.L[at] - first.L[at]) <= 1e-5) ++at;
                    if (std::getenv ("VER")) std::printf ("        n.º %d: %.4f, desde %zu; LFO %g %g %g %g / %g %g %g %g\n", turn, most, at, q[lfo (0, 0)], q[lfo (0, 1)], q[lfo (0, 2)], q[lfo (0, 4)], q[lfo (1, 0)], q[lfo (1, 1)], q[lfo (1, 2)], q[lfo (1, 4)]);
                    if (std::getenv ("VER")) { for (auto& v : ev) if (v.at <= (int) at + 40 && v.at > (int) at - 700) std::printf ("          %d tipo %d nota %d %.2f\n", v.at, v.m.type, v.m.note, v.m.value); for (size_t i = at; i < at + 200; i += 20) std::printf ("          %zu %.6f %.6f\n", i, first.L[i], o.L[i]); }
                }
            }
            en->reset();
        }
    }
    int held = 0;
    for (auto& s : samples) held += s->inUse.load();
    say (different == 0, "120 instrumentos al azar suenan igual con cualquier tamaño de bloque (%d distintos)", different);
    say (bad == 0 && silent < 20 && held == 0, "sin infinitos (%d), %d mudos y ninguna muestra cogida (%d)", bad, silent, held);

    // Cambiar el mapa con notas puestas
    auto en = std::make_unique<Engine>();
    Zone a; a.loop = Loop::forward; a.sample = 0;
    auto one = Map::make ({ deep }, { a }), none = Map::make ({}, {});
    a.loopEnd = 9000; a.gain = -6;
    auto two = Map::make ({ deep }, { a });
    en->setMap (one.get()); en->prepare (48000);
    play (*en, { on (0, 60) }, 20000, plain());
    en->setMap (two.get());
    play (*en, {}, 20000, plain());
    const int still = en->getNumVoices();
    en->setMap (none.get());
    const auto rest = play (*en, { off (3000, 60) }, 20000, plain());
    say (still == 1 && deep->inUse.load() == 0 && rms (rest.L, 0, 2000) > 0.001 && en->isSilent(), "al cambiar el mapa, la nota sigue hasta que se suelta");
}

void importing()
{
    std::puts ("· Nombres, notas y golpes");
    struct Case { const char* name; int note, layer, take; const char* stem; };
    bool good = true;
    for (auto& c : { Case { "JHPiano_Sus_Close_G#7_vl4_rr1.wav", 104, 4, 1, "JHPiano Sus Close" }, { "KSHarp_A2_mf1.wav", 45, 6, 1, "KSHarp" }, { "KSHarp_A4_f1.wav", 69, 7, 1, "KSHarp" }, { "glass2_F#4_Fast_1_Decay.wav", 66, -1, 1, "glass2 Fast Decay" },
                     { "Marimba_hit_Outrigger_B2_med_01.wav", 47, 6, 1, "Marimba hit Outrigger" }, { "Player_vl2_rr1_G6.wav", 91, 2, 1, "Player" }, { "GPiano_rel_A#-1_v2_rr1_Player.wav", 10, 2, 1, "GPiano rel Player" },
                     { "FF A#2.flac", 46, 8, -1, "" }, { "pizzT_G3_v2_RR2.wav", 55, 2, 2, "pizzT" }, { "UR1_G7_pp_RR2.wav", 103, 3, 2, "UR1" }, { "LDFlute_susvib_E5_v1_2.wav", 76, 1, 2, "LDFlute susvib" },
                     { "D3v2.wav", 50, 2, -1, "" }, { "Snare2_HitNS_v4_rr2_Mid.wav", -1, 4, 2, "Snare2 HitNS Mid" }, { "Strings Bb3.aif", 58, -1, -1, "Strings" }, { "Kick 01.wav", -1, -1, -1, "Kick" }, { "piano_060.wav", -1, 4, -1, "" },
                     { "Bass Drum.wav", -1, -1, -1, "Bass Drum" }, { "Sax/Vib_Main_G4_var3.wav", 67, -1, 3, "Sax/Vib Main" } })
    {
        const auto r = readName (c.name);
        if (r.note != c.note || r.layer != c.layer || r.take != c.take || r.stem != c.stem) { good = false; std::printf ("        %s → %d %d %d «%s»\n", c.name, r.note, r.layer, r.take, r.stem.c_str()); }
    }
    say (good, "18 nombres de librerías de verdad: nota, fuerza, toma y articulación");

    // Un piano: 3 notas × 2 fuerzas × 2 tomas, y otra articulación al lado
    std::vector<ImportFile> files;
    for (auto* note : { "C3", "F3", "C4" })
        for (auto* v : { "v1", "v2" })
            for (auto* t : { "rr1", "rr2" }) files.push_back ({ std::string ("P_sus_") + note + "_" + v + "_" + t + ".wav", -1 });
    files.push_back ({ "P_stac_C3_v1_rr1.wav", -1 });
    auto r = arrange (files);
    const auto find = [&r] (int key, int vel) { std::vector<int> s; for (auto& z : r.zones) if (z.plays (key, vel)) s.push_back (z.sample); return s; };
    int covered = 0;
    for (int k = 0; k < 128; ++k) for (int v = 1; v < 128; ++v) covered += find (k, v).size() == 2;
    say (r.pitched && r.layers == 2 && r.takes == 2 && r.zones.size() == 12 && covered == 128 * 127 && find (52, 20) == std::vector<int> { 4, 5 } && find (60, 90) == std::vector<int> { 10, 11 } && r.stems.size() == 2 && r.files[0] == 12,
         "las zonas cubren todo el teclado y toda la fuerza, sin huecos ni solapes, con sus dos tomas; la otra articulación, aparte");
    for (auto& f : files) f.heard = readName (f.name).note + 12.1;
    say (arrange (files).zones[0].root == 60, "si lo que suena está una octava más arriba de lo que dice el nombre, manda lo que suena");

    files.clear();
    for (auto* n : { "Kick_v1_rr1", "Kick_v1_rr2", "Kick_v2_rr1", "Snare", "Hat Closed", "Tom 1", "Tom 2" }) files.push_back ({ std::string (n) + ".wav", -1 });
    r = arrange (files);
    say (! r.pitched && find (36, 10).size() == 2 && find (36, 100) == std::vector<int> { 2 } && find (37, 80) == std::vector<int> { 3 } && find (40, 80) == std::vector<int> { 6 } && find (41, 80).empty() && find (35, 80).empty(),
         "sin notas, un kit: cada sonido en su tecla desde C1, con sus capas y sus tomas");
    files = { { "a.wav", 47.9 }, { "b.wav", 60.2 }, { "c.wav", 72.0 } };
    r = arrange (files);
    say (r.pitched && r.zones[0].root == 48 && std::abs (r.zones[0].tune - 10) < 0.1 && r.zones[1].root == 60 && find (60, 5) == std::vector<int> { 1 }, "sin nombres pero con notas claras, por lo que suena, y afinadas");
    files.clear();
    for (int n = 36; n < 84; n += 4) files.push_back ({ "str_" + std::to_string (n) + ".wav", -1 });
    r = arrange (files);
    say (r.pitched && r.zones.size() == 12 && r.zones[3].root == 48, "o por el número de la nota");

    files = { { "glass1_D#4_Fast_1_main.wav", -1 }, { "glass2_F#4_Fast_1_Main.wav", -1 }, { "glass3_A#4_Fast_1_Main.wav", -1 }, { "glass1_D#4_Slow_1_Main.wav", -1 } };
    r = arrange (files);
    say (r.stems.size() == 2 && r.zones.size() == 3, "«glass1», «glass2»… son el mismo instrumento, y Fast y Slow, dos articulaciones");

    // El tono
    double worst = 0;
    int missed = 0;
    std::mt19937 rng (2);
    for (double note = 28; note <= 103; note += 2.7)
        for (int kind = 0; kind < 3; ++kind)
        {
            const double hz = 440 * std::exp2 ((note - 69) / 12);
            Audio x (60000);
            for (int i = 0; i < 60000; ++i)
            {
                const double t = i / 44100.0;
                double s = 0;
                for (int h = 1; h <= 12 && h * hz < 18000; ++h)
                    s += (kind == 0 ? 1.0 / h : kind == 1 ? (h % 2 ? 1.0 / h : 0) : (h == 1 ? 0.12 : h == 2 ? 1 : 1.0 / h)) * std::sin (2 * pi * h * hz * t + h) * std::exp (-t * (0.8 + 0.4 * h));
                x[(size_t) i] = (float) (0.3 * s + 0.002 * ((double) (rng() % 2000) / 1000 - 1));
            }
            const auto p = findPitch (x, {}, 44100);
            if (p.hz <= 0) ++missed; else worst = std::max (worst, std::abs (p.note() - note));
        }
    Audio noise (60000);
    for (auto& v : noise) v = (float) (rng() % 2000) * 0.0005f - 0.5f;
    say (missed == 0 && worst < 0.08 && findPitch (noise, {}, 44100).hz == 0, "la nota, de E0 a G6 con tres timbres: %.3f semitonos lo peor, %d sin encontrar; un ruido no tiene", worst, missed);

    // Los golpes
    Audio x (48000 * 4);
    std::vector<int> true_;
    for (double t = 0.0; t < 3.9; t += 0.25)
    {
        const int at = (int) (t * 48000) + 40;
        true_.push_back (at);
        const bool kick = true_.size() % 2;
        for (int i = 0; i < 9000 && at + i < (int) x.size(); ++i)
            x[(size_t) (at + i)] += (float) (kick ? 0.8 * std::sin (2 * pi * (50 * i / 48000.0 + 6 * (1 - std::exp (-i / 900.0)))) * std::exp (-i / 1800.0) : 0.4 * ((double) (rng() % 2000) / 1000 - 1) * std::exp (-i / 1500.0));
    }
    const auto hits = findHits (x, {}, 48000, 0.5);
    if (std::getenv ("VER")) for (int h : hits) std::printf ("        %.4f s\n", h / 48000.0);
    double late = 0;
    if (hits.size() == true_.size()) for (size_t i = 1; i < hits.size(); ++i) late = std::max (late, std::abs (hits[i] - true_[i]) / 48.0);
    say (hits.size() == true_.size() && late < 3, "los golpes de un ritmo: %d de %d, a %.2f ms lo peor", (int) hits.size(), (int) true_.size(), late);

    auto s = sampleOf (90000, 48000, [] (double i) { return 0.5 * std::sin (2 * pi * 220 * i / 48000) + 0.2 * std::sin (2 * pi * 660 * i / 48000 + 1); }, 1);
    int end = 60100;
    const double alike = fitLoop (*s, 20000, end, 400);
    const double turns = (end - 20000) * 220.0 / 48000;
    say (alike > 0.99 && std::abs (turns - std::round (turns)) < 0.01, "el final de un bucle se arrima a una vuelta entera (%.4f)", alike);
}

void sfz()
{
    std::puts ("· SFZ");
    std::map<std::string, std::string> files;
    files["Piano.sfz"] = R"(//*** Un piano de mentira
/* y un comentario
   de dos líneas <region> sample=no.wav */
#define $EXT flac
#define $KEY 60
#define $KEYUP 72
<control> default_path=Samples\Sus\ set_hdcc72=0.5 note_offset=0
<global> ampeg_release=0.2 ampeg_release_oncc72=1 volume=-3 cutoff=300
<group> lovel=1 hivel=63 group_volume=-6
<region> sample=Soft C4.$EXT lokey=c4 hikey=eb4 pitch_keycenter=$KEY tune=-12
<region> sample=Soft C5.$EXT key=$KEYUP transpose=1 // la de arriba
<group> lovel=64 loop_mode=loop_sustain loop_start=100 loop_end=199
<region>
sample=Hard C4.$EXT
key=60
seq_length=2 seq_position=2
#include "extra/mas.txt"
)";
    files["extra/mas.txt"] = "<region> sample=..\\Release/up.wav key=60 trigger=release hicc1=64\r\n<region> sample=*sine key=50\n<region> sample=cc.wav key=50 locc20=1\n<region> sample=ok.wav key=50 hicc20=0 <region> sample=off.wav key=50 end=-1";
    const auto read = [&files] (const std::string& n, std::string& t) { const auto it = files.find (n); if (it == files.end()) return false; t = it->second; return true; };
    auto r = readSfz ("Piano.sfz", read);
    const auto& z = r.zones;
    bool good = r.error.empty() && z.size() == 5 && r.samples.size() == 5 && r.skipped == 3;
    good = good && r.samples[0].path == "Samples/Sus/Soft C4.flac" && z[0].lowKey == 60 && z[0].highKey == 63 && z[0].root == 60 && z[0].tune == -12 && z[0].highVel == 63 && std::abs (z[0].gain + 9) < 1e-6 && std::abs (z[0].release - 700) < 0.1 && r.loopFromFile[0];
    good = good && r.samples[1].path == "Samples/Sus/Soft C5.flac" && z[1].lowKey == 72 && z[1].highKey == 72 && z[1].root == 72 && z[1].tune == 100;
    good = good && z[2].lowVel == 64 && z[2].highVel == 127 && z[2].loop == Loop::sustain && z[2].loopStart == 100 && z[2].loopEnd == 200 && z[2].seqPosition == 2 && std::abs (z[2].gain + 3) < 1e-6 && ! r.loopFromFile[2];
    good = good && r.samples[3].path == "Samples/Sus/../Release/up.wav" && z[3].trigger == Trigger::release && r.samples[4].path == "Samples/Sus/ok.wav" && z[4].lowKey == 50;
    say (good, "comentarios, #define, #include, niveles, notas con nombre, mandos MIDI y nombres con espacios (%d zonas, %d fuera)", (int) z.size(), r.skipped);
    say (r.ignored.count ("cutoff") == 1 && r.ignored.size() <= 2, "y dice lo que no hace");

    files["ks.sfz"] = "<global> sw_lokey=24 sw_hikey=26 sw_default=24 <group> sw_last=24 sw_label=Sustain <region> sample=a.wav lokey=40 <group> sw_last=c#1 sw_label=Short notes <region> sample=b.wav lokey=40 <region> sample=siempre.wav key=41 sw_last=26 lorand=0 hirand=0.5";
    r = readSfz ("ks.sfz", read);
    say (r.switches == Switches { 24, 26, 24 } && r.switchNames[25] == "Short notes" && r.zones.size() == 3 && r.zones[1].switchKey == 25 && r.zones[2].highRandom == 0.5f, "cambios de articulación por tecla");
    auto p = plain();
    p[velAmount] = 0;
    std::vector<std::shared_ptr<const Sample>> two { sampleOf (48000, 48000, [] (double) { return 0.1; }, 1), sampleOf (48000, 48000, [] (double) { return 0.2; }, 1), sampleOf (48000, 48000, [] (double) { return 0.3; }, 1) };
    for (auto& q : r.zones) q.keyTrack = 0;
    const auto m = Map::make (two, r.zones, r.switches);
    const auto o = once (m, { on (0, 60), off (2000, 60), on (6000, 25), off (6100, 25), on (8000, 60) }, 12000, p);
    say (std::abs (o.L[1000] - 0.1) < 1e-6 && o.L[7000] == 0 && std::abs (o.L[10000] - 0.2) < 1e-6, "y al tocarlas cambian lo que suena, sin sonar ellas");

    // Textos rotos: nada se cae
    std::mt19937 rng (8);
    int alive = 0;
    const std::string bits[] { "<region>", "<group", ">", "sample=", "a b.wav ", "key=", "c4 ", "#define $A ", "$A", "#include \"x\"", "/*", "//", "\n", "=", "lokey=-1 ", "hikey=999 ", "loop_end=99999999999 ", "$", "sw_last=q ", "<control>default_path=", "\\", " " };
    for (int i = 0; i < 4000; ++i)
    {
        std::string text;
        for (int k = (int) (rng() % 40); k > 0; --k) text += bits[rng() % std::size (bits)];
        files["x"] = text;
        const auto broken = readSfz ("x", read);
        for (auto& q : broken.zones) alive += q.lowKey >= 0 && q.highKey <= 127 && q.lowKey <= q.highKey;
    }
    say (alive > 50 && ! readSfz ("no está.sfz", read).error.empty(), "4000 textos rotos no lo tiran (%d zonas buenas)", alive);
}

void cost()
{
    std::puts ("· Lo que cuesta (en este ordenador)");
    std::mt19937 rng (1);
    for (bool sixteen : { false, true })
        for (bool filter : { false, true })
        {
            auto s = sampleOf (480000, 44100, [&] (double) { return (double) (rng() % 2000) * 0.0002 - 0.2; }, 3, sixteen, [&] (double) { return (double) (rng() % 2000) * 0.0002 - 0.2; });
            Zone z; z.loop = Loop::forward; z.loopStart = 100000; z.loopEnd = 300000; z.crossfade = 5000;
            auto m = mapOf (s, z);
            auto p = plain();
            p[voices] = 64; p[filterOn] = filter; p[filterType] = low24; p[cutoff] = 4000;
            auto e = std::make_unique<Engine>();
            e->setMap (m.get()); e->prepare (48000);
            std::vector<Event> ev;
            for (int i = 0; i < 64; ++i) ev.push_back (on (i, 30 + i));
            play (*e, ev, 4800, p, [] { return 128; });
            double best = 1e9;
            for (int i = 0; i < 5; ++i)
            {
                const auto t = std::chrono::steady_clock::now();
                play (*e, {}, 48000, p, [] { return 128; });
                best = std::min (best, std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count());
            }
            std::printf ("  ..    64 voces en estéreo, %s bits%s: %.1f %% de un núcleo\n", sixteen ? "16" : "24", filter ? " y filtro de 24 dB" : "", best * 100);
            e->reset();
        }
}
}

namespace
{
/** Un WAV de 16, 24 o 32 bits, entero o en coma flotante. */
bool readWav (const std::string& path, Audio& l, Audio& r, double& rate)
{
    std::unique_ptr<FILE, int (*) (FILE*)> f (std::fopen (path.c_str(), "rb"), std::fclose);
    if (f == nullptr) return false;
    std::vector<unsigned char> d;
    std::fseek (f.get(), 0, SEEK_END); d.resize ((size_t) std::ftell (f.get())); std::fseek (f.get(), 0, SEEK_SET);
    if (std::fread (d.data(), 1, d.size(), f.get()) != d.size() || d.size() < 44) return false;
    const auto u = [&d] (size_t at, int n) { uint32_t v = 0; for (int i = 0; i < n; ++i) v |= (uint32_t) d[at + (size_t) i] << (8 * i); return v; };
    int channels = 0, bits = 0, kind = 0;
    for (size_t at = 12; at + 8 <= d.size();)
    {
        const size_t size = u (at + 4, 4);
        if (std::memcmp (&d[at], "fmt ", 4) == 0) { kind = (int) u (at + 8, 2); channels = (int) u (at + 10, 2); rate = u (at + 12, 4); bits = (int) u (at + 22, 2); if (kind == 0xfffe) kind = (int) u (at + 32, 2); }
        if (std::memcmp (&d[at], "data", 4) == 0 && channels > 0)
        {
            const size_t bytes = (size_t) bits / 8, frames = std::min (size, d.size() - at - 8) / (bytes * (size_t) channels);
            const auto get = [&] (size_t i, int c) -> float
            {
                const size_t p = at + 8 + (i * (size_t) channels + (size_t) c) * bytes;
                if (kind == 3) { float v; std::memcpy (&v, &d[p], 4); return v; }
                return (float) ((int32_t) (u (p, (int) bytes) << (32 - bits)) / 2147483648.0);
            };
            l.resize (frames); if (channels > 1) r.resize (frames);
            for (size_t i = 0; i < frames; ++i) { l[i] = get (i, 0); if (channels > 1) r[i] = get (i, 1); }
            return true;
        }
        at += 8 + size + (size & 1);
    }
    return false;
}

/** Enseña cómo quedaría repartida una carpeta de verdad. */
int folder (const std::string& path)
{
    std::vector<ImportFile> files;
    std::vector<std::string> paths;
    for (auto& e : std::filesystem::recursive_directory_iterator (path))
        if (e.path().extension() == ".wav") paths.push_back (e.path().string());
    std::sort (paths.begin(), paths.end());
    for (auto& p : paths) files.push_back ({ std::filesystem::relative (p, path).string(), -1 });
    const auto listen = toListen (files);
    for (int i : listen)
    {
        Audio l, r;
        double rate = 0;
        if (! readWav (paths[(size_t) i], l, r, rate)) { std::printf ("  no se lee %s\n", paths[(size_t) i].c_str()); continue; }
        const auto p = findPitch (l, r, rate);
        files[(size_t) i].heard = p.hz > 0 ? p.note() : -1;
        std::printf ("  %-60s suena %.2f (%.2f)\n", files[(size_t) i].name.c_str(), files[(size_t) i].heard, p.clarity);
    }
    const auto r = arrange (files);
    for (size_t i = 0; i < r.stems.size(); ++i) std::printf ("  articulación «%s»: %d\n", r.stems[i].c_str(), r.files[i]);
    std::printf ("  %s, %d zonas, hasta %d capas y %d tomas\n", r.pitched ? "afinado" : "kit", (int) r.zones.size(), r.layers, r.takes);
    for (auto& z : r.zones) std::printf ("    %3d–%3d  raíz %3d  fuerza %3d–%3d  toma %d/%d  %s\n", z.lowKey, z.highKey, z.root, z.lowVel, z.highVel, z.seqPosition, z.seqLength, files[(size_t) z.sample].name.c_str());
    return 0;
}
}

int showSfz (const std::string& path)
{
    const std::filesystem::path file (path);
    const auto r = readSfz (file.filename().string(), [&] (const std::string& n, std::string& t) { std::ifstream f (file.parent_path() / n, std::ios::binary); if (! f) return false; t.assign (std::istreambuf_iterator<char> (f), {}); return true; });
    std::string ignored;
    for (auto& i : r.ignored) ignored += " " + i;
    std::printf ("%-60s %4d zonas %4d muestras %3d fuera; cambios %d–%d (%d); no hace:%s %s\n", file.filename().string().c_str(), (int) r.zones.size(), (int) r.samples.size(), r.skipped, r.switches.low, r.switches.high, (int) r.switchNames.size(), ignored.c_str(), r.error.c_str());
    if (std::getenv ("LISTA")) for (auto& s : r.samples) std::puts (s.path.c_str());
    if (std::getenv ("ZONAS")) for (auto& z : r.zones) std::printf ("Z\t%s\t%d\t%g\t%d\t%d\t%g\t%d\t%d\t%g\t%d\t%d\n", r.samples[(size_t) z.sample].path.c_str(), z.root, z.tune, z.lowKey, z.highKey, z.keyTrack, (int) z.trigger, z.switchKey, z.gain, z.start, z.group);
    return r.error.empty() ? 0 : 1;
}

/** Un SoundFont hecho a mano: dos presets, una muestra estéreo y una mono. Con presets a false, solo los instrumentos. */
static std::string soundFont (bool withPresets)
{
    const auto le = [] (std::string& s, uint32_t x, int bytes) { for (int i = 0; i < bytes; ++i) s += (char) (x >> (8 * i)); };
    const auto chunk = [&] (const char* id, const std::string& body) { std::string s = id; le (s, (uint32_t) body.size(), 4); s += body; if (body.size() % 2) s += '\0'; return s; };
    const auto name = [] (std::string n) { n.resize (20); return n; };
    using Gen = std::pair<int, int>;
    using Zones = std::vector<std::vector<Gen>>;
    const auto range = [] (int a, int b) { return a | (b << 8); };
    std::string pcm;
    for (int i = 0; i < 3000; ++i) le (pcm, (uint32_t) (uint16_t) (int16_t) (i < 1000 ? i : i < 2000 ? -(i - 1000) : 5), 2);
    std::string shdr;
    const auto sample = [&] (const char* n, uint32_t a, uint32_t b, uint32_t l1, uint32_t l2, int root, int cents, int link, int type) { shdr += name (n); for (auto x : { a, b, l1, l2, 44100u }) le (shdr, x, 4); shdr += (char) root; shdr += (char) cents; le (shdr, (uint32_t) link, 2); le (shdr, (uint32_t) type, 2); };
    sample ("Flauta: Do L", 0, 1000, 100, 900, 60, 7, 1, 4);
    sample ("Flauta: Do R", 1000, 2000, 1100, 1900, 60, 7, 0, 2);
    sample ("Golpe", 2000, 3000, 2000, 2000, 255, 0, 0, 1);
    sample ("EOS", 0, 0, 0, 0, 0, 0, 0, 0);
    // El primer instrumento, con una zona global; el segundo, con una sola
    const std::vector<std::pair<std::string, Zones>> insts {
        { "Flauta", { { { 38, 1200 }, { 48, 100 } }, { { 43, range (50, 70) }, { 17, 65036 }, { 54, 1 }, { 53, 0 } }, { { 43, range (50, 70) }, { 17, 500 }, { 54, 1 }, { 53, 1 } }, { { 43, range (71, 90) }, { 44, range (64, 127) }, { 58, 76 }, { 51, 65535 }, { 8, 6000 }, { 53, 2 } } } },
        { "Caja", { { { 57, 3 }, { 56, 0 }, { 53, 2 } } } } };
    const std::vector<std::pair<std::string, Zones>> presets { { "Flauta / dulce", { { { 48, 50 } }, { { 43, range (60, 80) }, { 52, 10 }, { 41, 0 } } } }, { "Caja", { { { 41, 1 } } } } };
    const auto lists = [&] (const std::vector<std::pair<std::string, Zones>>& all, bool preset, std::string& head, std::string& bags, std::string& gens)
    {
        int bag = 0, gen = 0, k = 0;
        for (auto& [n, zones] : all)
        {
            head += name (n);
            if (preset) { le (head, (uint32_t) (10 - k), 2); le (head, 0, 2); }
            le (head, (uint32_t) bag, 2);
            if (preset) head += std::string (12, '\0');
            for (auto& z : zones) { le (bags, (uint32_t) gen, 2); le (bags, 0, 2); ++bag; for (auto [id, x] : z) { le (gens, (uint32_t) id, 2); le (gens, (uint32_t) x, 2); ++gen; } }
            ++k;
        }
        head += name ("EOS");
        if (preset) le (head, 0, 4);
        le (head, (uint32_t) bag, 2);
        if (preset) head += std::string (12, '\0');
        le (bags, (uint32_t) gen, 2);
        le (bags, 0, 2);
        le (gens, 0, 4);
    };
    std::string phdr, pbag, pgen, inst, ibag, igen;
    lists (withPresets ? presets : std::vector<std::pair<std::string, Zones>> {}, true, phdr, pbag, pgen);
    lists (insts, false, inst, ibag, igen);
    const auto all = "sfbk" + chunk ("LIST", "INFO" + chunk ("INAM", std::string ("Prueba"))) + chunk ("LIST", "sdta" + chunk ("smpl", pcm))
                   + chunk ("LIST", "pdta" + chunk ("phdr", phdr) + chunk ("pbag", pbag) + chunk ("pmod", std::string (10, '\0')) + chunk ("pgen", pgen) + chunk ("inst", inst) + chunk ("ibag", ibag) + chunk ("imod", std::string (10, '\0')) + chunk ("igen", igen) + chunk ("shdr", shdr));
    return chunk ("RIFF", all);
}

static void soundfonts()
{
    std::puts ("· SoundFont");
    const auto data = soundFont (true);
    const auto f = readSf2 (data.data(), data.size(), "Muestras");
    bool good = f.error.empty() && f.presets.size() == 2 && f.samples.size() == 2 && f.ignored;
    good = good && f.samples[0].stereo && f.samples[0].length == 1000 && f.at (f.samples[0].left + 10) == 10 && f.at (f.samples[0].right + 10) == -10 && f.samples[0].name == "Flauta_ Do.wav";
    say (good, "sus instrumentos y muestras, con las dos mitades de una estéreo juntas");
    const auto zonesOf = [] (const std::string& text) { return readSfz ("x", [&text] (const std::string& n, std::string& t) { t = text; return n == "x"; }); };
    if (good)
    {
        // Va por número de programa: primero la caja (9), después la flauta (10)
        const auto a = zonesOf (f.presets[0].sfz), b = zonesOf (f.presets[1].sfz);
        good = f.presets[0].name == "Caja" && f.presets[1].name == "Flauta _ dulce" && a.zones.size() == 1 && a.zones[0].group == 3 && a.zones[0].offBy == 3 && a.zones[0].keyTrack == 0 && a.zones[0].root == 60;
        good = good && b.ignored.empty() && b.zones.size() == 2 && b.zones[0].lowKey == 60 && b.zones[0].highKey == 70 && b.zones[0].tune == 17 && b.zones[0].loop == Loop::forward && b.zones[0].loopStart == 100 && b.zones[0].loopEnd == 900 && std::abs (b.zones[0].gain + 6) < 0.01 && std::abs (b.zones[0].release - 2000) < 1;
        good = good && b.zones[1].lowKey == 71 && b.zones[1].highKey == 80 && b.zones[1].lowVel == 64 && b.zones[1].root == 76 && b.zones[1].tune == -90 && b.zones[1].loop == Loop::off;
        say (good, "teclas, fuerza, afinación, bucle, volumen y envolvente: lo del preset recorta y suma");
    }
    const auto bare = soundFont (false);
    const auto g = readSf2 (bare.data(), bare.size(), "Muestras");
    say (g.error.empty() && g.presets.size() == 2 && g.presets[0].name == "Flauta", "sin presets, uno por instrumento");
    std::mt19937 rng (5);
    int alive = 0;
    for (int i = 0; i < 6000; ++i)
    {
        auto broken = i % 2 ? data : bare;
        for (int k = 1 + (int) (rng() % 6); k > 0; --k) broken[i % 3 ? broken.size() - 1 - rng() % 700 : rng() % broken.size()] = (char) rng();
        if (i % 5 == 0) broken.resize (rng() % broken.size());
        const auto h = readSf2 (broken.data(), broken.size(), "M");
        for (auto& s : h.samples) for (size_t at : { size_t (0), s.length / 2, s.length }) (void) (h.at (s.left + at) + h.at (s.right + at));
        for (auto& x : h.presets) for (auto& q : zonesOf (x.sfz).zones) alive += q.lowKey <= q.highKey && q.highKey <= 127;
    }
    say (alive > 1000 && ! readSf2 ("RIFF", 4, "M").error.empty() && ! readSf2 (nullptr, 0, "M").error.empty(), "6000 archivos rotos no lo tiran (%d zonas buenas)", alive);
}

/** Saca un SoundFont a una carpeta, como lo hace Valley: para mirarlo y para hacer el catálogo. */
static int unpackSf2 (const std::string& file, const std::string& folder)
{
    std::ifstream in (file, std::ios::binary);
    const std::string data ((std::istreambuf_iterator<char> (in)), {});
    const auto font = readSf2 (data.data(), data.size(), "Samples");
    if (! font.error.empty()) { std::puts (font.error.c_str()); return 1; }
    std::filesystem::create_directories (folder + "/Samples");
    for (auto& s : font.samples)
    {
        std::ofstream out (folder + "/Samples/" + s.name, std::ios::binary);
        const uint32_t ch = s.stereo ? 2 : 1, n = (uint32_t) s.length * ch * 2;
        const auto put = [&] (uint32_t x, int bytes) { for (int i = 0; i < bytes; ++i) out.put ((char) (x >> (8 * i))); };
        out << "RIFF"; put (n + 36, 4); out << "WAVEfmt "; put (16, 4); put (1, 2); put (ch, 2); put ((uint32_t) s.rate, 4); put ((uint32_t) s.rate * ch * 2, 4); put (ch * 2, 2); put (16, 2); out << "data"; put (n, 4);
        for (size_t i = 0; i < s.length; ++i) { put ((uint32_t) (font.at (s.left + i) & 0xffff), 2); if (s.stereo) put ((uint32_t) (font.at (s.right + i) & 0xffff), 2); }
    }
    for (auto& p : font.presets) std::ofstream (folder + "/" + p.name + ".sfz") << p.sfz;
    std::printf ("%d instrumentos, %d muestras%s\n", (int) font.presets.size(), (int) font.samples.size(), font.ignored ? "; hay filtros o LFO que no se hacen" : "");
    return 0;
}

int main (int argc, char** argv)
{
    if (argc > 3 && std::string (argv[1]) == "--sf2") return unpackSf2 (argv[2], argv[3]);
    if (argc > 2 && std::string (argv[1]) == "--sfz") { int bad = 0; for (int i = 2; i < argc; ++i) bad += showSfz (argv[i]); return bad; }
    if (argc > 2 && std::string (argv[1]) == "--carpeta") return folder (argv[2]);
    const std::string only = argc > 1 ? argv[1] : "";
    const std::pair<const char*, void (*)()> all[] { { "leer", reading }, { "bucles", loops }, { "zonas", zones }, { "formas", shaping }, { "ligar", tying }, { "voces", robust }, { "importar", importing }, { "sfz", sfz }, { "sf2", soundfonts }, { "coste", cost } };
    for (auto& [name, run] : all) if (only.empty() || only == name) run();
    std::puts (wrong == 0 ? "== MOTOR DE CHAMELEON BIEN ==" : "== HAY FALLOS ==");
    return wrong == 0 ? 0 : 1;
}
