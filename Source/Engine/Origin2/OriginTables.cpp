#include "OriginTables.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <functional>
#include <mutex>

namespace valley::origin2
{
namespace
{
    constexpr double pi = 3.14159265358979323846, tau = 2.0 * pi;
    using Complex = std::complex<double>;
    constexpr size_t largest = 16384;                           // la transformada mayor que se hace

    /** Transformada de Fourier en el sitio (el tamaño, potencia de dos). forward = false: la inversa, sin dividir. */
    void transform (std::vector<Complex>& x, bool forward)
    {
        const size_t n = x.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (x[i], x[j]);
        }
        static const auto turns = []
        {
            std::vector<Complex> t (largest / 2);
            for (size_t i = 0; i < t.size(); ++i) t[i] = std::polar (1.0, tau * (double) i / (double) largest);
            return t;
        }();
        for (size_t len = 2; len <= n; len <<= 1)
            for (size_t i = 0, step = largest / len; i < n; i += len)
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto a = x[i + k], b = x[i + k + len / 2];
                    const double cosine = turns[k * step].real(), sine = forward ? -turns[k * step].imag() : turns[k * step].imag();
                    const Complex c (b.real() * cosine - b.imag() * sine, b.real() * sine + b.imag() * cosine);
                    x[i + k] = a + c;
                    x[i + k + len / 2] = a - c;
                }
    }

    struct Rng
    {
        uint32_t s;
        double uni()    { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (double) (s >> 8) / 16777216.0; }
    };

    double mix (double a, double b, double t)       { return a + (b - a) * t; }
    double clamp01 (double x)                       { return x < 0 ? 0 : (x > 1 ? 1 : x); }
    double smooth (double x)                        { x = clamp01 (x); return x * x * (3 - 2 * x); }
    double bump (double x, double centre, double width)     { const double d = (x - centre) / width; return std::exp (-0.5 * d * d); }
}

//==============================================================================
void BendPower::measure (const float* a, const float* b, int harmonics, float* square, float* mean)
{
    std::fill (square, square + terms, 0.0f);
    std::fill (mean, mean + terms, 0.0f);
    for (int h = 0; h < harmonics; ++h) square[0] += 0.5f * (a[h] * a[h] + b[h] * b[h]);
    for (int n = 1; n < terms; ++n)
    {
        float sum = 0, crossed = 0;
        for (int h = 0; h + n < harmonics; ++h) sum += a[h + n] * a[h] + b[h + n] * b[h];
        for (int h = 1; h < n; ++h) if (h <= harmonics && n - h <= harmonics) crossed += a[h - 1] * a[n - h - 1] - b[h - 1] * b[n - h - 1];
        square[n] = sum + 0.5f * crossed;
        if (n <= harmonics) mean[n] = a[n - 1];
    }
}

std::unique_ptr<Table> Table::fromSpectra (std::string id, std::string name, std::vector<Spectrum>& spectra, bool keepFundamental)
{
    auto t = std::make_unique<Table>();
    t->id = std::move (id);
    t->name = std::move (name);
    t->frames = (int) spectra.size();
    size_t total = 0;
    for (int l = 0; l < numLevels; ++l)
    {
        t->start[(size_t) l] = total;
        total += (size_t) ((1 << bits (l)) + guard) * (size_t) t->frames;
    }
    t->data.assign (total, 0.0f);
    t->peaks.resize ((size_t) t->frames);
    std::vector<float> powers ((size_t) t->frames * 2 * BendPower::terms * 2);       // cuadrados y medias, por ciclo y centro

    for (int f = 0; f < t->frames; ++f)
    {
        auto& s = spectra[(size_t) f];
        // La fundamental siempre empieza igual: al barrer la tabla no se mueve, y el grave no se cancela a medio camino
        if (keepFundamental)
            if (const Complex first (s.re[1], s.im[1]); std::abs (first) > 1.0e-6)
            {
                const double turn = -pi / 2 - std::arg (first);
                for (size_t h = 1; h < s.re.size(); ++h)
                {
                    const auto c = Complex (s.re[h], s.im[h]) * std::polar (1.0, turn * (double) h);
                    s.re[h] = c.real();
                    s.im[h] = c.imag();
                }
            }

        float gain = 1.0f;
        for (int l = 0; l < numLevels; ++l)
        {
            const int n = 1 << bits (l), top = std::min (harmonics (l), n / 2 - 1);
            std::vector<Complex> x ((size_t) n);
            for (int h = 1; h <= top; ++h)
            {
                // El último tercio de octava cae poco a poco: sin el rizado de cortar en seco
                const double fall = l == 0 ? smooth ((1023.0 - h) / 200.0) : 1.0;
                x[(size_t) h] = 0.5 * fall * reader::boost ((double) h / n) * Complex (s.re[(size_t) h], s.im[(size_t) h]);
                x[(size_t) (n - h)] = std::conj (x[(size_t) h]);
            }
            transform (x, false);

            if (l == 0)
            {
                // Mismo volumen en todos los ciclos (eficaz de −9 dB); los muy picudos, algo menos: que uno solo a 0 dB no llegue al techo de la salida
                double peak = 1.0e-9, power = 1.0e-12;
                for (auto& c : x) { peak = std::max (peak, std::abs (c.real())); power += c.real() * c.real(); }
                gain = (float) std::min (0.95 / peak, 0.3548 / std::sqrt (power / n));
                t->peaks[(size_t) f] = gain * (float) peak;
            }

            float* out = t->data.data() + t->start[(size_t) l] + (size_t) f * (size_t) (n + guard);
            for (int i = 0; i < n + guard; ++i) out[i] = gain * (float) x[(size_t) ((i - 1 + n) & (n - 1))].real();
        }

        for (int centre = 0; centre < 2; ++centre)
        {
            constexpr int some = 128;
            float cosines[some], sines[some];
            for (int h = 1; h <= some; ++h)
            {
                const auto c = (double) gain * Complex (s.re[(size_t) h], s.im[(size_t) h]) * std::polar (1.0, 2 * pi * h * (centre == 0 ? 0.25 : 0.5));
                cosines[h - 1] = (float) c.real();
                sines[h - 1] = (float) -c.imag();
            }
            float* const to = powers.data() + (size_t) (f * 2 + centre) * BendPower::terms * 2;
            BendPower::measure (cosines, sines, some, to, to + BendPower::terms);
        }
    }

    // Cada ciclo, junto al siguiente: Position casi siempre está entre dos
    t->bends.resize (powers.size() * 2);
    for (int f = 0; f < t->frames; ++f)
        for (int centre = 0; centre < 2; ++centre)
            for (int next = 0; next < 2; ++next)
            {
                const float* const from = powers.data() + (size_t) (std::min (f + next, t->frames - 1) * 2 + centre) * BendPower::terms * 2;
                float* const to = t->bends.data() + (size_t) (f * 2 + centre) * BendPower::terms * 4 + 2 * next;
                for (int n = 0; n < BendPower::terms; ++n) { to[4 * n] = from[n]; to[4 * n + 1] = from[BendPower::terms + n]; }
            }
    return t;
}

std::unique_ptr<Table> Table::make (std::string id, std::string name, const std::vector<std::vector<float>>& cycles)
{
    std::vector<Spectrum> spectra;
    for (auto& cycle : cycles)
    {
        if (cycle.empty() || (int) spectra.size() >= maxFrames) break;
        std::vector<Complex> x ((size_t) cycleSize);
        for (size_t i = 0; i < x.size(); ++i) x[i] = i < cycle.size() && std::isfinite (cycle[i]) ? cycle[i] : 0.0f;
        transform (x, true);
        Spectrum s { std::vector<double> (1024), std::vector<double> (1024) };
        for (size_t h = 1; h < 1024; ++h) { s.re[h] = x[h].real() * 2 / cycleSize; s.im[h] = x[h].imag() * 2 / cycleSize; }
        spectra.push_back (std::move (s));
    }
    return spectra.empty() ? nullptr : fromSpectra (std::move (id), std::move (name), spectra, false);
}

//==============================================================================
namespace
{
    constexpr int frames = 65;                                      // así 25, 50 y 75 % caen justo en un ciclo
    using Harmonics = std::function<Complex (int h, double x)>;     // el armónico h en la posición x (0–1). −i·a: seno de amplitud a
    using Wave = std::function<double (double phase, double x)>;    // la onda, con la fase de 0 a 1
    constexpr Complex sine (0, -1);

    /** Vocales: frecuencias y niveles de cuatro formantes, como múltiplos de una fundamental de 65 Hz (Do grave). */
    struct Vowel { double hz[4], level[4], width[4]; };
    constexpr Vowel vowels[] = { { { 730, 1090, 2440, 3400 }, { 1, 0.62, 0.20, 0.12 }, { 90, 110, 160, 220 } },          // A
                                 { { 530, 1840, 2480, 3500 }, { 1, 0.44, 0.28, 0.12 }, { 70, 120, 160, 220 } },          // E
                                 { { 280, 2250, 2890, 3600 }, { 1, 0.30, 0.24, 0.14 }, { 55, 130, 170, 220 } },          // I
                                 { { 500, 880, 2410, 3300 },  { 1, 0.55, 0.08, 0.05 }, { 70, 90, 160, 220 } },           // O
                                 { { 310, 760, 2240, 3200 },  { 1, 0.32, 0.05, 0.03 }, { 55, 80, 160, 220 } } };         // U
    double formant (double hz, double centre, double width)     { const double d = (hz - centre) / width; return 1.0 / (1.0 + d * d); }

    struct Recipe { const char* id; const char* name; Harmonics harmonics; Wave wave; };

    const std::vector<Recipe>& recipes()
    {
        static const std::vector<Recipe> list = []
        {
            std::vector<Recipe> r;
            const auto spectral = [&r] (const char* id, const char* name, Harmonics h) { r.push_back ({ id, name, std::move (h), {} }); };
            const auto drawn = [&r] (const char* id, const char* name, Wave w)         { r.push_back ({ id, name, {}, std::move (w) }); };

            // Seno → triángulo → sierra → cuadrada → pulso fino
            spectral ("basic", "Basic Shapes", [] (int h, double x) -> Complex
            {
                const auto shape = [h] (int k) -> Complex
                {
                    const bool odd = h % 2 == 1;
                    if (k == 0) return h == 1 ? sine : Complex();
                    if (k == 1) return odd ? sine * (0.81 * ((h / 2) % 2 == 0 ? 1.0 : -1.0) / ((double) h * h)) : Complex();
                    if (k == 2) return sine * (0.64 / h);
                    if (k == 3) return odd ? sine * (1.0 / h) : Complex();
                    return Complex (std::sin (tau * h * 0.1), std::cos (tau * h * 0.1) - 1) * (0.5 / h);       // pulso del 10 %
                };
                const double at = x * 4;
                const int k = std::min (3, (int) at);
                return shape (k) * (1 - (at - k)) + shape (k + 1) * (at - k);
            });
            drawn ("pwm", "Pulse Width", [] (double p, double x) { const double w = mix (0.5, 0.03, x); return p < w ? 1.0 : -1.0; });
            drawn ("sync", "Hard Sync", [] (double p, double x) { const double q = p * mix (1, 6.5, x); return (1 - 2 * (q - std::floor (q))) * (1 - smooth ((p - 0.97) / 0.03)); });
            drawn ("fold", "Sine Fold", [] (double p, double x) { return std::sin ((1 + 9 * x * x) * std::sin (tau * p) + 0.35 * x); });
            drawn ("bend", "Phase Bend", [] (double p, double x)
            {
                // Un seno que resuena dentro de una ventana: como un filtro, sin filtro
                const double r = mix (1, 14, x * x), w = 1 - p;
                return std::sin (tau * p * r) * w * smooth (p * 40) + 0.5 * std::sin (tau * p) * (1 - x * 0.5);
            });
            spectral ("vowels", "Vowels", [] (int h, double x) -> Complex
            {
                const double at = x * 4, hz = 65.4 * h;
                const int k = std::min (3, (int) at);
                double a = 0;
                for (int f = 0; f < 4; ++f)
                    a += mix (vowels[k].level[f], vowels[k + 1].level[f], at - k)
                           * formant (hz, mix (vowels[k].hz[f], vowels[k + 1].hz[f], at - k), mix (vowels[k].width[f], vowels[k + 1].width[f], at - k));
                return sine * (a * std::pow (h, -0.35) + (h == 1 ? 0.7 : 0.02 / h));
            });
            spectral ("throat", "Throat", [] (int h, double x) -> Complex
            {
                // Dos resonancias que se cruzan sobre un pulso áspero: la base de un bajo que habla
                const double a = 2.2 * std::pow (12.0, x), b = 26 * std::pow (0.16, x), n = std::log2 ((double) h);
                const double v = 1.5 * bump (n, std::log2 (a), 0.22) + 1.1 * bump (n, std::log2 (b), 0.16) + 0.5 / h;
                return sine * (v * (h % 2 == 1 ? 1.0 : 0.72) * std::pow (h, -0.45) + (h == 1 ? 0.6 : 0.0)) * std::polar (1.0, 0.7 * std::sin (h * 0.9));
            });
            spectral ("reese", "Reese", [] (int h, double x) -> Complex
            {
                // Tres sierras que se van separando de fase: el barrido de un Reese, quieto en cada posición
                const double d = 0.5 * x;
                const Complex sum = 1.0 + std::polar (0.85, tau * h * d * 0.31) + std::polar (0.85, -tau * h * d * 0.47);
                return sine * (0.36 / h) * (h == 1 ? Complex (2.4) : sum);
            });
            drawn ("neuro", "Neuro Fold", [] (double p, double x)
            {
                const double m = std::sin (tau * p + 2.6 * x * std::sin (tau * 2 * p + 0.8));
                return std::sin ((1.5 + 5.5 * x) * m + 0.9 * std::sin (tau * 3 * p + 4 * x)) * 0.8 + 0.45 * std::sin (tau * p);
            });
            drawn ("fmbell", "FM Bell", [] (double p, double x) { return std::sin (tau * p + 6 * x * std::sin (tau * 7 * p)) + 0.35 * std::sin (tau * 2 * p + 3 * x * std::sin (tau * 11 * p)); });
            drawn ("fmgrowl", "FM Growl", [] (double p, double x)
            {
                double m = 0;
                for (int i = 0; i < 4; ++i) m = std::sin (tau * p + (0.4 + 1.2 * x) * m);
                return std::sin (tau * p + (0.5 + 5 * x) * m + 0.6 * x * std::sin (tau * 3 * p));
            });
            spectral ("peak", "Harmonic Peak", [] (int h, double x) -> Complex
            {
                const double centre = std::pow (2.0, 5.3 * x), n = std::log2 ((double) h) - std::log2 (centre);
                return sine * (bump (n, 0, 0.12) * 1.2 / std::sqrt (centre) + 0.22 / std::pow (h, 1.3) + (h == 1 ? 0.35 : 0));
            });
            spectral ("organ", "Drawbars", [] (int h, double x) -> Complex
            {
                constexpr int bar[] = { 1, 2, 3, 4, 6, 8, 10, 12, 16 };
                for (int i = 0; i < 9; ++i)
                    if (bar[i] == h) return sine * (mix (1.0 / (1 + i * 1.4), 0.35 + 0.65 * std::abs (std::sin (i * 1.9 + 0.7)), x) * clamp01 (1.5 + 8 * x - i));
                return {};
            });
            drawn ("digital", "Digital Steps", [] (double p, double x)
            {
                const double steps = std::pow (2.0, mix (6, 1.2, x)), slots = std::floor (mix (64, 6, x));
                return std::round (std::sin (tau * (std::floor (p * slots) + 0.5) / slots) * steps) / steps;
            });
            spectral ("glass", "Glass", [] (int h, double x) -> Complex
            {
                Rng rng { (uint32_t) (h * 7919 + 17) };
                rng.uni(); rng.uni();
                const double angle = tau * rng.uni(), often = rng.uni(), at = rng.uni();
                const double shine = often > 0.62 ? bump (x, at, 0.22) * std::pow (h, -0.55) : 0.0;
                return std::polar (h == 1 ? 0.8 : shine * clamp01 ((90.0 - h) / 40.0) * 1.3, h == 1 ? -pi / 2 : angle);
            });
            spectral ("metal", "Metal", [] (int h, double x) -> Complex
            {
                // Los modos de una barra que se tensa, cada uno repartido entre los dos armónicos vecinos
                constexpr double ratio[] = { 1, 2.76, 5.40, 8.93, 13.34, 18.64, 24.81, 31.87, 39.81 };
                double a = 0;
                for (int i = 0; i < 9; ++i) a += std::max (0.0, 1 - std::abs (h - ratio[i] * mix (1, 1.45, x * i / 8.0))) * std::pow (i + 1.0, -mix (1.3, 0.35, x));
                return sine * a * std::polar (1.0, 0.5 * h);
            });
            spectral ("breath", "Breath", [] (int h, double x) -> Complex
            {
                Rng rng { (uint32_t) (h * 104729 + 5) };
                rng.uni(); rng.uni();
                const double a = 0.4 + 0.6 * rng.uni(), angle = tau * (rng.uni() + x * (rng.uni() - 0.5) * 0.6);
                return std::polar (a * (bump (std::log2 ((double) h), mix (2.2, 6.2, x), 0.8) * std::pow (h, -0.4) + (h == 1 ? 0.8 : 0.0)), h == 1 ? -pi / 2 : angle);
            });
            spectral ("comb", "Comb Sweep", [] (int h, double x) -> Complex
            {
                const double notch = 0.5 + 0.5 * std::cos (tau * (std::log2 ((double) h) * 1.6 - 2 * x));
                return sine * ((h == 1 ? 0.7 : 0.7 * (0.06 + 0.94 * notch * notch)) / h);
            });
            spectral ("tilt", "Spectral Tilt", [] (int h, double x) -> Complex
            {
                return sine * std::pow (h, -mix (3.2, 0.8, x)) * clamp01 ((900.0 - h) / 300.0);
            });
            return r;
        }();
        return list;
    }

    /** Cada tabla con su cerrojo: mientras se calcula una, las demás se pueden usar. */
    struct Slot { std::mutex lock; std::atomic<bool> ready { false }; std::shared_ptr<const Table> table; };
    std::vector<Slot>& slots()
    {
        static std::vector<Slot> list (recipes().size());
        return list;
    }
}

int Factory::count()                        { return (int) recipes().size(); }
const char* Factory::id (int i)             { return recipes()[(size_t) i].id; }
const char* Factory::name (int i)           { return recipes()[(size_t) i].name; }
int Factory::indexOf (const std::string& id)
{
    for (int i = 0; i < count(); ++i) if (id == Factory::id (i)) return i;
    return -1;
}

bool Factory::isReady (int i)
{
    return i >= 0 && i < count() && slots()[(size_t) i].ready.load (std::memory_order_acquire);
}

std::shared_ptr<const Table> Factory::get (int i)
{
    if (i < 0 || i >= count()) return nullptr;
    auto& slot = slots()[(size_t) i];
    const std::lock_guard<std::mutex> guard (slot.lock);
    if (slot.table != nullptr) return slot.table;

    const auto& r = recipes()[(size_t) i];
    std::vector<Table::Spectrum> spectra;
    for (int f = 0; f < frames; ++f)
    {
        const double x = (double) f / (frames - 1);
        Table::Spectrum s { std::vector<double> (1024), std::vector<double> (1024) };
        if (r.harmonics)
        {
            for (int h = 1; h < 1024; ++h) { const auto c = r.harmonics (h, x); s.re[(size_t) h] = c.real(); s.im[(size_t) h] = c.imag(); }
        }
        else
        {
            // Dibujada con ocho puntos por muestra: lo que pasa del armónico 1023 no se dobla hacia abajo
            constexpr size_t n = largest;
            std::vector<Complex> w (n);
            for (size_t k = 0; k < n; ++k) w[k] = r.wave ((double) k / (double) n, x);
            transform (w, true);
            for (size_t h = 1; h < 1024; ++h) { s.re[h] = w[h].real() * 2 / n; s.im[h] = w[h].imag() * 2 / n; }
        }
        spectra.push_back (std::move (s));
    }
    slot.table = Table::fromSpectra (r.id, r.name, spectra, true);
    slot.ready.store (true, std::memory_order_release);
    return slot.table;
}
}
