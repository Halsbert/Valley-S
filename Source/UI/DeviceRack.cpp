#include "DeviceRack.h"
#include "PluginWindow.h"
#include "Icons.h"
#include "Engine/Effects/Effects.h"

namespace valley
{
namespace
{
    //==============================================================================
    const juce::Colour pearl { 0xfff2f1eb }, graphite { 0xff303d42 };

    struct PearlPower final : Icons::IconButton
    {
        PearlPower() : Icons::IconButton ("power", {}, graphite) {}
        void paintButton (juce::Graphics& g, bool hover, bool down) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.6f);
            const bool lit = getToggleState();
            g.setColour (lit ? graphite : Colours::panelLight);
            g.fillEllipse (r);
            g.setColour (hover || down ? graphite : Colours::outline);
            g.drawEllipse (r, 1.0f);
            if (lit)
            {
                g.setColour (pearl.withAlpha (0.18f));
                g.fillEllipse (r.reduced (1.6f));
            }
            Icons::draw (g, "power", r.reduced (2.1f), lit ? pearl : Colours::textDim);
        }
    };

    enum class Terrain { peaks, dunes, grove, tide, hills, cliffs };
    struct Skin
    {
        Terrain terrain;
        juce::Colour ink, sky;
        int seed;
    };

    Skin skinFor (const juce::String& name)
    {
        using T = Terrain;
        auto make = [&] (T terrain, juce::uint32 ink, juce::uint32 sky)
        {
            return Skin { terrain, juce::Colour (ink), juce::Colour (sky), name.hashCode() & 1023 };
        };
        if (name == "EQ Eight")        return make (T::peaks,  0xff236965, 0xffdfebe3);
        if (name == "Auto Filter")     return make (T::grove,  0xff42633c, 0xffedecc9);
        if (name == "Utility")         return make (T::hills,  0xff506257, 0xffe6e9db);
        if (name == "Tuner")           return make (T::grove,  0xff346654, 0xffe1ecd9);
        if (name == "Saturator")       return make (T::dunes,  0xff876348, 0xffefe3d2);
        if (name == "Redux")           return make (T::cliffs, 0xff774035, 0xffe9cfbb);
        if (name == "Overdrive")       return make (T::cliffs, 0xff805d49, 0xffeddfce);
        if (name == "Limiter")         return make (T::peaks,  0xff654b45, 0xffe8dacf);
        if (name == "Glue Compressor") return make (T::hills,  0xff745128, 0xfff0dbb7);
        if (name == "Compressor")      return make (T::cliffs, 0xff675447, 0xffe9dfcd);
        if (name == "Gate")            return make (T::grove,  0xff3d5947, 0xffd7e2d0);
        if (name == "Transient")       return make (T::peaks,  0xff854e1a, 0xfff6dfbd);
        if (name == "Delay")           return make (T::tide,   0xff22626b, 0xffc7e2dd);
        if (name == "Chorus-Ensemble") return make (T::tide,   0xff556866, 0xffdce6e1);
        if (name == "Phaser-Flanger")  return make (T::dunes,  0xff77665f, 0xffe9e2d9);
        if (name == "Auto Pan")        return make (T::tide,   0xff316255, 0xffd1e6d7);
        return make (T::hills, 0xff79542b, 0xfff4ddb6);
    }

    // Ilustración de fondo, sin datos de audio. El analizador se dibuja por encima.
    void drawRidges (juce::Graphics& g, juce::Rectangle<float> area, const Skin& skin)
    {
        if (area.isEmpty()) return;
        using T = Terrain;
        const auto kind = skin.terrain;
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.toNearestInt());
        const float h = area.getHeight(), w = area.getWidth(), top = area.getY(), left = area.getX();
        const juce::Colour paper (0xfffffaf0);
        g.setGradientFill (juce::ColourGradient (skin.sky, left, top, paper, left, top + h * 0.78f, false));
        g.fillRect (area);
        juce::Random rng (skin.seed + 11);
        const float sun = left + w * (0.18f + 0.64f * rng.nextFloat());
        g.setColour (paper.withAlpha (0.89f));
        g.fillEllipse (sun - h * 0.14f, top + h * 0.12f, h * 0.28f, h * 0.28f);
        for (int layer = 0; layer < 5; ++layer)
        {
            juce::Path ridge;
            ridge.startNewSubPath (left, area.getBottom());
            const float phase = rng.nextFloat() * 6.28f;
            float drift = 0;
            for (int i = 0; i <= 192; ++i)
            {
                const float t = (float) i / 192.0f;
                const float x = t * 9.0f + phase;
                drift = drift * 0.73f + (rng.nextFloat() - 0.5f) * 0.06f;
                float y = 0.41f + 0.115f * layer + 0.095f * std::sin (x);
                if (kind == T::peaks)
                    y += drift + 0.071f * std::sin (3.4f * x) - 0.26f * std::abs (t - 0.5f);
                if (kind == T::cliffs)
                    y = std::floor ((y + 0.07f * std::sin (2.1f * x)) * 13.0f) / 13.0f + drift * 0.25f;
                if (kind == T::dunes)
                    y += 0.08f * std::cos (0.48f * x) + 0.028f * std::cos (2.0f * x);
                if (kind == T::tide && layer >= 2)
                    y = 0.57f + 0.11f * (layer - 2) + 0.018f * std::sin (x * 1.6f);
                const float px = left + t * w, py = top + y * h;
                ridge.lineTo (px, py);
                if (kind == T::grove && i % 2 == 0)
                {
                    ridge.lineTo (px + w / 192, py - h * (0.025f + rng.nextFloat() * 0.13f));
                    ridge.lineTo (px + w / 96, py);
                }
            }
            ridge.lineTo (area.getRight(), area.getBottom());
            ridge.closeSubPath();
            const auto tone = paper.interpolatedWith (skin.ink, 0.18f + layer * 0.117f);
            g.setGradientFill (juce::ColourGradient (tone, left, top + h * (0.23f + layer * 0.11f),
                                                    tone.interpolatedWith (paper, 0.68f), left, area.getBottom(), false));
            g.fillPath (ridge);
        }
        if (kind == T::tide)
        {
            g.setColour (paper.withAlpha (0.56f));
            for (int i = 0; i < 38; ++i)
                g.fillRect (sun + (rng.nextFloat() - 0.5f) * w * 0.21f,
                            top + h * (0.59f + rng.nextFloat() * 0.4f), w * 0.04f, 0.85f);
        }
    }

    struct MineralDial final : ValleySlider
    {
        juce::Colour ink = graphite;
        void paint (juce::Graphics& g) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            const float radius = juce::jmin (35.0f, 0.5f * (float) juce::jmin (getWidth(), getHeight()) - 3.0f);
            if (radius < 5.0f) return;
            const float begin = -2.37f, end = 2.37f;
            const float angle = begin + (end - begin) * (float) valueToProportionOfLength (getValue());
            auto point = [c] (float a, float d) { return c.getPointOnCircumference (d, a); };
            for (int i = 0; i <= 20; ++i)
            {
                const float a = begin + (end - begin) * (float) i / 20.0f;
                g.setColour (i % 5 == 0 ? Colours::textDim : Colours::outline);
                g.drawLine (juce::Line<float> (point (a, radius - 1), point (a, radius + (i % 5 == 0 ? 2 : 0))), 1.0f);
            }
            auto arc = [&] (float stop, juce::Colour colour, float thickness)
            {
                juce::Path p;
                p.addCentredArc (c.x, c.y, radius - 4, radius - 4, 0, begin, stop, true);
                g.setColour (colour);
                g.strokePath (p, juce::PathStrokeType (thickness, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            };
            arc (end, graphite, 4.5f);
            arc (angle, pearl.withAlpha (0.26f), 5.3f);
            arc (angle, isMouseOverOrDragging() ? juce::Colours::white : pearl, 2.8f);
            const float d = radius * 0.69f;
            const auto disc = juce::Rectangle<float> (d * 2, d * 2).withCentre (c);
            g.setColour (Colours::accent.withAlpha (0.16f));
            g.fillEllipse (disc.translated (0, 2));
            juce::ColourGradient metal (juce::Colour (0xfffafaf9), c.x - d, c.y - d,
                                        juce::Colour (0xff9ca4a7), c.x + d, c.y + d, false);
            metal.addColour (0.28, juce::Colour (0xffd1d5d5));
            metal.addColour (0.52, juce::Colour (0xfffafaf8));
            metal.addColour (0.79, juce::Colour (0xffb4bbbe));
            g.setGradientFill (metal);
            g.fillEllipse (disc);
            g.setColour (graphite.withAlpha (0.55f));
            g.drawEllipse (disc, 1.0f);
            g.setColour (pearl);
            g.drawEllipse (disc.reduced (1.2f), 0.9f);
            g.setColour (ink);
            g.drawLine (juce::Line<float> (point (angle, d * 0.38f), point (angle, d * 0.9f)), 2.3f);
        }
    };

    /** Control de un parámetro: mando giratorio, desplegable o interruptor. */
    struct ParamControl  : public juce::Component
    {
        ParamControl (AudioEngine& a, te::AutomatableParameter::Ptr p, const juce::String& title, const fx::ParamSpec* spec)
            : audio (a), param (p)
        {
            kind = spec == nullptr ? Kind::knob
                 : spec->unit == fx::Unit::choice ? Kind::choice
                 : spec->unit == fx::Unit::toggle ? Kind::toggle : Kind::knob;

            name.setText (title, juce::dontSendNotification);
            name.setJustificationType (juce::Justification::centred);
            name.setFont (juce::FontOptions (12.0f));
            name.setColour (juce::Label::textColourId, Colours::textDim);
            name.setMinimumHorizontalScale (0.7f);
            addAndMakeVisible (name);

            if (kind == Kind::knob)
            {
                slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
                slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
                slider.setRange (0.0, 1.0);
                slider.setMouseClickGrabsKeyboardFocus (false);
                slider.setWantsKeyboardFocus (false);

                if (auto def = param->getDefaultValue())
                    slider.setDoubleClickReturnValue (true, param->valueRange.convertTo0to1 (*def));

                slider.onDragStart = [this]
                {
                    param->getEdit().getUndoManager().beginNewTransaction (param->getParameterName());
                    audio.beginParameterGesture (*param);   // último parámetro tocado + grabación
                };
                slider.onDragEnd = [this] { audio.endParameterGesture (*param); };
                slider.onValueChange = [this]
                {
                    param->setNormalisedParameter ((float) slider.getValue(), juce::sendNotificationSync);
                    updateText();
                };
                slider.onRightClick = [this] (const juce::MouseEvent&)
                {
                    juce::PopupMenu m;
                    m.addItem (1, txt ("Valor por defecto"), param->getDefaultValue().has_value());
                    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slider), [this] (int r)
                    {
                        if (r == 1)
                            if (auto def = param->getDefaultValue())
                                setValue (*def);
                    });
                };

                addAndMakeVisible (slider);
                value.setJustificationType (juce::Justification::centred);
                value.setFont (juce::Font (Fonts::mono (11.5f)));
                value.setColour (juce::Label::textColourId, Colours::accentAlt);
                addAndMakeVisible (value);
            }
            else if (kind == Kind::choice)
            {
                for (int i = 0; i < spec->choices.size(); ++i)
                    box.addItem (spec->choices[i], i + 1);

                box.setWantsKeyboardFocus (false);
                box.onChange = [this] { setValue ((float) (box.getSelectedId() - 1)); };
                addAndMakeVisible (box);
            }
            else
            {
                toggle.setButtonText (title);
                toggle.setClickingTogglesState (true);
                toggle.setWantsKeyboardFocus (false);
                toggle.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
                toggle.onClick = [this] { setValue (toggle.getToggleState() ? 1.0f : 0.0f); };
                addAndMakeVisible (toggle);
                name.setVisible (false);
            }

            sync (true);
        }

        int getPreferredWidth() const   { return kind == Kind::choice ? 104 : (kind == Kind::toggle ? 78 : 70); }

        void setValue (float v)
        {
            param->getEdit().getUndoManager().beginNewTransaction (param->getParameterName());
            audio.beginParameterGesture (*param);
            param->setParameter (v, juce::sendNotificationSync);
            audio.endParameterGesture (*param);
            sync (true);
        }

        void updateText()
        {
            value.setText (param->getCurrentValueAsStringWithLabel(), juce::dontSendNotification);
        }

        /** Si el parámetro cambia desde fuera (automatización, otro control), se refleja. */
        void sync (bool force = false)
        {
            if (kind == Kind::knob)
            {
                const auto v = (double) param->getCurrentNormalisedValue();

                if (force || (std::abs (v - slider.getValue()) > 1.0e-4 && ! slider.isMouseButtonDown()))
                {
                    slider.setValue (v, juce::dontSendNotification);
                    updateText();
                }
            }
            else if (kind == Kind::choice)
            {
                const int id = juce::roundToInt (param->getCurrentValue()) + 1;

                if (box.getSelectedId() != id)
                    box.setSelectedId (id, juce::dontSendNotification);
            }
            else
            {
                const bool on = param->getCurrentValue() >= 0.5f;

                if (toggle.getToggleState() != on)
                    toggle.setToggleState (on, juce::dontSendNotification);
            }
        }

        void resized() override
        {
            auto r = getLocalBounds();

            if (kind == Kind::knob)
            {
                name.setBounds (r.removeFromTop (16));
                value.setBounds (r.removeFromBottom (16));
                slider.setBounds (r);
            }
            else if (kind == Kind::choice)
            {
                name.setBounds (r.removeFromTop (16));
                box.setBounds (r.removeFromTop (26).reduced (2, 0));
            }
            else
            {
                toggle.setBounds (r.withSizeKeepingCentre (r.getWidth() - 6, 26));
            }
        }

        enum class Kind { knob, choice, toggle };
        Kind kind = Kind::knob;
        AudioEngine& audio;
        te::AutomatableParameter::Ptr param;
        MineralDial slider;
        juce::ComboBox box;
        juce::TextButton toggle;
        juce::Label name, value;
    };

    //==============================================================================
    /** Pantalla del afinador: nota, desviación en cents y aguja. */
    //==============================================================================
    /** EQ Eight: curva de respuesta, analizador y bandas que se arrastran (como en Ableton). */
    struct EqDisplay  : public juce::Component
    {
        EqDisplay (AudioEngine& a, fx::Effect& e)  : audio (a), eq (e), fft (12)
        {
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            spectrum.assign (fftSize / 2, -120.0f);
        }

        std::function<void (int)> onBandSelected;
        int selectedBand = 2;

        static constexpr int fftSize = 4096;

        float freqToX (double hz) const
        {
            return (float) (std::log (hz / 20.0) / std::log (1000.0) * getWidth());
        }

        double xToFreq (float x) const    { return 20.0 * std::pow (1000.0, juce::jlimit (0.0, 1.0, (double) x / juce::jmax (1, getWidth()))); }
        float dbToY (double db) const      { return (float) (getHeight() * 0.5 - db / 18.0 * getHeight() * 0.5); }
        double yToDb (float y) const       { return (getHeight() * 0.5 - y) / (getHeight() * 0.5) * 18.0; }

        float bandValue (int band, int k) const   { return eq.getParam (band * 5 + k).getCurrentValue(); }

        juce::Point<float> bandPoint (int b) const
        {
            const int type = juce::roundToInt (bandValue (b, 1));
            const bool hasGain = type == 2 || type == 3 || type == 5;   // estantes y campana
            return { freqToX (bandValue (b, 2)), hasGain ? dbToY (bandValue (b, 3)) : dbToY (0.0) };
        }

        void refresh()
        {
            // Analizador: FFT con ventana de Hann y caída suave
            std::vector<float> data ((size_t) fftSize * 2, 0.0f);

            if (fx::eqReadSpectrum (eq, data.data(), fftSize) == fftSize)
            {
                for (int i = 0; i < fftSize; ++i)
                    data[(size_t) i] *= 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (fftSize - 1));

                fft.performFrequencyOnlyForwardTransform (data.data());

                for (int i = 0; i < fftSize / 2; ++i)
                {
                    const float db = 20.0f * std::log10 (std::max (1.0e-7f, data[(size_t) i] / (float) fftSize * 4.0f));
                    spectrum[(size_t) i] = db > spectrum[(size_t) i] ? db : spectrum[(size_t) i] - 2.5f;
                }
            }

            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat();
            g.setColour (Colours::background);
            g.fillRoundedRectangle (r, 3.0f);
            static const auto eqSkin = skinFor ("EQ Eight");
            drawRidges (g, r, eqSkin);
            g.setColour (juce::Colours::white.withAlpha (0.43f));
            g.fillRect (r);

            // Rejilla: 100 Hz, 1 kHz, 10 kHz y ±6, ±12 dB
            g.setColour (Colours::line);

            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
                g.drawVerticalLine ((int) freqToX (f), 0.0f, r.getBottom());

            for (double db : { -12.0, -6.0, 6.0, 12.0 })
                g.drawHorizontalLine ((int) dbToY (db), 0.0f, r.getRight());

            g.setColour (Colours::outline);
            g.drawHorizontalLine ((int) dbToY (0.0), 0.0f, r.getRight());

            g.setColour (Colours::textFaint);
            g.setFont (juce::Font (Fonts::mono (8.5f)));

            for (auto [f, t] : { std::pair<double, const char*> { 100.0, "100" }, { 1000.0, "1k" }, { 10000.0, "10k" } })
                g.drawText (t, (int) freqToX (f) + 2, (int) r.getBottom() - 11, 30, 10, juce::Justification::left);

            // Analizador
            const double sr = fx::eqSampleRate (eq);
            juce::Path spec;
            bool started = false;

            for (int x = 0; x < getWidth(); x += 2)
            {
                const double f = xToFreq ((float) x);
                const int bin = juce::jlimit (1, fftSize / 2 - 1, (int) (f / sr * fftSize));
                const float db = spectrum[(size_t) bin];
                const float y = juce::jmap (juce::jlimit (-90.0f, 0.0f, db), -90.0f, 0.0f, r.getBottom(), r.getY() + 4.0f);

                if (! started)  { spec.startNewSubPath ((float) x, r.getBottom()); started = true; }
                spec.lineTo ((float) x, y);
            }

            spec.lineTo (r.getRight(), r.getBottom());
            spec.closeSubPath();
            g.setColour (graphite.withAlpha (0.24f));
            g.fillPath (spec);
            g.setColour (pearl);
            g.strokePath (spec, juce::PathStrokeType (1.2f));

            // Banda elegida (sombreada) y curva total
            auto curve = [&] (int band)
            {
                juce::Path p;

                for (int x = 0; x <= getWidth(); x += 2)
                {
                    const float y = dbToY (fx::eqResponseDb (eq, xToFreq ((float) x), band));

                    if (x == 0)  p.startNewSubPath ((float) x, y);
                    else         p.lineTo ((float) x, y);
                }

                return p;
            };

            if (juce::isPositiveAndBelow (selectedBand, 8) && bandValue (selectedBand, 0) >= 0.5f)
            {
                auto p = curve (selectedBand);
                auto fill = p;
                fill.lineTo (r.getRight(), dbToY (0.0));
                fill.lineTo (0.0f, dbToY (0.0));
                fill.closeSubPath();
                g.setColour (pearl.withAlpha (0.50f));
                g.fillPath (fill);
            }

            g.setColour (Colours::accent);
            g.strokePath (curve (-1), juce::PathStrokeType (2.1f));

            // Bandas
            for (int b = 0; b < 8; ++b)
            {
                auto pt = bandPoint (b);
                const bool on = bandValue (b, 0) >= 0.5f, sel = b == selectedBand;
                auto dot = juce::Rectangle<float> (13.0f, 13.0f).withCentre (pt);
                if (sel && on)
                {
                    g.setColour (pearl.withAlpha (0.58f));
                    g.fillEllipse (pt.x - 10.0f, pt.y - 10.0f, 20.0f, 20.0f);
                }
                g.setColour (on ? (sel ? pearl : Colours::panelHi) : Colours::background);
                g.fillEllipse (dot);
                g.setColour (on ? (sel ? Colours::accent : Colours::textDim) : Colours::outline);
                g.drawEllipse (dot, 1.0f);
                g.setColour (sel && on ? graphite : (on ? Colours::text : Colours::textFaint));
                g.setFont (juce::Font (Fonts::mono (8.5f)));
                g.drawText (juce::String (b + 1), dot, juce::Justification::centred);
            }
        }

        int bandAt (juce::Point<float> p) const
        {
            for (int b = 7; b >= 0; --b)
                if (bandPoint (b).getDistanceFrom (p) < 9.0f)
                    return b;

            return -1;
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragBand = bandAt (e.position);

            if (dragBand < 0)
                return;

            selectBand (dragBand);
            eq.edit.getUndoManager().beginNewTransaction (txt ("Mover banda del EQ"));
            audio.beginParameterGesture (eq.getParam (dragBand * 5 + 2));
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragBand < 0)
                return;

            if (bandValue (dragBand, 0) < 0.5f)
                eq.getParam (dragBand * 5).setParameter (1.0f, juce::sendNotificationSync);   // arrastrar la enciende

            eq.getParam (dragBand * 5 + 2).setParameter ((float) juce::jlimit (20.0, 20000.0, xToFreq (e.position.x)), juce::sendNotificationSync);
            eq.getParam (dragBand * 5 + 3).setParameter ((float) juce::jlimit (-15.0, 15.0, yToDb (e.position.y)), juce::sendNotificationSync);
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragBand >= 0)
                audio.endParameterGesture (eq.getParam (dragBand * 5 + 2));

            dragBand = -1;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            // Doble clic en una banda: encenderla o apagarla
            const int b = bandAt (e.position);

            if (b >= 0)
            {
                eq.edit.getUndoManager().beginNewTransaction (txt ("Banda del EQ"));
                eq.getParam (b * 5).setParameter (bandValue (b, 0) >= 0.5f ? 0.0f : 1.0f, juce::sendNotificationSync);
                repaint();
            }
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            // Rueda sobre una banda: su Q
            const int b = bandAt (e.position) >= 0 ? bandAt (e.position) : selectedBand;
            auto& q = eq.getParam (b * 5 + 4);
            const float v = juce::jlimit (0.1f, 18.0f, q.getCurrentValue() * (w.deltaY > 0 ? 1.12f : 1.0f / 1.12f));
            q.setParameter (v, juce::sendNotificationSync);
            selectBand (b);
            repaint();
        }

        void selectBand (int b)
        {
            if (b != selectedBand)
            {
                selectedBand = b;

                if (onBandSelected)
                    onBandSelected (b);
            }
        }

        AudioEngine& audio;
        fx::Effect& eq;
        juce::dsp::FFT fft;
        std::vector<float> spectrum;
        int dragBand = -1;
    };

    /** Cuánto reduce un compresor (barra roja que baja desde arriba). */
    struct ReductionMeter  : public juce::Component
    {
        explicit ReductionMeter (fx::Effect& e)  : effect (e) {}

        void refresh()
        {
            const float db = effect.getReductionDb();
            shown = db < shown ? db : shown + (db - shown) * 0.3f;
            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (0.0f, 2.0f);
            auto bar = r.removeFromTop (r.getHeight() - 14.0f).withSizeKeepingCentre (8.0f, r.getHeight() - 14.0f);
            g.setColour (Colours::background);
            g.fillRoundedRectangle (bar, 2.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, -shown / 24.0f);
            g.setColour (Colours::record.withAlpha (0.85f));
            g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * frac), 2.0f);
            g.setColour (Colours::textDim);
            g.setFont (juce::Font (Fonts::mono (9.0f)));
            g.drawText (juce::String (shown, 1).replaceCharacter ('.', ','), r, juce::Justification::centred);
        }

        fx::Effect& effect;
        float shown = 0.0f;
    };

    struct TunerDisplay  : public juce::Component
    {
        explicit TunerDisplay (te::Plugin& p)  : plugin (&p) {}

        void refresh()
        {
            if (plugin == nullptr)
                return;

            auto r = fx::readTuner (*plugin);

            if (r.valid)
            {
                reading = r;
                shownCents += (r.cents - shownCents) * 0.5;
                lastValid = juce::Time::getMillisecondCounter();
            }
            else if (juce::Time::getMillisecondCounter() - lastValid > 1500)
            {
                reading.valid = false;
            }

            repaint();
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (4.0f);
            g.setColour (Colours::background);
            g.fillRoundedRectangle (r, 5.0f);

            const bool inTune = reading.valid && std::abs (shownCents) < 3.0;
            auto top = r.removeFromTop (r.getHeight() * 0.55f);
            g.setColour (reading.valid ? (inTune ? Colours::play : Colours::text) : Colours::textDim);
            g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
            g.drawText (reading.valid ? fx::noteName (reading.midiNote) : juce::String ("--"), top, juce::Justification::centred);

            // Escala de -50 a +50 cents
            auto scale = r.reduced (10.0f, 4.0f);
            const float cy = scale.getCentreY();
            g.setColour (Colours::outline);
            g.drawHorizontalLine ((int) cy, scale.getX(), scale.getRight());

            for (int c = -50; c <= 50; c += 10)
            {
                const float x = scale.getX() + scale.getWidth() * (float) (c + 50) / 100.0f;
                g.drawVerticalLine ((int) x, cy - (c == 0 ? 8.0f : 4.0f), cy + (c == 0 ? 8.0f : 4.0f));
            }

            if (reading.valid)
            {
                const float x = scale.getX() + scale.getWidth() * (float) (juce::jlimit (-50.0, 50.0, shownCents) + 50.0) / 100.0f;
                g.setColour (inTune ? Colours::play : Colours::accent);
                g.fillRoundedRectangle (x - 2.0f, cy - 10.0f, 4.0f, 20.0f, 2.0f);
                g.setFont (juce::FontOptions (11.0f));
                g.setColour (Colours::textDim);
                g.drawText (juce::String (shownCents >= 0.0 ? "+" : "") + juce::String (shownCents, 1) + " cents  ·  "
                                + juce::String (reading.frequency, 1) + " Hz",
                            scale.withY (cy + 10.0f).withHeight (14.0f), juce::Justification::centred);
            }
        }

        te::Plugin* plugin;
        fx::TunerReading reading;
        double shownCents = 0.0;
        juce::uint32 lastValid = 0;
    };

    /** Parámetros del instrumento que se muestran como mandos. */
    const std::pair<const char*, const char*> instrumentParams[] = {
        { "filterFreq",      "Corte" },
        { "filterResonance", "Resonancia" },
        { "ampAttack",       "Ataque" },
        { "ampDecay",        "Caída" },
        { "ampSustain",      "Sostén" },
        { "ampRelease",      "Liberación" },
        { "reverbMix",       "Reverb" },
        { "masterLevel",     "Volumen" }
    };
}

//==============================================================================
/** Caja de un dispositivo: barra de título y sus controles. */
struct DeviceRack::Box  : public juce::Component
{
    Box (DeviceRack& o, te::Plugin& p, bool isEffect)  : owner (o), plugin (&p), effect (isEffect)
    {
        external = dynamic_cast<te::ExternalPlugin*> (&p);
        title.setText (effect ? p.getName() : txt ("Instrumento · ") + p.getName(), juce::dontSendNotification);
        title.setFont (juce::Font (Fonts::ui (12.0f, true)));
        title.setColour (juce::Label::textColourId, Colours::text);
        title.setMinimumHorizontalScale (0.6f);
        title.setInterceptsMouseClicks (false, false);
        addAndMakeVisible (title);
        landscape = skinFor (p.getName());
        if (external == nullptr)
        {
            detail.setWantsKeyboardFocus (false);
            detail.setClickingTogglesState (true);
            detail.setTooltip (txt ("Ampliar este dispositivo y mostrar todos sus parámetros disponibles"));
            detail.onClick = [this]
            {
                owner.layoutBoxes();
                resized();
                owner.viewport.setViewPosition (getX(), 0);
                repaint();
            };
            addAndMakeVisible (detail);
        }

        if (external != nullptr)
        {
            open.setTooltip (txt ("Abrir la ventana del plugin"));
            open.onClick = [this] { plugin->showWindowExplicitly(); };
            open.setWantsKeyboardFocus (false);
            addAndMakeVisible (open);

            const bool missing = external->isMissing() || external->getAudioPluginInstance() == nullptr;
            open.setEnabled (! missing);
            auto err = external->getLoadError();
            info.setText (missing ? txt ("No encontrado en este ordenador.") + (err.isNotEmpty() ? "\n" + err : juce::String())
                                    + txt ("\nSus ajustes se conservan: si vuelves a instalarlo, sonará igual.")
                                  : juce::String (p.getAutomatableParameters().size()) + txt (" parámetros. Ábrelo y mueve un mando: ")
                                    + txt ("quedará como «último tocado» para automatizarlo.")
                                    + (external->getLatencySeconds() > 0.0
                                         ? juce::String::formatted ("\nLatencia %.1f ms (compensada)", external->getLatencySeconds() * 1000.0)
                                         : juce::String()),
                          juce::dontSendNotification);
            info.setFont (juce::FontOptions (12.0f));
            info.setColour (juce::Label::textColourId, missing ? juce::Colour (0xffe06c5a) : Colours::textDim);
            info.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (info);
        }

        if (! effect)
        {
            change.setTooltip (txt ("Cambiar el instrumento (el de Valley S. o un plugin)"));
            change.setWantsKeyboardFocus (false);
            change.onClick = [this] { owner.showInstrumentMenu (change); };
            addAndMakeVisible (change);
        }

        if (effect)
        {
            power.setClickingTogglesState (true);
            power.setToggleState (p.isEnabled(), juce::dontSendNotification);
            power.setTooltip (txt ("Encender o apagar el efecto"));
            power.onClick = [this]
            {
                plugin->getUndoManager()->beginNewTransaction (txt ("Encender o apagar efecto"));
                plugin->setEnabled (power.getToggleState());
                repaint();
            };

            left.setTooltip (txt ("Mover a la izquierda"));
            right.setTooltip (txt ("Mover a la derecha"));
            remove.setTooltip (txt ("Quitar el efecto"));
            left.onClick   = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.moveEffect (*p, -1); }); };
            right.onClick  = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.moveEffect (*p, 1); }); };
            remove.onClick = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.removeEffect (*p); }); };

            for (auto* b : { static_cast<Icons::IconButton*> (&power), &left, &right, &remove })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }

            if (auto* e = dynamic_cast<fx::Effect*> (&p))
            {
                if (fx::isTuner (p))
                {
                    tuner = std::make_unique<TunerDisplay> (p);
                    addAndMakeVisible (*tuner);
                }

                for (int i = 0; i < e->getNumParams(); ++i)
                    addAndMakeVisible (controls.add (new ParamControl (owner.audio, &e->getParam (i), e->getSpecs()[(size_t) i].name,
                                                                       &e->getSpecs()[(size_t) i])));

                if (fx::isEqEight (p))
                {
                    eqDisplay = std::make_unique<EqDisplay> (owner.audio, *e);
                    eqDisplay->onBandSelected = [this] (int) { resized(); owner.layoutBoxes(); };
                    addAndMakeVisible (*eqDisplay);
                }

                if (e->hasReductionMeter())
                {
                    reduction = std::make_unique<ReductionMeter> (*e);
                    addAndMakeVisible (*reduction);
                }

                if (e->wantsSidechain())
                {
                    sidechainBox = std::make_unique<juce::ComboBox>();
                    sidechainBox->setTooltip (txt ("Sidechain: otra pista controla cuánto comprime (p. ej. el bombo baja el bajo)"));
                    sidechainBox->onChange = [this]
                    {
                        const int id = sidechainBox->getSelectedId();
                        auto tracks = owner.audio.getTracks();
                        te::Plugin::Ptr keep (plugin);
                        auto& a = owner.audio;
                        te::EditItemID src = (id >= 2 && id - 2 < tracks.size()) ? tracks[id - 2]->itemID : te::EditItemID();
                        juce::MessageManager::callAsync ([&a, keep, src] { a.setEffectSidechain (*keep, src); });
                    };
                    fillSidechainBox();
                    addAndMakeVisible (*sidechainBox);
                }
            }
        }
        else
        {
            auto params = p.getAutomatableParameters();

            for (auto& [id, name] : instrumentParams)
                for (auto* param : params)
                    if (param->paramID == id)
                        addAndMakeVisible (controls.add (new ParamControl (owner.audio, param, txt (name), nullptr)));
        }
        if (external == nullptr)
        {
            title.setColour (juce::Label::textColourId, landscape.ink);
            for (auto* control : controls)
            {
                control->slider.ink = graphite;
                control->value.setColour (juce::Label::textColourId, graphite);
                control->toggle.setColour (juce::TextButton::buttonOnColourId, graphite);
                control->toggle.setColour (juce::TextButton::textColourOnId, pearl);
            }
        }
    }

    // Plegado (como en Ableton): doble clic en la cabecera deja la caja en una franja estrecha
    bool isFolded() const   { return (bool) plugin->state.getProperty ("valleyFolded", false); }

    void setFolded (bool f)
    {
        plugin->state.setProperty ("valleyFolded", f, nullptr);
        resized();
        repaint();
        owner.layoutBoxes();
    }

    /** EQ Eight: solo se ven los mandos de la banda elegida (y la salida). */
    bool isControlShown (int i) const
    {
        if (eqDisplay == nullptr)
            return detail.getToggleState() || ! owner.compactButton.getToggleState() || i < 3;

        return i == 40 || i / 5 == eqDisplay->selectedBand;
    }

    void fillSidechainBox()
    {
        if (sidechainBox == nullptr)
            return;

        sidechainBox->clear (juce::dontSendNotification);
        sidechainBox->addItem (txt ("Sidechain: no"), 1);
        auto tracks = owner.audio.getTracks();
        const auto current = plugin->getSidechainSourceID();
        int selected = 1;

        for (int i = 0; i < tracks.size(); ++i)
        {
            if (tracks[i] == plugin->getOwnerTrack())
                continue;

            sidechainBox->addItem (txt ("SC: ") + tracks[i]->getName(), i + 2);

            if (tracks[i]->itemID == current)
                selected = i + 2;
        }

        sidechainBox->setSelectedId (selected, juce::dontSendNotification);
    }

    int getPreferredWidth() const
    {
        if (isFolded())
            return 30;

        if (external != nullptr)
            return 300;

        int w = 16 + (tuner != nullptr ? 220 : 0) + (eqDisplay != nullptr ? 340 : 0)
                   + (reduction != nullptr ? 40 : 0) + (sidechainBox != nullptr ? 0 : 0);

        for (int i = 0; i < controls.size(); ++i)
            if (isControlShown (i))
                w += controls[i]->getPreferredWidth();

        if (detail.getToggleState())
            return juce::jmax (660, w + (eqDisplay != nullptr ? 195 : 0));
        return juce::jmax (sidechainBox != nullptr ? 422 : (effect ? 282 : 252), w);
    }

    void paint (juce::Graphics& g) override
    {
        // Caja como en la maqueta: cuerpo S2, cabecera S3 de 30 px, borde fino y radio 4
        auto r = getLocalBounds().toFloat();
        g.setColour (Colours::panelLight);
        g.fillRoundedRectangle (r, 4.0f);

        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path shape;
            shape.addRoundedRectangle (r, 4.0f);
            g.reduceClipRegion (shape);
            g.setColour (external != nullptr ? Colours::panelHi : Colours::panelLight.interpolatedWith (Colours::panelHi, 0.60f));
            g.fillRect (r.withHeight (30.0f));
            g.setColour (Colours::line);
            g.fillRect (r.getX(), 30.0f, r.getWidth(), 1.0f);
        }

        if (external == nullptr && ! isFolded() && eqDisplay == nullptr && getHeight() > 162)
            drawRidges (g, r.reduced (1.0f).withTrimmedTop (30.0f).withHeight ((float) getHeight() - 150.0f), landscape);

        const bool on = ! effect || plugin->isEnabled();
        g.setColour (on ? Colours::outline : Colours::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

        if (external == nullptr)
        {
            g.setColour (landscape.ink);
            g.fillRect (1.0f, 9.0f, 2.0f, 12.0f);
        }

        if (! on)
        {
            g.setColour (Colours::background.withAlpha (0.45f));
            g.fillRoundedRectangle (r.withTrimmedTop (31.0f), 4.0f);
        }

        // Plegada: el nombre en vertical
        if (isFolded())
        {
            juce::Graphics::ScopedSaveState ss (g);
            const float cx = r.getCentreX(), top = 38.0f;
            g.addTransform (juce::AffineTransform::rotation (juce::MathConstants<float>::halfPi, cx, top));
            g.setColour (on ? Colours::text : Colours::textDim);
            g.setFont (juce::Font (Fonts::ui (11.5f, true)));
            g.drawText (title.getText(), juce::Rectangle<float> (cx, top - 8.0f, r.getHeight() - 46.0f, 16.0f),
                        juce::Justification::centredLeft, true);
        }
    }

    void resized() override
    {
        const bool folded = isFolded();

        for (juce::Component* c : { (juce::Component*) &title, (juce::Component*) &left, (juce::Component*) &right,
                                    (juce::Component*) &remove, (juce::Component*) &info })
            c->setVisible (! folded && (c != &left && c != &right && c != &remove ? true : effect)
                            && (c != &info || external != nullptr));

        detail.setVisible (! folded && external == nullptr);
        open.setVisible (! folded && external != nullptr);
        change.setVisible (! folded && ! effect);

        for (int i = 0; i < controls.size(); ++i)
            controls[i]->setVisible (! folded && isControlShown (i));

        for (juce::Component* c : { (juce::Component*) eqDisplay.get(), (juce::Component*) reduction.get(), (juce::Component*) sidechainBox.get() })
            if (c != nullptr)
                c->setVisible (! folded);

        if (tuner != nullptr)
            tuner->setVisible (! folded);

        if (folded)
        {
            if (effect)
                power.setBounds (6, 6, 18, 18);

            return;
        }

        auto r = getLocalBounds().reduced (8, 0);
        auto bar = r.removeFromTop (30).reduced (0, 6);

        if (effect)
        {
            power.setBounds (bar.removeFromLeft (18));
            bar.removeFromLeft (6);
            remove.setBounds (bar.removeFromRight (18));
            bar.removeFromRight (2);
            right.setBounds (bar.removeFromRight (18));
            bar.removeFromRight (2);
            left.setBounds (bar.removeFromRight (18));
            bar.removeFromRight (4);

            if (sidechainBox != nullptr)
            {
                sidechainBox->setBounds (bar.removeFromRight (140));
                bar.removeFromRight (6);
            }
        }
        else
        {
            bar.removeFromLeft (4);
            change.setBounds (bar.removeFromRight (62));
            bar.removeFromRight (4);
        }

        if (external != nullptr)
        {
            open.setBounds (bar.removeFromRight (48));
            bar.removeFromRight (4);
        }

        if (external == nullptr)
        {
            detail.setBounds (bar.removeFromRight (62));
            bar.removeFromRight (4);
        }
        title.setBounds (bar);
        r.removeFromTop (8);
        auto row = r.withHeight (juce::jmin (r.getHeight(), 96));
        if (external == nullptr)
        {
            r.removeFromBottom (6);
            const auto h = juce::jmin (r.getHeight(), 106);
            row = eqDisplay != nullptr ? r.withSizeKeepingCentre (r.getWidth(), h)
                                       : r.withTrimmedTop (r.getHeight() - h);
        }

        if (tuner != nullptr)
            tuner->setBounds (row.removeFromLeft (220));

        if (eqDisplay != nullptr)
        {
            const int graphWidth = detail.getToggleState() ? 525 : 330;
            const bool stacked = detail.getToggleState() && r.getHeight() >= 168;
            if (stacked)
            {
                eqDisplay->setBounds (r.removeFromTop (r.getHeight() - 108));
                row = r.withTrimmedTop (4).withSizeKeepingCentre (getPreferredWidth() - 535 - 16, 104);
            }
            else
            {
                eqDisplay->setBounds (r.removeFromLeft (graphWidth).reduced (0, 2));
                row.removeFromLeft (graphWidth);
            }
            if (! stacked)
                row.removeFromLeft (10);
        }

        if (external != nullptr)
            info.setBounds (r);

        if (reduction != nullptr)
            reduction->setBounds (row.removeFromRight (36));

        int spare = 0, visible = 0;
        if (detail.getToggleState() && eqDisplay == nullptr)
        {
            spare = row.getWidth();
            for (auto* control : controls)
            {
                spare -= control->getPreferredWidth();
                ++visible;
            }
        }
        const int extra = juce::jmax (0, spare) / juce::jmax (1, visible);
        for (int i = 0; i < controls.size(); ++i)
            if (isControlShown (i))
                controls[i]->setBounds (row.removeFromLeft (controls[i]->getPreferredWidth() + extra));
    }

    void sync()
    {
        for (auto* c : controls)
            c->sync();

        if (effect && power.getToggleState() != plugin->isEnabled())
        {
            power.setToggleState (plugin->isEnabled(), juce::dontSendNotification);
            repaint();
        }

        if (tuner != nullptr)
            tuner->refresh();

        if (eqDisplay != nullptr && eqDisplay->isVisible())
            eqDisplay->refresh();

        if (reduction != nullptr && reduction->isVisible())
            reduction->refresh();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        // En la cabecera (o plegada): plegar / desplegar. En el cuerpo de un plugin: abrir su ventana
        if (e.y < 30 || isFolded())
            return setFolded (! isFolded());

        if (open.isEnabled() && external != nullptr)
            plugin->showWindowExplicitly();
    }

    DeviceRack& owner;
    te::Plugin::Ptr plugin;
    bool effect;
    te::ExternalPlugin* external = nullptr;
    Skin landscape {};
    juce::TextButton detail { "Detalle" };
    juce::Label title, info;
    PearlPower power;
    Icons::IconButton left { "left", {} }, right { "right", {} }, remove { "close", {} };
    juce::TextButton open { "Abrir" }, change { "Cambiar" };
    juce::OwnedArray<ParamControl> controls;
    std::unique_ptr<TunerDisplay> tuner;
    std::unique_ptr<EqDisplay> eqDisplay;
    std::unique_ptr<ReductionMeter> reduction;
    std::unique_ptr<juce::ComboBox> sidechainBox;
};

//==============================================================================
DeviceRack::DeviceRack (AudioEngine& a)  : audio (a)
{
    header.setFont (juce::Font (Fonts::ui (11.0f, true)));
    header.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (header);

    addButton.setTooltip (txt ("Añadir un efecto (va antes del fader)"));
    addButton.setWantsKeyboardFocus (false);
    addButton.onClick = [this] { showAddMenu(); };
    addAndMakeVisible (addButton);

    compactButton.setClickingTogglesState (true);
    compactButton.setWantsKeyboardFocus (false);
    compactButton.setTooltip (txt ("Mostrar solo los tres primeros controles. El ecualizador conserva su banda activa."));
    compactButton.onClick = [this]
    {
        layoutBoxes();
        for (auto* box : boxes)
            box->resized();
    };
    addAndMakeVisible (compactButton);

    backButton.setButtonText (txt ("Ver la pista"));
    backButton.setTooltip (txt ("Volver a los dispositivos de la pista seleccionada"));
    backButton.setWantsKeyboardFocus (false);
    backButton.onClick = [this] { showMaster (false); };
    addChildComponent (backButton);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (false, true);
    addAndMakeVisible (viewport);

    rebuild();
    startTimerHz (15);
}

DeviceRack::~DeviceRack()
{
    stopTimer();
}

void DeviceRack::clear()
{
    boxes.clear();
}

void DeviceRack::showMaster (bool m)
{
    master = m;
    rebuild();
}

te::PluginList* DeviceRack::getTargetList()
{
    if (master)
        return &audio.getMasterPlugins();

    if (auto* t = audio.getSelectedTrack())
        return &t->pluginList;

    return nullptr;
}

void DeviceRack::rebuild()
{
    boxes.clear();
    backButton.setVisible (master);

    auto* list = getTargetList();
    auto* track = audio.getSelectedTrack();

    if (master)
        header.setText (txt ("Máster · efectos de la salida general"), juce::dontSendNotification);
    else if (track != nullptr)
    {
        const auto kind = AudioEngine::getTrackKind (*track);
        header.setText (track->getName() + (kind == AudioEngine::TrackKind::audio ? txt ("  ·  pista de audio")
                                            : kind == AudioEngine::TrackKind::aux ? txt ("  ·  Aux (") + audio.getBusName (AudioEngine::getAuxBus (*track)) + ")"
                                            : kind == AudioEngine::TrackKind::stack ? txt ("  ·  Track Stack")
                                                                                    : juce::String()),
                        juce::dontSendNotification);
    }
    else
        header.setText ({}, juce::dontSendNotification);

    if (list != nullptr)
    {
        if (! master && track != nullptr)
            if (auto* inst = AudioEngine::getInstrumentOf (*track))
                content.addAndMakeVisible (boxes.add (new Box (*this, *inst, false)));

        for (auto* e : AudioEngine::getEffects (*list))
            content.addAndMakeVisible (boxes.add (new Box (*this, *e, true)));
    }

    addButton.setEnabled (list != nullptr);
    resized();
}

namespace
{
    constexpr int externalBase = 1000, scanItem = 999, valleySynthItem = 998;

    /** Plugins agrupados por fabricante (ids externalBase + índice). */
    juce::PopupMenu externalMenu (const juce::Array<juce::PluginDescription>& list)
    {
        juce::PopupMenu m;

        if (list.isEmpty())
        {
            m.addItem (-1, txt ("(ninguno todavía: busca tus plugins)"), false);
            return m;
        }

        juce::PopupMenu sub;
        juce::String maker;

        for (int i = 0; i < list.size(); ++i)
        {
            const auto& d = list.getReference (i);
            auto name = d.manufacturerName.isNotEmpty() ? d.manufacturerName : txt ("Sin fabricante");

            if (name != maker && maker.isNotEmpty())
            {
                m.addSubMenu (maker, sub);
                sub = {};
            }

            maker = name;
            sub.addItem (externalBase + i, d.name);
        }

        m.addSubMenu (maker, sub);
        return m;
    }
}

void DeviceRack::showAddMenu()
{
    showAddMenuAt (addButton);
}

void DeviceRack::showAddMenuAt (juce::Component& target)
{
    juce::PopupMenu m;
    const auto& types = fx::getEffectTypes();

    for (size_t i = 0; i < types.size(); ++i)
    {
        juce::PopupMenu::Item item (types[i].name);
        item.itemID = (int) i + 1;
        m.addItem (item);
    }

    auto externals = audio.getExternalPlugins (false);
    m.addSeparator();
    m.addSubMenu (txt ("Plugins externos (VST3)"), externalMenu (externals));
    m.addItem (scanItem, txt ("Buscar plugins..."));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, externals] (int r)
    {
        if (r <= 0)
            return;

        if (r == scanItem)
        {
            PluginScanWindow::show (audio);
            return;
        }

        if (auto* list = getTargetList())
        {
            if (r >= externalBase && r - externalBase < externals.size())
            {
                if (auto* p = audio.addExternalEffect (*list, externals.getReference (r - externalBase)))
                    p->showWindowExplicitly();
            }
            else if (r <= (int) fx::getEffectTypes().size())
            {
                audio.addEffect (*list, fx::getEffectTypes()[(size_t) r - 1].xmlType);
            }
        }

        rebuild();
        viewport.setViewPositionProportionately (1.0, 0.0);
    });
}

void DeviceRack::showInstrumentMenu (juce::Component& target)
{
    auto* track = audio.getSelectedTrack();

    if (track == nullptr)
        return;

    juce::PopupMenu m;
    auto instruments = audio.getExternalPlugins (true);
    m.addItem (valleySynthItem, txt ("Sinte de Valley S."));
    m.addSeparator();
    m.addSubMenu (txt ("Instrumentos externos (VST3)"), externalMenu (instruments));
    m.addItem (scanItem, txt ("Buscar plugins..."));

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target),
                     [this, instruments, id = track->itemID] (int r)
    {
        if (r <= 0)
            return;

        if (r == scanItem)
        {
            PluginScanWindow::show (audio);
            return;
        }

        te::AudioTrack* t = nullptr;

        for (auto* tr : audio.getTracks())
            if (tr->itemID == id)
                t = tr;

        if (t == nullptr)
            return;

        te::Plugin* p = nullptr;

        if (r == valleySynthItem)
            p = audio.setInstrument (*t, nullptr);
        else if (r >= externalBase && r - externalBase < instruments.size())
            p = audio.setInstrument (*t, &instruments.getReference (r - externalBase));

        rebuild();

        if (p != nullptr && AudioEngine::isExternal (*p))
            p->showWindowExplicitly();
    });
}

void DeviceRack::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    g.setColour (Colours::line);
    g.fillRect (0, 27, getWidth(), 1);
}

void DeviceRack::layoutBoxes()
{
    const int h = viewport.getMaximumVisibleHeight();
    int x = 0;

    for (auto* b : boxes)
    {
        const int w = b->getPreferredWidth();
        b->setBounds (x, 0, w, h);
        x += w + 8;
    }

    content.setSize (juce::jmax (x, viewport.getWidth()), h);
}

void DeviceRack::resized()
{
    auto r = getLocalBounds().reduced (10, 0);
    auto top = r.removeFromTop (28).reduced (0, 3);
    addButton.setBounds (top.removeFromRight (90));
    top.removeFromRight (6);
    compactButton.setBounds (top.removeFromRight (100));
    top.removeFromRight (6);

    if (master)
    {
        top.removeFromRight (6);
        backButton.setBounds (top.removeFromRight (100));
    }

    header.setBounds (top);
    r.removeFromTop (8);
    r.removeFromBottom (8);
    viewport.setBounds (r);
    layoutBoxes();
}

void DeviceRack::timerCallback()
{
    if (! isShowing())
        return;

    // Cambios que no pasan por aquí (deshacer, abrir otro proyecto): se rehace la fila
    if (auto* list = getTargetList())
    {
        auto effects = AudioEngine::getEffects (*list);
        int n = 0;

        for (auto* b : boxes)
            if (b->effect)
                if (n >= effects.size() || effects[n++] != b->plugin.get())
                    n = -1000;

        te::Plugin* inst = nullptr;

        if (! master)
            if (auto* t = audio.getSelectedTrack())
                inst = AudioEngine::getInstrumentOf (*t);

        te::Plugin* shown = nullptr;

        for (auto* b : boxes)
            if (! b->effect)
                shown = b->plugin.get();

        if (n != effects.size() || inst != shown)
        {
            rebuild();
            return;
        }
    }

    for (auto* b : boxes)
        b->sync();
}
}
