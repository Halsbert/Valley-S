/*
    Valley S. · lector de Tracktion para los modos de warp propios (Beats, Texture y
    Complex Pro).

    OJO: este archivo se incluye DENTRO de tracktion_WaveNode.cpp (namespace
    tracktion::engine), justo después de sus lectores (lo hace el parche de
    cmake/PatchTracktion.cmake). Por eso puede usar AudioReader, ResamplerReader,
    TimeStretchReaderBase, WarpMap y tempo::Sequence.

    Sustituye a la cadena de Tracktion «warp → remuestreo → estirado → tono» por un
    solo paso: sabe en cada instante qué punto del original debe sonar (marcadores de
    warp, tempo del proyecto y bucles ya resueltos) y el motor del modo fabrica el
    sonido a partir de ahí.
*/

class ValleyStretchCore final  : public ResamplerReader
{
public:
    ValleyStretchCore (std::unique_ptr<AudioReader> input, const std::optional<WarpMap>& warp, TimeRange loop,
                       BeatRange loopBeats, double outputRate, int mode,
                       const TimeStretcher::ElastiqueProOptions& options,
                       const AudioFile& file, std::shared_ptr<tempo::Sequence> fileTempo, bool offline)
        : ResamplerReader (std::move (input)),
          outRate (outputRate), loopRange (loop), tempoSeq (std::move (fileTempo))
    {
        srcRate = source->getSampleRate();
        numChannels = (int) source->getNumChannels();

        // Bucle de un clip con tempo (en tiempos): Tracktion ya da cada posición dentro del
        // bucle y salta al inicio en cada vuelta. Sabiendo dónde está, esa vuelta se toma
        // como lo que es (seguir tocando) y no como un salto: sin cortes ni bajones.
        if (loopRange.isEmpty() && ! loopBeats.isEmpty() && tempoSeq != nullptr)
        {
            const auto s = tempoSeq->toTime (loopBeats.getStart());
            const auto e = tempoSeq->toTime (loopBeats.getEnd());

            if (e > s)
            {
                loopRange = { s, e };
                loopIsWrapped = true;
            }
        }

        if (warp && warp->size() > 1)
        {
            map = *warp;
            std::sort (map.begin(), map.end(), [] (const WarpPoint& a, const WarpPoint& b) { return a.warpTime < b.warpTime; });
        }

        // El bucle en muestras del original: el motor recibe posiciones desenrolladas
        // y la lectura del archivo da la vuelta sola (Adapter)
        if (! loopRange.isEmpty())
        {
            const auto ls = (int64_t) std::llround (warpToSource (loopRange.getStart().inSeconds()) * srcRate);
            const auto le = (int64_t) std::llround (warpToSource (loopRange.getEnd().inSeconds()) * srcRate);

            if (le - ls >= 64)
            {
                loopView.active = true;
                loopView.start = ls;
                loopView.length = le - ls;
            }
        }

        adapter.owner = this;
        adapter.length = file.getLengthInSamples();
        grid.owner = this;

        auto params = ::valley::stretch::Params::fromString (options.custom.toStdString());
        params.mode = mode;

        // Groove (solo en clips con tempo): el contenido se desplaza hacia la plantilla
        if (! params.groove.empty() && params.grooveAmount > 0.0 && tempoSeq != nullptr && file.engine != nullptr)
        {
            if (auto* gt = file.engine->getGrooveTemplateManager().getTemplateByName (juce::String::fromUTF8 (params.groove.c_str())))
            {
                groove = std::make_unique<GrooveTemplate> (*gt);
                grooveStrength = (float) (params.grooveAmount / 100.0);
            }
        }

        ::valley::stretch::Context ctx;
        ctx.source = &adapter;
        ctx.outputSampleRate = outRate;
        ctx.maxBlockSize = 4096;
        ctx.params = params;
        ctx.offline = offline;
        ctx.loop = loopView;
        ctx.transients = ::valley::stretch::requestTransientAnalysis (file.getFile().getFullPathName().toStdString());

        // Al exportar, el análisis tiene que estar (el resultado no puede depender de la prisa)
        if (offline)
            ::valley::stretch::waitForTransientAnalysis (ctx.transients, 30000);

        if (tempoSeq != nullptr)
            ctx.grid = &grid;

        for (auto& p : map)
            ctx.markers.push_back (p.sourceTime.inSeconds() * srcRate);

        engine = ::valley::stretch::createEngine (mode);
        engine->prepare (ctx);
    }

    //==============================================================================
    double getSampleRate() override                 { return outRate; }

    SampleCount getPosition() override
    {
        // Hacia fuera, la posición dentro del bucle (como la da Tracktion)
        if (loopIsWrapped)
        {
            const double ls = loopRange.getStart().inSeconds() * outRate;
            const double ll = loopRange.getLength().inSeconds() * outRate;
            double m = std::fmod (readPos - ls, ll);

            if (m < 0.0)
                m += ll;

            return (SampleCount) std::llround (ls + m);
        }

        return (SampleCount) std::llround (readPos);
    }

    void setPosition (TimePosition t) override      { setPosition (toSamples (t, outRate)); }
    void reset() override                           {}

    void setPosition (SampleCount t) override
    {
        // Como TimeStretchReader: los saltos pequeños son redondeos de bloque, no saltos
        if (std::abs ((double) t - readPos) <= 10.0)
            return;

        // Vuelta del bucle (o cualquier salto a la misma posición del bucle): se sigue
        // tocando como si nada; la posición interna sigue de largo (desenrollada)
        if (loopIsWrapped)
        {
            const double ll = loopRange.getLength().inSeconds() * outRate;

            if (ll > 100.0)
            {
                double d = std::fmod ((double) t - readPos, ll);

                if (d < 0.0)
                    d += ll;

                if (d <= 10.0 || ll - d <= 10.0)
                    return;
            }
        }

        readPos = (double) t;
        engine->reset();
        ::valley::stretch::debugCounters().resets++;
    }

    void setSpeedRatio (double newSpeed) override             { speed = newSpeed; }
    void setGains (float leftGain, float rightGain) override  { gains[0] = leftGain; gains[1] = rightGain; }
    void setPitchSemitones (double st)                        { semitones = st; }

    bool readSamples (choc::buffer::ChannelArrayView<float>& destBuffer) override
    {
        const auto numFrames = (int) destBuffer.getNumFrames();
        const auto numCh = std::min (8, (int) destBuffer.getNumChannels());
        float* outs[8] = {};

        for (int c = 0; c < numCh; ++c)
            outs[c] = destBuffer.getChannel ((choc::buffer::ChannelCount) c).data.data;

        adapter.allOk = true;
        Positions positions (*this);
        const auto t0 = std::chrono::steady_clock::now();
        engine->process (positions, std::pow (2.0, semitones / 12.0), outs, numCh, numFrames);

        if (auto& d = ::valley::stretch::debugCounters(); d.enabled)
        {
            const float ms = std::chrono::duration<float, std::milli> (std::chrono::steady_clock::now() - t0).count();
            d.blocks++;

            if (ms > d.worstMs.load())
                d.worstMs = ms;

            if (! adapter.allOk)
                d.failedReads++;

            float pk = 0.0f;

            for (int c = 0; c < numCh; ++c)
                for (int i = 0; i < numFrames; ++i)
                    pk = std::max (pk, std::abs (outs[c][i]));

            if (pk > d.peak.load())
                d.peak = pk;
        }

        for (int c = 0; c < numCh; ++c)
        {
            const float g = gains[c & 1];

            if (g != 1.0f)
                for (int i = 0; i < numFrames; ++i)
                    outs[c][i] *= g;
        }

        readPos += numFrames * speed;
        return adapter.allOk;
    }

private:
    //==============================================================================
    /** El original, leído a trozos del caché de archivos de Tracktion. */
    struct Adapter  : ::valley::stretch::Source
    {
        ValleyStretchCore* owner = nullptr;
        int64_t length = 0;
        bool allOk = true;

        int getNumChannels() const override         { return owner->numChannels; }
        double getSampleRate() const override        { return owner->srcRate; }
        int64_t getLengthInSamples() const override  { return length; }

        bool read (int64_t start, int numFrames, float* const* dest) override
        {
            const auto& loop = owner->loopView;

            if (! loop.active)
                return readFile (start, numFrames, dest, 0);

            // Posición desenrollada: se lee vuelta a vuelta dentro del bucle
            bool ok = true;

            for (int done = 0; done < numFrames;)
            {
                const int64_t x = start + done;
                int64_t k = (x - loop.start) / loop.length;

                if ((x - loop.start) % loop.length != 0 && x < loop.start)
                    --k;

                const int64_t filePos = x - k * loop.length;
                const int n = (int) std::min<int64_t> (numFrames - done, loop.start + loop.length - filePos);
                ok = readFile (filePos, n, dest, done) && ok;
                done += n;
            }

            return ok;
        }

        /** Lee del archivo tal cual (fuera de él, ceros). */
        bool readFile (int64_t start, int numFrames, float* const* destBase, int destOffset)
        {
            const int numCh = std::min (8, owner->numChannels);
            float* dest[8] = {};

            for (int c = 0; c < numCh; ++c)
                dest[c] = destBase[c] + destOffset;

            bool ok = true;
            int offset = 0;

            if (start < 0)
            {
                const int z = (int) std::min<int64_t> (numFrames, -start);

                for (int c = 0; c < numCh; ++c)
                    std::fill (dest[c], dest[c] + z, 0.0f);

                offset = z;
                start += z;
            }

            const int remaining = numFrames - offset;

            if (remaining <= 0)
                return true;

            const int valid = (int) std::clamp<int64_t> (length - start, 0, remaining);

            // El caché de Tracktion no acepta lecturas de más de 48000 muestras de golpe
            for (int done = 0; done < valid;)
            {
                const int n = std::min (valid - done, 32768);
                float* ptrs[8] = {};

                for (int c = 0; c < numCh; ++c)
                    ptrs[c] = dest[c] + offset + done;

                owner->source->setPosition ((SampleCount) (start + done));
                auto view = choc::buffer::createChannelArrayView (ptrs, (choc::buffer::ChannelCount) numCh,
                                                                  (choc::buffer::FrameCount) n);

                if (! owner->source->readSamples (view))
                {
                    allOk = false;
                    ok = false;
                }

                done += n;
            }

            for (int c = 0; c < numCh; ++c)
                std::fill (dest[c] + offset + valid, dest[c] + numFrames, 0.0f);

            return ok;
        }
    };

    /** Posición del original para cada muestra del bloque (desenrollada si hay bucle). */
    struct Positions  : ::valley::stretch::PositionMap
    {
        explicit Positions (const ValleyStretchCore& o) : owner (o) {}
        double sourcePosition (double outputOffset) const override   { return owner.positionFor (outputOffset); }
        const ValleyStretchCore& owner;
    };

    /** Rejilla de tiempos del original (Preservar 1/16…): tempo del archivo + warp. */
    struct Grid  : ::valley::stretch::GridProvider
    {
        ValleyStretchCore* owner = nullptr;

        bool gridSegmentAt (double sourcePos, double gridBeats, double& start, double& end) const override
        {
            if (owner->tempoSeq == nullptr || gridBeats <= 0.0)
                return false;

            const double w = owner->sourceToWarp (sourcePos / owner->srcRate);
            const double beats = owner->tempoSeq->toBeats (TimePosition::fromSeconds (w)).inBeats();
            const double k = std::floor (beats / gridBeats + 1.0e-9);
            const double w0 = owner->tempoSeq->toTime (BeatPosition::fromBeats (k * gridBeats)).inSeconds();
            const double w1 = owner->tempoSeq->toTime (BeatPosition::fromBeats ((k + 1.0) * gridBeats)).inSeconds();
            start = owner->warpToSource (w0) * owner->srcRate;
            end = owner->warpToSource (w1) * owner->srcRate;
            return end > start;
        }
    };

    //==============================================================================
    double positionFor (double outputOffset) const
    {
        const double w = (readPos + outputOffset * speed) / outRate;

        // Bucle. Clips sin tempo: la posición 0 es el inicio del bucle (como LoopReader).
        // Clips con tempo: la posición de partida ya está dentro del bucle.
        // Lo que viene después del final es la vuelta siguiente: se devuelve desenrollado
        // (sigue de largo) y el Adapter lee del archivo dando la vuelta.
        if (! loopRange.isEmpty())
        {
            const double ls = loopRange.getStart().inSeconds();
            const double ll = loopRange.getLength().inSeconds();
            const double origin = loopIsWrapped ? ls : 0.0;
            const double k = std::floor ((w - origin) / ll);
            const double inLoop = ls + (w - origin - k * ll);
            const double filePos = warpToSource (ungroove (inLoop)) * srcRate;

            return loopView.active ? filePos + k * (double) loopView.length : filePos;
        }

        return warpToSource (ungroove (w)) * srcRate;
    }

    /** Con groove: qué parte del audio suena ahora (la que el groove trae a este instante). */
    double ungroove (double w) const
    {
        if (groove == nullptr)
            return w;

        const double b = tempoSeq->toBeats (TimePosition::fromSeconds (w)).inBeats();
        double x = b;

        for (int i = 0; i < 4; ++i)
            x -= groove->beatsTimeToGroovyTime (BeatPosition::fromBeats (x), grooveStrength).inBeats() - b;

        return tempoSeq->toTime (BeatPosition::fromBeats (x)).inSeconds();
    }

    /** Tiempo «warpeado» (rejilla del clip) → tiempo del original. */
    double warpToSource (double w) const
    {
        if (map.size() < 2)
            return w;

        if (w <= map.front().warpTime.inSeconds())
            return map.front().sourceTime.inSeconds() + (w - map.front().warpTime.inSeconds());

        if (w >= map.back().warpTime.inSeconds())
            return map.back().sourceTime.inSeconds() + (w - map.back().warpTime.inSeconds());

        auto it = std::upper_bound (map.begin(), map.end(), w,
                                    [] (double t, const WarpPoint& p) { return t < p.warpTime.inSeconds(); });
        const auto& b = *it;
        const auto& a = *std::prev (it);
        const double wa = a.warpTime.inSeconds(), wb = b.warpTime.inSeconds();
        const double sa = a.sourceTime.inSeconds(), sb = b.sourceTime.inSeconds();
        return wb > wa ? sa + (sb - sa) * (w - wa) / (wb - wa) : sa;
    }

    double sourceToWarp (double s) const
    {
        if (map.size() < 2)
            return s;

        if (s <= map.front().sourceTime.inSeconds())
            return map.front().warpTime.inSeconds() + (s - map.front().sourceTime.inSeconds());

        if (s >= map.back().sourceTime.inSeconds())
            return map.back().warpTime.inSeconds() + (s - map.back().sourceTime.inSeconds());

        for (size_t i = 1; i < map.size(); ++i)
        {
            const double sb = map[i].sourceTime.inSeconds();

            if (s <= sb)
            {
                const double sa = map[i - 1].sourceTime.inSeconds();
                const double wa = map[i - 1].warpTime.inSeconds(), wb = map[i].warpTime.inSeconds();
                return sb > sa ? wa + (wb - wa) * (s - sa) / (sb - sa) : wa;
            }
        }

        return s;
    }

    //==============================================================================
    double outRate = 44100.0, srcRate = 44100.0, readPos = 0.0, speed = 1.0, semitones = 0.0;
    int numChannels = 2;
    bool loopIsWrapped = false;
    float gains[2] = { 1.0f, 1.0f };
    TimeRange loopRange;
    ::valley::stretch::LoopView loopView;
    WarpMap map;
    std::shared_ptr<tempo::Sequence> tempoSeq;
    std::unique_ptr<GrooveTemplate> groove;
    float grooveStrength = 1.0f;
    Adapter adapter;
    Grid grid;
    std::unique_ptr<::valley::stretch::Engine> engine;
};

/** Lo que ve el resto de la cadena de Tracktion: un estirador al que se le da velocidad y tono. */
class ValleyStretchFront final  : public TimeStretchReaderBase
{
public:
    explicit ValleyStretchFront (std::unique_ptr<ValleyStretchCore> c)
        : TimeStretchReaderBase (std::move (c)),
          core (static_cast<ValleyStretchCore*> (source.get()))
    {
    }

    void setSpeed (double speedRatio) override   { core->setSpeedRatio (speedRatio); }
    void setPitch (double semitones) override    { core->setPitchSemitones (semitones); }

private:
    ValleyStretchCore* core;
};

inline std::unique_ptr<TimeStretchReaderBase> makeValleyStretchReader (std::unique_ptr<AudioFileCacheReader> reader,
                                                                       const std::optional<WarpMap>& warp,
                                                                       TimeRange loop, BeatRange loopBeats,
                                                                       double outputRate, int mode,
                                                                       const TimeStretcher::ElastiqueProOptions& options,
                                                                       const AudioFile& file,
                                                                       std::shared_ptr<tempo::Sequence> fileTempo,
                                                                       bool offline, ResamplerReader*& gainsReader)
{
    auto core = std::make_unique<ValleyStretchCore> (std::move (reader), warp, loop, loopBeats, outputRate, mode,
                                                     options, file, std::move (fileTempo), offline);
    gainsReader = core.get();
    return std::make_unique<ValleyStretchFront> (std::move (core));
}
