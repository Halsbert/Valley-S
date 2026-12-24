//==============================================================================
/** Topobajo: convierte una batería en un bajo afinado.

    La entrada (en mono) pasa por TONO 1, que elige qué parte de la batería manda (solo el bombo, o también la caja y
    los platos), y de ahí salen siete estilos:

      Resonador  la batería hace vibrar un peine afinado en la nota (metálico y orgánico, conserva el timbre)
      Sub        un seno en la nota que sigue los golpes, con una caída de tono corta en cada ataque (tipo 808)
      Growl      un oscilador con modulación de fase: cuanto más fuerte el golpe, más sucio; la batería también lo mueve
      Neuro      sierras y modulación de fase por filtros de vocal muy marcados que se abren, se cierran y se vuelven a
                 abrir en cada golpe, con dos distorsiones seguidas y dos muescas entre medias
      Reese      tres sierras desafinadas que baten entre sí
      Triturado  sin osciladores: la propia batería, afinada por el peine, a volumen constante, por los filtros
                 de vocal y la distorsión

      Monstruo   una garganta: cada golpe dice tres vocales seguidas (tres formantes, antes y después de distorsionar:
                 la distorsión sola las emborrona), una voz una octava por debajo,
                 tono y aspereza irregulares (azar suavizado), más grito cuanto más fuerte el golpe y medios en estéreo

    AFINAR elige entre NOTA (fija) y TONO LIBRE (Hz, continuo): para automatizar caídas y subidas.

    En los cuatro últimos el subgrave va aparte y limpio: la distorsión solo toca los medios.
    No hay LFO: los filtros los mueve cada golpe, más cuanto más fuerte pega, y MOVIMIENTO dice cuánto (y cuánto se
    desafinan las sierras: a 0, al unísono). PEGADA es la caída de
    tono de cada ataque: a 0, la nota está afinada desde el principio.

    Después, COLOR (saturación) y TONO 2 (brillo). El bajo sale en mono, y BAJO lo mezcla con la batería original.
    La distorsión va a 4x y con la integral de la curva (ADAA) para que no haya aliasing. Los filtros que vuelven a la
    frecuencia normal retrasan el bajo un par de muestras, sin tocar la batería: no hay latencia que compensar. */
class Topobajo final  : public Effect
{
public:
    VALLEY_EFFECT_NAMES ("Topobajo", "valleyTopobajo")

    enum Param { bajo, nota, estilo, tono1, tono2, color, caida, movimiento, pegada, afinar, libre };
    enum Style { resonador, sub, growl, neuro, reese, triturado, monstruo, numStyles };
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
                          choice ("estilo", "Estilo", { "Resonador", "Sub", "Growl", "Neuro", "Reese", "Triturado", "Monstruo" }, neuro),
                          p ("tono1", "Tono 1", 60.0f, 8000.0f, 900.0f, Unit::hz, 700.0f),
                          p ("tono2", "Tono 2", 80.0f, 12000.0f, 2200.0f, Unit::hz, 1000.0f),
                          p ("color", "Color", 0.0f, 100.0f, 35.0f, Unit::percent),
                          p ("caida", "Caída", 50.0f, 4000.0f, 600.0f, Unit::ms, 600.0f),
                          p ("movimiento", "Movimiento", 0.0f, 100.0f, 60.0f, Unit::percent),
                          p ("pegada", "Pegada", 0.0f, 100.0f, 20.0f, Unit::percent),
                          choice ("afinar", "Afinar", { "Nota", "Libre" }, 0),
                          p ("libre", "Tono libre", 25.0f, 262.0f, 55.0f, Unit::hz, 81.0f) }) {}

    double tailSeconds() const override     { return 1.0; }   // cuenta desde que la salida ya está en silencio
    bool noTail() override                  { return false; }
    double getTailLength() const override   { return 8.0; }

    void prepare (double sr, int) override
    {
        line.setMaxSamples ((int) (sr / 24.0) + 8);   // un periodo de la nota más grave (25 Hz)
        fastAttack = coef (0.3);
        fastRelease = coef (25.0);
        slowCoef = coef (60.0);
        levelCoef = coef (1.5);
        sweepFall = (float) std::exp (-1.0 / (0.012 * sr));
        styleCoef = coef (8.0);
        dcCoef = (float) std::exp (-twoPi * 5.0 / sr);
        glideCoef = (float) (1.0 - std::exp (-controlStep / (0.012 * sr)));
        gestureFall = (float) std::exp (-1.0 / (0.11 * sr));
        gestureCoef = coef (4.0);

        for (int k = 0; k < 4; ++k)   // Butterworth de orden 8 para volver de 4x
            decimator[k].set (0.36 * sr, over * sr, (float) (2.0 * std::cos (juce::MathConstants<double>::pi * (2 * k + 1) / 16.0)));

        midTop.set (6000.0, over * sr, 1.414f);   // sin flancos bruscos antes de distorsionar: el brillo lo pone la distorsión
        sideCut.set (300.0, sr, 1.414f);
        sideTurn1.set (650.0, sr, 1.0f);
        sideTurn2.set (2300.0, sr, 1.0f);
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

        for (auto* f : { &midCut, &midTop, &vowel1, &vowel2, &notch, &notch2, &lowRing, &decimator[0], &decimator[1], &decimator[2], &decimator[3] })
            f->clear();

        for (auto* f : { &vowel3, &mouth1, &mouth2, &mouth3, &sideCut, &sideTurn1, &sideTurn2 })
            f->clear();

        beast[0] = 0.0; beast[1] = 0.23; beast[2] = 0.58;
        beastRate[0] = beastRate[1] = beastRate[2] = 1.0;
        wander = grit = scream = 0.0f;
        seed = 0x2545f491u;
        path = 0;
        throat[0] = 300.0; throat[1] = 870.0; throat[2] = 2240.0;
        gesture = shake = ringLevel = lastBase = lastRing = lastExciter = lastClean = 0.0f;
        saw[0] = 0.0; saw[1] = 0.31; saw[2] = 0.67;
        loop = quick = slow = peak = level = sweep = dcIn = dcOut = 0.0f;
        phase = satIn = midSatIn = hardIn = 0.0;
        satArea = midSatArea = hardArea = area (0.0);
        sinceHit = minGap;
        armed = true;
        tick = 0;
        started = false;   // la primera nota y el primer estilo entran en seco, sin deslizarse desde los anteriores
    }

    void process (float* L, float* R, int n, const BlockInfo&) override
    {
        const float mix = value (bajo) * 0.01f;
        const float noteTarget = isOn (afinar) ? 69.0f + 12.0f * std::log2 (juce::jmax (20.0f, value (libre)) / 440.0f)
                                               : (float) (lowestNote + juce::jlimit (0, numNotes - 1, choiceOf (nota)));
        const int style = juce::jlimit (0, numStyles - 1, choiceOf (estilo));
        const float amount = value (color) * 0.01f;
        const double fall = juce::jmax (0.05, value (caida) * 0.001);   // segundos hasta caer 60 dB

        exciter.set (value (tono1), rate, 1.414f);
        brightness.set (value (tono2), over * rate, 1.414f);

        const float peakFall = (float) std::exp (-6.907755 / (fall * rate));
        // COLOR: hasta la mitad, saturación suave; de ahí en adelante, además, más ganancia y plegado de onda
        const float extra = juce::jmax (0.0f, 2.0f * amount - 1.0f);
        const float drive = 1.0f + 9.0f * amount * amount + 4.0f * extra;
        const float midDrive = 1.5f + 7.0f * amount + 8.0f * extra;
        const float punch = 2.0f * value (pegada) * 0.01f;
        const float move = value (movimiento) * 0.01f;

        if (fold != 0.75 * extra)
        {
            fold = 0.75 * extra;
            satArea = area (satIn);        // con la curva nueva: si no, la diferencia de integrales daría un pico
            midSatArea = area (midSatIn);
            hardArea = area (hardIn);
        }
        const float even = 0.25f * amount;                       // asimetría: armónicos pares
        const float makeup = 0.7f / fast::tanh (0.7f * drive);   // un golpe a 0,7 sale igual de alto con cualquier COLOR

        if (! started)
        {
            pitch = noteTarget;
            for (int s = 0; s < numStyles; ++s)
                weight[s] = s == style ? 1.0f : 0.0f;
        }

        for (int i = 0; i < n; ++i)
        {
            // La nota se desliza en unos 12 ms: cambiarla (o automatizarla) no hace clic
            if (tick == 0)
            {
                updatePitch (noteTarget, fall);
                updateFilters (move, shake);
            }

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
                sweep = gesture = 1.0f;
                path = (path + 1) & 3;   // Monstruo: cada golpe dice otra cosa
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
            gesture *= gestureFall;
            shake += gestureCoef * (gesture * juce::jmin (1.0f, 1.6f * level) - shake);   // los golpes flojos abren menos

            for (int s = 0; s < numStyles; ++s)
                weight[s] += styleCoef * ((s == style ? 1.0f : 0.0f) - weight[s]);

            const double step = hz * (1.0 + punch * sweep) / rate;
            phase += step;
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

            const double growlDepth = depthScale * (0.6 + 3.2 * juce::jmin (1.0f, 1.4f * level));
            const float w3 = weight[neuro], w4 = weight[reese], w5 = weight[triturado], w6 = weight[monstruo];
            const bool heavy = w3 + w4 + w5 + w6 > 0.0005f;
            float clean = 0.0f, tamed = 0.0f;

            if (heavy)
            {
                // El peine a volumen constante: así la distorsión muerde igual en toda la cola (el volumen se pone después)
                const float r = std::abs (ring);
                ringLevel += (r > ringLevel ? fastAttack : fastRelease) * (r - ringLevel);
                tamed = ring / (ringLevel + 0.004f);
                clean = level * ((w3 + w4 + w6) * (float) std::sin (twoPi * phase) + w5 * 1.3f * lowRing.process (tamed, 0));
            }

            float out = 0.0f;
            const float hiss = w6 > 0.0005f ? 0.9f * move * scream * nextRandom() : 0.0f;   // aire del grito

            for (int k = 1; k <= over; ++k)
            {
                const float t = (float) k / (float) over;
                float base = lastBase + t * (y - lastBase);

                if (weight[growl] > 0.0005f)   // el oscilador, ya a 4x: interpolarlo ensuciaría los agudos
                {
                    const double w = twoPi * (phase - step * (over - k) / over);
                    const double fm = growlDepth * (std::sin (w) + 0.5 * std::sin (2.0 * w)) + 1.5 * (lastExciter + t * (x - lastExciter));
                    base += weight[growl] * level * (float) std::sin (w + fm);
                }

                float v = 0.0f;

                if (base != 0.0f || satIn != 0.0)   // con Neuro, Reese o Triturado a solas no hay nada que saturar aquí
                    v = saturate (drive * (base + even * base * base), satIn, satArea) * makeup;

                if (heavy)
                {
                    float source = w5 * (lastRing + t * (tamed - lastRing));

                    if (w3 + w4 > 0.0005f)
                    {
                        float saws[3];

                        for (int s = 0; s < 3; ++s)
                            saws[s] = nextSaw (saw[s], step * spread[s] / over);

                        if (w4 > 0.0f)
                            source += w4 * 0.5f * (saws[0] + saws[1] + saws[2]);

                        if (w3 > 0.0005f)
                        {
                            const double w = twoPi * (phase - step * (over - k) / over);
                            const double s1 = std::sin (w), c1 = std::cos (w);   // sin 2w y sin 3w salen de aquí
                            const double fm = 2.0 * s1 * c1 + 0.5 * s1 * (3.0 - 4.0 * s1 * s1);
                            source += w3 * (0.45f * (saws[0] + saws[2]) + 0.8f * (float) std::sin (w + neuroDepth * fm));
                        }
                    }

                    if (w6 > 0.0005f)
                    {
                        const float low = nextSaw (beast[0], 0.5 * step * beastRate[0] / over);
                        const float mid = nextSaw (beast[1], step * beastRate[1] / over) + nextSaw (beast[2], step * beastRate[2] / over);
                        const double w = twoPi * 2.0 * beast[0];
                        const float bark = (float) std::sin (w + neuroDepth * std::sin (2.0 * w) + hiss);
                        source += w6 * (0.75f * low + 0.4f * mid + 0.7f * bark + 0.35f * hiss);
                    }

                    source = midTop.process (midCut.process (source, 1), 0);
                    float voice = 0.45f * source + 1.5f * vowel1.process (source, 2) + 1.2f * vowel2.process (source, 2);

                    if (w6 > 0.0005f)   // más garganta y menos zumbido directo
                        voice += w6 * (1.3f * vowel3.process (source, 2) - 0.33f * source);

                    const float dirty = saturate (midDrive * (1.0f + 0.7f * w3 + (0.9f + 0.8f * scream) * beastDrive * w6) * (voice + 0.2f * voice * voice), midSatIn, midSatArea);
                    float mids = notch.process (dirty, 3);

                    const float twice = w3 + w6;

                    if (twice > 0.0005f)   // Neuro y Monstruo: otra muesca y una segunda distorsión, que saca armónicos de lo ya filtrado
                    {
                        const float again = saturate ((2.8f - 1.6f * (1.0f - beastDrive) * w6) * notch2.process (mids, 3), hardIn, hardArea);
                        mids += twice * (1.2f * again - mids);
                    }

                    if (w6 > 0.0005f)
                    {
                        const float said = 0.22f * mids + 1.7f * mouth1.process (mids, 2) + 1.7f * mouth2.process (mids, 2) + 1.2f * mouth3.process (mids, 2);
                        mids += w6 * (said - mids);
                        mids *= 1.0f + w6 * (0.25f - 0.45f * move * grit);
                    }

                    v += 0.6f * level * mids;
                }

                // TONO 2 y el techo suave, todavía a 4x: por muchos golpes que se sumen, no se dispara
                v += 0.75f * (lastClean + t * (clean - lastClean));
                v = 0.95f * fast::tanh (brightness.process (v, 0) * (1.0f / 0.95f));

                for (auto& f : decimator)
                    v = f.process (v, 0);

                out = v;
            }

            lastBase = y;
            lastExciter = x;
            lastRing = tamed;
            lastClean = clean;
            y = out;

            const float noDc = y - dcIn + dcCoef * dcOut;   // la asimetría mete continua
            dcIn = y;
            dcOut = noDc;

            // Los filtros de vuelta pueden asomar un pelo por encima del techo: nunca más de 0 dBFS
            const float bass = juce::jlimit (-1.0f, 1.0f, noDc);
            float bassL = bass, bassR = bass;

            if (w6 > 0.0005f)
            {
                // Monstruo: los medios, abiertos en estéreo. Lo que se suma en un lado se resta en el otro: en mono no cambia
                float side = sideCut.process (bass, 1);
                side -= 2.0f * sideTurn1.process (side, 2);
                side -= 2.0f * sideTurn2.process (side, 2);
                side *= 0.38f * w6;
                const float room = 1.0f - 0.2f * w6;
                bassL = juce::jlimit (-1.0f, 1.0f, room * bass + side);
                bassR = juce::jlimit (-1.0f, 1.0f, room * bass - side);
            }

            L[i] = dryL + mix * (bassL - dryL);
            R[i] = dryR + mix * (bassR - dryR);

            if (mix >= 1.0f)   // solo el bajo: que el redondeo de la mezcla tampoco lo saque del techo
            {
                L[i] = juce::jlimit (-1.0f, 1.0f, L[i]);
                R[i] = juce::jlimit (-1.0f, 1.0f, R[i]);
            }
        }

        display.capture (L, R, n);
        display.motion.store ((float) phase, std::memory_order_relaxed);
        display.secondary.store (level, std::memory_order_relaxed);
    }

private:
    /** Azar propio (siempre el mismo desde clear): dos exportaciones salen iguales. */
    float nextRandom()
    {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return (float) ((double) seed / 2147483648.0 - 1.0);
    }

    static constexpr int controlStep = 16;   // cada cuántas muestras se recalcula la afinación (potencia de 2)

    float coef (double ms) const    { return onePoleCoef (ms, rate); }

    /** Curva de distorsión: tanh y, con COLOR por encima de la mitad, también plegado (un seno). */
    double curve (double x) const   { return (1.0 - fold) * std::tanh (x) + fold * std::sin (1.3 * x); }

    /** Integral de la curva. */
    double area (double x) const
    {
        const double m = std::abs (x);
        const double a = m + std::log1p (std::exp (-2.0 * m)) - 0.693147180559945;
        return fold > 0.0 ? (1.0 - fold) * a - fold * std::cos (1.3 * x) / 1.3 : a;
    }

    /** Distorsión con poco aliasing (ADAA): la media de la curva entre la muestra anterior y esta, con su integral. */
    float saturate (double x, double& lastIn, double& lastArea) const
    {
        const double now = area (x), step = x - lastIn;
        const double y = std::abs (step) > 1.0e-4 ? (now - lastArea) / step : curve (0.5 * (x + lastIn));
        lastIn = x;
        lastArea = now;
        return (float) y;
    }

    /** Sierra sin aliasing (polyBLEP). */
    static float nextSaw (double& ph, double dt)
    {
        ph += dt;
        ph -= std::floor (ph);
        double v = 2.0 * ph - 1.0;

        if (ph < dt)
        {
            const double t = ph / dt;
            v -= t + t - t * t - 1.0;
        }
        else if (ph > 1.0 - dt)
        {
            const double t = (ph - 1.0) / dt;
            v -= t * t + t + t + 1.0;
        }

        return (float) v;
    }

    /** Filtros de vocal y muesca. `where` (0 a 1) es la posición del gesto: el golpe los abre y vuelven solos. */
    void updateFilters (float move, float where)
    {
        // Neuro: dentro de cada golpe el gesto va y vuelve (sin LFO: sale de la propia caída del golpe)
        const float n = weight[neuro];
        where += n * 0.45f * std::sin ((float) twoPi * where);
        const double x = 0.25 + move * (juce::jlimit (0.0f, 1.0f, where) - 0.25);
        const double sr = over * rate;
        vowel1.set (260.0 * std::exp2 ((1.9 + 0.4 * n) * x), sr, 0.35f - 0.15f * n);
        vowel2.set (900.0 * std::exp2 ((1.7 + 0.4 * n) * x), sr, 0.3f - 0.12f * n);
        notch.set (450.0 * std::exp2 (3.0 * (1.0 - x)), sr, 0.8f);
        notch2.set (1300.0 * std::exp2 (1.8 * x), sr, 0.6f);   // a contramano de la otra
        neuroDepth = depthScale * (0.8 + 3.0 * x);

        if (weight[monstruo] > 0.0005f)
            updateThroat (move, sr);

        const double cents = 16.0 * move;
        spread[0] = std::exp2 (-cents / 1200.0);
        spread[2] = std::exp2 (cents / 1200.0);
    }

    /** La garganta de Monstruo: formantes de una vocal a otra, y el tono y la aspereza, que nunca están quietos. */
    void updateThroat (float move, double sr)
    {
        static constexpr double vowels[5][3] = { { 300, 870, 2240 }, { 730, 1090, 2440 }, { 570, 840, 2410 }, { 270, 2290, 3010 }, { 530, 1840, 2480 } };   // u a o i e
        static constexpr int paths[4][3] = { { 0, 1, 3 }, { 3, 1, 0 }, { 2, 4, 0 }, { 1, 3, 2 } };   // u-a-i, i-a-u, o-e-u, a-i-o
        const float n = weight[monstruo];

        // Azar suavizado (unos 12 ms), llevado a una amplitud de alrededor de 1
        const float a = (float) (1.0 - std::exp (-controlStep / (0.012 * rate)));
        const float norm = 1.73f * std::sqrt ((2.0f - a) / a);
        wander += a * (nextRandom() - wander);
        grit += a * (juce::jlimit (0.0f, 1.0f, std::abs (nextRandom() * norm * 0.4f)) - grit);
        scream += a * (juce::jlimit (0.0f, 1.0f, 2.2f * (level - 0.35f)) - scream);

        const double shaky = juce::jlimit (-2.0f, 2.0f, wander * norm) * 30.0 * move;   // cents
        beastRate[0] = std::exp2 (shaky / 1200.0);
        beastRate[1] = std::exp2 ((-0.7 * shaky - 11.0 * move) / 1200.0);
        beastRate[2] = std::exp2 ((0.8 * shaky + 11.0 * move) / 1200.0);

        const double size = 0.82 * (1.0 + 0.45 * move * scream);   // garganta grande; al gritar se abre
        const double said = juce::jmin (1.999, 2.0 * sinceHit / (0.24 * rate));   // las tres vocales, en 240 ms
        const int syllable = (int) said;
        const double glide = 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * (said - syllable));
        const double wide = 0.2 + 1.0 * move;   // MOVIMIENTO: de una "o" casi quieta a vocales exageradas
        const double pull = 1.0 - std::exp (-controlStep / (0.007 * rate));

        for (int f = 0; f < 3; ++f)
        {
            const double from = vowels[paths[path][syllable]][f], to = vowels[paths[path][syllable + 1]][f];
            const double here = from * std::pow (to / from, glide), rest = vowels[2][f];
            throat[f] += pull * (size * rest * std::pow (here / rest, wide) - throat[f]);
        }

        // Al cambiar de estilo, los filtros van de una posición a otra con el fundido
        const double x = 0.25 + move * 0.25, y = 260.0 * std::exp2 (1.9 * x), z = 900.0 * std::exp2 (1.7 * x);
        vowel1.set (y + n * (throat[0] - y), sr, 0.35f - 0.22f * n);
        vowel2.set (z + n * (throat[1] - z), sr, 0.3f - 0.18f * n);

        vowel3.set (throat[2], sr, 0.14f);
        mouth1.set (throat[0], sr, 0.28f);
        mouth2.set (throat[1], sr, 0.2f);
        mouth3.set (throat[2], sr, 0.18f);
    }

    void updatePitch (float target, double fall)
    {
        pitch += glideCoef * (target - pitch);

        if (std::abs (target - pitch) < 0.0005f)
            pitch = target;

        hz = 440.0 * std::exp2 ((pitch - 69.0) / 12.0);

        // Growl: por encima de A2, menos modulación (los armónicos se saldrían de la banda y volverían como aliasing)
        depthScale = juce::jmin (1.0, std::pow (110.0 / hz, 0.7));
        beastDrive = (float) juce::jlimit (0.0, 1.0, 2.0 - hz / 130.0);   // el rugido de Monstruo, entero hasta C3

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

        midCut.set (2.2 * hz, over * rate, 1.414f);   // los medios, sin el grave que ya pone el sub limpio
        lowRing.set (1.4 * hz, rate, 1.0f);

        if (! started)
        {
            delay = wanted;
            started = true;
        }

        delayStep = (wanted - delay) / controlStep;
    }

    static constexpr int over = 4;           // sobremuestreo de la distorsión

    // Monstruo
    Svf vowel3, mouth1, mouth2, mouth3, sideCut, sideTurn1, sideTurn2;
    double beast[3] {}, beastRate[3] { 1.0, 1.0, 1.0 }, throat[3] { 300.0, 870.0, 2240.0 };
    float beastDrive = 1.0f, wander = 0.0f, grit = 0.0f, scream = 0.0f;
    uint32_t seed = 0x2545f491u;
    int path = 0;

    Svf midCut, midTop, vowel1, vowel2, notch, notch2, lowRing, decimator[4];
    float gesture = 0.0f, shake = 0.0f, gestureFall = 0.0f, gestureCoef = 0.0f, ringLevel = 0.0f, lastBase = 0.0f, lastRing = 0.0f, lastExciter = 0.0f, lastClean = 0.0f;
    double saw[3] {}, spread[3] { 1.0, 1.0, 1.0 }, neuroDepth = 1.0;
    double fold = 0.0, midSatIn = 0.0, midSatArea = 0.0, hardIn = 0.0, hardArea = 0.0;
    DelayLine line;
    Svf exciter, subsonic, brightness;
    float fastAttack = 0.0f, fastRelease = 0.0f, slowCoef = 0.0f, levelCoef = 0.0f, sweepFall = 0.0f, styleCoef = 0.0f;
    float dcCoef = 0.0f, glideCoef = 0.0f, damping = 1.0f, feedback = 0.0f, inputGain = 1.0f;
    float loop = 0.0f, quick = 0.0f, slow = 0.0f, peak = 0.0f, level = 0.0f, sweep = 0.0f, dcIn = 0.0f, dcOut = 0.0f;
    float pitch = 33.0f, weight[numStyles] {};
    double satIn = 0.0, satArea = 0.0, depthScale = 1.0;
    double phase = 0.0, hz = 55.0, delay = 100.0, delayStep = 0.0;
    int tick = 0, sinceHit = 0, minGap = 0;
    bool armed = true, started = false;
};
