/*
    Valley S. · piezas comunes de DSP para los modos de warp propios:
    ventana del audio original, búfer circular, interpolación y remuestreo.
*/

#pragma once

#include "StretchCommon.h"
#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstring>
#include <vector>

namespace valley::stretch
{
    constexpr double pi = 3.14159265358979323846;

    //==============================================================================
    /** Trozo del audio original en memoria para UN lector (una voz, un grano, el análisis).

        Avanza a pasos pequeños en la dirección en que se lee (como el caché de archivos de
        Tracktion, que solo tiene listo lo que viene justo después), así cada lectura del
        disco es corta. Cada lector tiene la suya: dos lectores lejos uno del otro (un bucle
        que vuelve al principio mientras el final aún se apaga, un grano viejo y uno nuevo)
        no se pisan la memoria. */
    class SourceWindow
    {
    public:
        /** capacity: muestras que caben; stepSize: lo que se lee de más hacia donde se avanza. */
        void prepare (Source& s, int capacity, int stepSize)
        {
            source = &s;
            numChannels = std::max (1, s.getNumChannels());
            cap = std::max (64, capacity);
            step = std::clamp (stepSize, 16, cap / 2);
            data.assign ((size_t) numChannels, std::vector<float> ((size_t) cap, 0.0f));
            ptrs.assign ((size_t) numChannels, nullptr);
            winStart = 0;
            winLen = 0;
            stale = readFailed = false;
            staleCount = 0;
        }

        int getNumChannels() const  { return numChannels; }

        /** Lo más largo que se puede pedir de una vez a ensure(). */
        int getMaxRequest() const   { return cap - step; }

        /** Asegura que [start, start + n) está en memoria (n <= getMaxRequest()). */
        void ensure (int64_t start, int n)
        {
            assert (n <= cap - step);
            n = std::min (n, cap - step);

            // Si una lectura falló (archivo aún sin cargar), se reintenta enseguida (~2000 muestras pedidas)
            if (stale && (staleCount += n) > 2048)
            {
                stale = false;
                staleCount = 0;
                winLen = 0;
            }

            const int64_t end = start + n;
            const int64_t winEnd = winStart + winLen;

            if (winLen > 0 && start >= winStart && end <= winEnd)
                return;

            int64_t a, b;

            if (winLen > 0 && start >= winStart && start <= winEnd + step)
            {
                // Sigue hacia delante: lo nuevo y un margen; se guarda toda la historia que quepa
                b = end + step;
                a = std::max (winStart, b - cap);
            }
            else if (winLen > 0 && start < winStart && end >= winStart - step)
            {
                // Sigue hacia atrás (bucles de ida y vuelta)
                a = start - step;
                b = std::max (end, std::min (winEnd, a + cap));
            }
            else
            {
                // Salto: solo lo necesario alrededor
                a = start - std::min<int64_t> (step / 2, cap - n - step);
                b = end + step;
            }

            moveTo (a, b);
        }

        /** Puntero a la muestra 'pos' (hay que haber llamado a ensure antes). */
        const float* channel (int ch, int64_t pos) const
        {
            return data[(size_t) std::min (ch, numChannels - 1)].data() + (pos - winStart);
        }

        /** Interpolación cúbica (Hermite) en una posición fraccionaria; asegura la zona sola. */
        float cubicAt (int ch, double pos)
        {
            const auto i = (int64_t) std::floor (pos);
            ensure (i - 1, 4);
            return hermite (channel (ch, i - 1), (float) (pos - (double) i));
        }

        /** Lo mismo para los dos primeros canales a la vez (dest[0], dest[1]). */
        void cubicFrame (double pos, float* dest)
        {
            const auto i = (int64_t) std::floor (pos);
            ensure (i - 1, 4);
            const auto t = (float) (pos - (double) i);
            dest[0] = hermite (channel (0, i - 1), t);
            dest[1] = numChannels > 1 ? hermite (channel (1, i - 1), t) : dest[0];
        }

    private:
        static float hermite (const float* p, float t)
        {
            const float c0 = p[1];
            const float c1 = 0.5f * (p[2] - p[0]);
            const float c2 = p[0] - 2.5f * p[1] + 2.0f * p[2] - 0.5f * p[3];
            const float c3 = 0.5f * (p[3] - p[0]) + 1.5f * (p[1] - p[2]);
            return ((c3 * t + c2) * t + c1) * t + c0;
        }

        /** Coloca la ventana en [a, b) aprovechando lo que ya hay en memoria. */
        void moveTo (int64_t a, int64_t b)
        {
            const int64_t winEnd = winStart + winLen;
            const int64_t ovStart = std::max (a, winStart);
            const int64_t ovEnd = std::min (b, winEnd);

            if (winLen > 0 && ovEnd > ovStart)
            {
                if (a != winStart)
                    for (auto& d : data)
                        std::memmove (d.data() + (ovStart - a), d.data() + (ovStart - winStart),
                                      (size_t) (ovEnd - ovStart) * sizeof (float));

                if (ovStart > a)  readInto (a, (int) (ovStart - a), 0);
                if (b > ovEnd)    readInto (ovEnd, (int) (b - ovEnd), (int) (ovEnd - a));
            }
            else
            {
                readInto (a, (int) (b - a), 0);
            }

            winStart = a;
            winLen = (int) (b - a);

            if (readFailed)
            {
                readFailed = false;
                stale = true;
                staleCount = 0;
            }
        }

        void readInto (int64_t start, int n, int offset)
        {
            for (int c = 0; c < numChannels; ++c)
                ptrs[(size_t) c] = data[(size_t) c].data() + offset;

            if (! source->read (start, n, ptrs.data()))
                readFailed = true;
        }

        bool readFailed = false, stale = false;
        int64_t staleCount = 0;

        Source* source = nullptr;
        int numChannels = 1, cap = 0, step = 16;
        std::vector<std::vector<float>> data;
        std::vector<float*> ptrs;
        int64_t winStart = 0;
        int winLen = 0;
    };

    //==============================================================================
    /** Búfer circular indexado por posición absoluta (potencia de dos). */
    struct Ring
    {
        void setSize (int pow2Size)
        {
            data.assign ((size_t) pow2Size, 0.0f);
            mask = pow2Size - 1;
        }

        void clear()                         { std::fill (data.begin(), data.end(), 0.0f); }
        float& at (int64_t i)                { return data[(size_t) (i & mask)]; }
        float at (int64_t i) const           { return data[(size_t) (i & mask)]; }
        int size() const                     { return (int) data.size(); }

        std::vector<float> data;
        int64_t mask = 0;
    };

    //==============================================================================
    /** Remuestreo de calidad (seno cardinal con ventana de Kaiser) con relación variable. */
    class SincResampler
    {
    public:
        static constexpr int halfTaps = 16;
        static constexpr int resolution = 256;

        /** rho = muestras de entrada por muestra de salida. */
        void setRatio (double rho)
        {
            if (std::abs (rho - ratio) < 1.0e-9 && ! table.empty())
                return;

            ratio = rho;
            cut = std::min (1.0, 1.0 / rho) * 0.94;
            width = (double) halfTaps / cut;
            const int n = (int) std::ceil (width * resolution) + 2;
            table.assign ((size_t) n, 0.0f);

            const double beta = 8.6;
            const double i0b = besselI0 (beta);

            for (int i = 0; i < n; ++i)
            {
                const double t = (double) i / resolution;

                if (t >= width)
                    continue;

                const double x = cut * t;
                const double s = x < 1.0e-9 ? 1.0 : std::sin (pi * x) / (pi * x);
                const double r = t / width;
                const double w = besselI0 (beta * std::sqrt (std::max (0.0, 1.0 - r * r))) / i0b;
                table[(size_t) i] = (float) (cut * s * w);
            }
        }

        double getWidth() const  { return width; }

        float interpolate (const Ring& ring, double x) const
        {
            const auto first = (int64_t) std::ceil (x - width);
            const auto last = (int64_t) std::floor (x + width);
            float sum = 0.0f;

            for (int64_t i = first; i <= last; ++i)
            {
                const double t = std::abs (x - (double) i) * resolution;
                const auto ti = (int) t;
                const auto frac = (float) (t - ti);

                if (ti + 1 >= (int) table.size())
                    continue;

                const float k = table[(size_t) ti] + frac * (table[(size_t) ti + 1] - table[(size_t) ti]);
                sum += ring.at (i) * k;
            }

            return sum;
        }

    private:
        static double besselI0 (double x)
        {
            double sum = 1.0, term = 1.0;

            for (int k = 1; k < 50; ++k)
            {
                term *= (x / (2.0 * k)) * (x / (2.0 * k));
                sum += term;

                if (term < 1.0e-12 * sum)
                    break;
            }

            return sum;
        }

        std::vector<float> table;
        double ratio = -1.0, cut = 1.0, width = halfTaps;
    };

    //==============================================================================
    /** Generador pseudoaleatorio pequeño y determinista (mismo resultado al exportar). */
    struct Random
    {
        uint32_t state = 0x9e3779b9u;

        void seed (uint32_t s)   { state = s ? s : 0x9e3779b9u; }

        uint32_t next()
        {
            state ^= state << 13;
            state ^= state >> 17;
            state ^= state << 5;
            return state;
        }

        /** -1..1 */
        float bipolar()   { return (float) ((double) next() / 2147483648.0 - 1.0); }
    };
}
