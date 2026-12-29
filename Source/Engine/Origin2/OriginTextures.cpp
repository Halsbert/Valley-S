#include "OriginTextures.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <functional>
#include <mutex>

namespace valley::origin2
{
namespace
{
    constexpr double twoPi = 6.28318530717958647692, rate = 48000.0, c3 = 130.8127827;

    struct Dice
    {
        uint32_t s;
        explicit Dice (uint32_t from) : s ((from * 2654435761u) | 1u) { for (int i = 0; i < 6; ++i) uni(); }
        double uni()        { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (s >> 8) * (1.0 / 16777216.0); }
        double bi()         { return 2.0 * uni() - 1.0; }
    };
    struct Stereo
    {
        std::vector<float> l, r;
        explicit Stereo (double seconds)  : l ((size_t) (seconds * rate)), r (l.size()) {}
        int size() const    { return (int) l.size(); }
        void add (int i, double x, double pan)
        {
            if (i < 0 || i >= size()) return;
            l[(size_t) i] += (float) (x * std::sqrt (0.5 * (1.0 - pan)));
            r[(size_t) i] += (float) (x * std::sqrt (0.5 * (1.0 + pan)));
        }
    };
    double smooth (double t)    { t = std::clamp (t, 0.0, 1.0); return t * t * (3.0 - 2.0 * t); }

    /** Un seno que se apaga, muestra a muestra y sin llamar a la biblioteca en cada una. */
    void ring (Stereo& to, double at, double hz, double level, double decay, double pan, double phase, double attack = 0.001, double seconds = 20.0)
    {
        if (hz > 17000) return;
        const double turn = twoPi * hz / rate, fall = std::exp (-1.0 / (decay * rate)), c = std::cos (turn) * fall, s = std::sin (turn) * fall;
        double x = std::cos (phase) * level, y = std::sin (phase) * level;
        const int from = (int) (at * rate), n = std::min (to.size() - from, (int) (std::min (seconds, 9.0 * decay) * rate));
        for (int i = 0; i < n; ++i)
        {
            const double t = i / (attack * rate);
            to.add (from + i, y * (t < 1 ? smooth (t) : 1.0), pan);
            const double nx = x * c - y * s;
            y = x * s + y * c;
            x = nx;
        }
    }

    /** Un ciclo de 2048 muestras con esos armónicos, para leerlo a cualquier afinación. */
    struct Cycle
    {
        std::vector<float> data = std::vector<float> (2048 + 3);
        Cycle (int harmonics, const std::function<double (int)>& level, Dice& dice)
        {
            for (int h = 1; h <= harmonics; ++h)
            {
                const double a = level (h), turn = twoPi * h / 2048, phase = twoPi * dice.uni(), c = std::cos (turn), s = std::sin (turn);
                double x = std::cos (phase) * a, y = std::sin (phase) * a;
                for (int i = 0; i < 2048; ++i) { data[(size_t) i + 1] += (float) y; const double nx = x * c - y * s; y = x * s + y * c; x = nx; }
            }
            data[0] = data[2048]; data[2049] = data[1]; data[2050] = data[2];
        }
        double at (double phase) const
        {
            const double p = phase * 2048.0;
            const int i = (int) p;
            const double f = p - i, a = data[(size_t) i], b = data[(size_t) i + 1], c = data[(size_t) i + 2], d = data[(size_t) i + 3 > 2050 ? 2050 : (size_t) i + 3];
            return b + 0.5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
        }
    };

    //==============================================================================
    /** Catorce voces, cada una con su vibrato, que pasan de una vocal a otra. */
    Stereo choir()
    {
        Stereo to (6.0);
        Dice dice (101);
        struct Vowel { double hz[4], db[4]; };
        const Vowel vowels[] = { { { 700, 1150, 2550, 3300 }, { 0, -5, -20, -26 } }, { { 440, 820, 2500, 3300 }, { 0, -8, -26, -30 } }, { { 320, 700, 2350, 3200 }, { 0, -16, -30, -34 } },
                                 { { 420, 1850, 2600, 3500 }, { 0, -12, -16, -24 } } };
        std::vector<Cycle> cycles;
        for (auto& v : vowels)
            cycles.emplace_back (90, [&v] (int h)
            {
                const double f = h * c3;
                double g = 0.004;
                for (int k = 0; k < 4; ++k) { const double w = 60.0 + 0.045 * v.hz[k], x = (f - v.hz[k]) / w; g += std::pow (10.0, v.db[k] / 20.0) / (1.0 + x * x); }
                return g / std::pow (h, 0.55);
            }, dice);
        for (int n = 0; n < 14; ++n)
        {
            const double off = 11.0 * dice.bi(), vib = 4.7 + 0.8 * dice.uni(), deep = 10.0 + 8.0 * dice.uni(), start = twoPi * dice.uni(), pan = 0.85 * dice.bi(), late = 0.5 * dice.bi(), octave = n >= 10 ? 0.5 : 1.0;
            double phase = dice.uni();
            for (int i = 0; i < to.size(); ++i)
            {
                const double t = i / rate, where = std::fmod ((t / 6.0) * 4.0 + late + 4.0, 4.0), mix = smooth (where - std::floor (where));
                const int a = (int) where & 3, b = (a + 1) & 3;
                const double breath = 0.75 + 0.25 * std::sin (twoPi * 0.21 * t + start);
                to.add (i, breath * (cycles[(size_t) a].at (phase) * (1 - mix) + cycles[(size_t) b].at (phase) * mix), pan);
                phase += c3 * octave * std::exp2 ((off + deep * std::sin (twoPi * vib * t + start)) / 1200.0) / rate;
                phase -= std::floor (phase);
            }
        }
        return to;
    }

    /** Un conjunto de cuerda: doce arcos, de oscuro a brillante y vuelta. */
    Stereo strings()
    {
        Stereo to (6.0);
        Dice dice (202);
        const auto body = [] (double f) { double g = 1; for (auto [hz, w, a] : { std::array { 290.0, 60.0, 1.6 }, { 470.0, 90.0, 1.0 }, { 1100.0, 260.0, 0.8 }, { 2700.0, 700.0, 1.1 } }) { const double x = (f - hz) / w; g += a / (1 + x * x); } return g; };
        const Cycle dark (110, [&] (int h) { return body (h * c3) / std::pow (h, 1.75); }, dice), bright (110, [&] (int h) { return body (h * c3) / std::pow (h, 1.05); }, dice);
        for (int n = 0; n < 12; ++n)
        {
            const double off = 13.0 * dice.bi(), vib = 5.2 + 0.9 * dice.uni(), start = twoPi * dice.uni(), pan = 0.9 * dice.bi(), octave = n >= 9 ? 0.5 : 1.0;
            double phase = dice.uni(), scrape = 0;
            for (int i = 0; i < to.size(); ++i)
            {
                const double t = i / rate, open = smooth (0.5 - 0.5 * std::cos (twoPi * (t / 6.0 + 0.04 * n)));
                scrape += 0.12 * (dice.bi() - scrape);
                to.add (i, (0.7 + 0.3 * open) * (dark.at (phase) * (1 - open) + bright.at (phase) * open) + 0.05 * scrape, pan);
                phase += c3 * octave * std::exp2 ((off + 9.0 * open * std::sin (twoPi * vib * t + start)) / 1200.0) / rate;
                phase -= std::floor (phase);
            }
        }
        return to;
    }

    /** Copas frotadas: modos de vidrio que laten. */
    Stereo glass()
    {
        Stereo to (6.0);
        Dice dice (303);
        const double ratios[] = { 1, 2, 2.76, 3, 5.40, 6, 8.93, 13.34, 4.02 };
        for (int k = 0; k < 9; ++k)
            for (int twin = 0; twin < 3; ++twin)
            {
                const double hz = 2 * c3 * ratios[k] * std::exp2 (7.0 * dice.bi() / 1200.0), beat = 0.12 + 0.5 * dice.uni(), start = twoPi * dice.uni(), pan = 0.8 * dice.bi(), level = 0.5 / std::pow (ratios[k], 0.9);
                const double turn = twoPi * hz / rate, c = std::cos (turn), s = std::sin (turn);
                double x = std::cos (start), y = std::sin (start);
                for (int i = 0; i < to.size(); ++i)
                {
                    const double swell = 0.5 - 0.5 * std::cos (twoPi * beat * i / rate + start);
                    to.add (i, level * y * swell * swell, pan);
                    const double nx = x * c - y * s; y = x * s + y * c; x = nx;
                }
            }
        return to;
    }

    /** Aire por un tubo: ruido con resonancias que se mueven. */
    Stereo breath()
    {
        Stereo to (6.0);
        for (int side = 0; side < 2; ++side)
        {
            Dice dice (404 + (uint32_t) side);
            struct Res { double a = 0, b = 0; } res[7];
            double air = 0, low = 0;
            auto& out = side == 0 ? to.l : to.r;
            for (int i = 0; i < to.size(); ++i)
            {
                const double t = i / rate, gust = 0.55 + 0.45 * std::sin (twoPi * 0.33 * t) * std::sin (twoPi * 0.19 * t + 1.0), white = dice.bi();
                low += 0.35 * (white - low);
                air += 0.02 * (low - air);
                double x = 0.10 * (low - air) * (0.4 + gust);
                for (int k = 0; k < 7; ++k)
                {
                    // Dos integradores y un poco de rozamiento: un tubo que suena donde toca
                    auto& q = res[k];
                    const double g = twoPi * c3 * 2 * (k + 1) * (1.0 + 0.004 * std::sin (twoPi * (0.21 + 0.07 * k) * t + side)) / rate;
                    q.a += g * (low - q.b - 0.018 * q.a);
                    q.b += g * q.a;
                    x += 0.05 * q.a * gust / (1.0 + 0.7 * k);
                }
                out[(size_t) i] = (float) x;
            }
        }
        return to;
    }

    /** Golpes en chapa. */
    Stereo metal()
    {
        Stereo to (6.0);
        Dice dice (505);
        const double times[] = { 0.0, 0.62, 1.10, 1.95, 2.24, 3.05, 3.90, 4.35, 5.10 }, pitch[] = { 1, 1.5, 0.75, 2, 1, 1.189, 0.5, 1.5, 1 };
        for (int n = 0; n < 9; ++n)
            for (int a = 1; a <= 5; ++a)
                for (int b = 1; b <= 4; ++b)
                {
                    const double ratio = (a * a + 1.37 * b * b) / 2.37, hz = c3 * pitch[n] * ratio;
                    ring (to, times[n], hz, 0.35 / (1 + 0.35 * ratio) * (0.6 + 0.4 * dice.uni()), 1.5 / (1 + 0.16 * ratio), 0.8 * dice.bi(), twoPi * dice.uni(), 0.0006);
                }
        return to;
    }

    /** Una cuerda de piano golpeada con fieltro, entera: del golpe a la cola. */
    Stereo felt()
    {
        Stereo to (6.0);
        Dice dice (606);
        for (int h = 1; h <= 46; ++h)
            for (int twin = 0; twin < 2; ++twin)
            {
                const double hz = c3 * h * std::sqrt (1.0 + 0.00031 * h * h) * std::exp2 ((twin == 0 ? 0.6 : -0.7) / 1200.0), strike = std::abs (std::sin (3.14159265 * h * 0.121));
                ring (to, 0.004, hz, 0.4 * strike * std::exp (-h / 9.0) / std::pow (h, 0.35), (twin == 0 ? 2.8 : 5.0) / (1 + 0.11 * h), 0.5 * std::sin (h * 1.9 + twin), twoPi * dice.uni(), 0.002);
            }
        double thud = 0;
        for (int i = 0; i < (int) (0.09 * rate); ++i) { thud += 0.05 * (dice.bi() - thud); to.add (i, 1.6 * thud * std::exp (-i / (0.018 * rate)), 0); }
        return to;
    }

    /** Un circuito que habla: ocho trozos de modulación de fase, cada uno con su proporción. */
    Stereo circuit()
    {
        Stereo to (6.4);
        Dice dice (707);
        const double ratios[] = { 1, 2, 0.5, 3, 1.5, 4, 1, 2.5 }, deep[] = { 2.5, 5, 7, 3.5, 6, 2, 9, 4.5 };
        double carrier = 0, mod = 0;
        for (int i = 0; i < to.size(); ++i)
        {
            const double t = i / rate;
            const int n = std::min (7, (int) (t / 0.8));
            const double u = t / 0.8 - n, edge = smooth (std::min (u, 1 - u) / 0.02), wah = 0.5 - 0.5 * std::cos (twoPi * u * (1 + n % 3));
            const double index = deep[n] * (0.15 + 0.85 * wah);
            mod += c3 * ratios[n] / rate; mod -= std::floor (mod);
            carrier += c3 * 0.5 / rate; carrier -= std::floor (carrier);
            const double m = std::sin (twoPi * mod), body = std::sin (twoPi * carrier), l = std::sin (twoPi * carrier + index * m), r = std::sin (twoPi * carrier + index * std::sin (twoPi * mod + 0.5));
            to.l[(size_t) i] = (float) (edge * (0.45 * l + 0.4 * body));
            to.r[(size_t) i] = (float) (edge * (0.45 * r + 0.4 * body));
        }
        return to;
    }

    /** Gotas: muchas, cortas y cada una en su sitio. Sin tono claro. */
    Stereo rain()
    {
        Stereo to (6.0);
        Dice dice (808);
        for (double t = 0; t < 5.9; t += -std::log (1.0 - dice.uni() * 0.999) / 46.0)
        {
            const double hz = 500.0 * std::exp2 (3.6 * dice.uni());
            ring (to, t, hz, 0.12 + 0.5 * std::pow (dice.uni(), 3), 0.006 + 0.03 * dice.uni(), 0.95 * dice.bi(), 0, 0.0005);
            if (dice.uni() < 0.3) ring (to, t + 0.004, hz * 1.52, 0.12, 0.02, 0.9 * dice.bi(), 0, 0.0005);
        }
        return to;
    }

    struct Entry { const char* id; const char* name; Stereo (*make)(); float root; };
    const Entry entries[] = { { "choir", "Choir", choir, (float) c3 }, { "strings", "Strings", strings, (float) c3 }, { "glass", "Bowed Glass", glass, (float) c3 * 2 }, { "breath", "Breath", breath, (float) c3 * 2 },
                              { "metal", "Metal Hits", metal, (float) c3 }, { "felt", "Felt String", felt, (float) c3 }, { "circuit", "Talking Circuit", circuit, (float) c3 }, { "rain", "Rain", rain, 0.0f },
                              { "glasses", "Glass Taps", nullptr, 0.0f }, { "piano", "Piano C1", nullptr, 32.7032f } };      // grabaciones de VCSL (CC0), hechas con Tests/Origin/muestras_libres.py
    constexpr int numEntries = (int) std::size (entries);
}

//==============================================================================
float Texture::findRoot (const std::vector<float>& left, const std::vector<float>& right, double sampleRate)
{
    if (left.empty() || ! (sampleRate > 0)) return 0;
    // En mono y a unos 12 kHz: para saber la nota sobra
    const int every = std::max (1, (int) std::floor (sampleRate / 12000.0)), n = (int) left.size() / every, span = 2048;
    const double sr = sampleRate / every;
    if (n < span * 2) return 0;
    std::vector<float> x ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        float sum = 0;
        for (int j = 0; j < every; ++j) sum += left[(size_t) (i * every + j)] + (right.size() == left.size() ? right[(size_t) (i * every + j)] : 0.0f);
        x[(size_t) i] = sum;
    }

    std::vector<std::pair<double, int>> pieces;
    for (int at = 0; at + 2 * span <= n; at += span / 2)
    {
        double power = 0;
        for (int i = 0; i < 2 * span; ++i) power += x[(size_t) (at + i)] * x[(size_t) (at + i)];
        pieces.push_back ({ power, at });
    }
    std::sort (pieces.rbegin(), pieces.rend());

    const int shortest = std::max (4, (int) (sr / 1300.0)), longest = std::min (span - 2, (int) (sr / 32.0));
    std::vector<double> found;
    std::vector<double> alike ((size_t) longest + 2);
    for (size_t p = 0; p < std::min<size_t> (pieces.size(), 40) && found.size() < 3; p += std::max<size_t> (1, std::min<size_t> (pieces.size(), 40) / 6))
    {
        const float* const y = x.data() + pieces[p].second;
        if (pieces[p].first < 1.0e-9) break;
        for (int lag = 1; lag <= longest + 1; ++lag)
        {
            double product = 0, energy = 1.0e-12;
            for (int i = 0; i < span; ++i) { product += y[i] * y[i + lag]; energy += y[i] * y[i] + y[i + lag] * y[i + lag]; }
            alike[(size_t) lag] = 2 * product / energy;
        }
        double best = 0;
        for (int lag = shortest; lag <= longest; ++lag) if (alike[(size_t) lag] > alike[(size_t) lag - 1] && alike[(size_t) lag] >= alike[(size_t) lag + 1]) best = std::max (best, alike[(size_t) lag]);
        if (best < 0.7) continue;
        // El primer parecido casi tan bueno como el mejor: los siguientes son el mismo, dos o tres ciclos después
        for (int lag = shortest; lag <= longest; ++lag)
        {
            const double a = alike[(size_t) lag - 1], b = alike[(size_t) lag], c = alike[(size_t) lag + 1];
            if (b < 0.9 * best || b <= a || b < c) continue;
            const double bow = a - 2 * b + c;
            found.push_back (sr / (lag + (bow != 0 ? 0.5 * (a - c) / bow : 0.0)));
            break;
        }
    }
    if (found.empty()) return 0;
    std::sort (found.begin(), found.end());
    return (float) found[found.size() / 2];
}

std::unique_ptr<Texture> Texture::make (std::string id, std::string name, std::vector<float> left, std::vector<float> right, double sampleRate, float rootHz)
{
    if (left.empty() || ! (sampleRate > 0)) return {};
    if (right.size() != left.size()) right.clear();

    // Los bordes, redondeados en 2 ms: un grano que llega al final no deja clic
    const int n = (int) left.size(), edge = std::min (n / 4, (int) (0.002 * sampleRate));
    for (auto* c : { &left, &right })
        if (! c->empty())
            for (int i = 0; i < edge; ++i) { const auto g = (float) smooth ((double) i / edge); (*c)[(size_t) i] *= g; (*c)[(size_t) (n - 1 - i)] *= g; }

    auto t = std::make_unique<Texture>();
    t->id = std::move (id);
    t->name = std::move (name);
    t->sound = granite::Sound::make (left, right, sampleRate);
    if (t->sound == nullptr) return {};
    if (rootHz > 0) t->rootHz = rootHz;

    // El nivel de lo que suena fuerte (tres cuartas partes de los trozos de 50 ms quedan por debajo), llevado al de las tablas
    const int span = std::max (1, std::min (n, (int) (0.05 * sampleRate)));
    std::vector<double> power;
    for (int at = 0; at + span <= n; at += span)
    {
        double sum = 0;
        for (int c = 0; c < (t->sound->stereo ? 2 : 1); ++c)
            for (int i = 0; i < span; ++i) { const double x = t->sound->levels[0].data[c][(size_t) (at + i + granite::Sound::pad)]; sum += x * x; }
        power.push_back (sum / (span * (t->sound->stereo ? 2 : 1)));
    }
    std::sort (power.begin(), power.end());
    const double loud = std::sqrt (power[(size_t) ((double) (power.size() - 1) * 0.75)]);
    t->gain = (float) std::min (4.0, 0.3548 / std::max (loud, 1.0e-3));
    return t;
}

//==============================================================================
int Textures::count()                                   { return numEntries; }
const char* Textures::id (int i)                        { return entries[(size_t) i].id; }
const char* Textures::name (int i)                      { return entries[(size_t) i].name; }
int Textures::indexOf (const std::string& id)           { for (int i = 0; i < numEntries; ++i) if (id == entries[(size_t) i].id) return i; return -1; }

namespace
{
    struct Slot { std::mutex lock; std::shared_ptr<const Texture> texture; std::atomic<bool> ready { false }; };
    Textures::Recording& recordings()       { static Textures::Recording r; return r; }
    Slot& slotOf (int i)    { static Slot slots[numEntries]; return slots[(size_t) i]; }
}

std::shared_ptr<const Texture> Textures::get (int i)
{
    auto& slot = slotOf (i);
    const std::lock_guard<std::mutex> hold (slot.lock);
    if (slot.texture == nullptr)
    {
        const auto& e = entries[(size_t) i];
        Stereo audio (e.make != nullptr ? 0.01 : 1.0);              // sin la grabación, un segundo de silencio
        double sampleRate = rate;
        if (e.make != nullptr) audio = e.make();
        else if (std::vector<float> l, r; recordings() && recordings() (e.id, l, r, sampleRate)) { audio.l = std::move (l); audio.r = std::move (r); }
        else sampleRate = rate;
        slot.texture = Texture::make (e.id, e.name, std::move (audio.l), std::move (audio.r), sampleRate, e.root);
        slot.ready.store (true, std::memory_order_release);
    }
    return slot.texture;
}

void Textures::setRecordings (Recording r)              { recordings() = std::move (r); }
bool Textures::isReady (int i)                          { return slotOf (i).ready.load (std::memory_order_acquire); }
}
