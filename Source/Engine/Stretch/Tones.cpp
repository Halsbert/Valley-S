/*
    Valley S. · Tones

    Estiramiento para material de una sola nota a la vez: voces, bajos, solistas.
    Granos solapados a la mitad (ventana de Hann). Cada grano nuevo se coloca donde la onda
    continúa la del anterior (se busca el parecido alrededor del sitio que toca), así los
    ciclos encajan y la nota no tiembla. «Grain Size» fija la duración de los granos: pequeños
    para melodías que se mueven mucho, grandes para sonidos con ruido o notas largas.
    Sin estirar ni transponer reproduce el original exacto.
*/

#include <JuceHeader.h>
#include "StretchDsp.h"
#include "Engines.h"

namespace valley::stretch
{
namespace
{
    class Tones final : public Engine
    {
    public:
        void prepare (const Context& c) override
        {
            src = c.source;
            srcRate = src->getSampleRate();
            outRate = c.outputSampleRate;
            C = std::min (2, std::max (1, src->getNumChannels()));

            for (auto& w : windows)
                w.prepare (*src, 8192, 2048);

            hop = std::max (32, (int) std::lround (c.params.tonesGrainMs * 0.001 * outRate * 0.5));
            grainLen = 2 * hop;
            win.resize ((size_t) grainLen);

            for (int n = 0; n < grainLen; ++n)
                win[(size_t) n] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * n / grainLen));

            // Se busca ±12 ms (un ciclo entero desde unos 42 Hz) comparando al menos 10 ms de onda
            reach = std::clamp ((int) std::lround (0.012 * srcRate), 64, 1536);
            maxCompare = std::clamp ((int) std::lround (0.025 * srcRate), 128, 4096);
            minCompare = std::clamp ((int) std::lround (0.010 * srcRate), 64, maxCompare);
            reference.assign ((size_t) maxCompare, 0.0f);
            candidates.assign ((size_t) (maxCompare + 2 * reach + 1), 0.0f);

            const int capacity = maxCompare + 2 * reach + 1 + 8192;
            referenceWindow.prepare (*src, capacity, 2048);
            searchWindow.prepare (*src, capacity, 2048);
            reset();
        }

        void reset() override
        {
            for (auto& g : grains)
                g.active = false;

            needsPrime = true;
            hasPrevious = false;
        }

        void process (const PositionMap& map, double pitchRatio,
                      float* const* out, int numOut, int numFrames) override
        {
            const double rateV = std::clamp (pitchRatio, 0.0625, 16.0) * srcRate / outRate;

            if (needsPrime)
            {
                outPos = 0;
                nextGrain = -(int64_t) hop;   // el grano que ya estaría sonando
                needsPrime = false;
            }

            blockStart = outPos;

            for (int ch = 0; ch < numOut; ++ch)
                std::fill (out[ch], out[ch] + numFrames, 0.0f);

            for (int j = 0; j < numFrames; ++j)
            {
                const int64_t t = outPos + j;

                while (nextGrain <= t)
                {
                    startGrain (map, nextGrain, rateV);
                    nextGrain += hop;
                }

                float acc[2] = { 0.0f, 0.0f };

                for (size_t gi = 0; gi < grains.size(); ++gi)
                {
                    auto& g = grains[gi];

                    if (! g.active)
                        continue;

                    const int age = (int) (t - g.start);

                    if (age >= grainLen)
                    {
                        g.active = false;
                        continue;
                    }

                    const float w = win[(size_t) age];
                    float v[2];
                    windows[gi].cubicFrame (g.srcStart + age * g.rate, v);
                    acc[0] += w * v[0];
                    acc[1] += w * v[1];
                }

                for (int ch = 0; ch < numOut; ++ch)
                    out[ch][j] = acc[std::min (ch, C - 1)];   // dos ventanas de Hann a la mitad suman 1
            }

            outPos += numFrames;
        }

    private:
        struct Grain
        {
            bool active = false;
            int64_t start = 0;
            double srcStart = 0.0, rate = 1.0;
        };

        Source* src = nullptr;
        double srcRate = 44100.0, outRate = 44100.0;
        int C = 2, grainLen = 1324, hop = 662;
        int reach = 529, maxCompare = 1102, minCompare = 441;
        std::vector<float> win, reference, candidates;
        std::array<Grain, 4> grains;
        std::array<SourceWindow, 4> windows;
        SourceWindow referenceWindow, searchWindow;
        bool needsPrime = true, hasPrevious = false;
        double continuation = 0.0;   // dónde seguiría leyendo el grano anterior
        int64_t outPos = 0, nextGrain = 0, blockStart = 0;

        void readMono (SourceWindow& w, int64_t start, int n, float* dest) const
        {
            w.ensure (start, n);
            const float* a = w.channel (0, start);
            const float* b = w.channel (C - 1, start);

            for (int i = 0; i < n; ++i)
                dest[i] = a[i] + b[i];
        }

        /** Parecido (-1..1) entre la continuación del grano anterior y el sitio «offset». */
        double similarity (int offset, int n, int step, double referenceEnergy) const
        {
            const float* c = candidates.data() + offset;
            const float* r = reference.data();
            float cross = 0.0f, energy = 0.0f;

            for (int i = 0; i < n; i += step)
            {
                cross += r[i] * c[i];
                energy += c[i] * c[i];
            }

            return cross / std::sqrt (referenceEnergy * energy + 1.0e-12);
        }

        /** El sitio más cercano a «nominal» donde la onda enlaza con la del grano anterior. */
        double align (double nominal, double rateV)
        {
            const int n = std::clamp ((int) std::lround (hop * rateV), minCompare, maxCompare);
            const auto refStart = (int64_t) std::floor (continuation);
            const double fraction = continuation - (double) refStart;
            const auto centre = (int64_t) std::llround (nominal - fraction);

            readMono (referenceWindow, refStart, n, reference.data());
            readMono (searchWindow, centre - reach, n + 2 * reach + 1, candidates.data());

            constexpr int coarse = 4;
            double refCoarse = 0.0, refFine = 0.0;

            for (int i = 0; i < n; ++i)
            {
                const double e = (double) reference[(size_t) i] * reference[(size_t) i];
                refFine += e;

                if (i % coarse == 0)
                    refCoarse += e;
            }

            if (refFine < 1.0e-9 * n)
                return nominal;   // silencio: nada que enlazar

            // A igual parecido gana lo más cercano al sitio que toca (todos los ciclos de una nota se parecen)
            auto score = [&] (int d, int step, double e)
            {
                return similarity (d + reach, n, step, e) - 0.05 * std::abs (d) / reach;
            };

            int best = 0;
            double bestScore = score (0, coarse, refCoarse);

            for (int d = -reach; d <= reach; d += 2)
                if (const double s = score (d, coarse, refCoarse); s > bestScore)
                {
                    bestScore = s;
                    best = d;
                }

            const int around = best;
            bestScore = score (best, 1, refFine);

            for (int d = std::max (-reach, around - 3); d <= std::min (reach, around + 3); ++d)
                if (const double s = score (d, 1, refFine); s > bestScore)
                {
                    bestScore = s;
                    best = d;
                }

            return (double) (centre + best) + fraction;
        }

        void startGrain (const PositionMap& map, int64_t start, double rateV)
        {
            const double centre = map.sourcePosition ((double) (start - blockStart) + grainLen * 0.5);
            const double nominal = centre - grainLen * rateV * 0.5;
            const double srcStart = hasPrevious ? align (nominal, rateV) : nominal;
            continuation = srcStart + hop * rateV;
            hasPrevious = true;

            for (auto& g : grains)
            {
                // El que acaba justo ahora ya no suena: su sitio queda libre
                if (! g.active || start - g.start >= grainLen)
                {
                    g.active = true;
                    g.start = start;
                    g.rate = rateV;
                    g.srcStart = srcStart;
                    return;
                }
            }
        }
    };
}

std::unique_ptr<Engine> makeTonesEngine()
{
    return std::make_unique<Tones>();
}
}
