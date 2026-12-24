//==============================================================================
/** Topobajo: convierte una batería en un bajo afinado.

    La entrada (en mono) pasa por TONO 1, que elige qué parte de la batería manda (solo el bombo, o también la caja y
    los platos), y de ahí salen tres estilos:

      Resonador  la batería hace vibrar un peine afinado en la nota (metálico y orgánico, conserva el timbre)
      Sub        un seno en la nota que sigue los golpes, con una caída de tono corta en cada ataque (tipo 808)
      Growl      un oscilador con modulación de fase: cuanto más fuerte el golpe, más sucio; la batería también lo mueve

    Después, COLOR (saturación) y TONO 2 (brillo). El bajo sale en mono, y BAJO lo mezcla con la batería original.
    Sin latencia que compensar: en vez de sobremuestreo, la saturación usa la integral de la curva (ADAA de primer orden),
    que quita el aliasing a cambio de media muestra de retardo. */
class Topobajo final  : public Effect
{
public:
    VALLEY_EFFECT_NAMES ("Topobajo", "valleyTopobajo")

    enum Param { bajo, nota, estilo, tono1, tono2, color, caida };
    static constexpr int lowestNote = 24, numNotes = 37;   // C1 a C4

    static juce::StringArray noteNames()
    {
        juce::StringArray names;

        for (int i = 0; i < numNotes; ++i)
            names.add (noteName (lowestNote + i));

        return names;
    }

    explicit Topobajo (te::PluginCreationInfo info)
        : Effect (info, { p ("bajo", "Bajo", 0.0f, 100.0f, 70.0f, Unit::percent),
                          choice ("nota", "Nota", noteNames(), 33 - lowestNote),   // A1, 55 Hz
                          choice ("estilo", "Estilo", { "Resonador", "Sub", "Growl" }, 0),
                          p ("tono1", "Tono 1", 60.0f, 8000.0f, 900.0f, Unit::hz, 700.0f),
                          p ("tono2", "Tono 2", 80.0f, 12000.0f, 2200.0f, Unit::hz, 1000.0f),
                          p ("color", "Color", 0.0f, 100.0f, 35.0f, Unit::percent),
                          p ("caida", "Caída", 50.0f, 4000.0f, 600.0f, Unit::ms, 600.0f) }) {}

    double tailSeconds() const override     { return 1.0; }   // cuenta desde que la salida ya está en silencio
    bool noTail() override                  { return false; }
    double getTailLength() const override   { return 8.0; }

    void prepare (double sr, int) override
    {
        line.setMaxSamples ((int) (sr / 30.0) + 8);   // un periodo de C1 (32,7 Hz)
        fastAttack = coef (0.3);
        fastRelease = coef (25.0);
        slowCoef = coef (60.0);
        levelCoef = coef (1.5);
        sweepFall = (float) std::exp (-1.0 / (0.018 * sr));
        styleCoef = coef (8.0);
        dcCoef = (float) std::exp (-twoPi * 5.0 / sr);
        glideCoef = (float) (1.0 - std::exp (-controlStep / (0.012 * sr)));
        minGap = (int) (0.04 * sr);
        clear();
    }

    void clear() override
    {
        line.clear();
        line.write = 0;
        exciter.clear();
        subsonic.clear();
        brightness.clear();
        loop = quick = slow = peak = level = sweep = dcIn = dcOut = 0.0f;
        phase = satIn = satArea = 0.0;
        sinceHit = minGap;
        armed = true;
        tick = 0;
        started = false;   // la primera nota y el primer estilo entran en seco, sin deslizarse desde los anteriores
    }

    void process (float* L, float* R, int n, const BlockInfo&) override
    {
        const float mix = value (bajo) * 0.01f;
        const float noteTarget = (float) (lowestNote + juce::jlimit (0, numNotes - 1, choiceOf (nota)));
        const int style = juce::jlimit (0, 2, choiceOf (estilo));
        const float amount = value (color) * 0.01f;
        const double fall = juce::jmax (0.05, value (caida) * 0.001);   // segundos hasta caer 60 dB

        exciter.set (value (tono1), rate, 1.414f);
        brightness.set (value (tono2), rate, 1.414f);

        const float peakFall = (float) std::exp (-6.907755 / (fall * rate));
        const float drive = 1.0f + 9.0f * amount * amount;
        const float even = 0.25f * amount;                       // asimetría: armónicos pares
        const float makeup = 0.7f / fast::tanh (0.7f * drive);   // un golpe a 0,7 sale igual de alto con cualquier COLOR

        if (! started)
        {
            pitch = noteTarget;
            for (int s = 0; s < 3; ++s)
                weight[s] = s == style ? 1.0f : 0.0f;
        }

        for (int i = 0; i < n; ++i)
        {
            // La nota se desliza en unos 12 ms: cambiarla (o automatizarla) no hace clic
            if (tick == 0)
                updatePitch (noteTarget, fall);

            tick = (tick + 1) & (controlStep - 1);
            delay += delayStep;

            const float dryL = L[i], dryR = R[i];
            const float x = exciter.process (0.5f * (dryL + dryR), 0);

            // Cuánto suena la batería: sube al momento y cae con CAÍDA
            const float a = std::abs (x);
            quick += (a > quick ? fastAttack : fastRelease) * (a - quick);
            slow += slowCoef * (quick - slow);
            peak = juce::jmax (peak * peakFall, quick);

            if (peak < 1.0e-7f)
                peak = 0.0f;

            // Golpe nuevo: el tono arranca más agudo y baja a la nota
            ++sinceHit;

            if (armed && sinceHit > minGap && quick > 0.003f && quick > 1.6f * slow)
            {
                sweep = 1.0f;
                armed = false;
                sinceHit = 0;

                if (level < 0.02f * quick)   // venía de silencio: todos los golpes empiezan igual
                    phase = 0.0;
            }
            else if (quick < 1.25f * slow)
            {
                armed = true;
            }

            level += levelCoef * (peak - level);
            sweep *= sweepFall;

            for (int s = 0; s < 3; ++s)
                weight[s] += styleCoef * ((s == style ? 1.0f : 0.0f) - weight[s]);

            phase += hz * (1.0 + 2.0 * sweep) / rate;
            phase -= std::floor (phase);

            // El peine recibe siempre la batería: al pasar a Resonador ya está sonando. Sin continua a la entrada,
            // que el peine también la haría resonar.
            const float in = subsonic.process (x, 1);
            loop += damping * (line.read (delay) - loop);
            const float ring = in * inputGain + loop * feedback;
            line.push (ring);

            float y = 0.0f;

            if (weight[0] > 0.0005f)
                y += weight[0] * ring;

            if (weight[1] > 0.0005f)
                y += weight[1] * level * (float) std::sin (twoPi * phase);

            if (weight[2] > 0.0005f)
            {
                const double w = twoPi * phase;
                const double depth = depthScale * (0.6 + 3.2 * juce::jmin (1.0f, 1.4f * level));
                const double fm = depth * (std::sin (w) + 0.5 * std::sin (2.0 * w)) + 1.5 * x;
                y += weight[2] * level * (float) std::sin (w + fm);
            }

            y = saturate (drive * (y + even * y * y)) * makeup;

            const float noDc = y - dcIn + dcCoef * dcOut;   // la asimetría mete continua
            dcIn = y;
            dcOut = noDc;

            // Techo suave: nunca pasa de 1, por muchos golpes que se sumen
            const float bass = fast::tanh (brightness.process (noDc, 0));
            L[i] = dryL + mix * (bass - dryL);
            R[i] = dryR + mix * (bass - dryR);
        }

        display.capture (L, R, n);
        display.motion.store ((float) phase, std::memory_order_relaxed);
        display.secondary.store (level, std::memory_order_relaxed);
    }

private:
    static constexpr int controlStep = 16;   // cada cuántas muestras se recalcula la afinación (potencia de 2)

    float coef (double ms) const    { return onePoleCoef (ms, rate); }

    /** tanh sin aliasing: la media de la curva entre la muestra anterior y esta, con su integral ln(cosh x). */
    float saturate (double x)
    {
        const double m = std::abs (x);
        const double area = m + std::log1p (std::exp (-2.0 * m)) - 0.693147180559945;
        const double step = x - satIn;
        const double y = std::abs (step) > 1.0e-4 ? (area - satArea) / step : std::tanh (0.5 * (x + satIn));
        satIn = x;
        satArea = area;
        return (float) y;
    }

    void updatePitch (float target, double fall)
    {
        pitch += glideCoef * (target - pitch);

        if (std::abs (target - pitch) < 0.0005f)
            pitch = target;

        hz = 440.0 * std::exp2 ((pitch - 69.0) / 12.0);

        // Growl: por encima de A2, menos modulación (los armónicos se saldrían de la banda y volverían como aliasing)
        depthScale = juce::jmin (1.0, std::pow (110.0 / hz, 0.7));

        // Filtro del bucle: apaga antes los agudos, como una cuerda. Retrasa un poco la nota: se descuenta de la línea.
        const double cutoff = juce::jlimit (1500.0, 8000.0, 20.0 * hz);
        damping = (float) (1.0 - std::exp (-twoPi * cutoff / rate));
        const double w = twoPi * hz / rate, k = 1.0 - damping;
        const double filterDelay = std::atan2 (k * std::sin (w), 1.0 - k * std::cos (w)) / w;
        const double wanted = rate / hz - filterDelay - 1.0;   // read (0) es la muestra anterior

        feedback = (float) juce::jmin (0.9995, std::pow (10.0, -3.0 / (hz * fall)));

        // Con más CAÍDA se suman más vueltas: la entrada baja para que el volumen no se dispare
        inputGain = (float) (1.5 * std::pow (1.0 - (double) feedback * feedback, 0.3));
        subsonic.set (0.5 * hz, rate, 1.414f);

        if (! started)
        {
            delay = wanted;
            started = true;
        }

        delayStep = (wanted - delay) / controlStep;
    }

    DelayLine line;
    Svf exciter, subsonic, brightness;
    float fastAttack = 0.0f, fastRelease = 0.0f, slowCoef = 0.0f, levelCoef = 0.0f, sweepFall = 0.0f, styleCoef = 0.0f;
    float dcCoef = 0.0f, glideCoef = 0.0f, damping = 1.0f, feedback = 0.0f, inputGain = 1.0f;
    float loop = 0.0f, quick = 0.0f, slow = 0.0f, peak = 0.0f, level = 0.0f, sweep = 0.0f, dcIn = 0.0f, dcOut = 0.0f;
    float pitch = 33.0f, weight[3] { 1.0f, 0.0f, 0.0f };
    double satIn = 0.0, satArea = 0.0, depthScale = 1.0;
    double phase = 0.0, hz = 55.0, delay = 100.0, delayStep = 0.0;
    int tick = 0, sinceHit = 0, minGap = 0;
    bool armed = true, started = false;
};
