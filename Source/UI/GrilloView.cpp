#include "GrilloView.h"
#include "AudioDrop.h"
#include "Engine/Grillo/Grillo.h"

namespace valley
{
namespace
{
    using grillo::Grillo;
    using Rects = juce::RectangleList<float>;

    // El tema «grafito» de Grillo
    const juce::Colour board { 0xff1b1f22 }, board3 { 0xff2a3035 }, silk { 0xffebe6d6 }, accent { 0xffff5a1f }, modulated { 0xff43c9c1 },
                       key1 { 0xffebe7dc }, key2 { 0xffcbc6b9 }, keyEdge { 0xff8a857a }, keyInk { 0xff23272a }, ledOff { 0xff5a2f25 },
                       cap1 { 0xfff4f1ea }, cap2 { 0xffc2bdb1 }, bezel { 0xff0d0f10 }, lcd1 { 0xffc9cfb8 }, lcd2 { 0xffb3bba0 }, lcdInk { 0xff161a13 };

    juce::Font mono (float size, bool bold = false)
    {
        return juce::Font (Fonts::mono (size).withStyle (bold ? "Bold" : "Regular"));
    }

    double nowMs()                                      { return juce::Time::getMillisecondCounterHiRes(); }
    juce::String twoDigits (int n)                      { return juce::String (n).paddedLeft ('0', 2); }

    void drawLed (juce::Graphics& g, juce::Point<float> centre, float size, bool on)
    {
        const auto led = juce::Rectangle<float> (size, size).withCentre (centre);

        if (on)
        {
            g.setColour (accent.withAlpha (0.3f));
            g.fillEllipse (led.expanded (2.0f));
        }

        g.setColour (on ? accent : ledOff);
        g.fillEllipse (led);
    }

    /** Una tecla de goma como las de Grillo. */
    void drawKey (juce::Graphics& g, juce::Rectangle<float> r, juce::Colour top, juce::Colour bottom, juce::Colour edge, float corner)
    {
        g.setColour (edge);
        g.fillRoundedRectangle (r.translated (0, 2.0f), corner);
        g.setGradientFill (juce::ColourGradient (top, 0, r.getY(), bottom, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, corner);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.fillRect (r.getX() + corner, r.getY(), r.getWidth() - 2 * corner, 1.0f);
    }

    struct Key final  : public juce::Button
    {
        Key (const juce::String& text, bool withLed, bool isMain = false)  : juce::Button (text), led (withLed), main (isMain)
        {
            setWantsKeyboardFocus (false);
            setMouseClickGrabsKeyboardFocus (false);
        }

        const bool led, main;

        void paintButton (juce::Graphics& g, bool over, bool down) override
        {
            const auto r = getLocalBounds().toFloat().withTrimmedBottom (2.0f).translated (0, down ? 1.5f : 0.0f);
            drawKey (g, r, main ? juce::Colour (0xffff8a5c) : key1, main ? accent : key2, main ? juce::Colour (0xffa93611) : keyEdge, 5.0f);

            if (over && ! down)
            {
                g.setColour (juce::Colours::white.withAlpha (0.15f));
                g.fillRoundedRectangle (r, 5.0f);
            }

            const auto font = mono (juce::jmin (10.0f, r.getHeight() * 0.62f), true).withExtraKerningFactor (0.06f);
            const float text = juce::GlyphArrangement::getStringWidth (font, getButtonText()), all = text + (led ? 12.0f : 0.0f);
            float x = r.getCentreX() - all * 0.5f;

            if (led)
            {
                drawLed (g, { x + 3.0f, r.getCentreY() }, 6.0f, getToggleState());
                x += 12.0f;
            }

            g.setColour (main ? juce::Colours::white : keyInk);
            g.setFont (font);
            g.drawText (getButtonText(), juce::Rectangle<float> (x, r.getY(), text + 4.0f, r.getHeight()), juce::Justification::centredLeft, false);
        }
    };

    //==============================================================================
    // Las letras de puntos y las cifras de la pantalla del original
    struct Glyph { juce::juce_wchar code; juce::uint8 rows[7]; };

    const Glyph glyphs[] =
    {
        { 0x30, { 14, 17, 19, 21, 25, 17, 14 } }, { 0x31, { 4, 12, 4, 4, 4, 4, 14 } }, { 0x32, { 14, 17, 1, 2, 4, 8, 31 } },
        { 0x33, { 31, 2, 4, 2, 1, 17, 14 } }, { 0x34, { 2, 6, 10, 18, 31, 2, 2 } }, { 0x35, { 31, 16, 30, 1, 1, 17, 14 } },
        { 0x36, { 6, 8, 16, 30, 17, 17, 14 } }, { 0x37, { 31, 1, 2, 4, 8, 8, 8 } }, { 0x38, { 14, 17, 17, 14, 17, 17, 14 } },
        { 0x39, { 14, 17, 17, 15, 1, 2, 12 } }, { 0x41, { 14, 17, 17, 17, 31, 17, 17 } }, { 0x42, { 30, 17, 17, 30, 17, 17, 30 } },
        { 0x43, { 14, 17, 16, 16, 16, 17, 14 } }, { 0x44, { 28, 18, 17, 17, 17, 18, 28 } }, { 0x45, { 31, 16, 16, 30, 16, 16, 31 } },
        { 0x46, { 31, 16, 16, 30, 16, 16, 16 } }, { 0x47, { 14, 17, 16, 23, 17, 17, 15 } }, { 0x48, { 17, 17, 17, 31, 17, 17, 17 } },
        { 0x49, { 14, 4, 4, 4, 4, 4, 14 } }, { 0x4a, { 7, 2, 2, 2, 2, 18, 12 } }, { 0x4b, { 17, 18, 20, 24, 20, 18, 17 } },
        { 0x4c, { 16, 16, 16, 16, 16, 16, 31 } }, { 0x4d, { 17, 27, 21, 21, 17, 17, 17 } }, { 0x4e, { 17, 17, 25, 21, 19, 17, 17 } },
        { 0xd1, { 14, 0, 17, 25, 21, 19, 17 } }, { 0x4f, { 14, 17, 17, 17, 17, 17, 14 } }, { 0x50, { 30, 17, 17, 30, 16, 16, 16 } },
        { 0x51, { 14, 17, 17, 17, 21, 18, 13 } }, { 0x52, { 30, 17, 17, 30, 20, 18, 17 } }, { 0x53, { 15, 16, 16, 14, 1, 1, 30 } },
        { 0x54, { 31, 4, 4, 4, 4, 4, 4 } }, { 0x55, { 17, 17, 17, 17, 17, 17, 14 } }, { 0x56, { 17, 17, 17, 17, 17, 10, 4 } },
        { 0x57, { 17, 17, 17, 21, 21, 21, 10 } }, { 0x58, { 17, 17, 10, 4, 10, 17, 17 } }, { 0x59, { 17, 17, 17, 10, 4, 4, 4 } },
        { 0x5a, { 31, 1, 2, 4, 8, 16, 31 } }, { 0x20, { 0, 0, 0, 0, 0, 0, 0 } }, { 0x2e, { 0, 0, 0, 0, 0, 12, 12 } },
        { 0x2c, { 0, 0, 0, 0, 12, 4, 8 } }, { 0x3a, { 0, 12, 12, 0, 12, 12, 0 } }, { 0x2d, { 0, 0, 0, 31, 0, 0, 0 } },
        { 0x2b, { 0, 4, 4, 31, 4, 4, 0 } }, { 0x2f, { 0, 1, 2, 4, 8, 16, 0 } }, { 0x25, { 24, 25, 2, 4, 8, 19, 3 } },
        { 0x23, { 10, 10, 31, 10, 31, 10, 10 } }, { 0x21, { 4, 4, 4, 4, 4, 0, 4 } }, { 0x3f, { 14, 17, 1, 2, 4, 0, 4 } },
        { 0x28, { 2, 4, 8, 8, 8, 4, 2 } }, { 0x29, { 8, 4, 2, 2, 2, 4, 8 } }, { 0xb7, { 0, 0, 0, 12, 12, 0, 0 } },
        { 0xd7, { 0, 17, 10, 4, 10, 17, 0 } }, { 0xb1, { 4, 4, 31, 4, 4, 0, 31 } }, { 0x2a, { 0, 4, 21, 14, 21, 4, 0 } },
        { 0x27, { 4, 4, 8, 0, 0, 0, 0 } }, { 0x26, { 12, 18, 20, 8, 21, 18, 13 } },
    };

    /** Escribe con puntos de tamaño s y devuelve dónde acaba. */
    float addText (Rects& out, const juce::String& text, float x, float y, float s)
    {
        const auto shown = text.toUpperCase().replaceCharacters (txt ("ÁÀÂÄÉÈÊËÍÌÎÏÓÒÔÖÚÙÛÜÇ"), "AAAAEEEEIIIIOOOOUUUUC");

        for (const auto c : shown)
        {
            const auto* glyph = std::find_if (std::begin (glyphs), std::end (glyphs), [c] (auto& g) { return g.code == c; });

            if (glyph != std::end (glyphs))
                for (int row = 0; row < 7; ++row)
                    for (int col = 0; col < 5; ++col)
                        if ((glyph->rows[row] & (16 >> col)) != 0)
                            out.addWithoutMerging ({ x + (float) col * s, y + (float) row * s, s * 0.84f, s * 0.84f });

            x += 6 * s;
        }

        return x;
    }

    /** Cifras de siete segmentos, algo inclinadas. */
    void addDigits (juce::Path& out, const juce::String& text, float x, float y, float h)
    {
        const char* const lit[] = { "abcdef", "bc", "abged", "abgcd", "fgbc", "afgcd", "afgedc", "abc", "abcdefg", "abcdfg" };
        const float w = h * 0.54f, t = juce::jmax (1.4f, h * 0.13f), g = t * 0.22f, gap = h * 0.2f, bottom = y + h;

        for (const auto c : text)
        {
            if (c == '.')
            {
                out.addRectangle (x - gap * 0.75f, bottom - h * 0.12f, h * 0.12f, h * 0.12f);
                continue;
            }

            const juce::String on (c == '-' ? "g" : c >= '0' && c <= '9' ? lit[c - '0'] : "");
            const float left = x + t / 2, right = x + w - t / 2, top = y + t / 2, middle = y + h / 2, low = bottom - t / 2;

            const auto segment = [&] (char name, std::initializer_list<juce::Point<float>> points)
            {
                if (! on.containsChar (name))
                    return;

                bool first = true;

                for (auto p : points)
                {
                    p.x += (bottom - p.y) * 0.1f;
                    if (std::exchange (first, false)) out.startNewSubPath (p); else out.lineTo (p);
                }

                out.closeSubPath();
            };

            const auto across = [&] (char name, float cy)
            {
                const float a = left + g, b = right - g;
                segment (name, { { a, cy }, { a + t / 2, cy - t / 2 }, { b - t / 2, cy - t / 2 }, { b, cy }, { b - t / 2, cy + t / 2 }, { a + t / 2, cy + t / 2 } });
            };

            const auto down = [&] (char name, float cx, float from, float to)
            {
                const float a = from + g, b = to - g;
                segment (name, { { cx, a }, { cx + t / 2, a + t / 2 }, { cx + t / 2, b - t / 2 }, { cx, b }, { cx - t / 2, b - t / 2 }, { cx - t / 2, a + t / 2 } });
            };

            across ('a', top);  down ('b', right, top, middle);  down ('c', right, middle, low);
            across ('d', low);  down ('e', left, middle, low);   down ('f', left, top, middle);   across ('g', middle);
            x += w + gap;
        }
    }

    /** Lo que se enciende en la pantalla: puntos, cifras y trazos. */
    struct Layer
    {
        Rects dots;
        juce::Path digits, strokes;

        void draw (juce::Graphics& g, float alpha) const
        {
            g.setColour (lcdInk.withAlpha (alpha));
            g.fillRectList (dots);
            g.fillPath (digits);
            g.strokePath (strokes, juce::PathStrokeType (1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    };

    //==============================================================================
    /** La pantalla: el sonido elegido con su onda y sus pasos, y el grillo, que mueve las antenas en cada tiempo, salta
        en cada compás y canta cuando suena algo. */
    class Screen final  : public juce::Component,
                          public juce::SettableTooltipClient
    {
    public:
        explicit Screen (Grillo& g)  : plugin (g)
        {
            setTooltip (txt ("Doble clic: abrir Grillo"));
        }

        /** El proyecto ha cambiado, o el sonido o el patrón que se enseña. */
        void refresh (int newSound, int newPattern)
        {
            sound = newSound;
            pattern = newPattern;
            title = sound < 0 ? txt ("MS MÁSTER") : twoDigits (sound + 1) + " " + plugin.getSoundName (sound).substring (0, 14);
            steps = sound < 0 ? Grillo::Steps() : plugin.getSteps (sound, pattern);
            engine = mode = {};
            slices.clear();
            grillo::SamplePtr newSample;

            if (sound >= 0)
            {
                const auto json = juce::JSON::parse (plugin.getPart (sound));
                const auto& values = json["p"];
                const auto value = [&values] (const char* id, double normal) { return (double) values.getProperty (id, normal); };
                const auto& engines = grillo::soundParams[grillo::soundParams.indexOf ("engine")];
                const int number = juce::jlimit (0, engines.numOptions - 1, juce::roundToInt (value ("engine", 0)));
                const bool chopped = json["mode"].toString() == "chop";
                engine = txt (engines.options[number]);
                mode = chopped ? txt ("TROCEADO") : txt ("MELÓDICO");
                start = chopped ? 0.0 : value ("start", 0);
                end = chopped ? 1.0 : start + value ("len", 1);

                // Los motores del 3 al 6 (wavetable, FM, aditiva y física) pueden sonar sin muestra
                if (const auto* zones = json["zones"].getArray(); zones != nullptr && ! zones->isEmpty())
                    newSample = grillo::Library::get().load (zones->getReference (0)["sid"].toString(), {});

                if (chopped)
                    if (const auto* list = json["slices"].getArray())
                        for (auto& s : *list)
                            slices.push_back ((float) (double) s);
            }

            if (newSample != sample)
            {
                sample = newSample;
                peaks.clear();
            }

            std::fill (history.begin(), history.end(), 0.0f);
            repaint();
        }

        void showParam (const juce::String& name, const juce::String& text, double n)
        {
            paramName = name;
            paramText = text;
            paramValue = (float) n;
            paramUntil = nowMs() + 1700;
            repaint();
        }

        /** Se llama 30 veces por segundo mientras se ve. */
        void update (const grillo::Status& st)
        {
            const double now = nowMs(), newBpm = plugin.edit.tempoSequence.getBpmAt (plugin.edit.getTransport().getPosition());

            // Sin la ventana abierta, los avisos de Grillo se enseñan aquí
            if (! plugin.windowState->isWindowShowing())
                if (const auto news = plugin.takeMessages(); ! news.isEmpty())
                {
                    message = news.joinIntoString ("\n");
                    messageUntil = now + 3500;
                }

            if (const int beat = st.playing ? (int) std::floor (st.position / 4) : -1; beat != lastBeat)
            {
                if (beat >= 0) beatTime = now;
                if (beat >= 0 && (lastBeat < 0 || beat / 4 != lastBeat / 4)) barTime = now;
                lastBeat = beat;
            }

            const float level = sound < 0 ? juce::jmax (st.masterL, st.masterR) : st.levels[sound];
            const bool alive = st.playing || st.numVoices > 0 || juce::jmax (st.masterL, st.masterR) > 1.0e-4f || now < messageUntil || now < paramUntil;

            if (alive)
            {
                std::rotate (history.begin(), history.begin() + 1, history.end());
                history.back() = level;
            }

            if (alive || wasAlive || std::abs (newBpm - bpm) > 0.01)
            {
                bpm = newBpm;
                repaint();
            }

            wasAlive = alive;
        }

        void resized() override                                    { background = {}; peaks.clear(); }
        void mouseDoubleClick (const juce::MouseEvent&) override   { plugin.showWindowExplicitly(); }

        void paint (juce::Graphics& g) override
        {
            g.setColour (bezel);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 7.0f);
            const auto area = getArea();

            if (const float scale = g.getInternalContext().getPhysicalPixelScaleFactor(); background.isNull() || scale != backgroundScale)
                makeBackground (scale);

            g.drawImage (background, area);
            g.addTransform (juce::AffineTransform::translation (area.getX(), area.getY()));

            const auto& st = plugin.getStatus();
            const double now = nowMs();
            const float w = area.getWidth(), h = area.getHeight();
            Layer on, dim;

            // Patrón, tempo, paso y volumen
            if (st.playing) on.digits.addTriangle (7.0f, 6.0f, 7.0f, 16.0f, 15.0f, 11.0f);
            addDigits (on.digits, twoDigits (pattern + 1), 42.0f, digitsY, digitsH);
            addDigits (on.digits, juce::String (bpm, 1).paddedLeft (' ', 5), 91.0f, digitsY, digitsH);
            const int step = sound >= 0 && st.playing ? st.steps[sound] : -1;
            addDigits (on.digits, step >= 0 ? twoDigits (step + 1) : "--", 166.0f, digitsY, digitsH);

            for (int i = 0; i < 9; ++i)
                for (int ch = 0; ch < 2; ++ch)
                    if ((float) i < std::sqrt (ch == 0 ? st.masterL : st.masterR) * 9.5f)
                        on.dots.addWithoutMerging (meterCell (w, i, ch));

            addText (on.dots, title, 8.0f, titleY, titleSize);

            // En medio, lo más nuevo: un aviso, el mando que se está moviendo o la onda
            const auto middle = getMiddle (w, h);

            if (now >= messageUntil && now < paramUntil)  drawParam (on, middle);
            else if (now >= messageUntil)                 drawWave (on, dim, middle, st);

            // Los 16 pasos de la página que suena
            const int page = step >= 0 ? step / 16 : 0;

            for (int i = 0; i < 16; ++i)
            {
                const int k = page * 16 + i;
                if (k < steps.length && ((steps.notes >> k) & 1) != 0) on.dots.addWithoutMerging (stepCell (h, i));
                if (k == step) on.dots.addWithoutMerging (stepCell (h, i).withHeight (2.0f).translated (0, 9.0f));
            }

            for (int p = 0; p * 16 < steps.length && sound >= 0; ++p)
                (p == page ? on : dim).dots.addWithoutMerging ({ 8.0f + (float) p * 7, h - 11.0f, 5.0f, 3.0f });

            const bool singing = juce::jmax (st.masterL, st.masterR) > 0.05f && (int) (now / 70) % 2 == 0;
            addCricket (on.strokes, w, h, now - beatTime < 120, singing, now - barTime < 140);

            {
                // La sombra de lo encendido sobre el fondo
                juce::Graphics::ScopedSaveState state (g);
                g.addTransform (juce::AffineTransform::translation (0.8f, 1.0f));
                on.draw (g, 0.16f);
            }

            dim.draw (g, 0.34f);
            on.draw (g, 0.88f);

            g.setColour (lcdInk.withAlpha (0.62f));
            g.setFont (mono (8.0f, true));
            g.drawText ("PAT", juce::Rectangle<float> (22.0f, 6.0f, 20.0f, 10.0f), juce::Justification::centredLeft, false);
            g.drawText ("BPM", juce::Rectangle<float> (71.0f, 6.0f, 20.0f, 10.0f), juce::Justification::centredLeft, false);
            g.drawText ("PASO", juce::Rectangle<float> (143.0f, 6.0f, 24.0f, 10.0f), juce::Justification::centredLeft, false);
            g.drawText (engine, juce::Rectangle<float> (w - 78.0f, titleY - 2.0f, 70.0f, 9.0f), juce::Justification::centredRight, false);
            g.setColour (lcdInk.withAlpha (0.42f));
            g.setFont (mono (7.5f));
            g.drawText (mode, juce::Rectangle<float> (w - 78.0f, titleY + 6.5f, 70.0f, 9.0f), juce::Justification::centredRight, false);

            if (now < messageUntil)
            {
                g.setColour (lcdInk.withAlpha (0.88f));
                g.setFont (mono (10.5f, true));
                g.drawFittedText (message, middle.toNearestInt(), juce::Justification::centred, 4, 0.8f);
            }
        }

    private:
        static constexpr float digitsY = 5.0f, digitsH = 12.5f, titleY = 24.0f, titleSize = 1.75f, cell = 3.0f;
        static constexpr int titleCells = 17;

        Grillo& plugin;
        int sound = 0, pattern = 0, lastBeat = -1;
        juce::String title, engine, mode, message, paramName, paramText;
        Grillo::Steps steps;
        grillo::SamplePtr sample;
        std::vector<float> peaks, slices;
        std::array<float, 80> history {};
        double start = 0, end = 1, bpm = 0, beatTime = -1.0e9, barTime = -1.0e9, messageUntil = 0, paramUntil = 0;
        float paramValue = 0, backgroundScale = 0;
        bool wasAlive = false;
        juce::Image background;

        juce::Rectangle<float> getArea() const                              { return getLocalBounds().toFloat().reduced (5.0f); }
        static juce::Rectangle<float> getMiddle (float w, float h)          { return juce::Rectangle<float> (80 * cell, h - 42.0f - 40.0f).withPosition ((w - 80 * cell) * 0.5f, 42.0f); }
        static juce::Rectangle<float> meterCell (float w, int i, int ch)    { return { w - 8.0f - (float) (9 - i) * 6.5f, 6.0f + (float) ch * 6.0f, 5.0f, 4.5f }; }
        static juce::Rectangle<float> stepCell (float h, int i)             { return { 8.0f + (float) i * 11.0f + (float) (i / 4) * 3.0f, h - 27.0f, 9.0f, 7.0f }; }

        static void addCricket (juce::Path& out, float w, float h, bool antennas, bool singing, bool jumping)
        {
            const auto add = [&] (const char* svg)
            {
                auto p = juce::Drawable::parseSVGPath (svg);
                out.addPath (p, juce::AffineTransform::scale (0.6f).translated (w - 58.0f, h - 39.0f));
            };

            add (antennas ? "M19 29 Q13 5 7 0 M21 28 Q22 4 16 0" : "M19 29 Q10 9 2 7 M21 28 Q17 7 9 2");
            add (singing ? "M32 31 Q43 15 60 17" : "M32 31 Q48 26 64 33");
            add (jumping ? "M50 40 L68 38 L79 51" : "M50 40 L64 26 L72 47");
            if (singing) add ("M11 27 Q6 34 11 41 M6 24 Q-1 34 6 44");
            add ("M24 34 m-7 0 a7 7 0 1 0 14 0 a7 7 0 1 0 -14 0 M20.6 32 a0.9 0.9 0 1 0 1.8 0 a0.9 0.9 0 1 0 -1.8 0");
            add ("M29 36 Q46 24 63 36 Q46 46 29 36 M30 41 L26 50 M36 43 L36 51 M42 43 L46 51");
        }

        /** El cristal y los segmentos apagados: solo se dibuja al cambiar de tamaño. */
        void makeBackground (float scale)
        {
            const auto area = getArea();
            const float w = area.getWidth(), h = area.getHeight();
            backgroundScale = scale;
            background = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (w * scale)), juce::jmax (1, juce::roundToInt (h * scale)), true);
            juce::Graphics g (background);
            g.addTransform (juce::AffineTransform::scale (scale));
            g.setGradientFill (juce::ColourGradient (lcd1, 0, 0, lcd2, w * 0.3f, h, false));
            g.fillRoundedRectangle (0, 0, w, h, 3.0f);

            Layer off;
            off.digits.addTriangle (7.0f, 6.0f, 7.0f, 16.0f, 15.0f, 11.0f);
            addDigits (off.digits, "88", 42.0f, digitsY, digitsH);
            addDigits (off.digits, "888.8", 91.0f, digitsY, digitsH);
            addDigits (off.digits, "88", 166.0f, digitsY, digitsH);

            for (int i = 0; i < 18; ++i)
                off.dots.addWithoutMerging (meterCell (w, i % 9, i / 9));

            for (int i = 0; i < titleCells * 35; ++i)
                off.dots.addWithoutMerging ({ 8.0f + (float) (i / 35 * 6 + i % 5) * titleSize, titleY + (float) (i / 5 % 7) * titleSize, titleSize * 0.84f, titleSize * 0.84f });

            const auto middle = getMiddle (w, h);

            for (int r = 0; r < getRows (middle); ++r)
                for (int c = 0; c < (int) history.size(); ++c)
                    off.dots.addWithoutMerging (waveCell (middle, c, r));

            for (int i = 0; i < 16; ++i)
                off.dots.addWithoutMerging (stepCell (h, i));

            addCricket (off.strokes, w, h, false, true, false);
            addCricket (off.strokes, w, h, true, false, true);
            off.draw (g, 0.07f);
        }

        // La onda va en una rejilla de 80 columnas y las filas que quepan (siempre pares, con el centro en medio)
        static int getRows (juce::Rectangle<float> r)                       { return juce::jmax (2, (int) (r.getHeight() / cell) & ~1); }

        static juce::Rectangle<float> waveCell (juce::Rectangle<float> r, int column, int row)
        {
            return { r.getX() + (float) column * cell, r.getCentreY() + (float) (row - getRows (r) / 2) * cell, cell - 0.6f, cell - 0.6f };
        }

        void drawWave (Layer& on, Layer& dim, juce::Rectangle<float> r, const grillo::Status& st)
        {
            const auto columns = (int) history.size();

            if (sample != nullptr && peaks.empty())
            {
                const int length = sample->length();
                peaks.resize ((size_t) columns);

                for (int c = 0; c < columns; ++c)
                {
                    const int a = (int) ((juce::int64) length * c / columns), b = juce::jmax (a + 1, (int) ((juce::int64) length * (c + 1) / columns));

                    if (b <= length)
                        for (const auto* x : { sample->L(), sample->R() })
                        {
                            const auto range = juce::FloatVectorOperations::findMinAndMax (x + a, b - a);
                            peaks[(size_t) c] = juce::jmax (peaks[(size_t) c], -range.getStart(), range.getEnd());
                        }
                }

                const float top = juce::jmax (1.0e-6f, *std::max_element (peaks.begin(), peaks.end()));
                for (auto& p : peaks) p = std::pow (p / top, 0.8f);
            }

            const int half = getRows (r) / 2;

            for (int c = 0; c < columns; ++c)
            {
                // Sin muestra, lo que ha ido sonando
                const float amount = sample != nullptr ? peaks[(size_t) c] : juce::jmin (1.0f, std::sqrt (history[(size_t) c]));
                const double at = (c + 0.5) / columns;
                auto& layer = sample == nullptr || (at >= start && at <= end) ? on : dim;

                for (int n = juce::roundToInt (amount * (float) half); --n >= 0;)
                {
                    layer.dots.addWithoutMerging (waveCell (r, c, half + n));
                    layer.dots.addWithoutMerging (waveCell (r, c, half - 1 - n));
                }
            }

            if (sample == nullptr)
                return;

            for (const float s : slices)
                for (float y = r.getY(); y < r.getBottom(); y += 5.0f)
                    on.dots.addWithoutMerging ({ r.getX() + s * r.getWidth() - 0.5f, y, 1.0f, 2.5f });

            if (st.selected != sound)
                return;

            for (int i = 0; i < st.numHeads; ++i)
                on.dots.addWithoutMerging ({ r.getX() + juce::jlimit (0.0f, 1.0f, st.heads[i]) * r.getWidth() - 0.7f, r.getY(), 1.4f, r.getHeight() });

            for (int i = 0; i < st.numGrains; ++i)
                on.dots.addWithoutMerging ({ r.getX() + juce::jlimit (0.0f, 1.0f, st.grains[i]) * r.getWidth() - 1.0f, r.getY() - 2.0f, 2.0f, 2.0f });
        }

        void drawParam (Layer& on, juce::Rectangle<float> r) const
        {
            addText (on.dots, paramName, r.getX(), r.getY() + 2.0f, 1.25f);
            const float size = juce::jlimit (1.0f, 3.0f, juce::jmin (r.getWidth() / (float) (6 * juce::jmax (1, paramText.length())), (r.getHeight() - 28.0f) / 7.0f));
            addText (on.dots, paramText, r.getX(), r.getY() + 15.0f, size);

            for (int i = 0; i < 48; ++i)
                if (const float x = (float) i / 47.0f; x <= paramValue + 0.001f)
                    on.dots.addWithoutMerging ({ r.getX() + (float) i * r.getWidth() / 48.0f, r.getBottom() - 7.0f, r.getWidth() / 48.0f - 1.2f, 6.0f });
        }
    };

    //==============================================================================
    /** Un mando de Grillo, con los gestos del original: arrastrar en vertical, Mayús para ir fino, rueda y doble clic. */
    class Dial final  : public juce::Component,
                        public juce::SettableTooltipClient
    {
    public:
        Dial (AudioEngine& a, Grillo& g, Screen& s, const char* paramId)  : audio (a), plugin (g), screen (s)
        {
            ref.id = paramId;
            setTooltip (txt ("Arrastra para cambiarlo (con Mayús, más fino). Doble clic: por defecto. Clic derecho: automatizarlo"));
        }

        /** El mando del sonido elegido. En el máster solo hay volumen. */
        void refresh (int sound)
        {
            ref.sound = sound;
            host = plugin.findHostParam (ref);
            const auto& list = sound < 0 ? grillo::masterParams : grillo::soundParams;
            index = list.indexOf (ref.id.toStdString());
            setVisible (index >= 0);

            if (index < 0)
                return;

            bipolar = list[index].bipolar();
            normal = grillo::pNorm (list[index], list[index].def);
            label = txt (list[index].label);
            value = -1;
            update (plugin.getStatus());
        }

        void update (const grillo::Status& st)
        {
            if (index < 0)
                return;

            // El volumen lo puede llevar una curva de Valley; lo demás, los moduladores y carriles de Grillo
            const double newValue = host != nullptr ? (double) host->getCurrentNormalisedValue() : plugin.getParam (ref);
            const double newLive = st.selected == ref.sound && index < st.numParams && (st.playing || st.numVoices > 0) ? (double) st.params[index] : newValue;

            if (std::abs (newValue - value) > 1.0e-5)
                text = host != nullptr ? host->getCurrentValueAsStringWithLabel() : plugin.getParamText (ref);

            if (std::abs (newValue - value) > 1.0e-5 || std::abs (newLive - live) > 0.004)
            {
                value = newValue;
                live = newLive;
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            const bool roomy = r.getHeight() >= 54.0f, busy = isMouseOverOrDragging();
            const auto under = r.removeFromBottom (roomy ? 24.0f : 12.0f);
            const auto c = r.getCentre();
            const float radius = juce::jmin (r.getWidth(), r.getHeight(), 48.0f) * 0.5f - 1.5f;
            const auto angle = [] (double n) { return (float) (n * 2.0 - 1.0) * juce::MathConstants<float>::pi * 0.75f; };

            const auto arc = [&] (float from, float to, juce::Colour colour)
            {
                juce::Path p;
                p.addCentredArc (c.x, c.y, radius, radius, 0, from, to, true);
                g.setColour (colour);
                g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };

            arc (angle (0), angle (1), silk.withAlpha (0.16f));
            arc (bipolar ? 0.0f : angle (0), angle (value), silk);

            if (std::abs (live - value) > 0.004)
            {
                arc (angle (value), angle (live), modulated);
                g.setColour (modulated);
                g.fillEllipse (juce::Rectangle<float> (4.5f, 4.5f).withCentre (c.getPointOnCircumference (radius, angle (live))));
            }

            const auto cap = juce::Rectangle<float> (radius * 1.44f, radius * 1.44f).withCentre (c);
            g.setColour (juce::Colours::black.withAlpha (0.4f));
            g.fillEllipse (cap.translated (0.6f, 1.6f));
            g.setGradientFill (juce::ColourGradient (cap1, cap.getX(), cap.getY(), cap2, cap.getRight(), cap.getBottom(), false));
            g.fillEllipse (cap);
            g.setColour (keyInk);
            g.drawLine (juce::Line<float> (c, c.getPointOnCircumference (radius * 0.62f, angle (value))), 2.0f);

            // Si no caben los dos, el valor sustituye al nombre mientras se toca
            g.setFont (mono (9.0f, true));
            g.setColour (silk.withAlpha (busy ? 1.0f : 0.6f));
            g.drawFittedText (roomy || ! busy ? label : text, under.withHeight (12.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);

            if (roomy)
            {
                g.setFont (mono (9.5f));
                g.setColour (silk);
                g.drawFittedText (text, under.withTrimmedTop (11.0f).toNearestInt(), juce::Justification::centred, 1, 0.7f);
            }
        }

        void mouseEnter (const juce::MouseEvent&) override   { repaint(); }
        void mouseExit (const juce::MouseEvent&) override    { repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addItem (1, "Automatizar en la pista");
                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe = juce::Component::SafePointer<Dial> (this)] (int r)
                {
                    if (safe != nullptr && r == 1)
                        if (auto* p = safe->plugin.useParameter (Grillo::getHostId (safe->ref)))
                            ParameterCatalogue::gesture (*p, ParameterCatalogue::Gesture::show);
                });
                return;
            }

            dragging = true;
            dragValue = value;
            lastY = e.position.y;
            begin();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging)
                return;

            dragValue = juce::jlimit (0.0, 1.0, dragValue + (lastY - e.position.y) / (e.mods.isShiftDown() ? 900.0 : 180.0));
            lastY = e.position.y;
            set (dragValue);
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (std::exchange (dragging, false))
                finish();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
                return;

            begin();
            set (normal);
            finish();
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override
        {
            // Lo que se mueve seguido con la rueda se deshace de una vez
            if (const double now = nowMs(); now - std::exchange (lastWheel, now) > 500)
                begin();
            else if (host != nullptr)
                audio.beginParameterGesture (*host);

            set (juce::jlimit (0.0, 1.0, value + (e.mods.isShiftDown() ? 0.002 : 0.01) * (wheel.deltaY < 0 ? -1.0 : 1.0)));
            finish();
        }

    private:
        AudioEngine& audio;
        Grillo& plugin;
        Screen& screen;
        grillo::ParamRef ref;
        te::AutomatableParameter::Ptr host;
        juce::String label, text;
        int index = -1;
        double value = -1, live = -1, normal = 0, dragValue = 0, lastWheel = 0;
        float lastY = 0;
        bool bipolar = false, dragging = false;

        void begin()
        {
            plugin.beginChange (label.toLowerCase());

            // Con la automatización encendida, el mando que se toca es el que se ve en la pista (y se graba si suena)
            if (host == nullptr && audio.isAutomationMode())
                host = plugin.useParameter (Grillo::getHostId (ref));

            if (host != nullptr) audio.beginParameterGesture (*host);
        }

        void finish()
        {
            if (host != nullptr) audio.endParameterGesture (*host);
        }

        void set (double n)
        {
            if (host != nullptr)  host->setNormalisedParameter ((float) n, juce::sendNotificationSync);
            else                  plugin.setParam (ref, n);

            update (plugin.getStatus());
            screen.showParam (label, text, value);
        }
    };

    //==============================================================================
    /** Un sonido: al pulsarlo se elige y suena. Debajo, sus 16 pasos. */
    class Pad final  : public juce::Component,
                       public juce::SettableTooltipClient
    {
    public:
        Pad (Grillo& g, int i)  : plugin (g), index (i)
        {
            setTooltip (txt ("Clic: elegirlo y tocarlo (las notas MIDI de la pista tocan el sonido elegido). Clic derecho: silenciar o solo"));
        }

        void refresh (bool isSelected, int pattern)
        {
            selected = isSelected;
            name = plugin.getSoundName (index);
            muted = plugin.isMutedNow (index);
            solo = plugin.isSoloNow (index);
            steps = plugin.getSteps (index, pattern);
            empty = plugin.getSamplesOf (index).isEmpty() && ! hasOwnSource();
            repaint();
        }

        void update (const grillo::Status& st)
        {
            const double now = nowMs();

            if (const bool m = plugin.isMutedNow (index), s = plugin.isSoloNow (index); m != muted || s != solo)
            {
                muted = m;
                solo = s;
                repaint();
            }

            if (st.triggers[index] != triggers)
            {
                triggers = st.triggers[index];
                hitTime = now;
            }

            const bool newLit = now - hitTime < 110;
            const int newStep = st.playing ? st.steps[index] : -1, newLevel = juce::jlimit (0, 12, juce::roundToInt (std::sqrt (st.levels[index]) * 12.0f));

            if (newLit != lit || newStep != step || newLevel != level)
            {
                lit = newLit;
                step = newStep;
                level = newLevel;
                repaint();
            }
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (2.0f);
            const auto strip = r.removeFromBottom (4.0f);
            r.removeFromBottom (5.0f);

            if (selected)
            {
                g.setColour (accent);
                g.drawRoundedRectangle (r.withTrimmedBottom (-2.0f).expanded (1.0f), 7.0f, 2.0f);
            }

            g.setOpacity (1.0f);
            const float alpha = muted ? 0.45f : 1.0f;
            drawKey (g, r, key1.withMultipliedAlpha (alpha), key2.withMultipliedAlpha (alpha), keyEdge.withMultipliedAlpha (alpha), 6.0f);
            drawLed (g, { r.getRight() - 9.0f, r.getY() + 8.0f }, 6.0f, lit);

            // Con poca altura, el número y el nombre van en la misma línea
            auto text = r.reduced (6.0f, 3.0f);
            const bool oneLine = text.getHeight() < 22.0f;
            auto top = oneLine ? text.removeFromLeft (15.0f) : text.removeFromTop (juce::jmin (12.0f, text.getHeight() * 0.45f));
            g.setColour (keyInk.withAlpha (0.5f));
            g.setFont (mono (8.5f, true));
            g.drawText (twoDigits (index + 1), top, juce::Justification::centredLeft, false);

            if (muted || solo)
            {
                g.setColour (muted ? keyInk : accent);
                g.drawText (muted ? "M" : "S", oneLine ? text.withTrimmedRight (10.0f) : top.withTrimmedLeft (17.0f),
                            oneLine ? juce::Justification::centredRight : juce::Justification::centredLeft, false);
            }

            g.setColour (keyInk.withAlpha (empty ? 0.45f : 1.0f));
            g.setFont (mono (9.5f, true));
            g.drawFittedText (name, text.withTrimmedRight (oneLine ? 10.0f : 0.0f).toNearestInt(), oneLine ? juce::Justification::centredLeft : juce::Justification::topLeft, 1, oneLine ? 0.62f : 0.75f);

            if (level > 0)
            {
                g.setColour (accent.withAlpha (0.85f));
                g.fillRect (r.getX() + 7.0f, r.getBottom() - 3.0f, (r.getWidth() - 14.0f) * (float) level / 12.0f, 1.5f);
            }

            const int page = step >= 0 ? step / 16 : 0;
            const float w = strip.getWidth() / 16.0f;

            for (int i = 0; i < 16; ++i)
            {
                const int k = page * 16 + i;
                const bool used = k < steps.length && ((steps.notes >> k) & 1) != 0;
                g.setColour (k == step ? accent : silk.withAlpha (used ? 1.0f : k < steps.length ? 0.16f : 0.06f));
                g.fillRect (strip.getX() + (float) i * w, strip.getY(), w - 1.0f, strip.getHeight());
            }
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (e.mods.isPopupMenu())
            {
                juce::PopupMenu m;
                m.addSectionHeader (twoDigits (index + 1) + txt (" · ") + name);
                m.addItem (1, "Silenciar", true, muted);
                m.addItem (2, "Solo", true, solo);
                juce::Component::SafePointer<Pad> safe (this);

                m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this), [safe] (int r)
                {
                    if (safe == nullptr || r == 0)
                        return;

                    safe->plugin.beginChange (r == 1 ? "silenciar" : "solo");
                    if (r == 1)  safe->plugin.setMuted (safe->index, ! safe->plugin.isMuted (safe->index));
                    else         safe->plugin.setSolo (safe->index, ! safe->plugin.isSolo (safe->index));
                });
                return;
            }

            plugin.setSelected (index);

            if (! empty)
            {
                // En los troceados, el primer trozo; en los demás, su nota: como en el original
                note = juce::JSON::parse (plugin.getPart (index))["mode"].toString() == "chop" ? 0 : 60;
                plugin.noteOn (index, note, 0.85f);
            }
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (const int n = std::exchange (note, -1); n >= 0)
                plugin.noteOff (index, n);
        }

    private:
        Grillo& plugin;
        const int index;
        juce::String name;
        Grillo::Steps steps;
        bool selected = false, muted = false, solo = false, empty = false, lit = false;
        int step = -1, level = 0, note = -1;
        juce::uint32 triggers = 0;
        double hitTime = -1.0e9;

        /** Wavetable, FM, aditiva y física suenan sin ninguna muestra. */
        bool hasOwnSource() const
        {
            const auto& p = grillo::soundParams[grillo::soundParams.indexOf ("engine")];
            const int engine = juce::roundToInt (grillo::pDen (p, juce::jmax (0.0, plugin.getParam ({ index, "engine" }))));
            return engine >= 3 && engine <= 6;
        }
    };

    //==============================================================================
    struct PatternButton final  : public juce::Button
    {
        explicit PatternButton (int i)  : juce::Button (twoDigits (i + 1))
        {
            setWantsKeyboardFocus (false);
            setMouseClickGrabsKeyboardFocus (false);
        }

        bool used = false, chosen = false, playing = false;

        void show (bool isUsed, bool isChosen, bool isPlaying)
        {
            if (std::exchange (used, isUsed) != isUsed || std::exchange (chosen, isChosen) != isChosen || std::exchange (playing, isPlaying) != isPlaying)
                repaint();
        }

        void paintButton (juce::Graphics& g, bool over, bool) override
        {
            const auto r = getLocalBounds().toFloat().reduced (0.5f);
            g.setColour (chosen ? silk : over ? board3.brighter (0.12f) : board3);
            g.fillRoundedRectangle (r, 4.0f);

            if (! chosen)
            {
                g.setColour (silk.withAlpha (used ? 0.3f : 0.1f));
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
            }

            g.setColour (chosen ? board : silk.withAlpha (used ? 1.0f : 0.5f));
            g.setFont (mono (9.0f, true));
            g.drawText (getButtonText(), r, juce::Justification::centred, false);

            if (playing)
                drawLed (g, { r.getRight() - 4.5f, r.getY() + 4.5f }, 4.0f, true);
        }
    };

    //==============================================================================
    class GrilloView final  : public juce::Component,
                              public AudioDropTarget,
                              public juce::FileDragAndDropTarget,
                              private juce::Timer
    {
    public:
        GrilloView (AudioEngine& a, Grillo& g)  : plugin (g), keep (&g), screen (g)
        {
            addAndMakeVisible (screen);

            record.setTooltip (txt ("Grabar en el patrón lo que toques, con MIDI o con los pads, mientras Valley reproduce"));
            record.onClick = [this] { plugin.setRecording (! plugin.isRecording()); };
            open.setTooltip (txt ("Abrir Grillo: la interfaz completa"));
            open.onClick = [this] { plugin.showWindowExplicitly(); };
            chain.setTooltip (txt ("Tocar los patrones en el orden de la cadena. Apagada, se repite el patrón elegido"));
            chain.onClick = [this]
            {
                plugin.beginChange ("cadena");
                plugin.setChainOn (! plugin.isChainOn());
            };

            for (auto* k : { &record, &open, &chain })
                addAndMakeVisible (k);

            for (int i = 0; i < grillo::numTracks; ++i)
                addAndMakeVisible (pads.add (new Pad (plugin, i)));

            for (int i = 0; i < grillo::numPatterns; ++i)
            {
                auto* b = patterns.add (new PatternButton (i));
                b->setTooltip (txt ("Elegir este patrón. Si está sonando otro, entra cuando acabe"));
                b->onClick = [this, i] { plugin.setPattern (i); };
                addAndMakeVisible (b);
            }

            for (auto* id : { "cut", "res", "aa", "ar", "tune", "drive", "vol", "pan" })
                addChildComponent (dials.add (new Dial (a, plugin, screen, id)));

            timerCallback();
            startTimerHz (30);
        }

        void resized() override
        {
            auto r = getLocalBounds().reduced (9);
            auto left = r.removeFromLeft (268);
            r.removeFromLeft (10);
            const auto middle = r.removeFromLeft (326);
            r.removeFromLeft (12);

            auto keys = left.removeFromBottom (26);
            left.removeFromBottom (6);
            screen.setBounds (left);
            record.setBounds (keys.removeFromLeft (keys.getWidth() / 2 - 3));
            open.setBounds (keys.withTrimmedLeft (6));

            const auto place = [] (juce::Component& c, juce::Rectangle<int> area, int columns, int rows, int i, int gap)
            {
                const auto edge = [i, gap] (int size, int count, int n) { return (size + gap) * n / count; };
                const int column = i % columns, row = i / columns;
                const int x = edge (area.getWidth(), columns, column), y = edge (area.getHeight(), rows, row);
                c.setBounds (area.getX() + x, area.getY() + y, edge (area.getWidth(), columns, column + 1) - gap - x, edge (area.getHeight(), rows, row + 1) - gap - y);
            };

            for (int i = 0; i < pads.size(); ++i)
                place (*pads[i], middle, 4, 4, i, 3);

            patternTitle = r.removeFromTop (16);
            chain.setBounds (patternTitle.removeFromRight (66));
            r.removeFromTop (5);
            const auto buttons = r.removeFromTop (juce::jlimit (42, 50, r.getHeight() / 4));

            for (int i = 0; i < patterns.size(); ++i)
                place (*patterns[i], buttons, 8, 2, i, 3);

            r.removeFromTop (juce::jlimit (4, 10, r.getHeight() / 20));
            soundTitle = r.removeFromTop (13);
            r.removeFromTop (3);

            for (int i = 0; i < dials.size(); ++i)
                place (*dials[i], r, 4, 2, i, 2);
        }

        void paint (juce::Graphics& g) override
        {
            g.setColour (board);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 6.0f);

            const auto title = mono (9.0f, true).withExtraKerningFactor (0.08f);
            g.setFont (title);
            g.setColour (silk.withAlpha (0.6f));
            g.drawText (txt ("PATRÓN"), patternTitle, juce::Justification::centredLeft, false);

            // La cadena, con el que suena resaltado; si no cabe entera, lo de alrededor
            if (chainOn)
            {
                const int count = (int) order.size(), shown = juce::jmin (6, count), first = juce::jlimit (0, count - shown, chainIndex - 2);
                auto r = patternTitle.withTrimmedLeft (52).withTrimmedRight (6);

                for (int i = first + shown; --i >= first;)
                {
                    g.setColour (i == chainIndex ? accent : silk.withAlpha (0.6f));
                    g.drawText (juce::String (order[(size_t) i] + 1), r.removeFromRight (12), juce::Justification::centredRight, false);

                    if (i > first)
                    {
                        g.setColour (silk.withAlpha (0.4f));
                        g.drawText (txt ("›"), r.removeFromRight (9), juce::Justification::centredRight, false);
                    }
                }
            }

            auto r = soundTitle;
            g.setColour (accent);
            g.drawText (sound < 0 ? juce::String ("MS") : twoDigits (sound + 1), r.removeFromLeft (18), juce::Justification::centredLeft, false);
            g.setColour (silk.withAlpha (0.6f));
            g.drawText (plugin.getSoundName (sound), r, juce::Justification::centredLeft, true);
        }

        // Un clip del arreglo o un archivo de Windows encima: al soltarlo entra en ese pad o, fuera de los pads, en el
        // sonido elegido
        void audioOver (juce::Point<int> p, bool on) override
        {
            if (const int now = on ? padAt (p) : -1; std::exchange (dropPad, now) != now)
                repaint();
        }

        bool audioDropped (const AudioPiece& piece, juce::Point<int> p, juce::String& error) override
        {
            const int pad = padAt (p);

            if (! plugin.setSampleOf (pad, piece, error))
                return false;

            plugin.setSelected (pad);
            return true;
        }

        bool isInterestedInFileDrag (const juce::StringArray& files) override    { return audiodrop::hasAudioFiles (files); }
        void fileDragEnter (const juce::StringArray&, int x, int y) override     { audioOver ({ x, y }, true); }
        void fileDragMove (const juce::StringArray&, int x, int y) override      { audioOver ({ x, y }, true); }
        void fileDragExit (const juce::StringArray&) override                    { audioOver ({}, false); }

        void filesDropped (const juce::StringArray& files, int x, int y) override
        {
            // Varios archivos: uno en cada pad, a partir de ese
            audioOver ({}, false);
            const int first = padAt ({ x, y });
            audiodrop::dropFiles (*this, files, [this, first] (int i) { return pads[juce::jmin (first + i, pads.size() - 1)]->getBounds().getCentre(); });
        }

        void paintOverChildren (juce::Graphics& g) override
        {
            if (! juce::isPositiveAndBelow (dropPad, pads.size()))
                return;

            const auto r = pads[dropPad]->getBounds().toFloat().reduced (1.0f);
            g.setColour (accent.withAlpha (0.3f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (accent);
            g.drawRoundedRectangle (r, 5.0f, 2.0f);
        }

    private:
        Grillo& plugin;
        te::Plugin::Ptr keep;
        int dropPad = -1;

        int padAt (juce::Point<int> p) const
        {
            for (int i = 0; i < pads.size(); ++i)
                if (pads[i]->getBounds().contains (p))
                    return i;

            return juce::jmax (0, plugin.getSelected());
        }

        Screen screen;
        Key record { "GRABAR", true }, open { "ABRIR GRILLO", false, true }, chain { "CADENA", true };
        juce::OwnedArray<Pad> pads;
        juce::OwnedArray<PatternButton> patterns;
        juce::OwnedArray<Dial> dials;
        juce::Rectangle<int> patternTitle, soundTitle;
        std::vector<int> order;
        std::array<bool, grillo::numPatterns> used {};
        int sound = -2, pattern = -1, chainIndex = -1;
        juce::uint32 revision = 0;
        bool chainOn = false;

        void refresh (int newSound, int newPattern)
        {
            sound = newSound;
            pattern = newPattern;
            order = plugin.getChain();
            chainOn = plugin.isChainOn() && ! order.empty();
            chain.setToggleState (plugin.isChainOn(), juce::dontSendNotification);

            for (int i = 0; i < pads.size(); ++i)
                pads[i]->refresh (i == sound, pattern);

            for (int i = 0; i < grillo::numPatterns; ++i)
                used[(size_t) i] = ! plugin.isPatternEmpty (i);

            for (auto* d : dials)
                d->refresh (sound);

            screen.refresh (sound, pattern);
            repaint();
        }

        void timerCallback() override
        {
            if (getPeer() != nullptr && ! isShowing())
                return;

            const auto& st = plugin.getStatus();
            const int newPattern = st.playing ? st.pattern : plugin.getPattern();

            if (const auto r = plugin.getRevision(); r != revision || plugin.getSelected() != sound || newPattern != pattern)
            {
                revision = r;
                refresh (plugin.getSelected(), newPattern);
            }

            if (const int now = st.playing ? st.chainIndex : -1; chainOn && now != chainIndex)
            {
                chainIndex = now;
                repaint (patternTitle);
            }

            for (int i = 0; i < patterns.size(); ++i)
                patterns[i]->show (used[(size_t) i], i == plugin.getPattern(), st.playing && i == st.pattern);

            for (auto* p : pads)
                p->update (st);

            for (auto* d : dials)
                d->update (st);

            record.setToggleState (plugin.isRecording(), juce::dontSendNotification);
            screen.update (st);
        }

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GrilloView)
    };
}

std::unique_ptr<juce::Component> createGrilloView (AudioEngine& audio, grillo::Grillo& g)
{
    return std::make_unique<GrilloView> (audio, g);
}
}
