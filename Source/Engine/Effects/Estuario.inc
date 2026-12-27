// Dentro del espacio anónimo de Effects.cpp.
class Estuario final : public Effect, public ImpulseEditor, public kick::SampleUser
{
    using Conv = juce::dsp::Convolution;
    struct Request
    {
        juce::AudioBuffer<float> data;
        double sr = 0;
        Request* next = nullptr;
    };
    std::atomic<Request*> pending { nullptr }, retired { nullptr };
    std::atomic<bool> ping { false };
    Conv convolution { Conv::NonUniform { 256 } };
    juce::AudioBuffer<float> wet, predelay, direct;
    std::shared_ptr<const kick::Sample> source;
    juce::String sourceId;
    const juce::Identifier irKey { "estuarioSource" };

    struct Line
    {
        std::vector<float> data;
        int pos = 0;
        float low = 0;
        double phase = 0;
    };
    std::array<Line, 8> lines;
    int prePos = 0;
    float bass[2] {}, treble[2] {}, hold = 0, series = 0, size = 1, pre = 0;
    enum { route, blend, delayMs, room, decay, damping, motion, lowCut, highCut, width, freeze, mix };

public:
    VALLEY_EFFECT_NAMES ("Estuario", "valleyEstuario")
    explicit Estuario (te::PluginCreationInfo info) : Effect (info, {
        choice ("esRoute", "Ruta", { "Paralelo", "Serie" }, 0),
        p ("esBlend", "IR / Cola", 0, 100, 54, Unit::percent),
        p ("esPre", "Pre-delay", 0, 300, 16, Unit::ms, 50),
        p ("esSize", "Sala", 35, 185, 100, Unit::percent),
        p ("esTail", "Cola (s)", 0.15f, 24, 3.2f, Unit::plain, 3),
        p ("esDamp", "Amort.", 400, 20000, 6400, Unit::hz, 4500),
        p ("esMod", "Movimiento", 0, 100, 18, Unit::percent),
        p ("esHP", "Corte bajo", 20, 2000, 92, Unit::hz, 200),
        p ("esLP", "Corte alto", 1000, 20000, 15800, Unit::hz, 7000),
        p ("esWidth", "Anchura", 0, 160, 105, Unit::percent),
        p ("esHold", "Freeze", 0, 1, 0, Unit::toggle),
        p ("esMix", "Mezcla", 0, 100, 29, Unit::percent) })
    {
        refreshIR();
    }

    ~Estuario() override
    {
        delete pending.exchange (nullptr);
        collect();
    }

    juce::StringArray getSampleIds() const override
    {
        return sourceId.isEmpty() ? juce::StringArray{} : juce::StringArray { sourceId };
    }

    bool setImpulse (const AudioPiece& piece, juce::String& error) override
    {
        float peak = 0;
        for (auto* ch : { &piece.left, &piece.right })
            for (float v : *ch)
                if (std::isfinite (v)) peak = std::max (peak, std::abs (v));

        if (peak < 1.e-7f || piece.isEmpty() || piece.seconds() > 8.001 || ! (piece.sampleRate > 0))
        {
            error = txt ("Elige un fragmento con señal de hasta 8 segundos.");
            return false;
        }
        auto id = piece.makeId();
        if (! kick::SampleStore::get().add (id, piece.left, piece.right, piece.sampleRate))
        {
            error = txt ("No se ha podido guardar el impulso en Muestras.");
            return false;
        }
        commitIR (id, piece.name, 0, 1, false);
        return true;
    }

    void resetImpulse() override { commitIR ({}, {}, 0, 1, false); }
    void audition() override { ping.store (true); }
    void editImpulse (float a, float b, bool flip) override { commitIR (sourceId, label, a, b, flip); }

    void restorePluginStateFromValueTree (const juce::ValueTree& v) override
    {
        Effect::restorePluginStateFromValueTree (v);
        state.setProperty (irKey, v.getProperty (irKey, ""), nullptr);
    }

    void valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& key) override
    {
        if (v == state && key == irKey) refreshIR();
        te::Plugin::valueTreePropertyChanged (v, key);
    }

private:
    void commitIR (juce::String id, juce::String name, float a, float b, bool flip)
    {
        getUndoManager()->beginNewTransaction (txt ("Editar impulso de Estuario"));
        state.setProperty (irKey, id + "|" + juce::String (a, 7) + "|" + juce::String (b, 7)
                         + "|" + (flip ? "1" : "0") + "|" + name.replaceCharacter ('|', '-'), getUndoManager());
    }

    static std::shared_ptr<kick::Sample> chamber()
    {
        auto s = std::make_shared<kick::Sample>();
        s->sr = 48000;
        juce::Random rng (8179);
        for (auto* ch : { &s->L, &s->R })
        {
            ch->resize (24000);
            float air = 0;
            for (int i = 0; i < 24000; ++i)
            {
                air += 0.48f * (rng.nextFloat() - 0.5f - air);
                (*ch)[i] = air * std::exp (-i / 3520.f) * std::min (1.f, i / 720.f);
            }
            for (int i : { 180, 428, 647, 982, 1293, 1774 })
                (*ch)[i + rng.nextInt (85)] += 1.4f - i / 1800.f;
        }
        return s;
    }

    void refreshIR()
    {
        collect();
        auto fields = juce::StringArray::fromTokens (state[irKey].toString(), "|", "");
        auto id = fields[0];
        if (! source || id != sourceId || missing)
        {
            sourceId = id;
            source = id.isEmpty() ? chamber() : kick::SampleStore::get().load (id,
                edit.editFileRetriever ? kick::SampleStore::projectSamples (edit.editFileRetriever()) : juce::File());
        }
        label = id.isEmpty() ? txt ("Cámara de madera") : fields[4];
        missing = ! source || source->L.empty() || ! (source->sr > 0);
        begin = juce::jlimit (0.f, 0.999f, fields[1].getFloatValue());
        end = juce::jlimit (begin + 0.001f, 1.f, fields.size() >= 3 ? fields[2].getFloatValue() : 1.f);
        reversed = fields[3] == "1";

        auto req = std::make_unique<Request>();
        peaks.fill (0);
        peaksR.fill (0);
        duration = 0;
        if (missing)
        {
            req->sr = 48000;
            req->data.setSize (1, 32);
            req->data.clear();
        }
        else
        {
            req->sr = source->sr;
            const int n = (int) source->L.size();
            duration = n / req->sr;
            const int offset = juce::jlimit (0, n-1, (int) (n * begin));
            const int len = juce::jlimit (offset+1, n, juce::roundToInt (n * end)) - offset;
            req->data.setSize (source->R.empty() ? 1 : 2, len);
            float peak = 1.e-8f;
            for (int c = 0; c < req->data.getNumChannels(); ++c)
            {
                auto& samples = c ? source->R : source->L;
                for (int i = 0; i < n; ++i)
                {
                    auto& bin = (c ? peaksR : peaks)[(size_t) i * peaks.size() / (size_t) n];
                    bin = std::max (bin, std::abs (samples[i]));
                    peak = std::max (peak, bin);
                }
                auto* out = req->data.getWritePointer (c);
                for (int i = 0; i < len; ++i)
                    out[i] = samples[offset + (reversed ? len-1-i : i)];
                const int fade = std::min (len / 8, (int) (req->sr * 0.004));
                if (fade > 0) req->data.applyGainRamp (c, len-fade, fade, 1.f, 0.f);
            }
            if (source->R.empty()) peaksR = peaks;
            for (auto* values : { &peaks, &peaksR })
                for (auto& x : *values) x = std::sqrt (x / peak);
        }
        delete pending.exchange (req.release());
    }

    void collect()
    {
        auto* r = retired.exchange (nullptr);
        while (r) { auto* next = r->next; delete r; r = next; }
    }

    // Un productor de audio. JUCE monta y funde la convolución en segundo plano.
    // El hilo de mensajes recupera la memoria de la solicitud.
    void acceptIR()
    {
        if (auto* r = pending.exchange (nullptr))
        {
            convolution.loadImpulseResponse (std::move (r->data), r->sr, Conv::Stereo::yes,
                                              Conv::Trim::no, Conv::Normalise::yes);
            r->next = retired.load();
            while (! retired.compare_exchange_weak (r->next, r)) {}
        }
    }

    bool canSleep() const override { return ! isOn (freeze) && ! ping.load() && ! pending.load(); }
    double tailSeconds() const override { return 8.4 + value (decay) * 1.5; }

    void prepare (double sr, int block) override
    {
        acceptIR();
        convolution.prepare ({ sr, (juce::uint32) block, 2 });
        wet.setSize (2, block);
        direct.setSize (2, block);
        predelay.setSize (2, (int) (sr * 0.31) + 4);
        for (auto& line : lines) line.data.resize ((size_t) (sr * 0.14) + 8);
        clear();
    }

    void clear() override
    {
        convolution.reset();
        meter[0] = meter[1] = 0.f;
        predelay.clear();
        prePos = 0;
        pre = value (delayMs) * 0.001f * (float) rate;
        size = value (room) * 0.01f;
        hold = isOn (freeze) ? 1.f : 0.f;
        series = isOn (route) ? 1.f : 0.f;
        for (int c = 0; c < 2; ++c) bass[c] = treble[c] = 0;
        for (auto& line : lines)
        {
            std::fill (line.data.begin(), line.data.end(), 0.f);
            line.pos = 0;
            line.low = 0;
            line.phase = 0;
        }
    }

    void process (float* l, float* r, int n, const BlockInfo&) override
    {
        juce::ScopedNoDenormals noDenormals;
        acceptIR();
        const float sr = (float) rate;
        const float glide = 1.f - std::exp (-1.f / (0.025f * sr));
        const float targetPre = value (delayMs) * sr * 0.001f;
        const int cap = predelay.getNumSamples();
        const bool test = ping.exchange (false);
        for (int i = 0; i < n; ++i)
        {
            pre += glide * (targetPre - pre);
            const int a = (prePos + cap - (int) pre) % cap, b = a ? a - 1 : cap - 1;
            for (int c = 0; c < 2; ++c)
            {
                auto* buf = predelay.getWritePointer (c);
                buf[prePos] = c ? r[i] : l[i];
                wet.setSample (c, i, buf[a] + (pre - (int) pre) * (buf[b] - buf[a])
                                    + (test && i == 0 ? 0.22f : 0.f));
            }
            prePos = (prePos + 1) % cap;
        }
        // La entrada del algoritmo en paralelo es la señal con pre-delay.
        auto block = juce::dsp::AudioBlock<float> (wet).getSubBlock (0, (size_t) n);
        for (int c = 0; c < 2; ++c) direct.copyFrom (c, 0, wet, c, 0, n);
        convolution.process (juce::dsp::ProcessContextReplacing<float> (block));

        const auto pole = [sr] (float hz) { return 1.f - std::exp (-6.2831853f * hz / sr); };
        const float damp = pole (value (damping)), hp = pole (value (lowCut)), lp = pole (value (highCut));
        const float amount = value (mix) * 0.01f, balance = value (blend) * 0.01f;
        const float spread = value (width) * 0.01f, depth = value (motion) * 0.000018f * sr;
        const float targetRoom = value (room) * 0.01f;
        const float targetHold = isOn (freeze) ? 1.f : 0.f, targetRoute = isOn (route) ? 1.f : 0.f;
        constexpr float times[] { .0197f,.0239f,.0293f,.0329f,.0371f,.0419f,.0487f,.0533f };
        float gains[8];
        for (int j = 0; j < 8; ++j)
            gains[j] = std::exp (-6.907755f * times[j] * size / value (decay));

        auto pos = cursor.load (std::memory_order_relaxed);
        float peakL = 0, peakR = 0;
        for (int i = 0; i < n; ++i)
        {
            hold += glide * (targetHold - hold);
            if (std::abs (targetHold - hold) < 0.0002f) hold = targetHold;
            series += glide * (targetRoute - series);
            size += glide * (targetRoom - size);
            float taps[8], sum = 0, out[2] {};
            for (int j = 0; j < 8; ++j)
            {
                auto& line = lines[j];
                const int len = (int) line.data.size();
                const float nominal = times[j] * size * sr;
                const float delay = nominal + hold * (std::round (nominal) - nominal)
                                    + depth * (1-hold) * (float) std::sin (line.phase);
                line.phase += twoPi * (0.13 + 0.053 * j) / rate;
                if (line.phase >= twoPi) line.phase -= twoPi;
                const int a = (line.pos + len - (int) delay) % len;
                const int b = a ? a-1 : len-1;
                const float tap = line.data[a] + (delay - (int) delay) * (line.data[b] - line.data[a]);
                line.low += damp * (tap - line.low);
                taps[j] = (1-hold) * gains[j] * line.low + hold * tap;
                sum += taps[j];
                out[j & 1] += (j & 2 ? -tap : tap) * 0.38f;
            }
            // Reflexión de Householder de ocho vías. En Freeze se cierra la entrada.
            for (int j = 0; j < 8; ++j)
            {
                auto& line = lines[j];
                const int c = j & 1;
                const float in = (1-series) * direct.getSample (c, i) + series * wet.getSample (c, i) * 4.f;
                line.data[line.pos] = taps[j] - 0.25f * sum + in * (1-hold) * (j & 4 ? -0.32f : 0.32f);
                if (++line.pos == (int) line.data.size()) line.pos = 0;
            }
            for (int c = 0; c < 2; ++c)
            {
                const float x = 4.f * wet.getSample (c, i) * (1-balance) + out[c] * balance;
                bass[c] += hp * (x - bass[c]);
                treble[c] += lp * (x - bass[c] - treble[c]);
            }
            const float m = (treble[0]+treble[1]) * 0.5f, s = (treble[0]-treble[1]) * 0.5f * spread;
            trace[pos++ & 2047u].store (m, std::memory_order_relaxed);
            l[i] += amount * (m + s - l[i]);
            r[i] += amount * (m - s - r[i]);
            peakL = std::max (peakL, std::abs (l[i]));
            peakR = std::max (peakR, std::abs (r[i]));
        }
        const float fall = std::exp (-n / (0.18f * sr));
        meter[0].store (std::max (peakL, meter[0].load() * fall));
        meter[1].store (std::max (peakR, meter[1].load() * fall));
        traceRate.store (sr);
        cursor.store (pos, std::memory_order_release);
    }
};
