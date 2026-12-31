#include "GraniteKeysLayout.h"
#include "Effects.h"
#include "MutationCapture.h"
#include "Estuario.h"
#include "Engine/Kick/Kickopotamus.h"
#include "Engine/Kick/KickSamples.h"
#include "FastMath.h"
#include <complex>
#include <array>

namespace valley::fx
{
namespace
{
    constexpr double twoPi = juce::MathConstants<double>::twoPi;

    inline float dbToGain (float db, float floorDb = -59.9f)   { return db <= floorDb ? 0.0f : std::pow (10.0f, db * 0.05f); }

    // Divisiones para los LFO sincronizados (en tiempos de negra)
    const juce::StringArray divisionNames { "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", txt ("1 bar"), "2 bars", "4 bars" };
    const double divisionBeats[] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 1.0, 2.0, 4.0, 8.0, 16.0 };

    juce::StringArray shapeNames()   { return { txt ("Sine"), txt ("Triangle"), txt ("Saw"), txt ("Square"), txt ("Random") }; }

    ParamSpec p (const char* id, const char* name, float mn, float mx, float def, Unit u, float centre = 0.0f)
    {
        ParamSpec s;
        s.id = id;
        s.name = txt (name);
        s.min = mn;
        s.max = mx;
        s.def = def;
        s.unit = u;
        s.centre = centre;
        return s;
    }

    ParamSpec choice (const char* id, const char* name, juce::StringArray items, int def)
    {
        auto s = p (id, name, 0.0f, (float) (items.size() - 1), (float) def, Unit::choice);
        s.choices = items;
        return s;
    }

    //==============================================================================
    /** LFO con formas de onda, libre (Hz) o sincronizado al tempo. */
    struct Lfo
    {
        double phase = 0.0;
        float held = 0.0f, smooth = 0.0f;
        uint32_t seed = 0x2545f491u;
        double lastCycle = -1.0;

        /** Fase (0..1) de la muestra i del bloque. */
        double phaseAt (bool sync, int division, float hz, const BlockInfo& bi, int i, double sr, double offset)
        {
            if (sync)
            {
                const double beats = divisionBeats[juce::jlimit (0, 10, division)];
                const double beat = bi.beat + (double) i * bi.bpm / 60.0 / sr;
                return std::fmod (beat / beats + offset + 1000.0, 1.0);
            }

            return std::fmod (phase + offset, 1.0);
        }

        void advanceFree (float hz, int n, double sr)
        {
            phase = std::fmod (phase + (double) hz * n / sr, 1.0);
        }

        /** Valor -1..1 de la forma elegida en la fase dada. */
        float shapeAt (int shape, double ph)
        {
            switch (shape)
            {
                case 0:  return (float) std::sin (twoPi * ph);
                case 1:  return (float) (ph < 0.5 ? 4.0 * ph - 1.0 : 3.0 - 4.0 * ph);
                case 2:  return (float) (2.0 * ph - 1.0);
                case 3:  return ph < 0.5 ? 1.0f : -1.0f;
                default:
                {
                    // Aleatoria (muestra y retención): valor nuevo en cada vuelta, suavizado para que no haga clic
                    if (ph < lastCycle)
                    {
                        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
                        held = (float) ((double) seed / 2147483648.0 - 1.0);
                    }

                    lastCycle = ph;
                    smooth += (held - smooth) * 0.01f;
                    return smooth;
                }
            }
        }
    };

    /** Línea de retardo con lectura interpolada (cúbica). */
    struct DelayLine
    {
        std::vector<float> buf;
        int mask = 0, write = 0;

        void setMaxSamples (int n)
        {
            int size = 1;
            while (size < n + 4)
                size <<= 1;
            buf.assign ((size_t) size, 0.0f);
            mask = size - 1;
            write = 0;
        }

        void clear()                    { std::fill (buf.begin(), buf.end(), 0.0f); }
        void push (float x)             { buf[(size_t) write] = x; write = (write + 1) & mask; }

        float read (double delaySamples) const
        {
            const double pos = (double) write - 1.0 - delaySamples;
            const auto i = (int) std::floor (pos);
            const auto t = (float) (pos - i);
            auto at = [this] (int k) { return buf[(size_t) (k & mask)]; };
            const float y0 = at (i - 1), y1 = at (i), y2 = at (i + 1), y3 = at (i + 2);
            const float c1 = 0.5f * (y2 - y0), c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3, c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * t + c2) * t + c1) * t + y1;
        }
    };

    /** Filtro de estado variable (Cytomic/Simper): estable aunque se module muy rápido. */
    struct Svf
    {
        float ic1 = 0.0f, ic2 = 0.0f, g = 0.1f, k = 1.0f, a1 = 0.0f, a2 = 0.0f, a3 = 0.0f;

        void set (double fc, double sr, float kDamp)
        {
            g = (float) std::tan (juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, fc) / sr);
            k = kDamp;
            a1 = 1.0f / (1.0f + g * (g + k));
            a2 = g * a1;
            a3 = g * a2;
        }

        void clear()  { ic1 = ic2 = 0.0f; }

        /** type: 0 paso bajo, 1 paso alto, 2 paso banda, 3 notch */
        float process (float x, int type)
        {
            const float v3 = x - ic2;
            const float v1 = a1 * ic1 + a2 * v3;
            const float v2 = ic2 + a2 * ic1 + a3 * v3;
            ic1 = 2.0f * v1 - ic1;
            ic2 = 2.0f * v2 - ic2;

            switch (type)
            {
                case 0:  return v2;
                case 1:  return x - k * v1 - v2;
                case 2:  return k * v1;   // ganancia unidad en el centro
                default: return x - k * v1;
            }
        }
    };

    /** Retardo estéreo fijo (para alinear la señal seca con la procesada, que llega con retardo). */
    struct FixedDelay
    {
        void prepare (int samples, int capacity = -1)
        {
            for (auto& b : buf)
                b.assign ((size_t) juce::jmax (1, juce::jmax (samples, capacity)), 0.0f);

            setLength (samples);
        }

        /** Cambia el retardo sin pedir memoria (hasta la capacidad de prepare). */
        void setLength (int samples)
        {
            length = juce::jlimit (0, (int) buf[0].size(), samples);
            clear();
        }

        void clear()
        {
            for (auto& b : buf)
                std::fill (b.begin(), b.end(), 0.0f);
            pos = 0;
        }

        void process (float* L, float* R, int n)
        {
            if (length <= 0)
                return;

            for (int i = 0; i < n; ++i)
            {
                const float l = buf[0][(size_t) pos], r = buf[1][(size_t) pos];
                buf[0][(size_t) pos] = L[i];
                buf[1][(size_t) pos] = R[i];
                L[i] = l;
                R[i] = r;

                if (++pos >= length)
                    pos = 0;
            }
        }

        int length = 0, pos = 0;
        std::vector<float> buf[2];
    };

    inline float onePoleCoef (double ms, double sr)   { return ms <= 0.0 ? 1.0f : (float) (1.0 - std::exp (-1.0 / (ms * 0.001 * sr))); }

    #define VALLEY_EFFECT_NAMES(display, xml) \
        static const char* getPluginName()                  { return display; } \
        static constexpr const char* xmlTypeName = xml; \
        juce::String getName() const override               { return display; } \
        juce::String getPluginType() override               { return xmlTypeName; } \
        juce::String getShortName (int) override            { return display; }

    //==============================================================================
    class Utility final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Utility", "valleyUtility")

        explicit Utility (te::PluginCreationInfo info)
            : Effect (info, { p ("gain", "Gain", -60.0f, 35.0f, 0.0f, Unit::dB, 0.0f),
                              p ("pan", "Pan", -100.0f, 100.0f, 0.0f, Unit::percent),
                              p ("width", "Width", 0.0f, 400.0f, 100.0f, Unit::percent, 100.0f),
                              p ("mono", "Mono", 0.0f, 1.0f, 0.0f, Unit::toggle),
                              p ("invertL", "Invert L", 0.0f, 1.0f, 0.0f, Unit::toggle),
                              p ("invertR", "Invert R", 0.0f, 1.0f, 0.0f, Unit::toggle) }) {}

        void prepare (double sr, int) override
        {
            for (auto* s : { &gl, &gr, &w })
                s->reset (sr, 0.02);
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            const float g = dbToGain (value (0));
            const float pan = value (1) / 100.0f;
            gl.setTargetValue (g * (pan > 0.0f ? 1.0f - pan : 1.0f) * (isOn (4) ? -1.0f : 1.0f));
            gr.setTargetValue (g * (pan < 0.0f ? 1.0f + pan : 1.0f) * (isOn (5) ? -1.0f : 1.0f));
            w.setTargetValue (isOn (3) ? 0.0f : value (2) / 100.0f);

            for (int i = 0; i < n; ++i)
            {
                const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]) * w.getNextValue();
                L[i] = (m + s) * gl.getNextValue();
                R[i] = (m - s) * gr.getNextValue();
            }
        }

    private:
        juce::SmoothedValue<float> gl { 1.0f }, gr { 1.0f }, w { 1.0f };
    };

    //==============================================================================
    class AutoFilter final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Auto Filter", "valleyAutoFilter")

        enum { type, freq, res, lfoAmt, lfoRate, sync, division, shape, spread, envAmt, envAttack, envRelease, mix };

        explicit AutoFilter (te::PluginCreationInfo info)
            : Effect (info, { choice ("type", "Type", { txt ("Low Pass"), txt ("High Pass"), txt ("Band Pass"), "Notch" }, 0),
                              p ("freq", "Frequency", 20.0f, 20000.0f, 2000.0f, Unit::hz, 1000.0f),
                              p ("res", "Resonance", 0.0f, 100.0f, 20.0f, Unit::percent),
                              p ("lfoAmount", "LFO", 0.0f, 100.0f, 0.0f, Unit::percent),
                              p ("lfoRate", "Rate", 0.01f, 20.0f, 1.0f, Unit::hz, 1.0f),
                              p ("lfoSync", "Sync", 0.0f, 1.0f, 1.0f, Unit::toggle),
                              choice ("lfoDivision", "Division", divisionNames, 6),
                              choice ("lfoShape", "Shape", shapeNames(), 0),
                              p ("lfoSpread", "Stereo Phase", 0.0f, 360.0f, 0.0f, Unit::degrees),
                              p ("envAmount", "Envelope", -100.0f, 100.0f, 0.0f, Unit::percent),
                              p ("envAttack", "Env Attack", 0.1f, 100.0f, 6.0f, Unit::ms, 10.0f),
                              p ("envRelease", "Env Release", 1.0f, 1000.0f, 200.0f, Unit::ms, 100.0f),
                              p ("mix", "Dry/Wet", 0.0f, 100.0f, 100.0f, Unit::percent) }) {}

        void prepare (double, int) override   { clear(); }
        void clear() override                 { for (auto& f : filters) f.clear(); env = 0.0f; }

        void process (float* L, float* R, int n, const BlockInfo& bi) override
        {
            const int t = choiceOf (type);
            const float r = value (res) / 100.0f;
            const float kDamp = 2.0f - 1.96f * r;
            const double base = value (freq);
            const float amtL = value (lfoAmt) / 100.0f, amtE = value (envAmt) / 100.0f;
            const bool sy = isOn (sync);
            const int div = choiceOf (division), sh = choiceOf (shape);
            const double spr = value (spread) / 360.0;
            const float atk = onePoleCoef (value (envAttack), rate), rel = onePoleCoef (value (envRelease), rate);
            const float wet = value (mix) / 100.0f;

            for (int i = 0; i < n; ++i)
            {
                const float in = std::max (std::abs (L[i]), std::abs (R[i]));
                env += (in - env) * (in > env ? atk : rel);

                if ((i & 7) == 0)
                {
                    const double ph = lfo.phaseAt (sy, div, value (lfoRate), bi, i, rate, 0.0);
                    const float l0 = lfo.shapeAt (sh, ph);
                    const float l1 = spr > 0.0 ? lfo2.shapeAt (sh, std::fmod (ph + spr, 1.0)) : l0;
                    const double envOct = amtE * 5.0 * std::min (1.0f, env * 2.0f);
                    filters[0].set (base * std::pow (2.0, amtL * 3.0 * l0 + envOct), rate, kDamp);
                    filters[1].set (base * std::pow (2.0, amtL * 3.0 * l1 + envOct), rate, kDamp);
                }

                const float yl = filters[0].process (L[i], t), yr = filters[1].process (R[i], t);
                L[i] += (yl - L[i]) * wet;
                R[i] += (yr - R[i]) * wet;
            }

            display.gLeft.store (filters[0].g, std::memory_order_relaxed);
            display.gRight.store (filters[1].g, std::memory_order_relaxed);
            if (! sy)
                lfo.advanceFree (value (lfoRate), n, rate);
        }

    private:
        Svf filters[2];
        Lfo lfo, lfo2;
        float env = 0.0f;
    };

    //==============================================================================
    class Redux final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Redux", "valleyRedux")

        explicit Redux (te::PluginCreationInfo info)
            : Effect (info, { p ("bits", "Bits", 1.0f, 16.0f, 16.0f, Unit::bits),
                              p ("downsample", "Downsample", 1.0f, 100.0f, 1.0f, Unit::ratio, 10.0f),
                              p ("mix", "Dry/Wet", 0.0f, 100.0f, 100.0f, Unit::percent) }) {}

        void prepare (double, int) override   { clear(); }
        void clear() override                 { counter = 1.0; held[0] = held[1] = 0.0f; }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            const int bits = juce::roundToInt (value (0));
            const float q = (float) (1 << (bits - 1));
            const double step = 1.0 / std::max (1.0f, value (1));
            const float wet = value (2) / 100.0f;
            float* ch[2] = { L, R };

            for (int i = 0; i < n; ++i)
            {
                counter += step;

                if (counter >= 1.0)
                {
                    counter -= 1.0;

                    for (int c = 0; c < 2; ++c)
                        held[c] = bits >= 16 ? ch[c][i] : std::round (juce::jlimit (-1.0f, 1.0f, ch[c][i]) * q) / q;
                }

                for (int c = 0; c < 2; ++c)
                    ch[c][i] += (held[c] - ch[c][i]) * wet;
            }
        }

    private:
        double counter = 1.0;
        float held[2] {};
    };

    //==============================================================================
    /** Limitador con anticipación: nunca pasa del techo y no deforma el ataque. */
    class Limiter final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Limiter", "valleyLimiter")

        explicit Limiter (te::PluginCreationInfo info)
            : Effect (info, { p ("gain", "Gain", 0.0f, 24.0f, 0.0f, Unit::dB),
                              p ("ceiling", "Ceiling", -24.0f, 0.0f, -0.3f, Unit::dB),
                              p ("release", "Release", 1.0f, 1000.0f, 100.0f, Unit::ms, 100.0f),
                              choice ("lookahead", "Lookahead", { "1.5 ms", "3 ms", "6 ms" }, 1) }) {}

        void prepare (double sr, int) override
        {
            maxLook = (int) std::ceil (sr * 0.006) + 2;
            delay[0].assign ((size_t) maxLook + 1, 0.0f);
            delay[1].assign ((size_t) maxLook + 1, 0.0f);
            box.assign ((size_t) maxLook + 1, 1.0f);
            dqVal.assign ((size_t) maxLook + 2, 1.0f);
            dqIdx.assign ((size_t) maxLook + 2, 0);
            // Retardo fijo (el de la anticipación más larga): así Tracktion lo compensa siempre igual,
            // aunque se cambie la anticipación mientras suena (lo que falta se añade con un retardo extra)
            totalLatency = maxLook;
            extra.prepare (0, maxLook);
            clear();
        }

        int latencyInSamples() const override   { return totalLatency; }

        void clear() override
        {
            for (auto& d : delay)
                std::fill (d.begin(), d.end(), 0.0f);

            std::fill (box.begin(), box.end(), 1.0f);
            boxSum = 0.0;
            look = -1;
            env = 1.0f;
            dqHead = dqTail = 0;
            count = 0;
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            static const double lookMs[] = { 1.5, 3.0, 6.0 };
            const int la = juce::jlimit (1, maxLook - 1, (int) std::round (rate * lookMs[juce::jlimit (0, 2, choiceOf (3))] * 0.001));

            if (la != look)
            {
                look = la;
                clear();
                look = la;
                boxSum = (double) look;
                extra.setLength (totalLatency - (look + 1));   // el retardo interno es look + 1
            }

            const float gain = dbToGain (value (0), -100.0f);
            const float ceil = dbToGain (value (1), -100.0f);
            const float rel = onePoleCoef (value (2), rate);
            const int size = look + 1;
            float lowest = 1.0f;      // para el dibujo: lo más que ha bajado en el bloque

            for (int i = 0; i < n; ++i)
            {
                const float l = L[i] * gain, r = R[i] * gain;
                const float peak = std::max (std::abs (l), std::abs (r));
                const float need = peak > ceil ? ceil / peak : 1.0f;

                // Mínimo de las últimas look+1 muestras (cola monótona)
                while (dqTail != dqHead && dqVal[(size_t) ((dqTail - 1 + (int) dqVal.size()) % (int) dqVal.size())] >= need)
                    dqTail = (dqTail - 1 + (int) dqVal.size()) % (int) dqVal.size();

                dqVal[(size_t) dqTail] = need;
                dqIdx[(size_t) dqTail] = count;
                dqTail = (dqTail + 1) % (int) dqVal.size();

                while (dqIdx[(size_t) dqHead] <= count - size)
                    dqHead = (dqHead + 1) % (int) dqVal.size();

                const float held = dqVal[(size_t) dqHead];

                // Media de las últimas «look» muestras retenidas: llega al mínimo justo a tiempo
                const int bi = (int) (count % look);
                boxSum += (double) held - (double) box[(size_t) bi];
                box[(size_t) bi] = held;
                const float smoothG = (float) (boxSum / look);

                env = smoothG < env ? smoothG : env + (smoothG - env) * rel;
                lowest = std::min (lowest, env);

                // Retardo de «look» muestras
                const int di = (int) (count % size);
                const float dl = delay[0][(size_t) di], dr = delay[1][(size_t) di];
                delay[0][(size_t) di] = l;
                delay[1][(size_t) di] = r;

                L[i] = juce::jlimit (-ceil, ceil, dl * env);
                R[i] = juce::jlimit (-ceil, ceil, dr * env);
                ++count;
            }

            extra.process (L, R, n);
            display.motion.store (lowest, std::memory_order_relaxed);
        }

    private:
        FixedDelay extra;
        int totalLatency = 0;
        std::vector<float> delay[2], box, dqVal;
        std::vector<int64_t> dqIdx;
        int maxLook = 300, look = -1, dqHead = 0, dqTail = 0;
        int64_t count = 0;
        double boxSum = 0.0;
        float env = 1.0f;
    };

    //==============================================================================
    class ChorusEnsemble final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Chorus-Ensemble", "valleyChorus")

        explicit ChorusEnsemble (te::PluginCreationInfo info)
            : Effect (info, { choice ("mode", "Mode", { "Chorus", "Ensemble", "Vibrato" }, 0),
                              p ("rate", "Rate", 0.01f, 10.0f, 0.6f, Unit::hz, 1.0f),
                              p ("amount", "Amount", 0.0f, 100.0f, 50.0f, Unit::percent),
                              p ("feedback", "Feedback", 0.0f, 95.0f, 0.0f, Unit::percent),
                              p ("width", "Width", 0.0f, 200.0f, 100.0f, Unit::percent),
                              p ("mix", "Dry/Wet", 0.0f, 100.0f, 50.0f, Unit::percent) }) {}

        void prepare (double sr, int) override
        {
            for (auto& d : lines)
                d.setMaxSamples ((int) (sr * 0.05));

            clear();
        }

        void clear() override
        {
            for (auto& d : lines)
                d.clear();

            fb[0] = fb[1] = 0.0f;
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            const int mode = choiceOf (0);
            const double hz = value (1);
            const float amount = value (2) / 100.0f;
            const float feedback = mode == 2 ? 0.0f : value (3) / 100.0f;
            const float width = value (4) / 100.0f;
            const float wet = mode == 2 ? 1.0f : value (5) / 100.0f;
            const int voices = mode == 1 ? 3 : (mode == 0 ? 2 : 1);
            const double baseMs = mode == 2 ? 3.0 : (mode == 1 ? 9.0 : 7.0);
            const double depthMs = (mode == 2 ? 3.0 : 6.0) * amount;
            const float norm = 1.0f / std::sqrt ((float) voices);
            float* ch[2] = { L, R };

            for (int i = 0; i < n; ++i)
            {
                float out[2];

                for (int c = 0; c < 2; ++c)
                {
                    float acc = 0.0f;

                    for (int v = 0; v < voices; ++v)
                    {
                        const double ph = phase + (double) v / voices + (c == 1 ? 0.25 : 0.0);
                        const double ms = baseMs + depthMs * 0.5 * (1.0 + std::sin (twoPi * ph));
                        acc += lines[c].read (ms * 0.001 * rate);
                    }

                    out[c] = acc * norm;
                    lines[c].push (ch[c][i] + fb[c] * feedback);
                    fb[c] = out[c];
                }

                // Anchura del eco (medio/lados)
                const float m = 0.5f * (out[0] + out[1]), s = 0.5f * (out[0] - out[1]) * width;
                L[i] += (m + s - L[i]) * wet;
                R[i] += (m - s - R[i]) * wet;
                phase = std::fmod (phase + hz / rate, 1.0);
            }
            display.motion.store ((float) phase, std::memory_order_relaxed);
        }

    private:
        DelayLine lines[2];
        double phase = 0.0;
        float fb[2] {};
    };

    //==============================================================================
    class PhaserFlanger final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Phaser-Flanger", "valleyPhaser")

        explicit PhaserFlanger (te::PluginCreationInfo info)
            : Effect (info, { choice ("mode", "Mode", { "Phaser", "Flanger", "Doubler" }, 0),
                              p ("rate", "Rate", 0.01f, 10.0f, 0.5f, Unit::hz, 1.0f),
                              p ("amount", "Amount", 0.0f, 100.0f, 50.0f, Unit::percent),
                              p ("feedback", "Feedback", -95.0f, 95.0f, 0.0f, Unit::percent),
                              p ("freq", "Frequency", 50.0f, 18000.0f, 800.0f, Unit::hz, 1000.0f),
                              choice ("stages", "Notches", { "2", "4", "6", "8", "12" }, 1),
                              p ("spin", "Stereo Rotation", 0.0f, 180.0f, 90.0f, Unit::degrees),
                              p ("mix", "Dry/Wet", 0.0f, 100.0f, 50.0f, Unit::percent) }) {}

        void prepare (double sr, int) override
        {
            for (auto& d : lines)
                d.setMaxSamples ((int) (sr * 0.06));

            clear();
        }

        void clear() override
        {
            for (auto& d : lines)
                d.clear();

            for (auto& s : ap)
                for (auto& v : s)
                    v = 0.0f;

            fb[0] = fb[1] = 0.0f;
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            static const int stageCounts[] = { 2, 4, 6, 8, 12 };
            const int mode = choiceOf (0);
            const double hz = value (1);
            const float amount = value (2) / 100.0f;
            const float feedback = mode == 2 ? 0.0f : value (3) / 100.0f;
            const double f0 = value (4);
            const int stages = stageCounts[juce::jlimit (0, 4, choiceOf (5))];
            const double spin = value (6) / 360.0;
            const float wet = value (7) / 100.0f;
            float* ch[2] = { L, R };

            for (int i = 0; i < n; ++i)
            {
                for (int c = 0; c < 2; ++c)
                {
                    const double lfo = std::sin (twoPi * (phase + (c == 1 ? spin : 0.0)));
                    const float x = ch[c][i];
                    float y;

                    if (mode == 0)
                    {
                        // Cadena de pasa-todos de primer orden: cada par hace una muesca
                        const double fc = juce::jlimit (20.0, rate * 0.45, f0 * std::pow (2.0, amount * 2.5 * lfo));
                        const double t = std::tan (juce::MathConstants<double>::pi * fc / rate);
                        const auto a = (float) ((t - 1.0) / (t + 1.0));
                        float s = x + fb[c] * feedback;

                        for (int k = 0; k < stages; ++k)
                        {
                            const float out = a * s + ap[c][k];
                            ap[c][k] = s - a * out;
                            s = out;
                        }

                        fb[c] = s;
                        y = s;
                    }
                    else
                    {
                        // Flanger: retardo corto modulado; Doubler: más largo y suave
                        const double baseMs = mode == 1 ? juce::jlimit (0.2, 10.0, 1000.0 / f0) : 20.0;
                        const double ms = mode == 1 ? baseMs * (1.0 + amount * 0.9 * lfo) : baseMs + 10.0 * amount * lfo;
                        y = lines[c].read (std::max (1.0, ms * 0.001 * rate));
                        lines[c].push (x + y * feedback);
                    }

                    // Al 50 % suena el clásico: original + desfasado a partes iguales
                    ch[c][i] = x + (y - x) * wet;
                }

                phase = std::fmod (phase + hz / rate, 1.0);
            }
            display.motion.store ((float) phase, std::memory_order_relaxed);
        }

    private:
        DelayLine lines[2];
        float ap[2][12] {};
        float fb[2] {};
        double phase = 0.0;
    };

    //==============================================================================
    /** Saturación tipo pedal con sobremuestreo (sin el brillo metálico del aliasing). */
    class Overdrive final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Overdrive", "valleyOverdrive")

        explicit Overdrive (te::PluginCreationInfo info)
            : Effect (info, { p ("drive", "Drive", 0.0f, 100.0f, 50.0f, Unit::percent),
                              p ("tone", "Tone", 0.0f, 100.0f, 50.0f, Unit::percent),
                              p ("lowCut", "Low Cut", 20.0f, 600.0f, 80.0f, Unit::hz, 150.0f),
                              p ("output", "Volume", -24.0f, 12.0f, 0.0f, Unit::dB),
                              p ("mix", "Dry/Wet", 0.0f, 100.0f, 100.0f, Unit::percent) }) {}

        void prepare (double, int maxBlock) override
        {
            // Retardo entero (se compensa en las demás pistas) y la señal seca, con el mismo retardo
            oversampling = std::make_unique<juce::dsp::Oversampling<float>> (2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true, true);
            oversampling->initProcessing ((size_t) std::max (64, maxBlock));
            latency = (int) std::lround (oversampling->getLatencyInSamples());
            dryDelay.prepare (latency);
            dry.setSize (2, std::max (64, maxBlock));
            clear();
        }

        int latencyInSamples() const override   { return latency; }

        void clear() override
        {
            if (oversampling != nullptr)
                oversampling->reset();

            dryDelay.clear();

            for (auto& v : hp) v = 0.0f;
            for (auto& v : hpx) v = 0.0f;
            for (auto& v : lp) v = 0.0f;
            for (auto& v : dc) v = 0.0f;
            for (auto& v : dcx) v = 0.0f;
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            // Bloques más grandes de lo previsto: se procesan por partes
            const int maxN = dry.getNumSamples();

            for (int done = 0; done < n;)
            {
                const int m = std::min (maxN, n - done);
                processChunk (L + done, R + done, m);
                done += m;
            }
        }

    private:
        std::unique_ptr<juce::dsp::Oversampling<float>> oversampling;
        juce::AudioBuffer<float> dry;
        FixedDelay dryDelay;
        int latency = 0;
        float hp[2] {}, hpx[2] {}, lp[2] {}, dc[2] {}, dcx[2] {};

        void processChunk (float* L, float* R, int n)
        {
            const float drive = value (0) / 100.0f;
            const float k = 1.0f + drive * drive * 40.0f;
            const double osRate = rate * 2.0;
            const float hpA = (float) std::exp (-twoPi * value (2) / rate);
            const double toneHz = 800.0 * std::pow (20.0, value (1) / 100.0);
            const float lpA = (float) (1.0 - std::exp (-twoPi * std::min (toneHz, osRate * 0.45) / osRate));
            const float outGain = dbToGain (value (3), -100.0f) / (1.0f + 0.12f * k);
            const float wet = value (4) / 100.0f;
            float* ch[2] = { L, R };

            dry.copyFrom (0, 0, ch[0], n);
            dry.copyFrom (1, 0, ch[1], n);
            dryDelay.process (dry.getWritePointer (0), dry.getWritePointer (1), n);   // alineada con la procesada

            for (int c = 0; c < 2; ++c)
            {
                // Corte de graves antes de saturar (el bajo no se emborrona)
                for (int i = 0; i < n; ++i)
                {
                    const float x = ch[c][i];
                    hp[c] = hpA * (hp[c] + x - hpx[c]);
                    hpx[c] = x;
                    ch[c][i] = hp[c];
                }
            }

            juce::dsp::AudioBlock<float> block (ch, 2, (size_t) n);
            auto up = oversampling->processSamplesUp (block);

            for (size_t c = 0; c < 2; ++c)
            {
                float* d = up.getChannelPointer (c);

                for (size_t i = 0; i < up.getNumSamples(); ++i)
                {
                    const float x = d[i] * k;
                    const float y = fast::tanh (x + 0.15f * x * x / (1.0f + x * x));   // un poco asimétrico, como un pedal
                    lp[c] += (y - lp[c]) * lpA;
                    d[i] = lp[c];
                }
            }

            oversampling->processSamplesDown (block);

            for (int c = 0; c < 2; ++c)
            {
                const float* dr = dry.getReadPointer (c);

                for (int i = 0; i < n; ++i)
                {
                    // Quita la continua que deja la asimetría
                    const float x = ch[c][i];
                    dc[c] = 0.9995f * (dc[c] + x - dcx[c]);
                    dcx[c] = x;
                    ch[c][i] = dr[i] + (dc[c] * outGain - dr[i]) * wet;
                }
            }
        }
    };

    //==============================================================================
    class AutoPan final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Auto Pan", "valleyAutoPan")

        explicit AutoPan (te::PluginCreationInfo info)
            : Effect (info, { p ("amount", "Amount", 0.0f, 100.0f, 100.0f, Unit::percent),
                              p ("rate", "Rate", 0.01f, 20.0f, 1.0f, Unit::hz, 1.0f),
                              p ("sync", "Sync", 0.0f, 1.0f, 1.0f, Unit::toggle),
                              choice ("division", "Division", divisionNames, 6),
                              choice ("shape", "Shape", shapeNames(), 0),
                              p ("phase", "Phase", 0.0f, 360.0f, 180.0f, Unit::degrees),
                              p ("offset", "Offset", 0.0f, 360.0f, 0.0f, Unit::degrees) }) {}

        void prepare (double sr, int) override
        {
            smoothA = onePoleCoef (1.0, sr);
            clear();
        }

        void clear() override   { gs[0] = gs[1] = 1.0f; }

        void process (float* L, float* R, int n, const BlockInfo& bi) override
        {
            const float amount = value (0) / 100.0f;
            const bool sy = isOn (2);
            const int div = choiceOf (3), sh = choiceOf (4);
            const double ph = value (5) / 360.0, off = value (6) / 360.0;
            float* ch[2] = { L, R };

            for (int i = 0; i < n; ++i)
            {
                const double base = lfo.phaseAt (sy, div, value (1), bi, i, rate, off);
                const float l0 = lfo.shapeAt (sh, base);
                const float l1 = lfo2.shapeAt (sh, std::fmod (base + ph, 1.0));
                const float target[2] = { 1.0f - amount * (0.5f - 0.5f * l0), 1.0f - amount * (0.5f - 0.5f * l1) };

                for (int c = 0; c < 2; ++c)
                {
                    gs[c] += (target[c] - gs[c]) * smoothA;   // sin clics con la onda cuadrada
                    ch[c][i] *= gs[c];
                }
            }

            display.motion.store ((float) std::fmod (lfo.phaseAt (sy, div, value (1), bi, 0, rate, off), 1.0), std::memory_order_relaxed);
            display.gLeft.store (gs[0], std::memory_order_relaxed);
            display.gRight.store (gs[1], std::memory_order_relaxed);
            if (! sy)
                lfo.advanceFree (value (1), n, rate);
        }

    private:
        Lfo lfo, lfo2;
        float gs[2] { 1.0f, 1.0f }, smoothA = 0.02f;
    };

    //==============================================================================
    class Gate final  : public Effect
    {
    public:
        VALLEY_EFFECT_NAMES ("Gate", "valleyGate")

        explicit Gate (te::PluginCreationInfo info)
            : Effect (info, { p ("threshold", "Threshold", -80.0f, 0.0f, -40.0f, Unit::dB),
                              p ("return", "Return", 0.0f, 24.0f, 3.0f, Unit::dB),
                              p ("attack", "Attack", 0.02f, 150.0f, 0.1f, Unit::ms, 5.0f),
                              p ("hold", "Hold", 0.0f, 500.0f, 10.0f, Unit::ms, 50.0f),
                              p ("release", "Release", 1.0f, 2000.0f, 100.0f, Unit::ms, 100.0f),
                              p ("floor", "Floor", -80.0f, 0.0f, -80.0f, Unit::dB),
                              p ("flip", "Reverse", 0.0f, 1.0f, 0.0f, Unit::toggle) }) {}

        void prepare (double, int) override   { clear(); }
        void clear() override                 { level = 0.0f; gain = 0.0f; open = false; holdLeft = 0; }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            const float thrOpen = dbToGain (value (0), -100.0f);
            const float thrClose = dbToGain (value (0) - value (1), -100.0f);
            const float atk = onePoleCoef (value (2), rate), rel = onePoleCoef (value (4), rate);
            const int holdSamples = (int) (value (3) * 0.001 * rate);
            const float floorGain = dbToGain (value (5), -79.9f);
            const bool flip = isOn (6);
            const float detRel = onePoleCoef (10.0, rate);
            const int traceStep = std::max (1, (int) (rate * 0.012));

            for (int i = 0; i < n; ++i)
            {
                const float in = std::max (std::abs (L[i]), std::abs (R[i]));
                level = in > level ? in : level + (in - level) * detRel;

                if (! open && level >= thrOpen)
                {
                    open = true;
                    holdLeft = holdSamples;
                }
                else if (open)
                {
                    if (level >= thrClose)
                        holdLeft = holdSamples;
                    else if (--holdLeft <= 0)
                        open = false;
                }

                const float target = (open != flip) ? 1.0f : floorGain;
                gain += (target - gain) * (target > gain ? atk : rel);
                L[i] *= gain;
                R[i] *= gain;

                // Para la pantalla: lo que entra y lo que pasa, un punto cada 12 ms
                traceIn = std::max (traceIn, in);
                traceOut = std::max (traceOut, in * gain);
                if (++traceCount >= traceStep)
                {
                    const auto at = display.scopePos.load (std::memory_order_relaxed);
                    display.oscTrace[0][at & 255u].store (traceIn, std::memory_order_relaxed);
                    display.oscTrace[1][at & 255u].store (traceOut, std::memory_order_relaxed);
                    display.scopePos.store (at + 1, std::memory_order_release);
                    traceIn = traceOut = 0.0f;
                    traceCount = 0;
                }
            }
            display.motion.store (gain, std::memory_order_relaxed);
            display.secondary.store (level, std::memory_order_relaxed);
        }

    private:
        float level = 0.0f, gain = 0.0f;
        bool open = false;
        int holdLeft = 0;
        float traceIn = 0.0f, traceOut = 0.0f;
        int traceCount = 0;
    };

    //==============================================================================
    /** Afinador: deja pasar el sonido y guarda lo último que ha oído para analizarlo. */
    class Tuner final  : public Effect
    {
    public:
        bool canSleep() const override   { return false; }
        VALLEY_EFFECT_NAMES ("Tuner", "valleyTuner")

        explicit Tuner (te::PluginCreationInfo info)
            : Effect (info, { p ("reference", "Reference", 410.0f, 480.0f, 440.0f, Unit::hz) }) {}

        void prepare (double, int) override
        {
            ring.assign (ringSize, 0.0f);
            writePos.store (0);
        }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            auto w = writePos.load (std::memory_order_relaxed);

            for (int i = 0; i < n; ++i)
                ring[(size_t) ((w + i) & (ringSize - 1))] = 0.5f * (L[i] + R[i]);

            writePos.store (w + n, std::memory_order_release);
        }

        /** Se llama desde la interfaz: detección de tono (YIN) sobre lo último que sonó. */
        TunerReading analyse()
        {
            TunerReading r;

            if (ring.empty())
                return r;

            const int N = 4096;
            std::vector<float> x ((size_t) N);
            const auto w = writePos.load (std::memory_order_acquire);

            for (int i = 0; i < N; ++i)
                x[(size_t) i] = ring[(size_t) ((w - N + i) & (ringSize - 1))];

            double energy = 0.0;

            for (auto v : x)
                energy += (double) v * v;

            if (std::sqrt (energy / N) < 0.002)
                return r;

            const int W = N / 2;
            const int maxTau = std::min (W - 2, (int) (rate / 40.0));
            const int minTau = std::max (2, (int) (rate / 2000.0));
            std::vector<double> d ((size_t) maxTau + 2, 0.0);

            for (int tau = 1; tau <= maxTau; ++tau)
            {
                double s = 0.0;

                for (int j = 0; j < W; ++j)
                {
                    const double diff = (double) x[(size_t) j] - x[(size_t) (j + tau)];
                    s += diff * diff;
                }

                d[(size_t) tau] = s;
            }

            // Diferencia normalizada acumulada y primer mínimo bajo el umbral
            double running = 0.0;
            int best = -1;
            std::vector<double> cmnd ((size_t) maxTau + 2, 1.0);

            for (int tau = 1; tau <= maxTau; ++tau)
            {
                running += d[(size_t) tau];
                cmnd[(size_t) tau] = running > 0.0 ? d[(size_t) tau] * tau / running : 1.0;
            }

            for (int tau = minTau; tau < maxTau; ++tau)
            {
                if (cmnd[(size_t) tau] < 0.15)
                {
                    while (tau + 1 < maxTau && cmnd[(size_t) tau + 1] < cmnd[(size_t) tau])
                        ++tau;

                    best = tau;
                    break;
                }
            }

            if (best < 0)
                return r;

            // Interpolación parabólica del mínimo
            const double a = cmnd[(size_t) best - 1], b = cmnd[(size_t) best], c = cmnd[(size_t) best + 1];
            const double den = a - 2.0 * b + c;
            const double tau = best + (std::abs (den) > 1.0e-12 ? 0.5 * (a - c) / den : 0.0);

            r.frequency = rate / tau;
            const double midi = 69.0 + 12.0 * std::log2 (r.frequency / std::max (1.0f, value (0)));
            r.midiNote = (int) std::lround (midi);
            r.cents = (midi - r.midiNote) * 100.0;
            r.valid = r.midiNote > 0 && r.midiNote < 128;
            return r;
        }

    private:
        static constexpr int ringSize = 8192;
        std::vector<float> ring;
        std::atomic<int> writePos { 0 };
    };

    //==============================================================================
    // Crossfader del máster (como en Ableton): el valor lo deja el máster y lo leen las pistas A/B
    std::atomic<float> crossfadeNow { 0.0f };   // -1 (todo A) .. 1 (todo B)

    class Crossfader final  : public Effect
    {
    public:
        bool canSleep() const override   { return false; }
        VALLEY_EFFECT_NAMES ("Crossfader", "valleyCrossfader")

        explicit Crossfader (te::PluginCreationInfo info)
            : Effect (info, { p ("xfade", "Crossfader", -100.0f, 100.0f, 0.0f, Unit::percent) }) {}

        void prepare (double, int) override {}
        void process (float*, float*, int, const BlockInfo&) override    { crossfadeNow.store (value (0) / 100.0f); }
    };

    class XfadeGain final  : public Effect
    {
    public:
        bool canSleep() const override   { return false; }
        VALLEY_EFFECT_NAMES ("Crossfade A/B", "valleyXfadeGain")

        explicit XfadeGain (te::PluginCreationInfo info)
            : Effect (info, { choice ("side", "Side", { "A", "B" }, 0) }) {}

        void prepare (double sr, int) override   { gain.reset (sr, 0.02); }

        void process (float* L, float* R, int n, const BlockInfo&) override
        {
            // Curva de Ableton por defecto: el lado propio suena entero hasta el centro y luego baja
            const float x = juce::jlimit (-1.0f, 1.0f, crossfadeNow.load());
            const float own = choiceOf (0) == 0 ? x : -x;   // >0: el crossfader se aleja de este lado
            gain.setTargetValue (own <= 0.0f ? 1.0f : std::cos (own * juce::MathConstants<float>::halfPi));

            for (int i = 0; i < n; ++i)
            {
                const float g = gain.getNextValue();
                L[i] *= g;
                R[i] *= g;
            }
        }

    private:
        juce::SmoothedValue<float> gain { 1.0f };
    };

#include "GraniteKeys.inc"
#include "Atelier.inc"
#include "Estuario.inc"
#include "MixEffects.inc"
#include "Topobajo.inc"

    template <typename T>
    void registerOne (te::Engine& e)   { e.getPluginManager().createBuiltInType<T>(); }
}

//==============================================================================
static bool isStepped (Unit u)     { return u == Unit::choice || u == Unit::toggle || u == Unit::bits || u == Unit::count || u == Unit::steps; }

Effect::Effect (te::PluginCreationInfo info, std::vector<ParamSpec> s)
    : te::Plugin (info), specs (std::move (s))
{
    auto* um = getUndoManager();

    for (auto& sp : specs)
    {
        auto cv = std::make_unique<juce::CachedValue<float>>();
        cv->referTo (state, juce::Identifier (sp.id), um, sp.def);

        juce::NormalisableRange<float> range (sp.min, sp.max);

        if (isStepped (sp.unit))
            range.interval = 1.0f;

        if (sp.centre > sp.min && sp.centre < sp.max)
            range.setSkewForCentre (sp.centre);

        auto spec = sp;
        auto* param = addParam (sp.id, sp.name, range,
                                [spec] (float v)              { return format (spec, v); },
                                [spec] (const juce::String& t) { return parse (spec, t, spec.def); });
        param->attachToCurrentValue (*cv);
        params.push_back (param);
        values.push_back (std::move (cv));
        ranges.push_back (range);
        smoothable.push_back (isStepped (sp.unit) ? 0 : 1);
    }

    smoothed = std::make_unique<std::atomic<float>[]> (std::max<size_t> (1, params.size()));
    pushed = std::make_unique<std::atomic<float>[]> (std::max<size_t> (1, params.size()));
    rampTarget.assign (params.size(), std::numeric_limits<float>::quiet_NaN());
    rampStep.assign (params.size(), 0.0f);
    snapSmoothing();
}

void Effect::push (int i, float offset)
{
    pushed[(size_t) i].store (offset, std::memory_order_relaxed);
    if (offset != 0.0f) anyPushed.store (true, std::memory_order_relaxed);
}

float Effect::getMoved (int i) const
{
    const float v = params[(size_t) i]->getCurrentValue();
    if (! anyPushed.load (std::memory_order_relaxed)) return v;
    const float offset = pushed[(size_t) i].load (std::memory_order_relaxed);
    if (offset == 0.0f) return v;
    const auto& r = ranges[(size_t) i];
    return r.snapToLegalValue (r.convertFrom0to1 (juce::jlimit (0.0f, 1.0f, r.convertTo0to1 (v) + offset)));
}

float Effect::getMovedNormalised (int i) const      { return ranges[(size_t) i].convertTo0to1 (getMoved (i)); }

void Effect::snapSmoothing()
{
    for (size_t i = 0; i < params.size(); ++i)
        smoothed[i].store (getMoved ((int) i), std::memory_order_relaxed);
}

bool Effect::parametersMoving() const
{
    for (size_t i = 0; i < params.size(); ++i)
        if (getMoved ((int) i) != smoothed[i].load (std::memory_order_relaxed))
            return true;

    return false;
}

void Effect::stepSmoothing (int numSamples, bool automated)
{
    const bool anyOffset = anyPushed.load (std::memory_order_relaxed);
    for (size_t i = 0; i < params.size(); ++i)
    {
        const float target = getMoved ((int) i);
        const float cur = smoothed[i].load (std::memory_order_relaxed);

        if (cur == target)
            continue;

        // Botones y selectores, en seco; lo automatizado (y lo que mueve quien lo lleva dentro) ya llega en pasos de 32 muestras: tal cual, sin retraso
        if (! smoothable[i] || (automated && params[i]->isAutomationActive()) || (anyOffset && pushed[i].load (std::memory_order_relaxed) != 0.0f))
        {
            smoothed[i].store (target, std::memory_order_relaxed);
            continue;
        }

        // Cada cambio se reparte en 30 ms en línea recta, en la escala del mando (no en Hz o dB): escalones diminutos
        const auto& r = ranges[i];
        const float a = r.convertTo0to1 (cur), b = r.convertTo0to1 (target);

        if (target != rampTarget[i] || (b - a) * rampStep[i] <= 0.0f)
        {
            rampTarget[i] = target;
            rampStep[i] = (b - a) / (float) (0.03 * rate);
        }

        const float next = a + rampStep[i] * (float) numSamples;
        const bool arrived = rampStep[i] >= 0.0f ? next >= b : next <= b;
        smoothed[i].store (arrived ? target : r.convertFrom0to1 (next), std::memory_order_relaxed);
    }
}

Effect::~Effect()
{
    notifyListenersOfDeletion();

    for (auto& p : params)
        p->detachFromCurrentValue();
}

void Effect::watch (bool on)
{
    if (on && traceMemory == nullptr)
    {
        traceMemory = std::make_unique<Traces>();
        traces.store (traceMemory.get(), std::memory_order_release);
    }

    watchers.fetch_add (on ? 1 : -1, std::memory_order_relaxed);
}

juce::String Effect::format (const ParamSpec& s, float v)
{
    switch (s.unit)
    {
        case Unit::dB:       return v <= s.min + 0.05f && s.min <= -59.0f ? juce::String ("-inf dB") : juce::String (v, 1) + " dB";
        // Con 100 o más, sin decimales (juce::String (v, 0) no los quita: escribe «519.997»)
        case Unit::hz:       return v >= 999.5f ? juce::String (v / 1000.0f, 2) + " kHz" : (v < 99.95f ? juce::String (v, v < 10.0f ? 2 : 1) : juce::String (juce::roundToInt (v))) + " Hz";
        case Unit::ms:       return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " s" : (v < 99.95f ? juce::String (v, v < 10.0f ? 2 : 1) : juce::String (juce::roundToInt (v))) + " ms";
        case Unit::percent:  return juce::String (juce::roundToInt (v)) + " %";
        case Unit::degrees:  return juce::String (juce::roundToInt (v)) + juce::String::fromUTF8 ("°");
        case Unit::bits:     return juce::String (juce::roundToInt (v)) + " bits";
        case Unit::ratio:    return "1:" + juce::String (v, v < 10.0f ? 1 : 0);
        case Unit::semitones: return juce::String (v, 2) + " st";
        case Unit::times:    return juce::String (v, 2) + " x";
        case Unit::amount:
        case Unit::count:    return juce::String (juce::roundToInt (v));
        case Unit::tenths:   return juce::String (v, 1) + " %";
        case Unit::toggle:   return v >= 0.5f ? txt ("Yes") : txt ("No");
        case Unit::choice:   return s.choices[juce::jlimit (0, s.choices.size() - 1, juce::roundToInt (v))];
        case Unit::steps:    return (juce::roundToInt (v) > 0 ? "+" : "") + juce::String (juce::roundToInt (v)) + " st";
        case Unit::cents:    return (v > 0.05f && s.min < 0 ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " ct";
        case Unit::pan:      return std::abs (v) < 0.5f ? juce::String ("C") : juce::String (juce::roundToInt (std::abs (v))) + (v < 0 ? " L" : " R");
        case Unit::bipolar:  return (v >= 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, std::abs (v - std::round (v)) < 0.05f ? 0 : 1) + " %";
        case Unit::pitch:    { const float hz = 440.0f * std::exp2 ((v - 69.0f) / 12.0f); return hz >= 999.5f ? juce::String (hz / 1000.0f, hz < 10000.0f ? 2 : 1) + " kHz" : (hz < 99.95f ? juce::String (hz, 1) : juce::String (juce::roundToInt (hz))) + " Hz"; }
        case Unit::perSecond: return (v < 9.95f ? juce::String (v, 1) : juce::String (juce::roundToInt (v))) + " /s";
        case Unit::slope:    return (v > 0.05f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, 1) + " dB/oct";
        case Unit::oddEven:  return std::abs (v) < 0.5f ? juce::String ("All") : (v > 0 ? "Odd " : "Even ") + juce::String (juce::roundToInt (std::abs (v))) + " %";
        case Unit::plain:
        default:             return juce::String (v, 2);
    }
}

float Effect::parse (const ParamSpec& s, const juce::String& typed, float fallback)
{
    const auto text = typed.trim().replaceCharacter (',', '.').replaceCharacter ((juce::juce_wchar) 0x2212, '-');
    if (text.isEmpty()) return fallback;

    if (s.unit == Unit::choice)
    {
        for (int i = 0; i < s.choices.size(); ++i)
            if (s.choices[i].equalsIgnoreCase (text)) return (float) i;
        for (int i = 0; i < s.choices.size(); ++i)
            if (s.choices[i].startsWithIgnoreCase (text)) return (float) i;
    }
    if (s.unit == Unit::toggle)
    {
        if (text.equalsIgnoreCase ("on") || text.startsWithIgnoreCase ("y"))  return 1.0f;
        if (text.equalsIgnoreCase ("off") || text.startsWithIgnoreCase ("n")) return 0.0f;
    }
    if (s.unit == Unit::pan && text.equalsIgnoreCase ("c")) return 0.0f;
    if (s.unit == Unit::oddEven)
    {
        if (text.equalsIgnoreCase ("all")) return 0.0f;
        for (auto [word, sign] : { std::pair { "odd", 1.0f }, { "even", -1.0f } })
            if (text.startsWithIgnoreCase (word))
            {
                const auto rest = text.fromFirstOccurrenceOf (word, false, true).trim();
                return juce::jlimit (s.min, s.max, sign * (rest.isEmpty() ? 100.0f : std::abs (rest.getFloatValue())));
            }
    }
    if (text.startsWithIgnoreCase ("-inf") || text.startsWithIgnoreCase ("off")) return s.min;

    // El número y, detrás, su unidad
    const auto body = s.unit == Unit::ratio && text.startsWith ("1:") ? text.substring (2) : text;
    const auto number = body.initialSectionContainingOnly ("+-.0123456789");
    const auto unit = body.substring (number.length()).trim().toLowerCase();
    if (number.containsAnyOf ("0123456789"))
    {
        float v = number.trimCharactersAtStart ("+").getFloatValue();
        if (s.unit == Unit::hz || s.unit == Unit::pitch)    { if (unit.startsWith ("k")) v *= 1000.0f; }
        if (s.unit == Unit::ms)                             { if (unit.startsWith ("s")) v *= 1000.0f; }
        if (s.unit == Unit::pan)                            { if (unit.startsWith ("l")) v = -std::abs (v); }
        if (s.unit == Unit::steps || s.unit == Unit::semitones) { if (unit.startsWith ("oct")) v *= 12.0f; }
        if (s.unit == Unit::pitch)                          v = v > 0.0f ? 69.0f + 12.0f * std::log2 (v / 440.0f) : s.min;
        if (s.unit == Unit::choice)                         return fallback;        // un número suelto no elige nada
        return std::isfinite (v) ? juce::jlimit (s.min, s.max, v) : fallback;
    }

    // Una nota («A3», «F#2»): su frecuencia
    if (s.unit == Unit::hz || s.unit == Unit::pitch)
    {
        static const juce::String letters ("c d ef g a b");
        if (int step = letters.indexOfChar (juce::CharacterFunctions::toLowerCase (text[0])); step >= 0 && text[0] != ' ')
        {
            int at = 1;
            if (text[at] == '#') { ++step; ++at; } else if (text[at] == 'b') { --step; ++at; }
            const auto octave = text.substring (at);
            if (octave.isNotEmpty() && octave.containsOnly ("-0123456789"))
            {
                const auto note = (float) (step + 12 * (octave.getIntValue() + 1));      // C4 = 60, como en el resto de Valley
                return juce::jlimit (s.min, s.max, s.unit == Unit::pitch ? note : 440.0f * std::exp2 ((note - 69.0f) / 12.0f));
            }
        }
    }
    return fallback;
}

void Effect::initialise (const te::PluginInitialisationInfo& info)
{
    rate = info.sampleRate;
    monoScratch.setSize (1, std::max (64, info.blockSizeSamples));
    preparedBlock = std::max (64, info.blockSizeSamples);
    snapSmoothing();
    prepare (rate, std::max (64, info.blockSizeSamples));
}

void Effect::reset()
{
    snapSmoothing();
    clear();
}

void Effect::applyToBuffer (const te::PluginRenderContext& fc)
{
    if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0 || fc.destBuffer->getNumChannels() < 1)
        return;

    // Al exportar, rebotar o congelar en Windows, Tracktion llama a _fpreset() en cada bloque y vuelven los números
    // desnormales: en silencio, los filtros de un efecto que no duerme (Spectra) iban unas 15 veces más lentos.
    const juce::ScopedNoDenormals noDenormals;

    auto& b = *fc.destBuffer;
    const int start = fc.bufferStartSample, n = fc.bufferNumSamples;

    BlockInfo bi;
    bi.playing = fc.isPlaying;
    const auto t = fc.editTime.getStart();
    // OJO: en el hilo de audio, la secuencia interna (como hace Tracktion). edit.tempoSequence.toBeats() puede
    // ponerse a rehacer el tempo aquí mismo y coger el cerrojo de la tarjeta: bloques de 1 s (o un cuelgue).
    const auto& tempo = edit.tempoSequence.getInternalSequence();
    bi.beat = tempo.toBeats (t).inBeats();
    bi.bpm = tempo.getBpmAt (t);

    // Sidechain: los canales 3 y 4 traen la pista que controla el detector
    scL = scR = nullptr;

    if (wantsSidechain() && getSidechainSourceID().isValid() && b.getNumChannels() >= 4)
    {
        scL = b.getReadPointer (2, start);
        scR = b.getReadPointer (3, start);
    }

    // Reposo en silencio (-100 dB): entrada (y sidechain) en silencio y salida ya apagada durante toda la cola
    if (canSleep())
    {
        constexpr float threshold = 1.0e-5f;
        auto peak = [n] (const float* p)
        {
            float m = 0.0f;
            for (int i = 0; i < n; ++i)
                m = std::max (m, std::abs (p[i]));
            return m;
        };

        float in = 0.0f;
        for (int c = 0; c < std::min (2, b.getNumChannels()); ++c)
            in = std::max (in, peak (b.getReadPointer (c, start)));
        display.input.store (heldPeak (display.input, in, n), std::memory_order_relaxed);
        if (scL != nullptr)
            in = std::max ({ in, peak (scL), peak (scR) });

        if (in < threshold && silentSeconds >= tailSeconds())
        {
            if (! sleeping.load (std::memory_order_relaxed))
            {
                sleeping.store (true, std::memory_order_relaxed);
                setReduction (0.0f);
            }

            b.clear (0, start, n);
            if (b.getNumChannels() >= 2)
                b.clear (1, start, n);
            return;
        }

        sleeping.store (false, std::memory_order_relaxed);

        if (in >= threshold)
            silentSeconds = 0.0;
    }

    auto* trace = isWatched() ? traces.load (std::memory_order_acquire) : nullptr;
    const auto traceAt = trace != nullptr ? trace->write.load (std::memory_order_relaxed) : 0u;
    const auto copyTo = [&] (auto& ring, int left, int right)
    {
        const float* l = b.getReadPointer (left, start);
        const float* r = b.getReadPointer (right, start);
        for (int i = 0; i < n; ++i)
            ring[(traceAt + (unsigned) i) & (Traces::size - 1)].store (0.5f * (l[i] + r[i]), std::memory_order_relaxed);
    };
    const int second = b.getNumChannels() > 1 ? 1 : 0;
    if (trace != nullptr) copyTo (trace->in, 0, second);

    const bool hasSidechain = scL != nullptr;

    auto processRange = [&] (int offset, int num)
    {
        if (offset > 0)
            bi.beat = tempo.toBeats (t + te::TimeDuration::fromSamples (offset, rate)).inBeats();

        if (hasSidechain)
        {
            scL = b.getReadPointer (2, start + offset);
            scR = b.getReadPointer (3, start + offset);
        }

        if (b.getNumChannels() >= 2)
        {
            process (b.getWritePointer (0, start + offset), b.getWritePointer (1, start + offset), num, bi);
        }
        else
        {
            // Mono: se procesa como estéreo y se vuelve a juntar
            for (int done = 0; done < num;)
            {
                const int m = std::min (monoScratch.getNumSamples(), num - done);
                float* l = b.getWritePointer (0, start + offset + done);
                float* r = monoScratch.getWritePointer (0);
                std::copy (l, l + m, r);
                process (l, r, m, bi);

                for (int i = 0; i < m; ++i)
                    l[i] = 0.5f * (l[i] + r[i]);

                done += m;
            }
        }
    };

    // Mientras algún parámetro se mueve (un mando o la automatización), el bloque se procesa en trozos de 32 muestras:
    // los cambios llegan suaves (sin "zipper") y la automatización cae en su sitio, no solo al principio del bloque.
    // Con todo quieto, de una vez (lo normal: no cuesta nada).
    const bool automated = fc.isPlaying && ! fc.isScrubbing && isAutomationNeeded()
                            && edit.getAutomationRecordManager().isReadingAutomation();

    if (! automated && ! parametersMoving())
    {
        // De una vez; si llega un bloque mayor que el previsto (al exportar con compensación de latencia, algunas
        // tarjetas...), en partes: un efecto nunca recibe más muestras de las que preparó
        for (int done = 0; done < n; done += preparedBlock)
            processRange (done, std::min (preparedBlock, n - done));
    }
    else
    {
        constexpr int subBlock = 32;

        for (int done = 0; done < n; done += subBlock)
        {
            const int m = std::min (subBlock, n - done);

            if (automated && done > 0)
                updateParameterStreams (t + te::TimeDuration::fromSamples (done, rate));

            stepSmoothing (m, automated);
            processRange (done, m);
        }
    }

    // Fuera infinitos y disparates. Con el umbral de serie de Tracktion, todo lo que no llegara a −108 dBFS se quedaba en cero: las colas se rompían al apagarse, y cada efecto
    // dejaba un resto de distorsión a −110 dBFS. A −180, el silencio sigue llegando a cero y lo que suena no se toca.
    te::sanitiseValues (b, start, n, 4.0f, 1.0e-9f);

    if (trace != nullptr)
    {
        copyTo (trace->left, 0, 0);
        copyTo (trace->right, second, second);
        trace->write.store (traceAt + (unsigned) n, std::memory_order_release);
    }

    if (canSleep() || isWatched())
    {
        const float leftPeak = b.getMagnitude (0, start, n);
        const float rightPeak = b.getNumChannels() > 1 ? b.getMagnitude (1, start, n) : leftPeak;
        const float out = std::max (leftPeak, rightPeak);
        const float left = heldPeak (display.left, leftPeak, n), right = heldPeak (display.right, rightPeak, n);
        display.left.store (left, std::memory_order_relaxed);
        display.right.store (right, std::memory_order_relaxed);

        display.peak.store (std::max (left, right), std::memory_order_relaxed);
        display.sampleRate.store ((float) rate, std::memory_order_relaxed);
        display.frame.fetch_add (1, std::memory_order_release);
        if (out < 1.0e-5f)
            silentSeconds += n / rate;
        else
            silentSeconds = 0.0;
    }
}

void Effect::getChannelNames (juce::StringArray* ins, juce::StringArray* outs)
{
    te::Plugin::getChannelNames (ins, outs);

    if (ins != nullptr && wantsSidechain())
    {
        while (ins->size() < 2)
            ins->add (ins->isEmpty() ? "L" : "R");

        ins->add ("Sidechain L");
        ins->add ("Sidechain R");
    }
}

void Effect::restorePluginStateFromValueTree (const juce::ValueTree& v)
{
    for (size_t i = 0; i < specs.size(); ++i)
        if (v.hasProperty (juce::Identifier (specs[i].id)))
            values[i]->setValue ((float) v.getProperty (juce::Identifier (specs[i].id)), nullptr);

    for (auto& p : params)
        p->updateFromAttachedValue();
}

/** Al deshacer o rehacer, Tracktion devuelve el valor guardado a su sitio, pero no avisa al parámetro: el proyecto decía
    una cosa y sonaba otra. Aquí el parámetro sigue a lo guardado (de un gesto, de un preset o de un cambio A/B). */
void Effect::valueTreePropertyChanged (juce::ValueTree& v, const juce::Identifier& id)
{
    te::Plugin::valueTreePropertyChanged (v, id);

    if (v == state)
        if (auto* um = getUndoManager(); um != nullptr && um->isPerformingUndoRedo())
            for (size_t i = 0; i < specs.size(); ++i)
                if (values[i]->getPropertyID() == id)
                {
                    params[i]->setParameter ((float) v.getProperty (id, specs[i].def), juce::sendNotificationSync);
                    break;
                }
}

//==============================================================================
juce::String effectFamilyName (EffectFamily family)
{
    switch (family)
    {
        case EffectFamily::filter: return txt ("EQ & Filters");
        case EffectFamily::dynamics: return txt ("Dynamics");
        case EffectFamily::drive: return txt ("Saturation & Distortion");
        case EffectFamily::modulation: return txt ("Modulation & Stereo");
        case EffectFamily::space: return txt ("Delay & Reverb");
        case EffectFamily::rhythm: return txt ("Rhythm & Slicing");
        case EffectFamily::spectral: return txt ("Spectral & Granular");
        case EffectFamily::resonance: return txt ("Sub Bass & Resonance");
        case EffectFamily::utility: return txt ("Utilities & Analysis");
        case EffectFamily::count: break;
    }

    return {};
}

const std::vector<EffectType>& getEffectTypes()
{
    static const std::vector<EffectType> types {
        { Utility::xmlTypeName,        "Utility",         txt ("Gain, pan, stereo width, mono and polarity inversion"), EffectFamily::utility },
        { AutoFilter::xmlTypeName,     "Auto Filter",     txt ("Filter with LFO and envelope follower"), EffectFamily::filter },
        { ChorusEnsemble::xmlTypeName, "Chorus-Ensemble", txt ("Chorus, ensemble and vibrato"), EffectFamily::modulation },
        { PhaserFlanger::xmlTypeName,  "Phaser-Flanger",  txt ("Phaser, flanger and doubler"), EffectFamily::modulation },
        { AutoPan::xmlTypeName,        "Auto Pan",        txt ("Tempo-syncable LFO panning and tremolo"), EffectFamily::modulation },
        { Overdrive::xmlTypeName,      "Overdrive",       txt ("Stompbox distortion"), EffectFamily::drive },
        { Redux::xmlTypeName,          "Redux",           txt ("Bit depth and sample rate reduction"), EffectFamily::drive },
        { Gate::xmlTypeName,           "Gate",            txt ("Noise gate"), EffectFamily::dynamics },
        { Limiter::xmlTypeName,        "Limiter",         txt ("Mastering limiter"), EffectFamily::dynamics },
        { EqEight::xmlTypeName,        "EQ Eight",        txt ("Eight-band EQ with spectrum analyzer"), EffectFamily::filter },
        { Compressor::xmlTypeName,     "Compressor",      txt ("Sidechain compressor"), EffectFamily::dynamics },
        { GlueCompressor::xmlTypeName, "Glue Compressor", txt ("Bus compressor for mix glue"), EffectFamily::dynamics },
        { StereoDelay::xmlTypeName,    "Delay",           txt ("Tempo-synced stereo delay with ping-pong"), EffectFamily::space },
        { Saturator::xmlTypeName,      "Saturator",       txt ("Multi-curve saturation and distortion"), EffectFamily::drive },
        { Transient::xmlTypeName,      "Transient",       txt ("Boost or soften attack and sustain"), EffectFamily::dynamics },
        { Tuner::xmlTypeName,          "Tuner",           txt ("Tuner"), EffectFamily::utility },
        { Rift::xmlTypeName, "Rift", "Tempo-synced repeats with dry bass", EffectFamily::rhythm, true, txt ("rhythmic repeat loop reverse stutter") },
        { Morph::xmlTypeName, "Morph", "Multiband envelope cross-synthesis with sidechain", EffectFamily::spectral, true, txt ("bands sidechain vocoder") },
        { Flux::xmlTypeName, "Flux", "Tempo-synced filter and gate", EffectFamily::modulation, true, txt ("rhythmic LFO gate filter") },
        { Abyss::xmlTypeName, "Abyss", "Envelope-triggered sub hits", EffectFamily::resonance, true, txt ("sub bass impact envelope") },
        { Estuario::xmlTypeName, "Estuario", txt ("Hybrid reverb. Drop a clip to use it as an impulse response."), EffectFamily::space, true, txt ("hybrid reverb convolution IR room tail freeze") },
        { Horizon::xmlTypeName, "Horizon", "Space with cross-channel reflections", EffectFamily::space, true, txt ("reverb reflections ambience delay") },
        { Mutation::xmlTypeName, "Mutation", "Analog-style saturation, wavefolding and evolving textures", EffectFamily::drive, true, txt ("fold wavefolding lo-fi feedback") },
        { Strata::xmlTypeName, "Strata", "Mid and high saturation above the crossover", EffectFamily::drive, true, txt ("multiband warmth mids") },
        { Spectra::xmlTypeName, "Spectra", "24-band resynthesis and freeze", EffectFamily::spectral, true, txt ("resynthesis freeze") },
        { Vortex::xmlTypeName, "Vortex", "Stereo detuned resonator", EffectFamily::resonance, true, txt ("feedback stereo comb") },
        { Topobajo::xmlTypeName, "Topobajo", txt ("Turn drums into tuned neuro, Reese, growl and sub bass"), EffectFamily::resonance, false, txt ("sub bass 808 drums resonator growl neuro reese dnb dubstep") },

    };

    return types;
}

void registerEffects (te::Engine& e)
{
    registerOne<GraniteKeys> (e);      // este y Granite (el efecto) ya no se ofrecen: los sustituye el instrumento Granite, pero los proyectos que los llevan se siguen abriendo
    registerOne<Rift> (e);
    registerOne<Morph> (e);
    registerOne<Flux> (e);
    registerOne<Abyss> (e);
    registerOne<Estuario> (e);
    registerOne<Horizon> (e);
    registerOne<Mutation> (e);
    registerOne<Strata> (e);
    registerOne<Granite> (e);
    registerOne<Spectra> (e);
    registerOne<Vortex> (e);
    registerOne<Topobajo> (e);
    registerOne<Utility> (e);
    registerOne<AutoFilter> (e);
    registerOne<Redux> (e);
    registerOne<Limiter> (e);
    registerOne<ChorusEnsemble> (e);
    registerOne<PhaserFlanger> (e);
    registerOne<Overdrive> (e);
    registerOne<AutoPan> (e);
    registerOne<Gate> (e);
    registerOne<Tuner> (e);
    registerOne<EqEight> (e);
    registerOne<Compressor> (e);
    registerOne<GlueCompressor> (e);
    registerOne<StereoDelay> (e);
    registerOne<Saturator> (e);
    registerOne<Transient> (e);
    registerOne<Crossfader> (e);
    registerOne<XfadeGain> (e);
}

const char* crossfaderType()    { return Crossfader::xmlTypeName; }
const char* xfadeGainType()     { return XfadeGain::xmlTypeName; }

bool isEqEight (te::Plugin& p)                    { return dynamic_cast<EqEight*> (&p) != nullptr; }
double eqSampleRate (te::Plugin& p)               { auto* e = dynamic_cast<EqEight*> (&p); return e != nullptr ? e->sampleRateForDisplay() : 48000.0; }

double eqResponseDb (te::Plugin& p, double hz, int onlyBand)
{
    auto* e = dynamic_cast<EqEight*> (&p);
    return e != nullptr ? e->responseDb (hz, onlyBand) : 0.0;
}

int eqReadSpectrum (te::Plugin& p, float* dest, int n)
{
    auto* e = dynamic_cast<EqEight*> (&p);
    return e != nullptr ? e->tap.read (dest, n) : 0;
}

bool isInternal (te::Plugin& p)
{
    return dynamic_cast<Crossfader*> (&p) != nullptr || dynamic_cast<XfadeGain*> (&p) != nullptr;
}

TunerReading readTuner (te::Plugin& p)
{
    if (auto* t = dynamic_cast<Tuner*> (&p))
        return t->analyse();

    return {};
}

bool isTuner (te::Plugin& p)
{
    return dynamic_cast<Tuner*> (&p) != nullptr;
}

juce::String noteName (int midiNote)
{
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[((midiNote % 12) + 12) % 12]) + juce::String (midiNote / 12 - 1);
}
}
