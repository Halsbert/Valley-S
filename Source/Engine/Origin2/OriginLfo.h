#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdlib>
#include <string>
#include <vector>

/*
    La forma dibujada de un LFO: puntos libres, unidos por rectas o curvas. Sin JUCE: la usan igual el motor, la ventana y las pruebas.

    El primer punto está siempre en 0 y el último en 1. Dos puntos en el mismo sitio son un salto en seco. Cada punto lleva la curva del tramo que empieza en él, la misma cuenta que
    las de las envolventes: partir un tramo por la mitad y repartir su curva lo deja exactamente igual.
    loop: el punto al que vuelve al acabar la primera vuelta (−1: a ninguno, da la vuelta entera).
*/
namespace valley::origin2
{
    struct LfoCurve
    {
        static constexpr int most = 128;
        struct Point
        {
            float x = 0, y = 0, bend = 0;       // 0 a 1, −1 a 1 y −1 a 1
            bool operator== (const Point& o) const  { return x == o.x && y == o.y && bend == o.bend; }
        };
        std::array<Point, most> points {};
        int size = 0, loop = -1;

        bool operator== (const LfoCurve& o) const   { return size == o.size && loop == o.loop && std::equal (points.begin(), points.begin() + size, o.points.begin()); }
        bool operator!= (const LfoCurve& o) const   { return ! (*this == o); }

        static LfoCurve of (std::initializer_list<Point> list)
        {
            LfoCurve c;
            for (auto& p : list) c.points[(size_t) c.size++] = p;
            return c;
        }

        /** Cuánto se ha andado del tramo, de 0 a 1. */
        static float bent (float t, float bend)
        {
            const float a = 9.0f * bend;
            return std::abs (a) < 0.01f ? t : (1.0f - std::exp (-a * t)) / (1.0f - std::exp (-a));
        }
        /** El tramo en el que cae x: el del último punto que no pasa de ahí (en un salto, ya el de después). */
        int segmentAt (float x) const
        {
            const auto* end = points.data() + size;
            const int i = (int) (std::upper_bound (points.data(), end, x, [] (float v, const Point& p) { return v < p.x; }) - points.data()) - 1;
            return std::clamp (i, 0, std::max (0, size - 2));
        }
        float valueIn (int segment, float x) const
        {
            const auto &a = points[(size_t) segment], &b = points[(size_t) segment + 1];
            const float wide = b.x - a.x;
            return wide < 1.0e-7f ? b.y : a.y + (b.y - a.y) * bent (std::clamp ((x - a.x) / wide, 0.0f, 1.0f), a.bend);
        }
        float at (float x) const                { return size < 2 ? 0.0f : valueIn (segmentAt (x), x); }
        /** Justo antes de x: en un salto, lo de la izquierda. */
        float before (float x) const
        {
            int i = segmentAt (x);
            while (i > 0 && points[(size_t) i].x >= x - 1.0e-6f) --i;
            return size < 2 ? 0.0f : valueIn (i, x);
        }

        //==============================================================================
        // Para editarla. Todo deja la forma en orden.

        /** Un punto nuevo encima de la forma, sin cambiarla. Da su sitio, o −1 si no cabe. */
        int split (float x)
        {
            if (size < 2 || size >= most || x <= 0.0f || x >= 1.0f) return -1;
            const int i = segmentAt (x);
            auto& a = points[(size_t) i];
            const float wide = points[(size_t) i + 1].x - a.x, part = wide > 1.0e-7f ? (x - a.x) / wide : 1.0f;
            const Point p { x, valueIn (i, x), a.bend * (1.0f - part) };
            a.bend *= part;
            for (int k = size; k > i + 1; --k) points[(size_t) k] = points[(size_t) k - 1];
            points[(size_t) i + 1] = p;
            ++size;
            if (loop > i) ++loop;
            return i + 1;
        }
        /** Quita los marcados; el primero y el último se quedan. */
        void remove (const std::vector<bool>& marked)
        {
            int kept = 0, newLoop = -1;
            for (int i = 0; i < size; ++i)
                if (i == 0 || i == size - 1 || i >= (int) marked.size() || ! marked[(size_t) i])
                {
                    if (i == loop) newLoop = kept;
                    points[(size_t) kept++] = points[(size_t) i];
                }
            size = kept;
            loop = newLoop;
        }
        /** Mueve los marcados a la vez: ninguno adelanta a un vecino, y el primero y el último solo suben y bajan. */
        void move (const std::vector<bool>& marked, float dx, float dy)
        {
            const auto is = [&] (int i) { return i >= 0 && i < size && i < (int) marked.size() && marked[(size_t) i]; };
            float least = -1.0f, largest = 1.0f, up = 2.0f, down = -2.0f;
            for (int i = 0; i < size; ++i)
            {
                if (! is (i)) continue;
                if (i == 0 || i == size - 1) least = largest = 0;
                else
                {
                    if (! is (i - 1)) least = std::max (least, points[(size_t) i - 1].x - points[(size_t) i].x);
                    if (! is (i + 1)) largest = std::min (largest, points[(size_t) i + 1].x - points[(size_t) i].x);
                }
                up = std::min (up, 1.0f - points[(size_t) i].y);
                down = std::max (down, -1.0f - points[(size_t) i].y);
            }
            dx = std::clamp (dx, std::min (least, largest), std::max (least, largest));
            dy = std::clamp (dy, std::min (down, up), std::max (down, up));
            for (int i = 0; i < size; ++i) if (is (i)) { points[(size_t) i].x += dx; points[(size_t) i].y += dy; }
        }
        void flipUp()                           { for (int i = 0; i < size; ++i) points[(size_t) i].y = -points[(size_t) i].y; }
        void flipAcross()
        {
            LfoCurve c;
            c.size = size;
            for (int i = 0; i < size; ++i) { const auto& p = points[(size_t) (size - 1 - i)]; c.points[(size_t) i] = { 1.0f - p.x, p.y, i < size - 1 ? -points[(size_t) (size - 2 - i)].bend : 0.0f }; }
            c.loop = -1;
            *this = c;
        }
        /** La misma forma dos veces en el mismo sitio. false si no cabe. */
        bool twice()
        {
            if (size * 2 > most) return false;
            const int n = size;
            for (int i = 0; i < n; ++i) { auto p = points[(size_t) i]; p.x = 0.5f + 0.5f * p.x; points[(size_t) (n + i)] = p; points[(size_t) i].x *= 0.5f; }
            points[(size_t) (n - 1)].x = points[(size_t) n].x = 0.5f;
            size = 2 * n;
            tidy();
            return true;
        }
        /** Cambia lo que hay entre a y b por esa forma (de 0 a 1, estirada), y deja lo demás exactamente igual. false si no cabe. */
        bool stamp (float a, float b, const std::vector<Point>& shape)
        {
            a = std::max (0.0f, a);
            b = std::min (1.0f, b);
            if (b - a < 1.0e-5f || shape.empty()) return false;
            LfoCurve c = *this;
            const float left = before (a), right = at (b);
            if (a > 0 && (c.points[(size_t) c.segmentAt (a)].x < a - 1.0e-6f) && c.split (a) < 0) return false;
            if (b < 1 && (c.points[(size_t) c.segmentAt (b)].x < b - 1.0e-6f) && c.split (b) < 0) return false;
            std::vector<Point> all;
            for (int i = 0; i < c.size; ++i) if (c.points[(size_t) i].x < a - 1.0e-6f) all.push_back (c.points[(size_t) i]);
            if (a > 0) all.push_back ({ a, left, 0 });
            for (auto p : shape) all.push_back ({ a + (b - a) * p.x, std::clamp (p.y, -1.0f, 1.0f), p.bend });
            if (b < 1)
            {
                // El último de los que caen en b lleva la curva de lo que sigue
                float next = 0;
                for (int i = 0; i < c.size; ++i) if (std::abs (c.points[(size_t) i].x - b) <= 1.0e-6f) next = c.points[(size_t) i].bend;
                all.push_back ({ b, right, next });
            }
            for (int i = 0; i < c.size; ++i) if (c.points[(size_t) i].x > b + 1.0e-6f) all.push_back (c.points[(size_t) i]);
            const float back = loop >= 0 ? points[(size_t) loop].x : -1.0f;
            LfoCurve d;
            if (! d.fill (all)) return false;
            for (int i = 0; i < d.size; ++i) if (back >= 0 && std::abs (d.points[(size_t) i].x - back) < 1.0e-6f) d.loop = i;
            *this = d;
            return true;
        }
        /** Pone esos puntos, ya en orden, sin los que sobran. false si no caben. */
        bool fill (std::vector<Point> all)
        {
            // Al estirar un trozo, el redondeo puede dejar un punto una pizca antes que el anterior
            for (size_t i = 0; i < all.size(); ++i) all[i].x = std::clamp (all[i].x, i > 0 ? all[i - 1].x : 0.0f, 1.0f);
            all = tidied (std::move (all));
            if ((int) all.size() > most || all.size() < 2) return false;
            std::copy (all.begin(), all.end(), points.begin());
            size = (int) all.size();
            loop = -1;
            points[0].x = 0;
            points[(size_t) size - 1].x = 1;
            return true;
        }
        void tidy()                             { fill (std::vector<Point> (points.begin(), points.begin() + size)); }

        //==============================================================================
        /** «# bucle x y curva …»: x en noventa y seis milavos (así son justos los tercios y las divisiones de 128), lo demás en milésimas. */
        std::string text() const
        {
            std::string s = "# " + std::to_string (loop);
            for (int i = 0; i < size; ++i)
            {
                const auto& p = points[(size_t) i];
                s += " " + std::to_string (std::lround (p.x * 96000.0f)) + " " + std::to_string (std::lround (p.y * 1000.0f)) + " " + std::to_string (std::lround (p.bend * 1000.0f));
            }
            return s;
        }
        /** Lee eso, o los 32 puntos fijos de los primeros dibujos (en milésimas, unidos por rectas y vuelta al primero). Si no se entiende, da false y no toca nada. */
        bool read (const std::string& s)
        {
            const char* p = s.c_str();
            while (*p == ' ') ++p;
            const bool free = *p == '#';
            if (free) ++p;
            std::vector<long> numbers;
            for (;;)
            {
                char* end = nullptr;
                const long v = std::strtol (p, &end, 10);
                if (end == p) break;
                numbers.push_back (v);
                p = end;
                if (numbers.size() > 3 * most + 1) return false;
            }
            const auto unit = [] (long v) { return std::clamp ((float) v * 0.001f, -1.0f, 1.0f); };
            std::vector<Point> all;
            if (! free)
            {
                if (numbers.size() != 32) return false;
                for (size_t i = 0; i < 32; ++i) all.push_back ({ (float) i / 32.0f, unit (numbers[i]), 0 });
                all.push_back ({ 1.0f, unit (numbers[0]), 0 });
                LfoCurve c;
                c.size = 33;
                std::copy (all.begin(), all.end(), c.points.begin());
                *this = c;
                return true;
            }
            if (numbers.size() < 7 || numbers.size() % 3 != 1) return false;
            LfoCurve c;
            float last = 0;
            for (size_t i = 1; i + 2 < numbers.size(); i += 3)
            {
                last = std::clamp ((float) numbers[i] / 96000.0f, last, 1.0f);
                c.points[(size_t) c.size++] = { last, unit (numbers[i + 1]), unit (numbers[i + 2]) };
            }
            c.points[0].x = 0;
            c.points[(size_t) c.size - 1].x = 1;
            c.loop = numbers[0] > 0 && numbers[0] < c.size - 1 ? (int) numbers[0] : -1;
            *this = c;
            return true;
        }

    private:
        /** Fuera los repetidos, y de más de dos en el mismo sitio, los de en medio: no se verían. */
        static std::vector<Point> tidied (std::vector<Point> all)
        {
            std::vector<Point> out;
            for (auto& p : all)
            {
                const auto same = [&p] (const Point& q) { return std::abs (q.x - p.x) < 1.0e-6f; };
                if (! out.empty() && same (out.back()))
                {
                    if (std::abs (out.back().y - p.y) < 1.0e-6f) { out.back().bend = p.bend; continue; }
                    if (out.size() > 1 && same (out[out.size() - 2])) { out.back() = p; if (std::abs (out[out.size() - 2].y - p.y) < 1.0e-6f) { out.pop_back(); out.back().bend = p.bend; } continue; }
                }
                out.push_back (p);
            }
            // En los dos extremos no hay saltos: al empezar vale lo segundo, y al acabar, lo primero
            if (out.size() > 2 && out[1].x < 1.0e-6f) out.erase (out.begin());
            if (out.size() > 2 && out[out.size() - 2].x > 1.0f - 1.0e-6f) out.pop_back();
            return out;
        }
    };

    /** La forma, de la ventana al audio sin esperas: quien escribe marca el número como impar mientras lo hace, y quien lee, si le ha pillado a medias, sigue con la que tenía. */
    class LfoCurveBox
    {
    public:
        void write (const LfoCurve& c)
        {
            const auto v = version.load (std::memory_order_relaxed);
            version.store (v + 1, std::memory_order_relaxed);
            std::atomic_thread_fence (std::memory_order_release);
            size.store (c.size, std::memory_order_relaxed);
            loop.store (c.loop, std::memory_order_relaxed);
            for (int i = 0; i < c.size; ++i)
            {
                data[(size_t) i][0].store (c.points[(size_t) i].x, std::memory_order_relaxed);
                data[(size_t) i][1].store (c.points[(size_t) i].y, std::memory_order_relaxed);
                data[(size_t) i][2].store (c.points[(size_t) i].bend, std::memory_order_relaxed);
            }
            version.store (v + 2, std::memory_order_release);
        }
        void read (LfoCurve& into, unsigned& seen) const
        {
            const auto v = version.load (std::memory_order_acquire);
            if (v == seen || (v & 1u) != 0) return;
            LfoCurve c;
            c.size = std::clamp (size.load (std::memory_order_relaxed), 0, LfoCurve::most);
            c.loop = loop.load (std::memory_order_relaxed);
            for (int i = 0; i < c.size; ++i) c.points[(size_t) i] = { data[(size_t) i][0].load (std::memory_order_relaxed), data[(size_t) i][1].load (std::memory_order_relaxed), data[(size_t) i][2].load (std::memory_order_relaxed) };
            std::atomic_thread_fence (std::memory_order_acquire);
            if (version.load (std::memory_order_relaxed) != v) return;
            into = c;
            seen = v;
        }

    private:
        std::atomic<unsigned> version { 0 };
        std::atomic<int> size { 0 }, loop { -1 };
        std::array<std::array<std::atomic<float>, 3>, LfoCurve::most> data {};
    };
}
