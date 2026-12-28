// Medida de rendimiento de los modos de warp propios: Valley S --bench-stretch
#include <JuceHeader.h>
#include <iostream>
#include "Engines.h"

namespace valley::stretch
{
namespace
{
    struct MemSource : Source
    {
        juce::AudioBuffer<float> buf;
        double rate = 48000.0;
        int getNumChannels() const override         { return buf.getNumChannels(); }
        double getSampleRate() const override        { return rate; }
        int64_t getLengthInSamples() const override  { return buf.getNumSamples(); }

        bool read (int64_t start, int n, float* const* dest) override
        {
            for (int c = 0; c < buf.getNumChannels(); ++c)
                for (int i = 0; i < n; ++i)
                {
                    const auto p = start + i;
                    dest[c][i] = (p >= 0 && p < buf.getNumSamples()) ? buf.getSample (c, (int) p) : 0.0f;
                }

            return true;
        }
    };

    struct Linear : PositionMap
    {
        double start = 0.0, rate = 1.0;
        double sourcePosition (double o) const override { return start + o * rate; }
    };
}

void runBench()
{
    MemSource src;
    const double sr = 48000.0;
    src.buf.setSize (2, (int) (sr * 20));
    juce::Random rnd (1);

    for (int i = 0; i < src.buf.getNumSamples(); ++i)
    {
        const float t = (float) i / (float) sr;
        float v = 0.3f * std::sin (2.0f * 3.14159f * 220.0f * t) + 0.2f * std::sin (2.0f * 3.14159f * 331.0f * t);

        if (i % 24000 < 800)   // golpes
            v += (rnd.nextFloat() * 2.0f - 1.0f) * (1.0f - (float) (i % 24000) / 800.0f);

        src.buf.setSample (0, i, v);
        src.buf.setSample (1, i, v * 0.9f);
    }

    for (int mode : { (int) modeBeats, (int) modeTexture, (int) modeTones, (int) modeComplexPro })
        for (double speed : { 1.0, 0.75, 1.3 })
            for (double pitch : { 0.0, 12.0 })
            {
                auto e = createEngine (mode);
                Context ctx;
                ctx.source = &src;
                ctx.outputSampleRate = sr;
                ctx.maxBlockSize = 512;
                ctx.params.mode = mode;
                e->prepare (ctx);

                const int block = 512, total = (int) (sr * 8);
                juce::AudioBuffer<float> out (2, block);
                float* outs[2] = { out.getWritePointer (0), out.getWritePointer (1) };
                Linear map;
                map.rate = speed;
                double worst = 0.0;
                const auto t0 = juce::Time::getMillisecondCounterHiRes();

                for (int done = 0; done < total; done += block)
                {
                    const auto b0 = juce::Time::getMillisecondCounterHiRes();
                    map.start = done * speed;
                    e->process (map, std::pow (2.0, pitch / 12.0), outs, 2, block);
                    worst = std::max (worst, juce::Time::getMillisecondCounterHiRes() - b0);
                }

                const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
                std::cout << "mode " << mode << " speed " << speed << " pitch " << pitch
                          << ": " << juce::String (ms / (total / sr * 1000.0) * 100.0, 1) << " % of real time, worst block "
                          << juce::String (worst, 2) << " ms (of " << juce::String (block / sr * 1000.0, 2) << " ms)" << std::endl;
            }
}
}
