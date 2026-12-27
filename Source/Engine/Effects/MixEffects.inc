// Efectos de mezcla: EQ Eight, Compressor, Glue Compressor, Delay, Saturator y Transient.
// (Se incluye dentro del espacio de nombres anónimo de Effects.cpp: usa sus utilidades.)

    //==============================================================================
    /** Biquad (RBJ) en forma directa transpuesta, estéreo. */
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1[2] {}, z2[2] {};

        void clear()   { z1[0] = z1[1] = z2[0] = z2[1] = 0.0; }

        inline float process (float x, int ch)
        {
            const double y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return (float) y;
        }

        /** Los dos canales a la vez, con el estado en variables locales (más rápido que muestra a muestra). */
        void processStereo (float* L, float* R, int n)
        {
            double zl1 = z1[0], zl2 = z2[0], zr1 = z1[1], zr2 = z2[1];

            for (int i = 0; i < n; ++i)
            {
                const double xl = L[i], xr = R[i];
                const double yl = b0 * xl + zl1;
                const double yr = b0 * xr + zr1;
                zl1 = b1 * xl - a1 * yl + zl2;
                zr1 = b1 * xr - a1 * yr + zr2;
                zl2 = b2 * xl - a2 * yl;
                zr2 = b2 * xr - a2 * yr;
                L[i] = (float) yl;
                R[i] = (float) yr;
            }

            // Sin restos diminutos (denormales) que frenan la CPU cuando la señal se apaga
            z1[0] = std::abs (zl1) < 1.0e-20 ? 0.0 : zl1;  z2[0] = std::abs (zl2) < 1.0e-20 ? 0.0 : zl2;
            z1[1] = std::abs (zr1) < 1.0e-20 ? 0.0 : zr1;  z2[1] = std::abs (zr2) < 1.0e-20 ? 0.0 : zr2;
        }

        /** Respuesta en módulo a una frecuencia. */
        double magnitude (double hz, double sr) const
        {
            const double w = twoPi * hz / sr;
            const std::complex<double> z = std::polar (1.0, -w), z2c = z * z;
            const auto num = b0 + b1 * z + b2 * z2c;
            const auto den = 1.0 + a1 * z + a2 * z2c;
            return std::abs (num / den);
        }
    };

    /** Tipos de banda de EQ Eight (como en Ableton). */
    enum EqType { lowCut48, lowCut12, lowShelf, bell, notch, highShelf, highCut12, highCut48 };

    const juce::StringArray eqTypeNames { "Corte graves 48", "Corte graves 12", "Estante graves", "Campana",
                                          "Notch", "Estante agudos", "Corte agudos 12", "Corte agudos 48" };

    /** Coeficientes de una etapa de la banda (las de 48 dB/oct usan 4 etapas Butterworth). */
    Biquad designStage (int type, double f, double gainDb, double q, double sr, int stage)
    {
        Biquad c;
        f = juce::jlimit (10.0, sr * 0.49, f);
        q = juce::jlimit (0.1, 18.0, q);
        const double w0 = twoPi * f / sr, cw = std::cos (w0), sw = std::sin (w0);
        const double A = std::pow (10.0, gainDb / 40.0);
        double b0 = 1, b1 = 0, b2 = 0, a0 = 1, a1 = 0, a2 = 0;

        static const double butter8[] = { 0.5098, 0.6013, 0.9000, 2.5629 };
        double qs = q;

        if (type == lowCut48 || type == highCut48)
            qs = butter8[stage] * (stage == 3 ? q / 0.7071 : 1.0);

        const double alpha = sw / (2.0 * qs);

        switch (type)
        {
            case lowCut48:
            case lowCut12:
                b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;

            case highCut48:
            case highCut12:
                b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;

            case notch:
                b0 = 1; b1 = -2 * cw; b2 = 1;
                a0 = 1 + alpha; a1 = -2 * cw; a2 = 1 - alpha;
                break;

            case lowShelf:
            case highShelf:
            {
                const double sq = 2 * std::sqrt (A) * alpha;
                const double s = type == lowShelf ? 1.0 : -1.0;
                b0 = A * ((A + 1) - s * (A - 1) * cw + sq);
                b1 = 2 * s * A * ((A - 1) - s * (A + 1) * cw);
                b2 = A * ((A + 1) - s * (A - 1) * cw - sq);
                a0 = (A + 1) + s * (A - 1) * cw + sq;
                a1 = -2 * s * ((A - 1) + s * (A + 1) * cw);
                a2 = (A + 1) + s * (A - 1) * cw - sq;
                break;
            }

            case bell:
            default:
                b0 = 1 + alpha * A; b1 = -2 * cw; b2 = 1 - alpha * A;
                a0 = 1 + alpha / A; a1 = -2 * cw; a2 = 1 - alpha / A;
                break;
        }

        c.b0 = b0 / a0; c.b1 = b1 / a0; c.b2 = b2 / a0;
        c.a1 = a1 / a0; c.a2 = a2 / a0;
        return c;
    }

    inline int eqStages (int type)   { return (type == lowCut48 || type == highCut48) ? 4 : 1; }

    std::vector<ParamSpec> eqSpecs()
    {
        std::vector<ParamSpec> s;
        static const float freqs[] = { 30.0f, 100.0f, 250.0f, 500.0f, 1000.0f, 2500.0f, 6000.0f, 16000.0f };
        static const int types[] = { lowCut48, lowShelf, bell, bell, bell, bell, highShelf, highCut12 };

        for (int b = 0; b < 8; ++b)
        {
            const auto n = juce::String (b + 1);
            auto mk = [] (juce::String id, juce::String name, float mn, float mx, float def, Unit u, float centre = 0.0f)
            {
                ParamSpec ps;
                ps.id = id; ps.name = name; ps.min = mn; ps.max = mx; ps.def = def; ps.unit = u; ps.centre = centre;
                return ps;
            };

            // Los cortes empiezan apagados (no cambian el sonido al ponerlo); las campanas, a 0 dB
            s.push_back (mk ("b" + n + "on", txt ("Banda ") + n, 0.0f, 1.0f, (b == 0 || b == 7) ? 0.0f : 1.0f, Unit::toggle));
            auto t = mk ("b" + n + "type", txt ("Tipo ") + n, 0.0f, 7.0f, (float) types[b], Unit::choice);
            t.choices = eqTypeNames;
            s.push_back (t);
            s.push_back (mk ("b" + n + "freq", txt ("Frecuencia ") + n, 20.0f, 20000.0f, freqs[b], Unit::hz, 1000.0f));
            s.push_back (mk ("b" + n + "gain", txt ("Ganancia ") + n, -15.0f, 15.0f, 0.0f, Unit::dB));
            s.push_back (mk ("b" + n + "q", "Q " + n, 0.1f, 18.0f, 0.71f, Unit::plain, 1.0f));
        }

        s.push_back (p ("out", "Salida", -12.0f, 12.0f, 0.0f, Unit::dB));
        return s;
    }

    /** Analizador: anillo de muestras (mono) que la pantalla lee sin bloquear el audio. */
    struct SpectrumTap
    {
        static constexpr int size = 8192;
        std::array<float, size> ring {};
        std::atomic<int> write { 0 };

        void push (const float* L, const float* R, int n)
        {
            int w = write.load (std::memory_order_relaxed);

            for (int i = 0; i < n; ++i)
            {
                ring[(size_t) w] = 0.5f * (L[i] + R[i]);
                w = (w + 1) & (size - 1);
            }

            write.store (w, std::memory_order_release);
        }

        int read (float* dest, int n) const
        {
            n = std::min (n, size);
            const int w = write.load (std::memory_order_acquire);

            for (int i = 0; i < n; ++i)
                dest[i] = ring[(size_t) ((w - n + i + size) & (size - 1))];

            return n;
        }
    };

    class EqEight final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("EQ Eight", "valleyEqEight")

        explicit EqEight (te::PluginCreationInfo info)  : Effect (info, eqSpecs()) {}

        void prepare (double, int) override   { clear(); }

        void clear() override
        {
            for (auto& band : stages)
                for (auto& st : band)
                    st.clear();
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            for (int b = 0; b < 8; ++b)
            {
                const int base = b * 5;
                auto& band = stages[(size_t) b];

                if (! isOn (base))
                {
                    lastType[(size_t) b] = -1;   // al volver a encenderla, empieza limpia
                    continue;
                }

                const int type = choiceOf (base + 1);
                const int ns = eqStages (type);
                const float f = value (base + 2), gain = value (base + 3), q = value (base + 4);

                if (lastType[(size_t) b] != type)
                {
                    for (auto& st : band)
                        st.clear();

                    lastType[(size_t) b] = type;
                    designed[(size_t) b] = {};
                }

                // Una campana o un estante a 0 dB no cambia el sonido: no se calcula (como en las EQ de
                // las DAW grandes; las bandas que no se tocan no gastan). Se limpia para empezar sin restos.
                if ((type == bell || type == lowShelf || type == highShelf) && std::abs (gain) < 0.005f)
                {
                    if (! designed[(size_t) b].idle)
                    {
                        band[0].clear();
                        designed[(size_t) b].idle = true;
                    }

                    continue;
                }

                // Coeficientes solo cuando cambian los mandos (no en cada bloque)
                auto& d = designed[(size_t) b];

                if (d.idle || d.f != f || d.gain != gain || d.q != q || d.rate != rate)
                {
                    for (int s = 0; s < ns; ++s)
                    {
                        auto c = designStage (type, f, gain, q, rate, s);
                        auto& st = band[(size_t) s];
                        st.b0 = c.b0; st.b1 = c.b1; st.b2 = c.b2; st.a1 = c.a1; st.a2 = c.a2;
                    }

                    d = { f, gain, q, rate, false };
                }

                for (int s = 0; s < ns; ++s)
                    band[(size_t) s].processStereo (L, R, n);
            }

            const float out = dbToGain (value (40), -100.0f);

            if (std::abs (out - 1.0f) > 1.0e-4f)
                for (int i = 0; i < n; ++i)
                {
                    L[i] *= out;
                    R[i] *= out;
                }

            tap.push (L, R, n);
        }

        /** Respuesta total (o de una banda) en dB, para la gráfica. */
        double responseDb (double hz, int onlyBand)
        {
            // Con el valor de los mandos: en silencio el efecto duerme y el suavizado no avanza
            const auto now = [this] (int i) { return getParam (i).getCurrentValue(); };
            double mag = 1.0;

            for (int b = 0; b < 8; ++b)
            {
                if (onlyBand >= 0 && b != onlyBand)
                    continue;

                const int base = b * 5;

                if (onlyBand < 0 && now (base) < 0.5f)
                    continue;

                const int type = juce::roundToInt (now (base + 1));

                for (int s = 0; s < eqStages (type); ++s)
                    mag *= designStage (type, now (base + 2), now (base + 3), now (base + 4), sampleRateForDisplay(), s)
                               .magnitude (hz, sampleRateForDisplay());
            }

            if (onlyBand < 0)
                mag *= dbToGain (now (40), -100.0f);

            return 20.0 * std::log10 (std::max (1.0e-6, mag));
        }

        double sampleRateForDisplay() const   { return rate > 0.0 ? rate : 48000.0; }

        SpectrumTap tap;

    private:
        struct Designed
        {
            float f = -1.0f, gain = 0.0f, q = 0.0f;
            double rate = 0.0;
            bool idle = false;
        };

        std::array<std::array<Biquad, 4>, 8> stages;
        std::array<int, 8> lastType { -1, -1, -1, -1, -1, -1, -1, -1 };
        std::array<Designed, 8> designed {};
    };

    //==============================================================================
    /** Detector y calculadora de ganancia comunes a los compresores. */
    struct GainComputer
    {
        /** Reducción (dB, <= 0) para un nivel en dB, con codo suave. */
        static float reduction (float levelDb, float thrDb, float ratio, float kneeDb)
        {
            const float over = levelDb - thrDb;
            const float slope = 1.0f - 1.0f / std::max (1.0f, ratio);

            if (kneeDb > 0.0f && std::abs (over) <= kneeDb * 0.5f)
            {
                const float x = over + kneeDb * 0.5f;
                return -slope * x * x / (2.0f * kneeDb);
            }

            return over > 0.0f ? -slope * over : 0.0f;
        }
    };

    class Compressor final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Compressor", "valleyCompressor")

        explicit Compressor (te::PluginCreationInfo info)
            : Effect (info, { p ("threshold", "Umbral", -60.0f, 0.0f, -18.0f, Unit::dB),
                              p ("ratio", "Ratio", 1.0f, 30.0f, 4.0f, Unit::ratio, 4.0f),
                              p ("attack", "Ataque", 0.05f, 200.0f, 10.0f, Unit::ms, 10.0f),
                              p ("release", "Liberación", 1.0f, 3000.0f, 100.0f, Unit::ms, 150.0f),
                              p ("knee", "Codo", 0.0f, 24.0f, 6.0f, Unit::dB),
                              p ("makeup", "Ganancia", -12.0f, 24.0f, 0.0f, Unit::dB),
                              choice ("mode", "Detector", { "Pico", "RMS" }, 0),
                              p ("schp", "Filtro SC", 20.0f, 1000.0f, 20.0f, Unit::hz, 120.0f),
                              p ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, Unit::percent) }) {}

        bool wantsSidechain() const override   { return true; }
        bool hasReductionMeter() const override  { return true; }

        void prepare (double, int) override   { clear(); }
        void clear() override                 { rms = 0.0f; grDb = 0.0f; hp[0] = hp[1] = 0.0f; hpIn[0] = hpIn[1] = 0.0f; }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            const float thr = value (0), ratio = value (1), knee = value (4);
            const float atk = onePoleCoef (value (2), rate), rel = onePoleCoef (value (3), rate);
            const float makeup = value (5);
            const bool useRms = choiceOf (6) == 1;
            const float schp = value (7);
            const float wet = value (8) / 100.0f;
            const float hpA = schp > 21.0f ? (float) std::exp (-twoPi * schp / rate) : 0.0f;   // filtro del detector (evita que el bombo bombee)
            const float rmsCoef = onePoleCoef (10.0, rate);
            const float makeupGain = fast::dbToGain (makeup);
            // Por debajo del codo no hay reducción: ni logaritmo ni exponencial (lo normal en una mezcla)
            const float quietLevel = fast::dbToGain (thr - knee * 0.5f);
            float maxGr = 0.0f;

            for (int i = 0; i < n; ++i)
            {
                // Detector: la propia señal o la de otra pista (sidechain)
                float dl = scL != nullptr ? scL[i] : L[i];
                float dr = scR != nullptr ? scR[i] : R[i];

                if (hpA > 0.0f)
                {
                    const float yl = hpA * (hp[0] + dl - hpIn[0]), yr = hpA * (hp[1] + dr - hpIn[1]);
                    hpIn[0] = dl; hpIn[1] = dr; hp[0] = yl; hp[1] = yr;
                    dl = yl; dr = yr;
                }

                float level = std::max (std::abs (dl), std::abs (dr));

                if (useRms)
                {
                    rms += (level * level - rms) * rmsCoef;
                    level = std::sqrt (rms) * 1.414f;
                }

                const float target = level > quietLevel ? GainComputer::reduction (fast::gainToDb (level, -120.0f), thr, ratio, knee) : 0.0f;
                grDb += (target - grDb) * (target < grDb ? atk : rel);
                maxGr = std::min (maxGr, grDb);

                const float g = grDb > -1.0e-4f ? makeupGain : fast::dbToGain (grDb + makeup);
                L[i] = L[i] * (1.0f - wet) + L[i] * g * wet;
                R[i] = R[i] * (1.0f - wet) + R[i] * g * wet;
            }

            setReduction (maxGr);
        }

    private:
        float rms = 0.0f, grDb = 0.0f, hp[2] {}, hpIn[2] {};
    };

    //==============================================================================
    /** Compresor de bus (estilo consola): pocos mandos, ataque y liberación por pasos, y liberación automática. */
    class GlueCompressor final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Glue Compressor", "valleyGlue")

        explicit GlueCompressor (te::PluginCreationInfo info)
            : Effect (info, { p ("threshold", "Umbral", -40.0f, 0.0f, -10.0f, Unit::dB),
                              choice ("ratio", "Ratio", { "2:1", "4:1", "10:1" }, 1),
                              choice ("attack", "Ataque", { "0,01 ms", "0,1 ms", "0,3 ms", "1 ms", "3 ms", "10 ms", "30 ms" }, 4),
                              choice ("release", "Liberación", { "0,1 s", "0,2 s", "0,4 s", "0,6 s", "0,8 s", "1,2 s", "Auto" }, 6),
                              p ("makeup", "Ganancia", 0.0f, 20.0f, 0.0f, Unit::dB),
                              p ("range", "Rango", -60.0f, 0.0f, -60.0f, Unit::dB),
                              p ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, Unit::percent),
                              p ("clip", "Soft clip", 0.0f, 1.0f, 0.0f, Unit::toggle) }) {}

        bool wantsSidechain() const override     { return true; }
        bool hasReductionMeter() const override  { return true; }

        void prepare (double, int) override   { clear(); }
        void clear() override                 { grDb = 0.0f; slow = 0.0f; rms = 0.0f; }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            static const float ratios[] = { 2.0f, 4.0f, 10.0f };
            static const float attacks[] = { 0.01f, 0.1f, 0.3f, 1.0f, 3.0f, 10.0f, 30.0f };
            static const float releases[] = { 100.0f, 200.0f, 400.0f, 600.0f, 800.0f, 1200.0f };

            const float thr = value (0), ratio = ratios[juce::jlimit (0, 2, choiceOf (1))];
            const float atk = onePoleCoef (attacks[juce::jlimit (0, 6, choiceOf (2))], rate);
            const int relChoice = juce::jlimit (0, 6, choiceOf (3));
            const bool autoRel = relChoice == 6;
            const float rel = onePoleCoef (autoRel ? 100.0f : releases[relChoice], rate);
            const float relSlow = onePoleCoef (1200.0, rate);
            const float makeup = value (4), range = value (5), wet = value (6) / 100.0f;
            const bool clip = isOn (7);
            const float rmsCoef = onePoleCoef (5.0, rate);
            float maxGr = 0.0f;

            for (int i = 0; i < n; ++i)
            {
                const float dl = scL != nullptr ? scL[i] : L[i], dr = scR != nullptr ? scR[i] : R[i];
                const float x = std::max (std::abs (dl), std::abs (dr));
                rms += (x * x - rms) * rmsCoef;
                const float levelDb = 0.5f * fast::gainToDb (std::max (1.0e-12f, rms), -240.0f) + 3.0f;
                const float target = std::max (range, GainComputer::reduction (levelDb, thr, ratio, 4.0f));

                if (target < grDb)
                {
                    grDb += (target - grDb) * atk;
                }
                else if (autoRel)
                {
                    // Liberación automática: rápida tras golpes cortos y lenta con compresión sostenida
                    slow += (grDb - slow) * relSlow;
                    const float fast = grDb + (target - grDb) * rel;
                    grDb = std::max (fast, slow) + (target - std::max (fast, slow)) * relSlow;
                }
                else
                {
                    grDb += (target - grDb) * rel;
                }

                maxGr = std::min (maxGr, grDb);
                const float g = fast::dbToGain (grDb + makeup);
                float l = L[i] * g, r = R[i] * g;

                if (clip)
                {
                    l = fast::tanh (l);
                    r = fast::tanh (r);
                }

                L[i] = L[i] * (1.0f - wet) + l * wet;
                R[i] = R[i] * (1.0f - wet) + r * wet;
            }

            setReduction (maxGr);
        }

    private:
        float grDb = 0.0f, slow = 0.0f, rms = 0.0f;
    };

    //==============================================================================
    /** Delay estéreo sincronizado al tempo, con ping-pong, filtro en la realimentación y modulación. */
    class StereoDelay final  : public Effect
    {
    public:
        // Cola: repeticiones hasta -100 dB × el retardo máximo (4,2 s); con realimentación casi total no duerme
        double tailSeconds() const override
        {
            const double fb = value (5) / 100.0;
            if (fb >= 0.99) return 1.0e9;
            if (fb <= 0.001) return 4.3;
            return std::min (120.0, 4.2 * (1.0 + 5.0 / -std::log10 (fb)));
        }

        VALLEY_EFFECT_NAMES ("Delay", "valleyDelay")

        explicit StereoDelay (te::PluginCreationInfo info)
            : Effect (info, { p ("sync", "Sincro", 0.0f, 1.0f, 1.0f, Unit::toggle),
                              choice ("divL", "Izquierda", divisionNames, 4),
                              choice ("divR", "Derecha", divisionNames, 4),
                              p ("msL", "Tiempo izq.", 1.0f, 2000.0f, 250.0f, Unit::ms, 250.0f),
                              p ("msR", "Tiempo der.", 1.0f, 2000.0f, 250.0f, Unit::ms, 250.0f),
                              p ("feedback", "Realim.", 0.0f, 100.0f, 40.0f, Unit::percent),
                              p ("pingpong", "Ping-pong", 0.0f, 1.0f, 0.0f, Unit::toggle),
                              p ("filter", "Filtro", 0.0f, 1.0f, 1.0f, Unit::toggle),
                              p ("freq", "Frecuencia", 50.0f, 18000.0f, 1000.0f, Unit::hz, 1000.0f),
                              p ("width", "Anchura", 0.5f, 9.0f, 6.0f, Unit::plain, 3.0f),
                              p ("mod", "Modulación", 0.0f, 100.0f, 0.0f, Unit::percent),
                              p ("mix", "Mezcla", 0.0f, 100.0f, 35.0f, Unit::percent) }) {}

        void prepare (double sr, int) override
        {
            for (auto& d : lines)
                d.setMaxSamples ((int) (sr * 4.2));

            clear();
        }

        void clear() override
        {
            for (auto& d : lines)
                d.clear();

            for (auto& f : lp)  f.clear();
            for (auto& f : hpf) f.clear();
            curL = curR = -1.0;
            modPhase = 0.0;
        }

        void process (float* L, float* R, int n, const BlockInfo& bi) override
        {
            const bool sync = isOn (0);
            const double beatSec = 60.0 / std::max (20.0, bi.bpm);
            const double secL = sync ? divisionBeats[juce::jlimit (0, 10, choiceOf (1))] * beatSec : value (3) * 0.001;
            const double secR = sync ? divisionBeats[juce::jlimit (0, 10, choiceOf (2))] * beatSec : value (4) * 0.001;
            const double maxS = lines[0].buf.size() - 8.0;
            const double targetL = juce::jlimit (1.0, maxS, secL * rate), targetR = juce::jlimit (1.0, maxS, secR * rate);

            if (curL < 0.0) { curL = targetL; curR = targetR; }

            const float fb = value (5) / 100.0f * 0.98f;
            const bool ping = isOn (6), filt = isOn (7);
            const double fc = value (8), widthOct = value (9);
            const double lo = fc / std::pow (2.0, widthOct * 0.5), hi = fc * std::pow (2.0, widthOct * 0.5);
            const float wet = value (11) / 100.0f;
            const double modDepth = value (10) / 100.0 * 0.004 * rate;   // hasta ±4 ms

            for (int c = 0; c < 2; ++c)
            {
                lp[c].set (hi, rate, 1.4142f);
                hpf[c].set (lo, rate, 1.4142f);
            }

            const double glide = 1.0 - std::exp (-1.0 / (0.08 * rate));   // cambios de tiempo sin clics

            for (int i = 0; i < n; ++i)
            {
                curL += (targetL - curL) * glide;
                curR += (targetR - curR) * glide;
                modPhase += 0.7 / rate;

                if (modPhase >= 1.0)
                    modPhase -= 1.0;

                const double m = modDepth > 0.0 ? modDepth * std::sin (twoPi * modPhase) : 0.0;   // sin modulación, nada que calcular
                float yl = lines[0].read (curL + m), yr = lines[1].read (curR - m);

                if (filt)
                {
                    yl = lp[0].process (hpf[0].process (yl, 1), 0);
                    yr = lp[1].process (hpf[1].process (yr, 1), 0);
                }

                const float inL = L[i], inR = R[i];

                if (ping)
                {
                    // Entra la mezcla mono por la izquierda y rebota de un lado a otro
                    lines[0].push (0.5f * (inL + inR) + yr * fb);
                    lines[1].push (yl * fb);
                }
                else
                {
                    lines[0].push (inL + yl * fb);
                    lines[1].push (inR + yr * fb);
                }

                L[i] = inL * (1.0f - wet) + yl * wet;
                R[i] = inR * (1.0f - wet) + yr * wet;
            }
        }

    private:
        DelayLine lines[2];
        Svf lp[2], hpf[2];
        double curL = -1.0, curR = -1.0, modPhase = 0.0;
    };

    //==============================================================================
    /** Saturator: varias curvas de saturación, con sobremuestreo para que no ensucie los agudos. */
    class Saturator final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Saturator", "valleySaturator")

        explicit Saturator (te::PluginCreationInfo info)
            : Effect (info, { p ("drive", "Drive", -36.0f, 36.0f, 0.0f, Unit::dB),
                              choice ("type", "Curva", { txt ("Analógica"), "Seno suave", "Curva media", "Curva dura", "Pliegue", "Digital" }, 0),
                              p ("output", "Salida", -36.0f, 12.0f, 0.0f, Unit::dB),
                              p ("color", "Color", 0.0f, 100.0f, 0.0f, Unit::percent),
                              p ("softclip", "Soft clip", 0.0f, 1.0f, 0.0f, Unit::toggle),
                              p ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, Unit::percent) }) {}

        void prepare (double, int maxBlock) override
        {
            // Retardo entero (se compensa en las demás pistas) y la señal seca, con el mismo retardo
            oversampler = std::make_unique<juce::dsp::Oversampling<float>> (2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
            oversampler->initProcessing ((size_t) maxBlock);
            latency = (int) std::lround (oversampler->getLatencyInSamples());
            dryDelay.prepare (latency);
            dry.setSize (2, maxBlock);
            clear();
        }

        int latencyInSamples() const override   { return latency; }

        void clear() override
        {
            if (oversampler != nullptr)
                oversampler->reset();

            dryDelay.clear();
            dc[0] = dc[1] = dcIn[0] = dcIn[1] = 0.0f;
        }

        /** Curva dura: recta al principio y plana desde ±1. Fuera de ahí hay que recortar antes: el polinomio vuelve a bajar
            y, con mucho drive, daba la vuelta a la onda. */
        static float hard (float x)
        {
            x = juce::jlimit (-1.0f, 1.0f, x);
            return 1.5f * x - 0.5f * x * x * x;
        }

        static float shape (int type, float x, float color)
        {
            // El color añade un poco de asimetría (armónicos pares, como en válvulas o cinta)
            x += color * 0.15f * x * x;

            switch (type)
            {
                case 0:  return fast::tanh (x);                                                                 // analógica
                case 1:  return std::abs (x) < juce::MathConstants<float>::halfPi ? std::sin (x) : (x > 0 ? 1.0f : -1.0f);
                case 2:  return x / std::sqrt (1.0f + x * x);                                                    // curva media
                case 3:  return hard (x);                                                                         // curva dura
                case 4:  return std::sin (x);                                                                    // pliegue
                default: return juce::jlimit (-1.0f, 1.0f, x);                                                   // digital
            }
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            if (oversampler == nullptr || n > dry.getNumSamples())
                return;

            const float drive = dbToGain (value (0), -100.0f);
            const int type = juce::jlimit (0, 5, choiceOf (1));
            const float out = dbToGain (value (2), -100.0f);
            const float color = value (3) / 100.0f;
            const bool soft = isOn (4);
            const float wet = value (5) / 100.0f;
            // Compensación aproximada: subir el drive no sube tanto el volumen
            const float comp = 1.0f / std::max (1.0f, std::sqrt (drive));

            dry.copyFrom (0, 0, L, n);
            dry.copyFrom (1, 0, R, n);
            dryDelay.process (dry.getWritePointer (0), dry.getWritePointer (1), n);   // alineada con la procesada

            float* chans[2] = { L, R };
            juce::dsp::AudioBlock<float> block (chans, 2, (size_t) n);
            auto up = oversampler->processSamplesUp (block);

            // El tipo de curva se elige una vez por bloque (no en cada muestra): así el bucle se vectoriza
            auto run = [&] (auto curve)
            {
                for (size_t c = 0; c < 2; ++c)
                {
                    auto* d = up.getChannelPointer (c);
                    const auto num = up.getNumSamples();

                    for (size_t i = 0; i < num; ++i)
                    {
                        float x = d[i] * drive;
                        x += color * 0.15f * x * x;   // asimetría (armónicos pares, como en válvulas o cinta)
                        d[i] = curve (x) * comp;
                    }
                }
            };

            switch (type)
            {
                case 0:  run ([] (float x) { return fast::tanh (x); }); break;
                case 1:  run ([] (float x) { return std::abs (x) < juce::MathConstants<float>::halfPi ? std::sin (x) : (x > 0 ? 1.0f : -1.0f); }); break;
                case 2:  run ([] (float x) { return x / std::sqrt (1.0f + x * x); }); break;
                case 3:  run ([] (float x) { return hard (x); }); break;
                case 4:  run ([] (float x) { return std::sin (x); }); break;
                default: run ([] (float x) { return juce::jlimit (-1.0f, 1.0f, x); }); break;
            }

            oversampler->processSamplesDown (block);

            for (int c = 0; c < 2; ++c)
            {
                auto* d = chans[c];
                auto* dr = dry.getReadPointer (c);

                for (int i = 0; i < n; ++i)
                {
                    // Quitar la continua que añade el color
                    const float x = d[i];
                    const float y = x - dcIn[c] + 0.9995f * dc[c];
                    dcIn[c] = x;
                    dc[c] = y;

                    float v = y * out;

                    if (soft)
                        v = fast::tanh (v);

                    d[i] = dr[i] * (1.0f - wet) + v * wet;
                }
            }
        }

    private:
        std::unique_ptr<juce::dsp::Oversampling<float>> oversampler;
        juce::AudioBuffer<float> dry;
        FixedDelay dryDelay;
        int latency = 0;
        float dc[2] {}, dcIn[2] {};
    };

    //==============================================================================
    /** Transient: realza o suaviza el ataque y la cola de cada golpe. */
    class Transient final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Transient", "valleyTransient")

        explicit Transient (te::PluginCreationInfo info)
            : Effect (info, { p ("attack", "Ataque", -100.0f, 100.0f, 0.0f, Unit::percent),
                              p ("sustain", "Cola", -100.0f, 100.0f, 0.0f, Unit::percent),
                              p ("speed", "Velocidad", 1.0f, 100.0f, 30.0f, Unit::ms, 30.0f),
                              p ("output", "Salida", -24.0f, 12.0f, 0.0f, Unit::dB),
                              p ("mix", "Mezcla", 0.0f, 100.0f, 100.0f, Unit::percent) }) {}

        void prepare (double, int) override   { clear(); }
        void clear() override                 { e1 = e2 = e3 = e4 = 0.0f; gDb = 0.0f; }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            const float atkAmt = value (0) / 100.0f, susAmt = value (1) / 100.0f;
            const float speed = value (2);
            const float out = dbToGain (value (3), -100.0f), wet = value (4) / 100.0f;
            const float fastA = onePoleCoef (0.5, rate), slowA = onePoleCoef (speed, rate);
            const float relShort = onePoleCoef (speed * 1.5, rate), relLong = onePoleCoef (speed * 10.0, rate);
            const float smooth = onePoleCoef (1.0, rate);
            float attackMost = 0.0f, sustainMost = 0.0f;    // para el dibujo

            for (int i = 0; i < n; ++i)
            {
                const float x = std::max (std::abs (L[i]), std::abs (R[i]));

                // Ataque: seguidor rápido contra uno lento (la diferencia es el golpe)
                e1 += (x - e1) * (x > e1 ? fastA : relLong);
                e2 += (x - e2) * (x > e2 ? slowA : relLong);
                // Cola: liberación larga contra liberación corta (la diferencia es lo que queda sonando)
                e3 += (x - e3) * (x > e3 ? fastA : relShort);
                e4 += (x - e4) * (x > e4 ? fastA : relLong);

                // Diferencias en dB con un solo logaritmo cada una: 20·log10(a) - 20·log10(b) = 20·log10(a/b)
                const auto dbRatio = [] (float a, float b) { return fast::gainToDb (std::max (1.0e-6f, a) / std::max (1.0e-6f, b)); };
                const float attackDiff = std::max (0.0f, dbRatio (e1, e2));
                const float sustainDiff = std::max (0.0f, dbRatio (e4, e3));
                attackMost = std::max (attackMost, attackDiff);
                sustainMost = std::max (sustainMost, sustainDiff);
                const float target = juce::jlimit (-24.0f, 24.0f, atkAmt * 0.8f * attackDiff + susAmt * 0.6f * sustainDiff);
                gDb += (target - gDb) * smooth;

                const float g = fast::dbToGain (gDb) * out;
                L[i] = L[i] * (1.0f - wet) + L[i] * g * wet;
                R[i] = R[i] * (1.0f - wet) + R[i] * g * wet;
            }

            display.motion.store (attackMost, std::memory_order_relaxed);
            display.secondary.store (sustainMost, std::memory_order_relaxed);
        }

    private:
        float e1 = 0.0f, e2 = 0.0f, e3 = 0.0f, e4 = 0.0f, gDb = 0.0f;
    };
