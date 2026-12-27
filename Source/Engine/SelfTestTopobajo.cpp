// Autopruebas de Topobajo (batería a bajo): que cada estilo dé la nota pedida, que CAÍDA dure lo que dice, que nada
// pase de 0 dBFS, que girar los mandos no haga clic, que suene igual con cualquier bloque y que se guarde.
#include "SelfTestArrange.h"
#include "Effects/Effects.h"

namespace valley
{
namespace
{
    constexpr double rate = 48000.0;
    constexpr const char* type = "valleyTopobajo";
    enum { bajo, nota, estilo, tono1, tono2, color, caida, movimiento, pegada, afinar, libre, numParams };
    constexpr int numStyles = 7;
    const char* const styleNames[] = { "Resonador", "Sub", "Growl", "Neuro", "Reese", "Triturado", "Monstruo" };

    using Audio = juce::AudioBuffer<float>;
    using Settings = std::array<float, numParams>;

    double noteHz (int index)     { return 440.0 * std::exp2 ((24 + index - 69) / 12.0); }

    /** Un golpe de batería: bombo con caída de tono y un chasquido de ruido. */
    void addHit (Audio& b, double seconds, float gain)
    {
        juce::Random rnd (7);
        const int start = (int) (seconds * rate);
        double phase = 0.0;

        for (int i = 0; i < (int) (0.12 * rate) && start + i < b.getNumSamples(); ++i)
        {
            const double t = i / rate;
            phase += (48.0 + 140.0 * std::exp (-t / 0.02)) / rate;
            const double v = 0.8 * std::exp (-t / 0.03) * std::sin (juce::MathConstants<double>::twoPi * phase)
                              + 0.2 * std::exp (-t / 0.004) * (rnd.nextDouble() * 2.0 - 1.0);
            for (int c = 0; c < 2; ++c)
                b.addSample (c, start + i, gain * (float) v);
        }
    }

    void setAll (fx::Effect& e, const Settings& s)
    {
        for (int i = 0; i < numParams; ++i)
            e.getParam (i).setParameter (s[(size_t) i], juce::dontSendNotification);
    }

    /** Pasa el audio por el efecto, por bloques. `before` se llama al empezar cada bloque (para mover mandos). */
    void run (fx::Effect& e, Audio& b, int block, std::function<void (int)> before = nullptr)
    {
        e.baseClassInitialise ({ te::TimePosition(), rate, block });

        for (int pos = 0; pos < b.getNumSamples(); pos += block)
        {
            const int n = std::min (block, b.getNumSamples() - pos);

            if (before != nullptr)
                before (pos);

            te::PluginRenderContext rc (&b, pos, n, nullptr, 0.0,
                                        { te::TimePosition::fromSeconds (pos / rate), te::TimePosition::fromSeconds ((pos + n) / rate) },
                                        false, false, false, false);
            e.applyToBuffer (rc);
        }

        e.baseClassDeinitialise();
    }

    /** Desafinación en cents respecto a `hz`: autocorrelación a 8 periodos, buscando a ±3 % (medio semitono). */
    double centsOff (const Audio& b, double from, double hz)
    {
        const float* d = b.getReadPointer (0) + (int) (from * rate);
        const double centre = 8.0 * rate / hz;
        const int lo = (int) (centre * 0.97) - 1, hi = (int) (centre * 1.03) + 1, len = (int) (0.4 * rate);
        std::vector<double> r;

        for (int lag = lo; lag <= hi; ++lag)
        {
            double xy = 0.0, xx = 0.0, yy = 0.0;

            for (int i = 0; i < len; ++i)
            {
                xy += (double) d[i] * d[i + lag];
                xx += (double) d[i] * d[i];
                yy += (double) d[i + lag] * d[i + lag];
            }

            r.push_back (xy / std::sqrt (xx * yy + 1.0e-20));
        }

        const auto best = (int) (std::max_element (r.begin(), r.end()) - r.begin());

        if (best == 0 || best == (int) r.size() - 1 || r[(size_t) best] < 0.8)
            return 1000.0;

        const double y0 = r[(size_t) best - 1], y1 = r[(size_t) best], y2 = r[(size_t) best + 1];
        const double lag = lo + best + 0.5 * (y0 - y2) / (y0 - 2.0 * y1 + y2);
        return 1200.0 * std::log2 (centre / lag);
    }

    double rmsDb (const Audio& b, double from, double seconds)
    {
        return juce::Decibels::gainToDecibels ((double) b.getRMSLevel (0, (int) (from * rate), (int) (seconds * rate)), -200.0);
    }

    /** Mayor curvatura (segunda diferencia) de un tramo: un clic la dispara, una onda suave no. */
    double worstBend (const Audio& b, double from, double to)
    {
        const float* d = b.getReadPointer (0);
        double worst = 0.0;

        for (int i = (int) (from * rate) + 2; i < (int) (to * rate); ++i)
            worst = std::max (worst, std::abs ((double) d[i] - 2.0 * d[i - 1] + d[i - 2]));

        return worst;
    }

    /** Dos compases de batería, de drum & bass (174 BPM) o de dubstep (140) (bombo, caja y platos sintéticos, con algo de estéreo en los platos). */
    Audio makeLoop (bool dubstep)
    {
        const double step = 60.0 / (dubstep ? 140.0 : 174.0) / 4.0;   // semicorchea
        Audio b (2, (int) (32 * step * rate));
        b.clear();
        juce::Random rnd (21);
        auto noise = [&rnd] { return rnd.nextDouble() * 2.0 - 1.0; };
        auto add = [&] (int at, double seconds, float left, float right, std::function<double (double)> voice)
        {
            const int start = (int) (at * step * rate);

            for (int i = 0; i < (int) (seconds * rate) && start + i < b.getNumSamples(); ++i)
            {
                const auto v = (float) voice (i / rate);
                b.addSample (0, start + i, left * v);
                b.addSample (1, start + i, right * v);
            }
        };

        for (int at : dubstep ? std::vector<int> { 0, 3, 6, 14, 16, 19, 22, 29 } : std::vector<int> { 0, 7, 10, 16, 18, 26, 30 })
        {
            double phase = 0.0;
            add (at, 0.2, 0.75f, 0.75f, [&] (double t)
            {
                phase += (50.0 + 160.0 * std::exp (-t / 0.018)) / rate;
                return std::exp (-t / 0.05) * std::sin (juce::MathConstants<double>::twoPi * phase) * std::min (1.0, t / 0.0005);
            });
        }

        for (int at : dubstep ? std::vector<int> { 8, 24, 31 } : std::vector<int> { 4, 12, 20, 28, 31 })
            add (at, 0.18, at == 31 ? 0.22f : 0.45f, at == 31 ? 0.22f : 0.45f, [&] (double t)
                 { return 0.6 * std::exp (-t / 0.045) * noise() + 0.6 * std::exp (-t / 0.03) * std::sin (juce::MathConstants<double>::twoPi * 190.0 * t); });

        for (int at = 0; at < 32; ++at)
        {
            double last = 0.0;
            const float g = at % 4 == 2 ? 0.2f : 0.1f;
            add (at, 0.05, g * (at % 2 == 0 ? 1.0f : 0.6f), g * (at % 2 == 0 ? 0.6f : 1.0f), [&] (double t)
                 { const double x = noise(), v = x - last; last = x; return 0.6 * std::exp (-t / 0.012) * v; });
        }

        return b;
    }

    /** Demo para escuchar: batería sola y Neuro, Reese, Triturado y Monstruo (el bajo solo y con la batería). El segundo compás sube
        tres semitonos. Al final, Monstruo con la afinación libre bajando una octava en cada compás. Todos los tramos van a la misma sonoridad (RMS), para comparar el timbre y no el volumen. */
    bool writeDemo (fx::Effect& e, const juce::File& file, bool dubstep)
    {
        const auto loop = makeLoop (dubstep);
        const int len = loop.getNumSamples(), gap = (int) (0.4 * rate), section = len + gap;
        Audio out (2, section * 10);
        out.clear();
        const float tone1[] = { 500.0f, 400.0f, 2500.0f, 700.0f, 700.0f }, tone2[] = { 5000.0f, 2800.0f, 5500.0f, 5500.0f, 5500.0f };
        const float colour[] = { 65.0f, 45.0f, 70.0f, 75.0f, 75.0f }, move[] = { 85.0f, 60.0f, 90.0f, 90.0f, 90.0f };
        const float root = dubstep ? 4.0f : 5.0f;   // E1 y F1

        for (int part = 0; part < 10; ++part)
        {
            Audio b (2, section);
            b.clear();

            for (int c = 0; c < 2; ++c)
                b.copyFrom (c, 0, loop, c, 0, len);

            if (part > 0)
            {
                const int k = (part - 1) / 2;
                setAll (e, { part % 2 == 1 ? 100.0f : 55.0f, root, (float) std::min (6, 3 + k), tone1[k], tone2[k], colour[k],
                             dubstep ? 900.0f : 600.0f, move[k], 10.0f, part == 9 ? 1.0f : 0.0f, 87.3f });
                run (e, b, 480, [&] (int pos)
                {
                    if (part == 9)   // la automatización: una octava hacia abajo en cada compás
                        e.getParam (libre).setParameter ((float) (87.3 * std::exp2 (-std::fmod (2.0 * pos / len, 1.0))), juce::dontSendNotification);

                    if (pos / 480 == len / 2 / 480)
                        e.getParam (nota).setParameter (root + 3.0f, juce::dontSendNotification);
                });
            }

            const float rms = std::max (1.0e-6f, 0.5f * (b.getRMSLevel (0, 0, len) + b.getRMSLevel (1, 0, len)));
            const float gain = std::min (0.12f / rms, 0.89f / std::max (1.0e-6f, b.getMagnitude (0, section)));
            std::cout << "  ..    demo, tramo " << part << ": " << part * section / rate << " s, RMS "
                      << juce::Decibels::gainToDecibels (rms * gain) << " dB, pico antes de igualar " << b.getMagnitude (0, section) << std::endl;
            b.applyGain (gain);
            b.applyGainRamp (section - gap / 2, gap / 2, 1.0f, 0.0f);

            for (int c = 0; c < 2; ++c)
                out.copyFrom (c, part * section, b, c, 0, section);
        }

        file.deleteFile();
        juce::WavAudioFormat wav;
        auto stream = file.createOutputStream();

        if (stream == nullptr)
            return false;

        std::unique_ptr<juce::AudioFormatWriter> w (wav.createWriterFor (stream.get(), rate, 2, 24, {}, 0));

        if (w == nullptr)
            return false;

        stream.release();   // ahora es del escritor
        return w->writeFromAudioSampleBuffer (out, 0, out.getNumSamples());
    }

    fx::Effect* findTopobajo (AudioEngine& audio)
    {
        for (auto* t : audio.getTracks())
            for (auto* p : t->pluginList)
                if (p->getPluginType() == type)
                    return dynamic_cast<fx::Effect*> (p);

        return nullptr;
    }
}

void runTopobajoTests (AudioEngine& audio, const juce::File& folder, const SelfTestCheck& check)
{
    audio.newProject();
    auto* track = audio.addAudioTrack();
    auto* e = track != nullptr ? dynamic_cast<fx::Effect*> (audio.addEffect (track->pluginList, type)) : nullptr;
    check (e != nullptr && e->getNumParams() == numParams, "Topobajo: crear");

    if (e == nullptr || e->getNumParams() != numParams)
        return;

    const Settings base { 100.0f, 9.0f, 0.0f, 900.0f, 2200.0f, 35.0f, 4000.0f, 60.0f, 20.0f, 0.0f, 55.0f };

    // --- Afinación: E1, A1, A2 y C4 en todos los estilos ---
    for (int style = 0; style < numStyles; ++style)
    {
        double worst = 0.0;

        for (int note : { 4, 9, 21, 36 })
        {
            auto s = base;
            s[estilo] = (float) style;
            s[nota] = (float) note;
            s[movimiento] = 0.0f;   // sierras al unísono: se mide la nota, no el batido
            setAll (*e, s);
            Audio b (2, (int) (1.6 * rate));
            b.clear();
            addHit (b, 0.0, 0.9f);
            run (*e, b, 512);
            const double c = centsOff (b, 0.5, noteHz (note));

            if (std::abs (c) > std::abs (worst))
                worst = c;
        }

        check (std::abs (worst) < 5.0, fmt ("Topobajo %s: afinado (peor nota, %.2f cents)", styleNames[style], worst));
    }

    // --- CAÍDA: 60 dB en el tiempo que marca (a 1 s, 18 dB entre 0,2 y 0,5 s) ---
    for (int style = 0; style < 2; ++style)
    {
        auto s = base;
        s[estilo] = (float) style;
        s[color] = 0.0f;
        s[caida] = 1000.0f;
        setAll (*e, s);
        Audio b (2, (int) rate);
        b.clear();
        addHit (b, 0.0, 0.5f);
        run (*e, b, 512);
        const double drop = rmsDb (b, 0.2, 0.1) - rmsDb (b, 0.5, 0.1);
        check (std::abs (drop - 18.0) < 2.0, fmt ("Topobajo %s: la caída dura lo que dice (%.1f dB, esperado 18)", styleNames[style], drop));
    }

    // --- Conserva el ritmo y suena en un nivel útil con los valores de fábrica ---
    for (int style = 0; style < numStyles; ++style)
    {
        auto s = base;
        s[estilo] = (float) style;
        s[caida] = 250.0f;
        setAll (*e, s);
        Audio b (2, (int) (1.3 * rate));
        b.clear();
        addHit (b, 0.1, 0.8f);
        addHit (b, 0.6, 0.8f);
        run (*e, b, 512);
        const double hit = rmsDb (b, 0.6, 0.08), gap = rmsDb (b, 0.5, 0.08), start = rmsDb (b, 0.0, 0.08);
        check (start < -120.0 && hit - gap > 30.0 && hit > -20.0,
               fmt ("Topobajo %s: sigue los golpes (golpe %.1f dB, hueco %.1f dB)", styleNames[style], hit, gap));
    }

    // --- BAJO a 0: la batería sale intacta ---
    {
        auto s = base;
        s[bajo] = 0.0f;
        setAll (*e, s);
        Audio b (2, 24000), ref;
        juce::Random rnd (3);

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                b.setSample (c, i, rnd.nextFloat() - 0.5f);

        ref.makeCopyOf (b);
        run (*e, b, 512);
        bool same = true;

        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < b.getNumSamples(); ++i)
                same = same && b.getSample (c, i) == ref.getSample (c, i);

        check (same, "Topobajo: con BAJO a 0 la batería sale idéntica");
    }

    // --- Mandos al azar con ruido a tope (y a +12 dB): ni pasa de 0 dBFS ni se rompe ---
    {
        juce::Random rnd (11);
        float worst = 0.0f;
        bool finite = true;

        for (int k = 0; k < 90; ++k)
        {
            Settings s;

            for (int i = 0; i < numParams; ++i)
                s[(size_t) i] = e->getParam (i).valueRange.convertFrom0to1 (k % 9 == 0 ? (float) rnd.nextInt (2) : rnd.nextFloat());

            s[bajo] = 100.0f;
            s[estilo] = (float) (k % numStyles);
            setAll (*e, s);
            Audio b (2, 14400);
            const float gain = k % 2 == 0 ? 1.0f : 4.0f;

            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, gain * (rnd.nextFloat() * 2.0f - 1.0f));

            run (*e, b, 256);

            for (int i = 0; i < b.getNumSamples(); ++i)
                finite = finite && std::isfinite (b.getSample (0, i));

            worst = std::max (worst, b.getMagnitude (0, b.getNumSamples()));
        }

        check (finite && worst <= 1.0f, fmt ("Topobajo: 90 ajustes al azar con ruido a tope, sin pasar de 0 dBFS (pico %.4f)", worst));
    }

    // --- Igual con cualquier tamaño de bloque ---
    for (int style = 0; style < numStyles; ++style)
    {
        auto s = base;
        s[estilo] = (float) style;
        setAll (*e, s);
        Audio src (2, 48000);
        src.clear();
        addHit (src, 0.05, 0.8f);
        addHit (src, 0.4, 0.5f);
        Audio a, b;
        a.makeCopyOf (src);
        b.makeCopyOf (src);
        run (*e, a, 512);
        run (*e, b, 37);
        double diff = 0.0;

        for (int i = 0; i < src.getNumSamples(); ++i)
            diff = std::max (diff, (double) std::abs (a.getSample (0, i) - b.getSample (0, i)));

        check (diff < 1.0e-6, fmt ("Topobajo %s: igual con bloques de 512 y de 37 (diferencia %.1e)", styleNames[style], diff));
    }

    // --- Cambiar la nota o el estilo mientras suena no hace clic ---
    {
        auto bend = [&] (int startStyle, int param, float newValue)
        {
            auto s = base;
            s[estilo] = (float) startStyle;
            s[nota] = 9.0f;
            setAll (*e, s);
            Audio b (2, (int) (1.0 * rate));

            for (int i = 0; i < b.getNumSamples(); ++i)
                for (int c = 0; c < 2; ++c)
                    b.setSample (c, i, 0.4f * (float) std::sin (juce::MathConstants<double>::twoPi * 55.0 * i / rate));

            run (*e, b, 480, [&] (int pos)
            {
                if (pos == 24000)
                    e->getParam (param).setParameter (newValue, juce::dontSendNotification);
            });

            const double calm = std::max (worstBend (b, 0.4, 0.499), worstBend (b, 0.8, 0.99));
            return worstBend (b, 0.499, 0.6) / std::max (1.0e-9, calm);
        };

        for (int style = 0; style < numStyles; ++style)
        {
            const double r = bend (style, nota, 16.0f);
            check (r < 4.0, fmt ("Topobajo %s: cambiar de nota no hace clic (curvatura ×%.1f)", styleNames[style], r));
        }

        const double r = std::max ({ bend (0, estilo, 1.0f), bend (1, estilo, 2.0f), bend (2, estilo, 3.0f), bend (3, estilo, 4.0f), bend (4, estilo, 5.0f), bend (5, estilo, 6.0f), bend (6, estilo, 0.0f) });
        check (r < 4.0, fmt ("Topobajo: cambiar de estilo no hace clic (curvatura ×%.1f)", r));
    }

    // --- Los estilos con oscilador en la nota más aguda, con COLOR y brillo a tope: sin aliasing audible ---
    for (int style : { 2, 3, 4, 6 })
    {
        auto s = base;
        s[estilo] = (float) style;
        s[movimiento] = 0.0f;   // sierras al unísono: así, lo que no es armónico es aliasing
        s[nota] = 36.0f;
        s[color] = 100.0f;
        s[tono2] = 12000.0f;
        setAll (*e, s);
        constexpr int order = 15, size = 1 << order;
        Audio b (2, size + 24000);

        for (int c = 0; c < 2; ++c)   // una entrada constante deja el oscilador quieto: solo hay armónicos y, si acaso, aliasing
            juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.6f, b.getNumSamples());

        run (*e, b, 512);
        std::vector<float> fft ((size_t) size * 2, 0.0f);
        std::copy (b.getReadPointer (0) + 24000, b.getReadPointer (0) + 24000 + size, fft.begin());
        juce::dsp::WindowingFunction<float> ((size_t) size, juce::dsp::WindowingFunction<float>::blackmanHarris).multiplyWithWindowingTable (fft.data(), (size_t) size);
        juce::dsp::FFT (order).performFrequencyOnlyForwardTransform (fft.data());
        double harmonic = 0.0, other = 0.0;

        for (int k = 20; k < size / 2; ++k)
        {
            const double step = noteHz (36) * (style == 6 ? 0.5 : 1.0);   // Monstruo lleva una voz una octava por debajo
            const double h = k * rate / size / step;
            const bool near = std::abs (h - std::round (h)) * step < 6.0 * rate / size;
            (near ? harmonic : other) += (double) fft[(size_t) k] * fft[(size_t) k];
        }

        const double db = 10.0 * std::log10 (other / harmonic + 1.0e-30);
        check (db < -60.0, fmt ("Topobajo %s: aliasing por debajo de -60 dB en C4 (%.1f dB)", styleNames[style], db));
    }

    // --- Afinación libre: cualquier frecuencia, y automatizada baja sin escalones ni clics hasta donde se le pide ---
    for (int style : { 0, 1, 3, 6 })
    {
        auto s = base;
        s[estilo] = (float) style;
        s[movimiento] = 0.0f;
        s[pegada] = 0.0f;
        s[afinar] = 1.0f;
        s[libre] = 63.3f;   // entre B1 y C2
        setAll (*e, s);
        Audio b (2, (int) (1.6 * rate));
        b.clear();
        addHit (b, 0.0, 0.9f);
        run (*e, b, 512);
        const double still = centsOff (b, 0.5, 63.3);

        Audio c (2, (int) (2.4 * rate));
        c.clear();
        addHit (c, 0.0, 0.9f);
        addHit (c, 1.2, 0.9f);
        s[libre] = 110.0f;
        setAll (*e, s);
        run (*e, c, 64, [&] (int pos)
        {
            const double t = juce::jlimit (0.0, 1.0, (pos / rate - 0.2) / 0.8);
            e->getParam (libre).setParameter ((float) (110.0 * std::exp2 (-t * 1.3)), juce::dontSendNotification);
        });
        const double landed = centsOff (c, 1.5, 110.0 * std::exp2 (-1.3));
        const double clicks = worstBend (c, 0.25, 1.15) / worstBend (c, 0.1, 0.2);
        check (std::abs (still) < 5.0 && std::abs (landed) < 5.0 && clicks < 2.0,
               fmt ("Topobajo %s: afinación libre (%.2f cents quieta, %.2f tras bajar 1,3 octavas, curvatura ×%.1f)", styleNames[style], still, landed, clicks));
    }

    // --- Monstruo: medios abiertos y grave centrado; dos pasadas suenan igual aunque lleve azar ---
    {
        auto s = base;
        s[estilo] = 6.0f;
        s[pegada] = 0.0f;
        setAll (*e, s);
        Audio a (2, 48000), b;
        a.clear();
        addHit (a, 0.0, 0.9f);
        b.makeCopyOf (a);
        run (*e, a, 512);
        run (*e, b, 512);
        bool same = true;
        double sr = 0.0, si = 0.0, mr = 0.0, mi = 0.0, side = 0.0, mid = 0.0;

        for (int i = 9600; i < 48000; ++i)
        {
            const double l = a.getSample (0, i), r = a.getSample (1, i), w = juce::MathConstants<double>::twoPi * 55.0 * i / rate;
            same = same && a.getSample (0, i) == b.getSample (0, i) && a.getSample (1, i) == b.getSample (1, i);
            sr += (l - r) * std::cos (w); si += (l - r) * std::sin (w);
            mr += (l + r) * std::cos (w); mi += (l + r) * std::sin (w);
            side += (l - r) * (l - r);
            mid += (l + r) * (l + r);
        }

        const double low = 20.0 * std::log10 (std::hypot (sr, si) / std::hypot (mr, mi)), wide = 10.0 * std::log10 (side / mid);
        check (same, "Topobajo Monstruo: dos pasadas suenan idénticas");
        check (low < -25.0 && wide > -20.0, fmt ("Topobajo Monstruo: grave centrado (%.1f dB a los lados) y medios abiertos (%.1f dB)", low, wide));
    }

    // --- Triturado no lleva osciladores: con una entrada constante (sin golpes ni sonido) calla ---
    {
        auto s = base;
        s[estilo] = 5.0f;
        setAll (*e, s);
        Audio b (2, 48000);

        for (int c = 0; c < 2; ++c)
            juce::FloatVectorOperations::fill (b.getWritePointer (c), 0.6f, b.getNumSamples());

        s[caida] = 300.0f;
        setAll (*e, s);
        run (*e, b, 512);
        const double still = rmsDb (b, 0.8, 0.2);
        check (still < -60.0, fmt ("Topobajo Triturado: sin osciladores (con entrada constante, %.1f dB)", still));
    }

    // --- Silencio: entra silencio y sale silencio; tras la cola se duerme y al volver el sonido despierta ---
    {
        auto s = base;
        s[caida] = 300.0f;
        setAll (*e, s);
        Audio b (2, (int) (5.0 * rate));
        b.clear();
        addHit (b, 0.0, 0.8f);
        addHit (b, 4.5, 0.8f);
        bool slept = false;
        run (*e, b, 480, [&] (int pos) { if (pos == (int) (4.4 * rate)) slept = e->isSleeping(); });
        check (slept && rmsDb (b, 3.0, 1.0) < -100.0 && rmsDb (b, 4.5, 0.1) > -25.0, "Topobajo: se duerme en silencio y despierta con el golpe");
    }

    // --- Coste: % de un núcleo a 48 kHz. La mejor de ocho pasadas: si el equipo está ocupado, las demás miden la espera ---
    for (int style = 0; style < numStyles; ++style)
    {
        auto s = base;
        s[estilo] = (float) style;
        setAll (*e, s);
        Audio src (2, (int) (2.0 * rate)), b;
        src.clear();

        for (int k = 0; k < 8; ++k)
            addHit (src, k * 0.25, 0.7f);

        double pc = 1000.0;

        for (int pass = 0; pass < 8; ++pass)
        {
            b.makeCopyOf (src);
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            run (*e, b, 512);
            pc = std::min (pc, (juce::Time::getMillisecondCounterHiRes() - t0) / 20.0);
        }

        // En el PC de Alberto, el peor (Monstruo) sale al 3,3 %; en las máquinas de GitHub ronda el 5
        check (pc < 8.0, fmt ("Topobajo %s: %.2f %% de un núcleo", styleNames[style], pc));
    }

    check (writeDemo (*e, folder.getChildFile ("topobajo-dnb-174.wav"), false)
            && writeDemo (*e, folder.getChildFile ("topobajo-dubstep-140.wav"), true), "Topobajo: demos para escuchar");

    // --- Ningún efecto se atasca en silencio (números desnormales; Spectra no duerme e iba 15 veces más lento) ---
    if (auto* spectra = dynamic_cast<fx::Effect*> (audio.addEffect (track->pluginList, "valleySpectra")))
    {
        auto cost = [&] (bool silence)
        {
            double best = 1.0e9;

            for (int pass = 0; pass < 4; ++pass)
            {
                Audio b (2, (int) (3.0 * rate));
                b.clear();
                addHit (b, 0.0, 0.8f);

                for (int k = 1; ! silence && k < 24; ++k)
                    addHit (b, k * 0.125, 0.8f);

                const auto t0 = juce::Time::getMillisecondCounterHiRes();
                run (*spectra, b, 512);
                best = std::min (best, juce::Time::getMillisecondCounterHiRes() - t0);
            }

            return best;
        };

        const double ratio = cost (true) / cost (false);
        check (ratio < 2.0, fmt ("efectos: Spectra no se atasca en silencio (×%.2f de lo que cuesta con sonido)", ratio));
        audio.removeEffect (*spectra);
    }

    // --- Se guarda con el proyecto ---
    const Settings saved { 63.0f, 14.0f, 2.0f, 1234.0f, 3456.0f, 77.0f, 890.0f, 42.0f, 55.0f, 1.0f, 73.5f };
    setAll (*e, saved);
    audio.getEdit().flushState();
    auto file = folder.getChildFile ("topobajo" + juce::String (projectExtension));
    const bool written = te::EditFileOperations (audio.getEdit()).writeToFile (file, false);   // aparte: debe soltar el proyecto antes de abrir otro
    check (written && audio.openProject (file), "Topobajo: guardar y abrir el proyecto");
    auto* again = findTopobajo (audio);
    bool same = again != nullptr;

    for (int i = 0; same && i < numParams; ++i)
        same = std::abs (again->getParam (i).getCurrentValue() - saved[(size_t) i]) < 0.01f;

    check (same, "Topobajo: los mandos vuelven igual");
}
}
