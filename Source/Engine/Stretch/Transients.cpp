#include "Transients.h"
#include "Engines.h"
#include "StretchDsp.h"

namespace valley::stretch
{
namespace
{
    /** Flujo espectral con filtro de máximos (SuperFlux): marca dónde aparece energía nueva. */
    struct OnsetDetector
    {
        explicit OnsetDetector (double sampleRate)
        {
            order = juce::jlimit (9, 12, (int) std::lround (std::log2 (sampleRate * 0.0232)));
            n = 1 << order;
            hop = n / 4;
            fft = std::make_unique<juce::dsp::FFT> (order);
            window.resize ((size_t) n);

            for (int i = 0; i < n; ++i)
                window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * pi * i / n));

            buffer.assign ((size_t) (2 * n), 0.0f);
            prev.assign ((size_t) (n / 2 + 1), 0.0f);
            prevMax.assign ((size_t) (n / 2 + 1), 0.0f);
            kMin = std::max (1, (int) std::lround (30.0 * n / sampleRate));
            kMax = std::min (n / 2, (int) std::lround (16000.0 * n / sampleRate));
            kHigh = std::min (kMax, (int) std::lround (2000.0 * n / sampleRate));
        }

        /** Un valor de flujo por marco (centrado en el marco). */
        float frame (const float* mono)
        {
            for (int i = 0; i < n; ++i)
                buffer[(size_t) i] = mono[i] * window[(size_t) i];

            std::fill (buffer.begin() + n, buffer.end(), 0.0f);
            fft->performFrequencyOnlyForwardTransform (buffer.data(), true);

            const float scale = 4.0f / (float) n;
            float flux = 0.0f;
            highFlux = 0.0f;

            for (int k = 0; k <= n / 2; ++k)
            {
                const float l = std::log1p (100.0f * buffer[(size_t) k] * scale);

                if (k >= kMin && k <= kMax && hasPrev)
                {
                    const float d = std::max (0.0f, l - prevMax[(size_t) k]);
                    flux += d;

                    if (k >= kHigh)
                        highFlux += d;
                }

                prev[(size_t) k] = l;
            }

            for (int k = 0; k <= n / 2; ++k)
            {
                float m = prev[(size_t) k];

                if (k > 0)      m = std::max (m, prev[(size_t) k - 1]);
                if (k < n / 2)  m = std::max (m, prev[(size_t) k + 1]);

                prevMax[(size_t) k] = m;
            }

            hasPrev = true;
            return flux;
        }

        int order = 10, n = 1024, hop = 256, kMin = 1, kMax = 512, kHigh = 46;
        float highFlux = 0.0f;   // parte del último flujo por encima de 2 kHz
        std::unique_ptr<juce::dsp::FFT> fft;
        std::vector<float> window, buffer, prev, prevMax;
        bool hasPrev = false;
    };

    /** Lee un tramo en mono (ceros fuera del archivo). */
    void readMono (juce::AudioFormatReader& reader, int64_t start, int num, std::vector<float>& out,
                   juce::AudioBuffer<float>& scratch)
    {
        out.assign ((size_t) num, 0.0f);
        const auto chans = (int) std::max (1u, reader.numChannels);
        scratch.setSize (chans, num, false, false, true);
        scratch.clear();
        reader.read (&scratch, 0, num, start, true, chans > 1);

        for (int c = 0; c < chans; ++c)
        {
            const float* d = scratch.getReadPointer (c);

            for (int i = 0; i < num; ++i)
                out[(size_t) i] += d[i] / (float) chans;
        }
    }

    /** Ajusta el golpe a la muestra: el punto donde empieza a subir la energía. */
    int64_t refineOnset (juce::AudioFormatReader& reader, int64_t approx, double sampleRate,
                         std::vector<float>& tmp, juce::AudioBuffer<float>& scratch, float& sharpness)
    {
        sharpness = 0.0f;
        const int block = std::max (8, (int) std::lround (sampleRate * 0.0007));   // ~0.7 ms
        const int before = (int) std::lround (sampleRate * 0.035);
        const int after = (int) std::lround (sampleRate * 0.015);
        const int64_t start = approx - before;
        const int num = before + after;
        readMono (reader, start, num, tmp, scratch);

        const int numBlocks = num / block;

        if (numBlocks < 4)
            return approx;

        std::vector<float> db ((size_t) numBlocks);

        for (int b = 0; b < numBlocks; ++b)
        {
            double e = 1.0e-12;

            for (int i = 0; i < block; ++i)
            {
                const float v = tmp[(size_t) (b * block + i)];
                e += (double) v * v;
            }

            db[(size_t) b] = (float) (10.0 * std::log10 (e / block));
        }

        // Subida más fuerte
        int best = 1;
        float bestRise = -1.0e9f;

        for (int b = 1; b < numBlocks; ++b)
        {
            const float rise = db[(size_t) b] - db[(size_t) b - 1];

            if (rise > bestRise)
            {
                bestRise = rise;
                best = b;
            }
        }

        // Retrocede hasta donde empieza de verdad el ataque: cerca del suelo de ruido de antes
        const int back = std::min (best, (int) std::lround (0.028 * sampleRate / block));
        float floorDb = db[(size_t) best];

        for (int b = best - back; b <= best; ++b)
            floorDb = std::min (floorDb, db[(size_t) b]);

        int onset = best;
        const int maxBack = (int) std::lround (0.010 * sampleRate / block);

        while (onset > 1 && best - onset < maxBack && db[(size_t) onset - 1] > floorDb + 6.0f)
            --onset;

        // Lo seco del ataque: cuánto sube hasta ~8 ms después del golpe respecto a los ~10 ms de antes
        {
            const int pre = std::max (1, (int) std::lround (0.010 * sampleRate / block));
            const int post = std::max (1, (int) std::lround (0.008 * sampleRate / block));
            double before = 0.0;
            int count = 0;

            for (int b = std::max (0, onset - pre); b < onset; ++b, ++count)
                before += std::pow (10.0, db[(size_t) b] / 10.0);

            float peak = -1.0e9f;

            for (int b = onset; b < std::min (numBlocks, std::max (onset, best) + post); ++b)
                peak = std::max (peak, db[(size_t) b]);

            if (count > 0)
                sharpness = peak - (float) (10.0 * std::log10 (before / count + 1.0e-12));
        }

        return start + (int64_t) onset * block;
    }

    void computeStrongSpaced (TransientAnalysis& a)
    {
        const int64_t spacing = complexProFftSize (a.sampleRate);
        std::vector<size_t> order (a.transients.size());

        for (size_t i = 0; i < order.size(); ++i)
            order[i] = i;

        std::sort (order.begin(), order.end(), [&] (size_t x, size_t y)
                   { return a.transients[x].strength > a.transients[y].strength; });

        std::vector<int64_t> chosen;

        for (auto i : order)
        {
            const auto& t = a.transients[i];

            if (t.strength < 0.25f)
                break;

            if (t.percussive < 0.4f)   // las notas no se tocan: solo los golpes secos
                continue;

            bool free = true;

            for (auto c : chosen)
                if (std::abs (c - t.position) < spacing)
                {
                    free = false;
                    break;
                }

            if (free)
                chosen.push_back (t.position);
        }

        std::sort (chosen.begin(), chosen.end());
        a.strongSpaced = std::move (chosen);
    }
}

//==============================================================================
std::shared_ptr<TransientAnalysis> analyseTransients (juce::AudioFormatReader& reader)
{
    auto result = std::make_shared<TransientAnalysis>();
    result->sampleRate = reader.sampleRate > 0 ? reader.sampleRate : 44100.0;
    const auto length = reader.lengthInSamples;

    OnsetDetector det (result->sampleRate);
    const int n = det.n, hop = det.hop;

    // 1) Curva de flujo leyendo por trozos
    std::vector<float> flux, highFlux;
    flux.reserve ((size_t) (length / hop + 2));
    highFlux.reserve ((size_t) (length / hop + 2));

    const int chunk = 1 << 16;
    std::vector<float> mono, tmp;
    juce::AudioBuffer<float> scratch;
    std::vector<float> stream;   // muestras desde streamStart
    int64_t streamStart = -n / 2;

    for (int64_t frameCentre = 0; frameCentre < length; frameCentre += hop)
    {
        const int64_t frameStart = frameCentre - n / 2;

        // Mantiene en «stream» el audio de [frameStart, frameStart + n)
        if (stream.empty() || frameStart + n > streamStart + (int64_t) stream.size())
        {
            const int64_t keepFrom = frameStart;
            std::vector<float> next;

            if (! stream.empty() && keepFrom < streamStart + (int64_t) stream.size())
                next.assign (stream.begin() + (keepFrom - streamStart), stream.end());

            const int64_t readFrom = keepFrom + (int64_t) next.size();
            readMono (reader, readFrom, chunk, tmp, scratch);
            next.insert (next.end(), tmp.begin(), tmp.end());
            stream = std::move (next);
            streamStart = keepFrom;
        }

        flux.push_back (det.frame (stream.data() + (frameStart - streamStart)));
        highFlux.push_back (det.highFlux);
    }

    // 2) Picos: máximo local y por encima de la media reciente
    const int numFrames = (int) flux.size();
    std::vector<float> sorted (flux);
    std::sort (sorted.begin(), sorted.end());
    const float p95 = sorted.empty() ? 0.0f : sorted[(size_t) (sorted.size() * 95 / 100)];
    const float p50 = sorted.empty() ? 0.0f : sorted[sorted.size() / 2];
    const float delta = std::max (0.02f * p95, 0.5f * p50) + 1.0e-6f;

    const int maxW = std::max (1, (int) std::lround (0.03 * result->sampleRate / hop));
    const int avgW = std::max (2, (int) std::lround (0.10 * result->sampleRate / hop));
    const int minGap = std::max (1, (int) std::lround (0.03 * result->sampleRate / hop));

    std::vector<std::pair<int, float>> peaks;
    int last = -1000000;

    for (int i = 1; i < numFrames; ++i)
    {
        const float v = flux[(size_t) i];
        bool isMax = true;

        for (int j = std::max (0, i - maxW); j <= std::min (numFrames - 1, i + maxW) && isMax; ++j)
            if (flux[(size_t) j] > v || (flux[(size_t) j] == v && j < i))
                isMax = false;

        if (! isMax)
            continue;

        double mean = 0.0;
        int count = 0;

        for (int j = std::max (0, i - avgW); j <= i; ++j, ++count)
            mean += flux[(size_t) j];

        mean /= std::max (1, count);

        if (v < mean + delta || i - last < minGap)
            continue;

        peaks.push_back ({ i, v });
        last = i;
    }

    // Fuerza relativa a los golpes más claros del archivo
    std::vector<float> peakValues;

    for (auto& p : peaks)
        peakValues.push_back (p.second);

    std::sort (peakValues.begin(), peakValues.end());
    const float ref = peakValues.empty() ? 1.0f : peakValues[(size_t) (peakValues.size() * 9 / 10)];

    // 3) Posición exacta de cada golpe
    for (auto& p : peaks)
    {
        // El flujo sube cuando el golpe entra en la mitad del marco
        const int64_t approx = (int64_t) p.first * hop;
        Transient t;
        float sharpness = 0.0f;
        t.position = std::max<int64_t> (0, refineOnset (reader, approx, result->sampleRate, tmp, scratch, sharpness));
        t.strength = std::clamp (p.second / std::max (1.0e-9f, ref), 0.0f, 1.0f);

        // Percusivo: cuánta energía nueva aparece en los agudos (los golpes son de banda ancha)
        float all = 0.0f, high = 0.0f;

        for (int j = std::max (0, p.first - 1); j <= std::min (numFrames - 1, p.first + 1); ++j)
        {
            all += flux[(size_t) j];
            high += highFlux[(size_t) j];
        }

        const float hf = all > 0.0f ? high / all : 0.0f;
        t.percussive = std::clamp ((sharpness - 6.0f) / 18.0f, 0.0f, 1.0f) * std::clamp (hf * 2.0f, 0.0f, 1.0f);

        if (! result->transients.empty() && t.position <= result->transients.back().position)
            continue;

        result->transients.push_back (t);
    }

    computeStrongSpaced (*result);
    result->ready.store (true, std::memory_order_release);
    return result;
}

//==============================================================================
std::shared_ptr<TransientAnalysis> requestTransientAnalysis (const std::string& pathUtf8)
{
    if (pathUtf8.empty())
        return {};

    return TransientCache::getInstance().get (juce::File (juce::String::fromUTF8 (pathUtf8.c_str())));
}

bool waitForTransientAnalysis (const std::shared_ptr<TransientAnalysis>& a, int timeoutMs)
{
    return TransientCache::waitUntilReady (a, timeoutMs);
}

//==============================================================================
TransientCache& TransientCache::getInstance()
{
    static TransientCache cache;
    return cache;
}

TransientCache::TransientCache() = default;

TransientCache::~TransientCache()
{
    pool.removeAllJobs (true, 10000);
}

void TransientCache::stopAll()
{
    {
        std::lock_guard<std::mutex> sl (lock);
        readerFactory = nullptr;
    }

    pool.removeAllJobs (true, 20000);
}

void TransientCache::setReaderFactory (std::function<std::unique_ptr<juce::AudioFormatReader> (const juce::File&)> f)
{
    std::lock_guard<std::mutex> sl (lock);
    readerFactory = std::move (f);
}

std::shared_ptr<TransientAnalysis> TransientCache::get (const juce::File& file)
{
    const auto key = file.getFullPathName() + "|" + juce::String (file.getLastModificationTime().toMilliseconds())
                       + "|" + juce::String (file.getSize());

    std::lock_guard<std::mutex> sl (lock);

    if (auto it = entries.find (key); it != entries.end())
        return it->second;

    auto entry = std::make_shared<TransientAnalysis>();
    entries[key] = entry;
    auto factory = readerFactory;

    pool.addJob ([this, file, entry, factory]
    {
        std::unique_ptr<juce::AudioFormatReader> reader;

        if (factory)
            reader = factory (file);

        if (reader == nullptr)
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            reader.reset (fm.createReaderFor (file));
        }

        if (reader != nullptr)
        {
            auto result = analyseTransients (*reader);
            entry->sampleRate = result->sampleRate;
            entry->transients = std::move (result->transients);
            entry->strongSpaced = std::move (result->strongSpaced);
        }

        entry->ready.store (true, std::memory_order_release);

        if (juce::MessageManager::getInstanceWithoutCreating() == nullptr)
            return;

        juce::MessageManager::callAsync ([file]
        {
            auto& cache = TransientCache::getInstance();

            if (cache.onAnalysisFinished)
                cache.onAnalysisFinished (file);
        });
    });

    return entry;
}

bool TransientCache::waitUntilReady (const std::shared_ptr<TransientAnalysis>& a, int timeoutMs)
{
    if (a == nullptr)
        return false;

    const auto end = juce::Time::getMillisecondCounter() + (juce::uint32) timeoutMs;

    while (! a->ready.load (std::memory_order_acquire))
    {
        if (juce::Time::getMillisecondCounter() > end)
            return false;

        juce::Thread::sleep (5);
    }

    return true;
}
}
