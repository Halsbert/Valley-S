/*
    Valley S. · Texture

    Estiramiento granular para texturas, pads, ruidos y orquesta: granos solapados
    (ventana de Hann, cuatro a la vez) que se leen del original alrededor de la
    posición que toca. «Grano» fija su tamaño y «Flux» añade aleatoriedad a dónde se
    lee cada grano, lo que deshace el sonido metálico al estirar mucho.
    Sin estirar y con Flux a 0 reproduce el original exacto.
*/

#include <JuceHeader.h>
#include "StretchDsp.h"
#include "Engines.h"

namespace valley::stretch
{
namespace
{
    class Texture final : public Engine
    {
    public:
        void prepare (const Context& c) override
        {
            ctx = c;
            src = c.source;
            srcRate = src->getSampleRate();
            outRate = c.outputSampleRate;
            C = std::min (2, std::max (1, src->getNumChannels()));

            // Una ventana pequeña por grano: cada uno lee su trozo sin pisar a los demás
            for (auto& w : windows)
                w.prepare (*src, 8192, 2048);

            grainLen = std::max (64, (int) std::lround (ctx.params.grainMs * 0.001 * outRate));
            grainLen = (grainLen / 4) * 4;
            hop = grainLen / 4;
            win.resize ((size_t) grainLen);

            for (int n = 0; n < grainLen; ++n)
                win[(size_t) n] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * n / grainLen));

            rng.seed (0x51ed2701u);
            reset();
        }

        void reset() override
        {
            for (auto& g : grains)
                g.active = false;

            rng.seed (0x51ed2701u);   // misma posición de inicio → mismos granos (y la exportación igual)
            needsPrime = true;
        }

        void process (const PositionMap& map, double pitchRatio,
                      float* const* out, int numOut, int numFrames) override
        {
            const double rateV = std::clamp (pitchRatio, 0.0625, 16.0) * srcRate / outRate;

            if (needsPrime)
            {
                // Granos que ya habrían empezado antes del primer instante
                outPos = 0;
                nextGrain = -(int64_t) grainLen + hop;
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

                    if (age < 0)
                        continue;

                    const float w = win[(size_t) age];
                    float v[2];
                    windows[gi].cubicFrame (g.srcStart + age * g.rate, v);
                    acc[0] += w * v[0];
                    acc[1] += w * v[1];
                }

                for (int ch = 0; ch < numOut; ++ch)
                    out[ch][j] = 0.5f * acc[std::min (ch, C - 1)];   // 4 ventanas de Hann solapadas suman 2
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

        Context ctx;
        Source* src = nullptr;
        double srcRate = 44100.0, outRate = 44100.0;
        int C = 2, grainLen = 3087, hop = 771;
        std::vector<float> win;
        std::array<Grain, 8> grains;
        std::array<SourceWindow, 8> windows;
        Random rng;
        bool needsPrime = true;
        int64_t outPos = 0, nextGrain = 0, blockStart = 0;

        void startGrain (const PositionMap& map, int64_t start, double rateV)
        {
            // Centro del grano en el original + desplazamiento aleatorio (Flux)
            const double centreOut = (double) (start - blockStart) + grainLen * 0.5;
            double centre = map.sourcePosition (centreOut);
            const double extent = grainLen * rateV;
            centre += rng.bipolar() * (ctx.params.flux / 100.0) * extent;

            for (auto& g : grains)
            {
                if (! g.active)
                {
                    g.active = true;
                    g.start = start;
                    g.rate = rateV;
                    g.srcStart = centre - extent * 0.5;
                    return;
                }
            }
        }
    };
}

std::unique_ptr<Engine> makeTextureEngine()
{
    return std::make_unique<Texture>();
}
}
