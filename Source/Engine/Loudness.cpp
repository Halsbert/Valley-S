#include "Loudness.h"

namespace valley
{
namespace
{
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1 = 0, z2 = 0;

        double process (double x)
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    /** Filtro K de BS.1770 para cualquier frecuencia de muestreo (las mismas fórmulas que libebur128). */
    void makeKWeighting (double sr, Biquad& shelf, Biquad& highPass)
    {
        {
            const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
            const double Vh = std::pow (10.0, G / 20.0), Vb = std::pow (Vh, 0.4996667741545416);
            const double a0 = 1.0 + K / Q + K * K;
            shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
            shelf.b1 = 2.0 * (K * K - Vh) / a0;
            shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
            shelf.a1 = 2.0 * (K * K - 1.0) / a0;
            shelf.a2 = (1.0 - K / Q + K * K) / a0;
        }

        {
            const double f0 = 38.13547087602444, Q = 0.5003270373238773;
            const double K = std::tan (juce::MathConstants<double>::pi * f0 / sr);
            const double a0 = 1.0 + K / Q + K * K;
            highPass.b0 = 1.0; highPass.b1 = -2.0; highPass.b2 = 1.0;
            highPass.a1 = 2.0 * (K * K - 1.0) / a0;
            highPass.a2 = (1.0 - K / Q + K * K) / a0;
        }
    }

    double toDb (double v)    { return v > 1.0e-10 ? 20.0 * std::log10 (v) : -200.0; }
}

juce::String LoudnessInfo::describe() const
{
    if (! valid)
        return {};

    auto num = [] (double v) { return juce::String (v, 1).replaceCharacter ('.', ','); };
    return (integratedLufs <= -69.9 ? txt ("silencio") : num (integratedLufs) + " LUFS")
           + txt (" · pico real ") + num (truePeakDb) + " dBTP";
}

LoudnessInfo measureLoudness (const juce::File& file, std::atomic<bool>* shouldStop, std::atomic<float>* progress)
{
    LoudnessInfo info;
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (file));

    if (reader == nullptr || reader->lengthInSamples <= 0 || reader->sampleRate <= 0.0)
        return info;

    const double sr = reader->sampleRate;
    const int channels = juce::jmin (2, (int) reader->numChannels);
    const auto total = reader->lengthInSamples;

    std::vector<Biquad> shelf ((size_t) channels), highPass ((size_t) channels);

    for (int c = 0; c < channels; ++c)
        makeKWeighting (sr, shelf[(size_t) c], highPass[(size_t) c]);

    // Energía de cada tramo de 100 ms (los bloques de 400 ms son 4 tramos seguidos, con salto de 100 ms)
    const int hop = juce::jmax (1, juce::roundToInt (sr * 0.1));
    std::vector<double> hopEnergy;
    double acc = 0.0;
    int inHop = 0;

    // Pico real: sobremuestreo 4x de fase lineal (FIR), como pide BS.1770 para el pico real
    juce::dsp::Oversampling<float> os ((size_t) channels, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true);
    constexpr int chunk = 16384;
    os.initProcessing ((size_t) chunk);
    juce::AudioBuffer<float> buf (channels, chunk);
    double truePeak = 0.0, samplePeak = 0.0;

    for (juce::int64 pos = 0; pos < total; pos += chunk)
    {
        if (shouldStop != nullptr && shouldStop->load())
            return info;

        const int n = (int) juce::jmin ((juce::int64) chunk, total - pos);
        buf.clear();
        reader->read (&buf, 0, n, pos, true, channels > 1);

        for (int i = 0; i < n; ++i)
        {
            double e = 0.0;

            for (int c = 0; c < channels; ++c)
            {
                const double x = buf.getSample (c, i);
                samplePeak = std::max (samplePeak, std::abs (x));
                const double y = highPass[(size_t) c].process (shelf[(size_t) c].process (x));
                e += y * y;
            }

            acc += e;

            if (++inHop == hop)
            {
                hopEnergy.push_back (acc / hop);
                acc = 0.0;
                inHop = 0;
            }
        }

        juce::dsp::AudioBlock<float> block (buf.getArrayOfWritePointers(), (size_t) channels, (size_t) n);
        auto up = os.processSamplesUp (block);

        for (size_t c = 0; c < up.getNumChannels(); ++c)
        {
            const auto* d = up.getChannelPointer (c);

            for (size_t i = 0; i < up.getNumSamples(); ++i)
                truePeak = std::max (truePeak, (double) std::abs (d[i]));
        }

        if (progress != nullptr)
            progress->store ((float) ((double) (pos + n) / (double) total));
    }

    // Bloques de 400 ms (4 tramos) cada 100 ms
    std::vector<double> blocks;

    for (size_t i = 3; i < hopEnergy.size(); ++i)
        blocks.push_back ((hopEnergy[i] + hopEnergy[i - 1] + hopEnergy[i - 2] + hopEnergy[i - 3]) * 0.25);

    auto lufsOf = [] (double meanSquare) { return meanSquare > 0.0 ? -0.691 + 10.0 * std::log10 (meanSquare) : -200.0; };

    // Puerta absoluta (-70 LUFS) y relativa (-10 LU por debajo de la media de lo que pasa la absoluta)
    double sumAbs = 0.0;
    int nAbs = 0;

    for (double b : blocks)
        if (lufsOf (b) > -70.0)
        {
            sumAbs += b;
            ++nAbs;
        }

    double integrated = -70.0;

    if (nAbs > 0)
    {
        const double relGate = lufsOf (sumAbs / nAbs) - 10.0;
        double sumRel = 0.0;
        int nRel = 0;

        for (double b : blocks)
            if (lufsOf (b) > -70.0 && lufsOf (b) > relGate)
            {
                sumRel += b;
                ++nRel;
            }

        if (nRel > 0)
            integrated = lufsOf (sumRel / nRel);
    }

    info.valid = true;
    info.integratedLufs = std::max (-70.0, integrated);
    info.truePeakDb = toDb (std::max (truePeak, samplePeak));
    info.samplePeakDb = toDb (samplePeak);
    return info;
}

juce::String writeWithGain (const juce::File& source, const juce::File& dest, int bitDepth, float gain,
                            std::atomic<bool>* shouldStop, std::atomic<float>* progress)
{
    juce::AudioFormatManager fm;
    fm.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader (fm.createReaderFor (source));

    if (reader == nullptr)
        return txt ("No se pudo leer el render.");

    const int channels = (int) reader->numChannels;
    dest.deleteFile();
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::OutputStream> os (dest.createOutputStream());

    if (os == nullptr)
        return txt ("No se pudo escribir el archivo.");

    std::unique_ptr<juce::AudioFormatWriter> writer (wav.createWriterFor (os.get(), reader->sampleRate, (unsigned int) channels,
                                                                          bitDepth, reader->metadataValues, 0));

    if (writer == nullptr)
        return txt ("No se pudo escribir el archivo.");

    os.release();

    constexpr int chunk = 16384;
    juce::AudioBuffer<float> buf (channels, chunk);
    const bool dither = bitDepth < 32;
    const float lsb = dither ? 1.0f / (float) (1 << (bitDepth - 1)) : 0.0f;
    juce::Random rnd (0x56616c6cLL);   // misma semilla: exportar dos veces da el mismo archivo
    const auto total = reader->lengthInSamples;

    for (juce::int64 pos = 0; pos < total; pos += chunk)
    {
        if (shouldStop != nullptr && shouldStop->load())
            return txt ("Exportación cancelada.");

        const int n = (int) juce::jmin ((juce::int64) chunk, total - pos);
        reader->read (&buf, 0, n, pos, true, true);

        for (int c = 0; c < channels; ++c)
        {
            auto* d = buf.getWritePointer (c);

            for (int i = 0; i < n; ++i)
            {
                float v = d[i] * gain;

                // Dither TPDF: dos ruidos uniformes restados (triangular, ±1 LSB)
                if (dither)
                    v += (rnd.nextFloat() - rnd.nextFloat()) * lsb;

                // En coma flotante (32 bits) no hay techo: se guarda tal cual, por encima de 0 dBFS si hace falta
                d[i] = dither ? juce::jlimit (-1.0f, 1.0f - lsb, v) : v;
            }
        }

        if (! writer->writeFromAudioSampleBuffer (buf, 0, n))
            return txt ("No se pudo escribir el archivo.");

        if (progress != nullptr)
            progress->store ((float) ((double) (pos + n) / (double) total));
    }

    return {};
}
}
