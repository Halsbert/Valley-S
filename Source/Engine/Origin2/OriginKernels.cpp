#include "OriginModels.h"

#include <algorithm>

/*
    Lo que suena de cada modelo de filtro, menos los catorce primeros (OriginFilter.cpp). Todo va al doble de la frecuencia de los osciladores y con dos voces a la vez.

    Los que saturan por dentro resuelven el circuito sin retardo en la vuelta: cada etapa suma la media exacta de su curva x / √(1 + ⅔x²) entre las dos muestras,
    (x₁+x₀) / (√(1+⅔x₁²) + √(1+⅔x₀²)), y con lo que saturaban al empezar queda un sistema lineal, que se resuelve de una vez. Es lo mismo que hace el ladder.
    Ninguno añade retraso: lo que sale en i es lo que entró en i.
*/
namespace valley::origin2
{
namespace
{
    constexpr float knee = 2.0f / 3.0f;

    /** Un mando de las dos voces: da lo mismo cómo se corten los bloques, porque sale de por dónde va cada una en su tramo. */
    struct Track { f4 start, step; f4 at (f4 k) const { return start + step * k; } };
    Track track (const ModelCall& c, int i)
    {
        const auto &a = c.p->r[i], &b = c.q->r[i];
        return { f4 (a.start, a.start, b.start, b.start), f4 (a.step, a.step, b.step, b.step) };
    }
    bool moves (const ModelCall& c, int i)      { return ! (c.p->r[i].isZero() && c.q->r[i].isZero()); }
    f4 root (f4 x)                              { return sqrt (f4 (1.0f) + f4 (knee) * x * x); }

    /** Las líneas de las dos voces, partidas en anillos iguales. at es donde se escribe ahora: lo de hace d muestras está en at − d. */
    class Tape
    {
    public:
        Tape (const ModelCall& c, int size_) : lines { c.lines[0], c.lines[1] }, size (size_), easing (c.easing)
        {
            ready = lines[0] != nullptr && lines[1] != nullptr && lines[0]->data != nullptr && lines[1]->data != nullptr;
            for (auto* l : lines) if (l != nullptr) l->take (c.model);
        }
        bool isReady() const                    { return ready; }
        /** Cuánto entra de lo que llega: todo, menos si se acaba de encender. */
        f4 opening() const
        {
            if (lines[0]->eased >= CombLine::always && lines[1]->eased >= CombLine::always) return f4 (1.0f);
            const auto ease = [this] (const CombLine& l) { const float x = l.eased >= CombLine::always ? 1.0f : std::min (1.0f, easing * (float) l.eased); return x * x * (3.0f - 2.0f * x); };
            const float a = ease (*lines[0]), b = ease (*lines[1]);
            return { a, a, b, b };
        }
        /** Entre muestras: la cúbica que pasa por las cuatro de alrededor. back: cuánto hace, en cada voz. */
        f4 read (int ring, float backA, float backB) const
        {
            const float* points[2][4];
            const float part[2] = { find (0, ring, backA, points[0]), find (1, ring, backB, points[1]) };
            const f4 a = load2 (points[0][0], points[1][0]), b = load2 (points[0][1], points[1][1]), c = load2 (points[0][2], points[1][2]), d = load2 (points[0][3], points[1][3]);
            const f4 t (part[0], part[0], part[1], part[1]), half (0.5f);
            return b + half * t * ((c - a) + t * ((f4 (2.0f) * a - f4 (5.0f) * b + f4 (4.0f) * c - d) + t * (f4 (3.0f) * (b - c) + d - a)));
        }
        /** En línea recta, cada lado con su distancia: para las salas. */
        f4 readApart (int ring, float leftA, float rightA, float leftB, float rightB) const
        {
            const float back[4] = { leftA, rightA, leftB, rightB };
            float out[4];
            for (int i = 0; i < 4; ++i)
            {
                const auto& l = *lines[i / 2];
                const float d = std::clamp (back[i], 1.0f, (float) (size - 2));
                const int whole = (int) d;
                if (whole >= l.filled) { out[i] = 0; continue; }
                int one = l.at - whole;
                if (one < 0) one += size;
                const int two = one > 0 ? one - 1 : size - 1;
                const float* const data = l.data + 2 * (size_t) (ring * size) + (i & 1);
                const float x = data[2 * one], y = data[2 * two];
                out[i] = x + (d - (float) whole) * (y - x);
            }
            return f4::load (out);
        }
        void write (int ring, f4 x)
        {
            const size_t from = 2 * (size_t) (ring * size);
            store2 (x, lines[0]->data + from + 2 * (size_t) lines[0]->at, lines[1]->data + from + 2 * (size_t) lines[1]->at);
        }
        void next()
        {
            for (auto* l : lines)
            {
                if (++l->at >= size) l->at = 0;
                if (l->filled < size) ++l->filled;
                if (l->eased < CombLine::always) l->eased = std::min (l->eased + 1, CombLine::always - 1);
            }
        }

    private:
        float find (int voice, int ring, float back, const float* (&points)[4]) const
        {
            static constexpr float nothing[2] {};
            const auto& l = *lines[voice];
            back = std::clamp (back, 3.0f, (float) (size - 4));
            const int whole = (int) back;
            const float* const data = l.data + 2 * (size_t) (ring * size);
            for (int t = 0; t < 4; ++t)
            {
                const int away = whole - 1 + t;         // de más nueva a más vieja
                int from = l.at - away;
                if (from < 0) from += size;
                points[t] = away <= l.filled ? data + 2 * from : nothing;
            }
            return back - (float) whole;
        }
        CombLine* lines[2];
        const int size;
        const float easing;
        bool ready;
    };

    //==============================================================================
    /** Secciones de dos polos (TPT), en cadena o en paralelo. Con Fat, cada una frena su resonancia cuanto más grande es: a poco nivel, la misma de siempre. */
    template <int N, bool Fat> void sections (const ModelCall& c, unsigned fresh, unsigned fat)
    {
        const f4 one (1.0f), two (2.0f), step (0.5f), bend (knee), most (2.5f);
        const Track dry = track (c, 0), fatness = track (c, 1);
        Track g[N], damping[N], m0[N], m1[N], m2[N];
        f4 s1[N], s2[N], k = c.k;
        for (int j = 0; j < N; ++j)
        {
            const int at = 2 + 5 * j;
            g[j] = track (c, at); damping[j] = track (c, at + 1); m0[j] = track (c, at + 2); m1[j] = track (c, at + 3); m2[j] = track (c, at + 4);
            s1[j] = c.memory[2 * j]; s2[j] = c.memory[2 * j + 1];
        }
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i];
            f4 sum = dry.at (k) * x, v = x;
            for (int j = 0; j < N; ++j)
            {
                if (((fresh >> j) & 1u) != 0) { sum += v; v = x; }
                const f4 cut = g[j].at (k), m = m0[j].at (k);
                f4 d = damping[j].at (k), w = m1[j].at (k);
                if constexpr (Fat)
                    if (((fat >> j) & 1u) != 0)
                    {
                        const f4 more = fatness.at (k) * most * (one - one / sqrt (one + bend * s1[j] * s1[j]));
                        d += more;
                        w -= m * more;
                    }
                const f4 a1 = one / (one + cut * (cut + d)), rest = v - s2[j], band = a1 * (s1[j] + cut * rest), low = s2[j] + cut * band;
                s1[j] = two * band - s1[j];
                s2[j] = two * low - s2[j];
                v = m * v + w * band + m2[j].at (k) * low;
            }
            c.out[i] = sum + v;
        }
        for (int j = 0; j < N; ++j) { c.memory[2 * j] = s1[j]; c.memory[2 * j + 1] = s2[j]; }
    }

    void sections (const ModelCall& c)
    {
        const auto [count, fresh, fat] = sectionShape (c.model);
        const bool pushed = moves (c, 1);
        switch (count)
        {
            case 1:  pushed ? sections<1, true> (c, fresh, fat) : sections<1, false> (c, fresh, fat); break;
            case 2:  pushed ? sections<2, true> (c, fresh, fat) : sections<2, false> (c, fresh, fat); break;
            case 3:  pushed ? sections<3, true> (c, fresh, fat) : sections<3, false> (c, fresh, fat); break;
            default: pushed ? sections<4, true> (c, fresh, fat) : sections<4, false> (c, fresh, fat); break;
        }
    }

    //==============================================================================
    /** Cuatro etapas de OTA: satura lo que hay entre una y la siguiente, no lo que lleva cada una. Los graves pasan limpios y lo que se dobla es lo rápido. */
    void ota (const ModelCall& c)
    {
        static constexpr float taps[4][5] = { { 0, 0, 1, 0, 0 }, { 0, 0, 0, 0, 1 }, { 0, 2, -2, 0, 0 }, { 1, -4, 6, -4, 1 } };
        const float* const t = taps[c.model - otaLow12];
        const f4 one (1.0f), half (0.5f), step (0.5f), four (4.0f), five (5.0f), bend (knee), heat (knee * 1.2f), t0 (t[0]), t1 (t[1]), t2 (t[2]), t3 (t[3]), t4 (t[4]);
        const Track cut = track (c, 0), loop = track (c, 1), fatness = track (c, 2);
        const auto size = [&] (f4 d) { return sqrt (one + heat * d * d); };
        f4* const m = c.memory;
        f4 y1 = m[0], y2 = m[1], y3 = m[2], y4 = m[3], d1 = m[4], d2 = m[5], d3 = m[6], d4 = m[7], r1 = size (d1), r2 = size (d2), r3 = size (d3), r4 = size (d4), k = c.k;
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 g = cut.at (k), G = g + g, whole = loop.at (k), f = fatness.at (k);
            const f4 back = whole / sqrt (one + bend * (four + five * f) * y4 * y4), u = c.in[i] * (one + half * (one + f) * whole);
            const f4 R1 = size (u - back * y4 - y1) + r1, R2 = r2 + r2, R3 = r3 + r3, R4 = r4 + r4;
            const f4 q1 = one / (R1 + G), q2 = one / (R2 + G), q3 = one / (R3 + G), q4 = one / (R4 + G);
            const f4 b1 = G * q1, b2 = G * q2, b3 = G * q3, b4 = G * q4;
            const f4 a1 = q1 * (R1 * y1 + G * d1), a2 = q2 * (R2 * y2 + G * d2), a3 = q3 * (R3 * y3 + G * d3), a4 = q4 * (R4 * y4 + G * d4);
            const f4 rest = a4 + b4 * (a3 + b3 * (a2 + b2 * a1)), y0 = (u - back * rest) / (one + back * b4 * b3 * b2 * b1);
            y1 = a1 + b1 * y0; y2 = a2 + b2 * y1; y3 = a3 + b3 * y2; y4 = a4 + b4 * y3;
            d1 = y0 - y1; d2 = y1 - y2; d3 = y2 - y3; d4 = y3 - y4;
            r1 = size (d1); r2 = size (d2); r3 = size (d3); r4 = size (d4);
            c.out[i] = t0 * y0 + t1 * y1 + t2 * y2 + t3 * y3 + t4 * y4;
        }
        m[0] = y1; m[1] = y2; m[2] = y3; m[3] = y4; m[4] = d1; m[5] = d2; m[6] = d3; m[7] = d4;
    }

    /** Ladder de diodos. La corriente que entra la da un par que satura; entre etapa y etapa hay un diodo, que deja volver lo que ya ha pasado: por eso su codo es tan
        suave y su resonancia, tan fina. El último da a la alimentación por otro. */
    void diode (const ModelCall& c)
    {
        const bool acid = c.model == acidLow18;
        const f4 one (1.0f), two (2.0f), half (0.5f), step (0.5f), wide (1.41421356f), heat (knee * 4.0f), first (acid ? 2.0f : 1.0f);
        const Track cut = track (c, 0), loop = track (c, 1), level = track (c, 2), bass = track (c, 3), under = track (c, 4);
        f4* const m = c.memory;
        f4 v1 = m[0], v2 = m[1], v3 = m[2], v4 = m[3], y0 = m[4], d2 = m[5], d3 = m[6], d4 = m[7], band = m[8], low = m[9], k = c.k;
        const auto eases = [&] (f4 d) { return one / sqrt (one + heat * d * d); };
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i], g = cut.at (k), back = loop.at (k);
            // De abajo arriba: lo que pasa por cada unión, según lo que hay en la anterior
            const f4 c2 = g * eases (d2), c3 = g * eases (d3), c4 = g * eases (d4), c5 = g * eases (v4);
            const f4 p4 = one / (one + c4 + c5), b4 = c4 * p4, a4 = p4 * (v4 + c4 * d4 - c5 * v4);
            const f4 p3 = one / (one + c3 + c4 * (one - b4)), b3 = c3 * p3, a3 = p3 * (v3 + c3 * d3 + c4 * (a4 - d4));
            const f4 p2 = one / (one + c2 + c3 * (one - b3)), b2 = c2 * p2, a2 = p2 * (v2 + c2 * d2 + c3 * (a3 - d3));
            const f4 p1 = one / (one + first * c2 * (one - b2)), b1 = first * two * g * p1, a1 = p1 * (v1 + first * c2 * (a2 - d2));
            const f4 rest = a4 + b4 * (a3 + b3 * (a2 + b2 * a1)), gain = b4 * b3 * b2 * b1;
            const f4 z = (x - back * rest + y0) / (root (x - back * v4) + root (y0) + back * gain);
            v1 = a1 + b1 * z; v2 = a2 + b2 * v1; v3 = a3 + b3 * v2; v4 = a4 + b4 * v3;
            y0 = x - back * v4;
            d2 = v1 - v2; d3 = v2 - v3; d4 = v3 - v4;
            // Los graves que se lleva la resonancia, por fuera
            const f4 h = under.at (k), q = one / (one + h * (h + wide)), b = q * (band + h * (x - low)), l = low + h * b;
            band = two * b - band;
            low = two * l - low;
            c.out[i] = level.at (k) * (acid ? half * v3 : v4) + bass.at (k) * l;
        }
        m[0] = v1; m[1] = v2; m[2] = v3; m[3] = v4; m[4] = y0; m[5] = d2; m[6] = d3; m[7] = d4; m[8] = band; m[9] = low;
    }

    /** Variables de estado con los integradores saturados: los de un OTA, suaves e iguales a los dos lados; los de un CMOS, pronto y más por uno que por otro.
        Con esa inclinación, la curva ya no es recta ni a poco nivel: la media se toma con su pendiente, y no solo con lo que saturaba al empezar. */
    void state (const ModelCall& c)
    {
        const bool dirty = c.model == cmosMorph;
        const float hot = dirty ? 2.4f : 1.2f, lean = dirty ? 0.7f : 0.05f, calm = std::sqrt (1.0f + knee * lean * lean);
        const f4 one (1.0f), two (2.0f), half (0.5f), step (0.5f), four (4.0f), bend (knee), heat (hot), bias (lean), still (lean / calm), scale (calm * calm * calm / hot), hold (dirty ? 0.7f : 0.25f), most (2.5f);
        const Track cut = track (c, 0), damping = track (c, 1), high = track (c, 2), middle = track (c, 3), bottom = track (c, 4), fatness = track (c, 5);
        f4 *const m = c.memory, h = m[0], b = m[1], l = m[2], k = c.k;
        f4 uh = heat * h + bias, rh = root (uh);
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i], g = cut.at (k), G = two * g * scale;
            const f4 d = damping.at (k) + (hold + most * fatness.at (k)) * (one - one / sqrt (one + bend * four * b * b));
            // b' = S(h) y l' = S(b), con S(u) = (u + bias) / √… sin lo que da en reposo. h se adivina, y lo que falle va en recta
            const f4 guess = x - d * b - l, ug = heat * guess + bias, rg = root (ug), q = one / (rg + rh), mean = (ug + uh) * q, slope = heat * q * (one - bend * mean * ug / rg);
            const f4 ub = heat * b + bias, pb = one / root (ub), slopeB = half * heat * pb * pb * pb;
            const f4 ch = G * slope, eh = G * (mean - still - slope * guess), cb = G * slopeB, eb = G * (ub * pb - still) - cb * b;
            const f4 rest = x - l - eb;
            b = (b + ch * rest + eh) / (one + ch * (d + cb));
            l = l + cb * b + eb;
            h = rest - (d + cb) * b;
            uh = heat * h + bias;
            rh = root (uh);
            c.out[i] = high.at (k) * h + middle.at (k) * b + bottom.at (k) * l;
        }
        m[0] = h; m[1] = b; m[2] = l;
    }

    /** Sallen-Key. El amplificador de la vuelta recorta: con una nota grave y fuerte, la resonancia se rompe en cada cresta. */
    void sallen (const ModelCall& c)
    {
        const f4 one (1.0f), two (2.0f), step (0.5f), bend (knee);
        const Track cut = track (c, 0), loop = track (c, 1), bite = track (c, 2);
        f4 *const m = c.memory, a = m[0], b = m[1], y = m[2], last = m[3], k = c.k;
        if (c.model == sallenLow)
            for (int i = 0; i < c.n; ++i, k = k + step)
            {
                // a: lo que guarda el condensador de la vuelta; b: el de la salida
                const f4 x = c.in[i], g = cut.at (k), back = loop.at (k) / sqrt (one + bend * bite.at (k) * b * b);
                const f4 q = one / (one + two * g), e = g * (one - two * back), h = g * (one - back);
                const f4 rest = a * (one - two * g) + g * (x + last) + e * b;
                b = (b * (one - h) + g * a + g * q * rest) / (one + h - g * q * e);
                a = q * (rest + e * b);
                last = x;
                c.out[i] = b;
            }
        else
            for (int i = 0; i < c.n; ++i, k = k + step)
            {
                const f4 x = c.in[i], g = cut.at (k), heat = bend * bite.at (k), next = x - a - b;
                const f4 back = two * loop.at (k) / (sqrt (one + heat * next * next) + sqrt (one + heat * y * y));
                const f4 q = one / (one + g), h = g * (one - back), rest = q * (a * (one - g) + g * (x + last) + h * y);
                const f4 now = (x - b - g * y - rest) / (one + g + q * h);
                a = rest + q * h * now;
                b = b + g * (y + now);
                y = now;
                last = x;
                c.out[i] = now;
            }
        m[0] = a; m[1] = b; m[2] = y; m[3] = last;
    }

    /** Un Sallen-Key que grita: la vuelta satura mucho y pasa antes por un paso bajo, que es lo que mueve Scream. */
    void scream (const ModelCall& c)
    {
        const bool band = c.model == screamBand;
        const f4 one (1.0f), two (2.0f), half (0.5f), step (0.5f), four (4.0f), heat (knee * 9.0f);
        const Track cut = track (c, 0), loop = track (c, 1), tone = track (c, 2);
        f4 *const m = c.memory, a = m[0], b = m[1], f = m[2], last = m[3], k = c.k;
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i], g = cut.at (k), t = tone.at (k), r = one / (one + t), back = loop.at (k) / sqrt (one + heat * f * f);
            // La media de la vuelta en este paso es w0 + w1·b, con b al final
            const f4 w1 = half * back * t * r, w0 = back * r * f + w1 * b;
            const f4 q = one / (one + two * g), e = g * (one - four * w1);
            const f4 rest = a * (one - two * g) + g * (x + last + b) - four * g * w0;
            const f4 now = (b * (one - g) + g * a + two * g * w0 + g * q * rest) / (one + g - two * g * w1 - g * q * e);
            a = q * (rest + e * now);
            f = r * (f * (one - t) + t * (now + b));
            c.out[i] = band ? (now - b) / (two * g) : now;
            b = now;
            last = x;
        }
        m[0] = a; m[1] = b; m[2] = f; m[3] = last;
    }

    //==============================================================================
    void silence (const ModelCall& c)           { std::fill (c.out, c.out + c.n, f4 (0.0f)); }

    /** Una, dos o cuatro cuerdas: líneas de retardo que se oyen a sí mismas, cada una con su paso bajo y su paso alto de un polo en la vuelta. */
    template <int N> void strings (const ModelCall& c)
    {
        Tape tape (c, c.lineLength);
        if (! tape.isReady()) { silence (c); return; }
        const f4 step (0.5f);
        const Track loop = track (c, 0), tone = track (c, 1), cut = track (c, 2), level = track (c, 3);
        Track length[N];
        f4 low[N], slow[N], k = c.k;
        for (int j = 0; j < N; ++j) { length[j] = track (c, 4 + j); low[j] = c.memory[2 * j]; slow[j] = c.memory[2 * j + 1]; }
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i] * tape.opening(), f = loop.at (k), t = tone.at (k), h = cut.at (k);
            f4 sum (0.0f);
            for (int j = 0; j < N; ++j)
            {
                float back[4];
                length[j].at (k).store (back);
                low[j] += t * (tape.read (j, back[0], back[2]) - low[j]);
                slow[j] += h * (low[j] - slow[j]);
                const f4 y = x + f * (low[j] - slow[j]);
                tape.write (j, y);
                sum += y;
            }
            tape.next();
            c.out[i] = level.at (k) * sum;
        }
        for (int j = 0; j < N; ++j) { c.memory[2 * j] = low[j]; c.memory[2 * j + 1] = slow[j]; }
    }

    /** Un filtro cuya resonancia es un comb: lo que sale vuelve a entrar un poco después, saturado. Lo que resuena son los armónicos del comb que deja pasar el filtro. */
    void dirty (const ModelCall& c)
    {
        Tape tape (c, c.lineLength);
        if (! tape.isReady()) { silence (c); return; }
        const bool band = c.model == dirtyBandPlus || c.model == dirtyBandMinus;
        const f4 one (1.0f), two (2.0f), step (0.5f), heat (knee * 2.25f);
        const Track cut = track (c, 0), damping = track (c, 1), length = track (c, 2), loop = track (c, 3), level = track (c, 4);
        f4 *const m = c.memory, s1 = m[0], s2 = m[1], old = m[2], size = sqrt (one + heat * old * old), k = c.k;
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            float back[4];
            length.at (k).store (back);
            const f4 late = tape.read (0, back[0], back[2]), now = sqrt (one + heat * late * late);
            const f4 x = c.in[i] * tape.opening() + loop.at (k) * (late + old) / (now + size);
            old = late;
            size = now;
            const f4 g = cut.at (k), d = damping.at (k), b = (s1 + g * (x - s2)) / (one + g * (g + d)), l = s2 + g * b;
            s1 = two * b - s1;
            s2 = two * l - s2;
            const f4 y = band ? d * b : l;
            tape.write (0, y);
            tape.next();
            c.out[i] = level.at (k) * y;
        }
        m[0] = s1; m[1] = s2; m[2] = old;
    }

    void flanger (const ModelCall& c)
    {
        Tape tape (c, c.lineLength);
        if (! tape.isReady()) { silence (c); return; }
        const bool minus = c.model == flangeLowMinus || c.model == flangeHighMinus || c.model == flangeBandMinus;
        const f4 step (0.5f), side (minus ? -1.0f : 1.0f);
        const Track loop = track (c, 0), tone = track (c, 1), cut = track (c, 2), level = track (c, 3), length = track (c, 4);
        f4 low = c.memory[0], slow = c.memory[1], k = c.k;
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            float back[4];
            length.at (k).store (back);
            const f4 late = tape.read (0, back[0], back[2]);
            low += tone.at (k) * (late - low);
            slow += cut.at (k) * (low - slow);
            tape.write (0, c.in[i] * tape.opening() + loop.at (k) * (low - slow));
            tape.next();
            c.out[i] = level.at (k) * (c.in[i] + side * late);
        }
        c.memory[0] = low; c.memory[1] = slow;
    }

    /** Hasta doce pasatodos iguales. La vuelta va sin retardo: la cadena es una recta de lo que le entra, y se despeja. */
    void phaser (const ModelCall& c)
    {
        constexpr int most = 12;
        const bool minus = c.model == phaseLowMinus || c.model == phaseHighMinus || c.model == phaseBandMinus, free = c.model == phaseStages;
        const int stages = free ? most : 8;
        const f4 zero (0.0f), one (1.0f), two (2.0f), half (0.5f), step (0.5f), side (minus ? -1.0f : 1.0f);
        const Track pole = track (c, 0), loop = track (c, 1), top = track (c, 2), bottom = track (c, 3), level = track (c, 4), taps = track (c, 5);
        f4 s[most], upper = c.memory[most], lower = c.memory[most + 1], k = c.k;
        std::copy_n (c.memory, most, s);
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i], G = pole.at (k), turn = two * G - one, hold = two * (one - G), count = free ? half * taps.at (k) : f4 (4.0f);
            // Lo que ya hay dentro de la cadena (rest) y lo que pasa de lo que entra (gain), en el punto donde se escucha
            f4 rest = zero, gain = one, heardRest = zero, heardGain = zero;
            for (int j = 0; j < stages; ++j)
            {
                rest = turn * rest + hold * s[j];
                gain = turn * gain;
                if ((j & 1) != 0)
                {
                    // Entre dos parejas de etapas, un poco de cada una
                    const f4 away = f4 ((float) (j + 1) * 0.5f) - count, weight = max (zero, one - abs (away));
                    heardRest += weight * rest;
                    heardGain += weight * gain;
                }
            }
            const f4 t = top.at (k), b = bottom.at (k), pass = one - b, c1 = t * pass, c0 = pass * ((one - t) * upper - lower), f = loop.at (k);
            const f4 u = (x + f * (c1 * heardRest + c0)) / (one - f * c1 * heardGain), tap = heardRest + heardGain * u;
            const f4 low = upper + t * (tap - upper), slow = lower + b * (low - lower);
            upper = two * low - upper;
            lower = two * slow - lower;
            f4 v = u;
            for (int j = 0; j < stages; ++j)
            {
                const f4 l = s[j] + G * (v - s[j]);
                s[j] = two * l - s[j];
                v = two * l - v;
            }
            c.out[i] = level.at (k) * (x + side * tap);
        }
        std::copy_n (s, most, c.memory);
        c.memory[most] = upper; c.memory[most + 1] = lower;
    }

    /** Una cadena de pasatodos con retardo: no quita nada, lo reparte en el tiempo. Va a la mitad de la frecuencia, como las salas. */
    void smear (const ModelCall& c)
    {
        constexpr int stages = mostSmears;
        Tape tape (c, c.tankLength / stages);
        if (! tape.isReady()) { silence (c); return; }
        const f4 zero (0.0f), half (0.5f), one (1.0f);
        const Track amount = track (c, 0), count = track (c, 1), length = track (c, 2);
        f4 last = c.memory[0], k = c.k;
        for (int i = 0; i < c.n; i += 2, k = k + one)
        {
            float back[4];
            length.at (k).store (back);
            const f4 a = amount.at (k), n = count.at (k);
            f4 x = half * (c.in[i] + c.in[i + 1]) * tape.opening();
            for (int j = 0; j < stages; ++j)
            {
                const f4 late = tape.read (j, back[0] * smearRatios[j], back[2] * smearRatios[j]), w = x - a * late, weight = min (one, max (zero, n - f4 ((float) j)));
                tape.write (j, w);
                x += weight * (a * w + late - x);
            }
            tape.next();
            c.out[i] = half * (last + x);
            c.out[i + 1] = x;
            last = x;
        }
        c.memory[0] = last;
    }

    /** Las salas, a la frecuencia de los osciladores: la mitad que aquí. Cuatro líneas por lado, distintas a izquierda y derecha. */
    void tank (const ModelCall& c)
    {
        constexpr int rings = 6;                // las cuatro y dos más, para difundir lo que entra o cerrar el círculo
        static constexpr float left[rings] = { 1.0f, 0.8123f, 0.6671f, 0.5389f, 0.2311f, 0.1487f }, right[rings] = { 0.9437f, 0.7603f, 0.6229f, 0.5017f, 0.2159f, 0.1601f };
        Tape tape (c, c.tankLength / rings);
        if (! tape.isReady()) { silence (c); return; }
        const f4 zero (0.0f), half (0.5f), one (1.0f), smear (0.6f), turnA (0.8f), turnB (-0.6f, 0.6f, -0.6f, 0.6f);
        const Track size = track (c, 0), hold[4] = { track (c, 1), track (c, 2), track (c, 3), track (c, 4) }, tone = track (c, 5), level = track (c, 6);
        f4 damp[4] = { c.memory[0], c.memory[1], c.memory[2], c.memory[3] }, last = c.memory[4], k = c.k;
        for (int i = 0; i < c.n; i += 2, k = k + one)
        {
            float back[4];
            size.at (k).store (back);
            const auto read = [&] (int j) { return tape.readApart (j, back[0] * left[j], back[0] * right[j], back[2] * left[j], back[2] * right[j]); };
            const auto allpass = [&] (int j, f4 x) { const f4 late = read (j), w = x - smear * late; tape.write (j, w); return late + smear * w; };
            const f4 t = tone.at (k), x = half * (c.in[i] + c.in[i + 1]) * tape.opening();
            f4 y;
            if (c.model == allpassLoop)
            {
                // Un círculo de cuatro pasatodos con una línea que lo cierra
                damp[0] += t * (read (4) - damp[0]);
                f4 v = x + hold[0].at (k) * damp[0];
                for (int j = 0; j < 4; ++j) v = allpass (j, v);
                tape.write (4, v);
                tape.write (5, zero);
                y = v;
            }
            else
            {
                f4 v[4];
                for (int j = 0; j < 4; ++j) { damp[j] += t * (read (j) - damp[j]); v[j] = hold[j].at (k) * damp[j]; }
                if (c.model == chamber)
                {
                    // Cada una por su lado
                    y = zero;
                    for (int j = 0; j < 4; ++j) { const f4 w = x + v[j]; tape.write (j, w); y += w; }
                    y = half * y;
                    tape.write (4, zero);
                    tape.write (5, zero);
                }
                else
                {
                    // Todas con todas, sin ganar ni perder: Hadamard entre las cuatro y un giro entre los dos lados
                    const f4 in = allpass (5, allpass (4, x));
                    const f4 a = v[0] + v[1], b = v[0] - v[1], d = v[2] + v[3], e = v[2] - v[3];
                    const f4 mixed[4] = { half * (a + d), half * (b + e), half * (a - d), half * (b - e) };
                    for (int j = 0; j < 4; ++j) tape.write (j, (j & 1) != 0 ? turnA * mixed[j] + turnB * swapSides (mixed[j]) - in : turnA * mixed[j] - turnB * swapSides (mixed[j]) + in);
                    y = v[0] + v[1] - v[2] + v[3];
                }
            }
            tape.next();
            y = level.at (k) * y;
            c.out[i] = half * (last + y);
            c.out[i + 1] = y;
            last = y;
        }
        for (int j = 0; j < 4; ++j) c.memory[j] = damp[j];
        c.memory[4] = last;
    }

    /** Ocho resonancias en paralelo: los modos de un cuerpo. */
    void modal (const ModelCall& c)
    {
        constexpr int modes = 8;
        const f4 zero (0.0f), one (1.0f), two (2.0f), step (0.5f);
        const Track damping = track (c, 0);
        Track g[modes], level[modes];
        f4 s1[modes], s2[modes], k = c.k;
        for (int j = 0; j < modes; ++j) { g[j] = track (c, 1 + j); level[j] = track (c, 1 + modes + j); s1[j] = c.memory[2 * j]; s2[j] = c.memory[2 * j + 1]; }
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i], d = damping.at (k);
            f4 sum = zero;
            for (int j = 0; j < modes; ++j)
            {
                const f4 cut = g[j].at (k), band = (s1[j] + cut * (x - s2[j])) / (one + cut * (cut + d));
                s1[j] = two * band - s1[j];
                s2[j] += two * cut * band;
                sum += level[j].at (k) * band;
            }
            c.out[i] = sum;
        }
        for (int j = 0; j < modes; ++j) { c.memory[2 * j] = s1[j]; c.memory[2 * j + 1] = s2[j]; }
    }

    //==============================================================================
    /** El seno de una fase en ciclos, de −0,5 a 0,5. */
    f4 sineOf (f4 phase)
    {
        const f4 x = phase + phase, half (0.5f), one (1.0f);
        return sinPi (pick (half, abs (x), signed_ (one, x) - x, x));
    }

    void ring (const ModelCall& c)
    {
        const f4 step (0.5f);
        const Track one = track (c, 0), other = track (c, 1), still = track (c, 2), turning = track (c, 3), loop = track (c, 4);
        const f4 sides (0.0f, 1.0f, 0.0f, 1.0f);
        f4 phase = c.memory[0], last = c.memory[1], k = c.k;
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 left = one.at (k);
            phase += left + sides * (other.at (k) - left);
            phase -= nearest (phase);
            last = (c.in[i] + loop.at (k) * last / root (last)) * (still.at (k) + turning.at (k) * sineOf (phase));
            c.out[i] = last;
        }
        c.memory[0] = phase; c.memory[1] = last;
    }

    /** Mueve todas las frecuencias lo mismo, en hercios: las dos cadenas dan la señal y ella misma un cuarto de vuelta después, y al girarlas queda una sola banda lateral.
        Mezclado con lo de siempre y muy despacio, los huecos suben o bajan sin llegar nunca (Barber Pole). */
    void shifter (const ModelCall& c)
    {
        constexpr int poles = PhaseNetwork::poles;
        const f4 two (2.0f), quarter (0.25f), step (0.5f);
        const Track speed = track (c, 0), side = track (c, 1), loop = track (c, 2), dry = track (c, 3), level = track (c, 4);
        f4 s[2 * poles], phase = c.memory[2 * poles], last = c.memory[2 * poles + 1], k = c.k;
        std::copy_n (c.memory, 2 * poles, s);
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i] + loop.at (k) * last / root (last);
            f4 a = x, b = x;
            for (int j = 0; j < poles; ++j)
            {
                const f4 u = s[j] + c.network->a[j] * (a - s[j]), v = s[poles + j] + c.network->b[j] * (b - s[poles + j]);
                s[j] = two * u - s[j];
                s[poles + j] = two * v - s[poles + j];
                a = two * u - a;
                b = two * v - b;
            }
            phase += speed.at (k);
            phase -= nearest (phase);
            const f4 ahead = phase + quarter;
            last = b * sineOf (ahead - nearest (ahead)) - side.at (k) * a * sineOf (phase);
            c.out[i] = level.at (k) * (last + dry.at (k) * c.in[i]);
        }
        std::copy_n (s, 2 * poles, c.memory);
        c.memory[2 * poles] = phase; c.memory[2 * poles + 1] = last;
    }

    /** Toma una muestra al doble del corte y la guarda hasta la siguiente. El escalón cae entre dos muestras de aquí: cada una lleva la parte que le toca, y no tiembla.
        Lo que se dobla de los agudos es lo que se busca. */
    void hold (const ModelCall& c)
    {
        const bool rest = c.model == holdDifference;
        const f4 one (1.0f), half (0.5f), step (0.5f), tiny (1.0e-9f);
        const Track speed = track (c, 0), loop = track (c, 1), level = track (c, 2), grid = track (c, 3);
        f4 phase = c.memory[0], held = c.memory[1], last = c.memory[2], k = c.k;
        for (int i = 0; i < c.n; ++i, k = k + step)
        {
            const f4 x = c.in[i], inc = speed.at (k), size = grid.at (k) + tiny;
            phase += inc;
            // ago: cuánto hace que tocaba, en muestras
            const f4 ago = max (f4 (0.0f), (phase - one) / (inc + tiny)), taken = level.at (k) * (x + ago * (last - x)) - loop.at (k) * held;
            const f4 next = size * nearest (taken / size), y = pick (phase, one, held, held + ago * (next - held));
            held = pick (phase, one, held, next);
            phase = pick (phase, one, phase, phase - one);
            c.out[i] = rest ? half * (x + last) - y : y;
            last = x;
        }
        c.memory[0] = phase; c.memory[1] = held; c.memory[2] = last;
    }
}

void runModel (const ModelCall& c)
{
    switch (modelInfo (c.model).kernel)
    {
        case Kernel::sections:  sections (c); break;
        case Kernel::ota:       ota (c); break;
        case Kernel::diode:     diode (c); break;
        case Kernel::state:     state (c); break;
        case Kernel::sallen:    sallen (c); break;
        case Kernel::scream:    scream (c); break;
        case Kernel::strings:   c.model == chordStrings ? strings<4> (c) : c.model == twinPlus || c.model == twinMinus ? strings<2> (c) : strings<1> (c); break;
        case Kernel::dirty:     dirty (c); break;
        case Kernel::flanger:   flanger (c); break;
        case Kernel::phaser:    phaser (c); break;
        case Kernel::diffusor:  smear (c); break;
        case Kernel::tank:      tank (c); break;
        case Kernel::modal:     modal (c); break;
        case Kernel::ring:      ring (c); break;
        case Kernel::shifter:   shifter (c); break;
        case Kernel::hold:      hold (c); break;
        case Kernel::early:     sections (c); break;          // un SVF de los de siempre, con Fat
    }
}
}
