#include "Engine/Effects/OriginForge.h"
#include "Engine/Effects/OriginSlices.h"
#include "Engine/Effects/OriginLayout.h"
#include "DeviceRack.h"
#include "AudioDrop.h"
#include "Engine/Effects/Estuario.h"
#include "Engine/Benchmark.h"
#include "Engine/VirtualDevice.h"
#include "Engine/Exporter.h"
#include "Engine/NativeHelpers.h"
#include <iostream>
#include <array>
#include "PluginWindow.h"
#include "Icons.h"
#include "Engine/Effects/Effects.h"
#include "Engine/Granite/Granite.h"
#include "Engine/Kick/Kickopotamus.h"
#include "Engine/Percu/Percuspin.h"
#include "Engine/Grillo/Grillo.h"
#include "Faces/Face.h"
#include "Chameleon/ChameleonView.h"
#include "Origin2/OriginView.h"
#include "Origin2/OriginWindowTest.h"
#include "KickView.h"
#include "PercuView.h"
#include "GrilloView.h"

namespace valley
{
struct OriginValidation;
struct OriginProbe;
namespace
{
    //==============================================================================
    const juce::Colour pearl { 0xfff2f1eb }, graphite { 0xff303d42 };

    /** Botón de la cabecera. En un efecto con cara propia es solo el icono, con su tinta. */
    struct HeaderButton : Icons::IconButton
    {
        HeaderButton (const juce::String& name, juce::Colour on = Colours::accent) : Icons::IconButton (name, {}, on), icon (name) {}
        juce::Colour ink;       // transparente: el botón de siempre
        void paintButton (juce::Graphics& g, bool hover, bool down) override
        {
            if (ink.isTransparent()) return paintNormal (g, hover, down);
            const bool dim = getClickingTogglesState() ? ! getToggleState() : true;
            Icons::draw (g, icon, getLocalBounds().toFloat().reduced (4.0f), ink.withMultipliedAlpha (hover ? 1.0f : dim ? 0.6f : 0.9f));
        }
        virtual void paintNormal (juce::Graphics& g, bool hover, bool down)     { Icons::IconButton::paintButton (g, hover, down); }
        const juce::String icon;
    };

    struct PearlPower final : HeaderButton
    {
        PearlPower() : HeaderButton ("power", graphite) {}
        void paintNormal (juce::Graphics& g, bool hover, bool down) override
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
    void plotSurface (juce::Graphics& g, juce::Rectangle<float> area, const Skin& skin)
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfffafaf8), 0.f, area.getY(),
            pearl.interpolatedWith (skin.sky, 0.62f), 0.f, area.getBottom(), false));
        g.fillRect (area);
    }

    // Isolíneas derivadas de la misma curva que se edita. Sin texturas ni FFT adicionales.
    void relief (juce::Graphics& g, const juce::Path& path, juce::Rectangle<float> area,
                 juce::Colour ink, float depth = 1.f)
    {
        if (area.isEmpty() || path.isEmpty()) return;
        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (area.toNearestInt());
        for (int i = 1; i <= 8; ++i)
        {
            const float u = (float) i / 9;
            const float scale = 1.f - u * depth;
            g.setColour (ink.withAlpha (0.25f * (1.f - u)));
            g.strokePath (path, juce::PathStrokeType (1.f),
                juce::AffineTransform::scale (1.f, scale, area.getX(), area.getBottom()));
        }
    }

    struct MineralDial final : ValleySlider
    {
        juce::Colour ink = graphite;
        bool copperDial = false;
        void paint (juce::Graphics& g) override
        {
            const auto c = getLocalBounds().toFloat().getCentre();
            const float radius = juce::jmin (copperDial ? 58.0f : 35.0f, 0.5f * (float) juce::jmin (getWidth(), getHeight()) - 3.0f);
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
            if (copperDial && radius > 14)
            {
                const auto warm = juce::Colour (0xffb77950);
                arc (end, juce::Colour (0xff90867f), 2.3f);
                arc (angle, warm, 3.8f);
                const float d = radius * 0.77f;
                const auto disc = juce::Rectangle<float> (d*2,d*2).withCentre (c);
                for (int j = 5; j > 0; --j)
                {
                    g.setColour (juce::Colours::black.withAlpha (0.055f));
                    g.fillEllipse (disc.translated (0, 3).expanded ((float) j));
                }
                juce::ColourGradient metal (juce::Colour (0xffaea59b), c.x-d, c.y-d, juce::Colour (0xffd5cbc2), c.x+d, c.y+d, false);
                metal.addColour (0.28, juce::Colour (0xfffffcf7));
                metal.addColour (0.50, juce::Colour (0xffc7bdb3));
                metal.addColour (0.73, juce::Colour (0xfff9f6f1));
                g.setGradientFill (metal);
                g.fillEllipse (disc);
                for (int j = 0; j < 140; ++j)
                {
                    const float t = j * juce::MathConstants<float>::twoPi / 140.f;
                    const float light = std::sin (3*t+0.6f);
                    g.setColour ((light < 0 ? juce::Colours::black : juce::Colours::white).withAlpha (0.11f*std::abs (light)));
                    g.drawLine (juce::Line<float> (c,point (t,d-1)), 1.8f);
                }
                g.setColour (juce::Colour (0xff8c8176));
                g.drawEllipse (disc, 1);
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.drawEllipse (disc.reduced (1.3f), 1);
                g.setColour (ink);
                g.drawLine (juce::Line<float> (point (angle,d*0.40f), point (angle,d*0.89f)), d > 32 ? 3.f : 2.f);
                return;
            }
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
                    m.addItem (1, txt ("Default Value"), param->getDefaultValue().has_value());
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
                box.setBounds (r.withTrimmedBottom (16).withSizeKeepingCentre (r.getWidth()-4, 26));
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
#include "EstuarioView.inc"

    // Panel de edición en coordenadas normalizadas. La curva es una guía estática;
    // los cortes modulados y el nivel proceden del último bloque procesado.
    // Editor del 4OSC. Usa los parámetros de Tracktion para conservar automatización
    // y deshacer. Las formas discretas se guardan en los CachedValue del instrumento.
    struct SynthView final : juce::Component
    {
        using Param = te::AutomatableParameter::Ptr;
        using Rect = juce::Rectangle<float>;
        AudioEngine& audio;
        te::FourOscPlugin& synth;
        int page = 0, selected = 0, handle = -1;
        juce::TextButton tabs[4];
        juce::ComboBox mode;
        Param px, py;
        juce::Point<float> start;
        juce::StringArray links;
        int firstLink = 0;

        SynthView (AudioEngine& a, te::FourOscPlugin& p) : audio (a), synth (p)
        {
            const char* names[] = { "Oscillators", "Filter", "ADSR", "Routes" };
            for (int i=0; i<4; ++i)
            {
                auto& b = tabs[i];
                b.setButtonText (names[i]);
                b.setWantsKeyboardFocus (false);
                b.onClick = [this,i] { finish(); page = i; configure(); };
                addAndMakeVisible (b);
            }
            mode.setWantsKeyboardFocus (false);
            mode.onChange = [this]
            {
                const int value = mode.getSelectedId()-1;
                if (value < 0) return;
                synth.getUndoManager()->beginNewTransaction (txt ("4OSC Waveform"));
                if (page == 0) synth.oscParams[selected]->waveShapeValue = value;
                else if (page == 1) synth.filterTypeValue = value;
                repaint();
            };
            addAndMakeVisible (mode);
            configure();
        }
        ~SynthView() override { finish(); }
        Rect plot() const { return getLocalBounds().toFloat().reduced (5,0).withTrimmedTop (25).withTrimmedBottom (17); }
        static float norm (Param p) { return p->getCurrentNormalisedValue(); }
        static float val (Param p) { return p->getCurrentValue(); }
        static float clamp (float f) { return juce::jlimit (0.f,1.f,f); }
        int shape() const { return synth.oscParams[selected]->waveShapeValue.get(); }
        void configure()
        {
            for (int i=0; i<4; ++i) tabs[i].setToggleState (page == i, juce::dontSendNotification);
            mode.clear (juce::dontSendNotification);
            mode.setVisible (page < 2);
            if (page == 0) mode.addItemList ({ "Off", "Sine", "Square", "Saw", "Triangle", "Noise" },1);
            if (page == 1) mode.addItemList ({ "Off", "Low Pass", "High Pass", "Band Pass", "Notch" },1);
            tick();
        }
        void resized() override
        {
            auto bar = getLocalBounds().removeFromTop (22);
            mode.setBounds (bar.removeFromRight (122));
            int width = juce::jmin (100, bar.getWidth()/4);
            for (auto& b : tabs) b.setBounds (bar.removeFromLeft (width).reduced (1,0));
        }
        void tick()
        {
            if (page < 2)
                mode.setSelectedId (1 + (page == 0 ? shape() : synth.filterTypeValue.get()), juce::dontSendNotification);
            if (page == 3)
            {
                links.clear();
                auto collect = [&] (Param p)
                {
                    for (auto source : synth.getModulationSources (p))
                        links.add (synth.modulationSourceToName (source) + txt ("   →   ") + p->getParameterName()
                                   + "    " + juce::String (100.f*synth.getModulationDepth (source,p),1) + " %");
                };
                for (auto* osc : synth.oscParams)
                    for (auto p : {osc->level,osc->tune,osc->fineTune,osc->pulseWidth,osc->detune,osc->spread,osc->pan}) collect (p);
                for (auto p : {synth.filterFreq,synth.filterResonance,synth.ampAttack,synth.ampDecay,synth.ampSustain,synth.ampRelease}) collect (p);
                if (std::abs (val (synth.filterAmount)) > 0.0001f)
                    links.add (txt ("Filter Envelope → Cutoff    ") + juce::String (100*val (synth.filterAmount),1)+" %");
                firstLink = juce::jlimit (0,juce::jmax (0,links.size()-1),firstLink);
            }
            repaint();
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            if (page != 3) { juce::Component::mouseWheelMove (e,w); return; }
            firstLink = juce::jlimit (0,juce::jmax (0,links.size()-1),firstLink + (w.deltaY < 0 ? 1 : -1));
            repaint();
        }
        juce::Point<float> node (int i) const
        {
            const float a = 0.04f + 0.27f*norm (synth.ampAttack);
            const float d = a + 0.04f + 0.25f*norm (synth.ampDecay);
            const float s = 0.9f - 0.8f*norm (synth.ampSustain);
            if (i == 0) return plot().getRelativePoint (a,0.1f);
            if (i == 1) return plot().getRelativePoint (d,s);
            return plot().getRelativePoint (0.68f+0.29f*norm (synth.ampRelease),0.9f);
        }
        void finish()
        {
            if (py != nullptr) audio.endParameterGesture (*py);
            if (px != nullptr) audio.endParameterGesture (*px);
            px = nullptr; py = nullptr; handle = -1;
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            auto r = plot();
            if (! r.contains (e.position) || page == 3 || ! e.mods.isLeftButtonDown()) return;
            finish();
            if (page == 0)
            {
                selected = juce::jlimit (0,3,(int)(4*(e.position.x-r.getX())/r.getWidth()));
                auto* osc = synth.oscParams[selected];
                px = osc->tune; py = osc->level;
                tick();
            }
            else if (page == 1) { px = synth.filterFreq; py = synth.filterResonance; }
            else
            {
                for (int i=0; i<3; ++i)
                    if (node (i).getDistanceFrom (e.position) <= 13.f) { handle = i; break; }
                if (handle < 0) return;
                px = handle == 0 ? synth.ampAttack : handle == 1 ? synth.ampDecay : synth.ampRelease;
                if (handle == 1) py = synth.ampSustain;
            }
            start = {norm (px),py != nullptr ? norm (py) : 0.f};
            synth.getUndoManager()->beginNewTransaction ("4OSC");
            audio.beginParameterGesture (*px);
            if (py != nullptr) audio.beginParameterGesture (*py);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (px == nullptr) return;
            const float factor = e.mods.isShiftDown() ? 0.15f : 1.f;
            const float width = page == 0 ? 0.25f : page == 1 ? 1.f : handle == 0 ? 0.27f : handle == 1 ? 0.25f : 0.29f;
            float ax = clamp (start.x + factor * e.getDistanceFromDragStartX() / (plot().getWidth()*width));
            if (page == 0) ax = std::round (72*ax)/72;
            px->setNormalisedParameter (ax,juce::sendNotificationSync);
            if (py != nullptr)
                py->setNormalisedParameter (clamp (start.y - factor * e.getDistanceFromDragStartY() /
                    (plot().getHeight()*(page == 2 ? 0.8f : 1.f))),juce::sendNotificationSync);
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override { finish(); }

        void paint (juce::Graphics& g) override
        {
            const auto r = plot();
            if (r.isEmpty()) return;
            g.setColour (Colours::panel);
            g.fillRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
            g.setFont (juce::Font (Fonts::ui (11,true)));
            auto path = [&] (const juce::Path& p, juce::Colour colour)
            {
                g.setColour (colour);
                g.strokePath (p,juce::PathStrokeType (1.8f));
            };
            auto dot = [&] (juce::Point<float> pt)
            {
                g.setColour (Colours::accent);
                g.fillEllipse (pt.x-4,pt.y-4,8,8);
            };
            juce::String status;
            if (page == 0)
            {
                for (int i=0; i<4; ++i)
                {
                    auto* o = synth.oscParams[i];
                    int wave = o->waveShapeValue.get();
                    auto cell = r.withWidth (r.getWidth()/4).translated (i*r.getWidth()/4,0).reduced (2,1);
                    g.setColour (i == selected ? Colours::accent : Colours::outline);
                    g.drawRoundedRectangle (cell,4,1);
                    auto area = cell.reduced (5,0);
                    g.setColour (wave == 0 ? Colours::textFaint : Colours::text);
                    g.drawText ("OSC "+juce::String (i+1)+"   "+(wave == 0 ? juce::String ("Off") : juce::String (val (o->level),1)+" dB"),area.removeFromTop (16),juce::Justification::centred);
                    juce::Path p;
                    juce::Random rng (i+91);
                    const float amp = wave == 0 ? 0 : 0.43f*std::pow (10.f,val (o->level)/40.f);
                    for (int j=0; j<=180; ++j)
                    {
                        const float t = j/180.f;
                        const float phase = std::fmod (t*2*std::exp2 (val (o->tune)/12.f),1.f);
                        const float z = wave == 1 ? std::sin (phase*6.283185f) : wave == 2 ? (phase < val (o->pulseWidth) ? 1.f : -1.f)
                            : wave == 3 ? 2*phase-1 : wave == 4 ? 1-4*std::abs (phase-0.5f) : 2*rng.nextFloat()-1;
                        auto pt = area.getRelativePoint (t,0.5f-amp*z);
                        if (! j) p.startNewSubPath (pt); else p.lineTo (pt);
                    }
                    path (p, i == selected ? Colours::accent : Colours::textDim);
                }
                status = "OSC "+juce::String (selected+1)+txt ("    ↔ Tuning  ")+synth.oscParams[selected]->tune->getCurrentValueAsStringWithLabel()+txt ("     ↕ Level     ·     Select a voice and choose its waveform");
            }
            if (page == 1)
            {
                const int type = synth.filterTypeValue.get();
                const float f = norm (synth.filterFreq), q = norm (synth.filterResonance);
                juce::Path p;
                for (int i=0; i<=320; ++i)
                {
                    const float t = i/320.f, u = std::exp2 ((t-f)*135.076232f/12.f);
                    const float k = (1-0.99f*q)/0.707107f, a = 1-u*u;
                    float num = type == 1 ? 1 : type == 2 ? u*u : type == 3 ? k*u : std::abs (a);
                    const float m = type == 0 ? 1 : num / std::sqrt (a*a+k*k*u*u);
                    auto pt = r.getRelativePoint (t,1-clamp ((juce::Decibels::gainToDecibels (m,-48.f)+48)/84));
                    if (! i) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                path (p, Colours::accent);
                dot (r.getRelativePoint (f,1-q));
                status = txt ("Filter · Guide     ↔ Cutoff  ")+synth.filterFreq->getCurrentValueAsStringWithLabel()+txt ("     ↕ Resonance  ")+synth.filterResonance->getCurrentValueAsStringWithLabel();
            }
            if (page == 2)
            {
                juce::Path p;
                p.startNewSubPath (r.getRelativePoint (0.0f, 0.9f));
                p.lineTo (node (0)); p.lineTo (node (1)); p.lineTo (r.getRelativePoint (0.64f, 0.0f).x,node (1).y); p.lineTo (node (2));
                path (p, Colours::accent);
                for (int i=0; i<3; ++i) dot (node (i));
                status = txt ("Attack    ·    Decay and Sustain    ·    Release     /     Drag the three handles");
            }
            if (page == 3)
            {
                g.setColour (Colours::text);
                if (links.isEmpty()) g.drawText (txt ("No active voice, amp or filter routes"),r,juce::Justification::centred);
                auto rows = r.reduced (10,2);
                for (int i=firstLink; i<links.size() && rows.getHeight()>=16; ++i)
                    g.drawText (links[i],rows.removeFromTop (16),juce::Justification::centredLeft);
                status = txt ("Modulation    ·    Source → Destination    ·    Depth    /    Scroll with the mouse wheel");
            }
            auto footer = getLocalBounds().removeFromBottom (16);
            g.setColour (Colours::chrome);
            g.fillRect (footer);
            g.setColour (Colours::textDim);
            g.drawFittedText (status,footer.reduced (4,0),juce::Justification::centred,1);
        }
    };

    struct LivePlot final : juce::Component
    {
        AudioEngine& audio;
        juce::OwnedArray<ParamControl>& knobs;
        fx::Effect* fxp;
        juce::String id;
        Skin skin;
        int x = 0, y = 1;
        bool dragging = false, fresh = false, animated = true;
        float motion = 0, second = 0, input = 0, lPeak = 0, rPeak = 0, reduction = 0;
        std::array<float, 96> history {}, dryHistory {};
        int cursor = 0;
        unsigned frame = 0;
        std::vector<float> previous;
        bool wasFresh = false;
        float bpm = 120;
        float rate = 48000, gl = 0, gr = 0, peak = 0;
        juce::uint32 last = 0;
        juce::Point<float> origin;
        juce::String caption;

        LivePlot (AudioEngine& a, juce::OwnedArray<ParamControl>& k, te::Plugin& p, Skin s)
            : audio (a), knobs (k), fxp (dynamic_cast<fx::Effect*> (&p)), id (p.getName()), skin (s)
        {
            setMouseCursor (juce::MouseCursor::CrosshairCursor);
            axes();
            if (id == "Delay") bpm = (float) audio.getBpm();
            previous.assign ((size_t) k.size(), -1.f);
        }
        ~LivePlot() override { finish(); }
        auto& param (int i) const { return *knobs[i]->param; }
        float v (int i) const { return param (i).getCurrentValue(); }
        float n (int i) const { return param (i).getCurrentNormalisedValue(); }
        bool filter() const { return id == "Auto Filter"; }
        bool comp() const { return id == "Compressor" || id == "Glue Compressor"; }
        int synthPage = 0;
        void axes()
        {
            auto pair = [&] (int a, int b, const char* text)
            {
                x = a; y = b; caption = txt (text);
            };
            if (id == "ORIGIN" || id == "Granite Keys")
            {
                constexpr int axisX[] = {1,10,16,22,24,30,37,42,49};
                constexpr int axisY[] = {2,7,13,19,25,33,38,43,50};
                pair (axisX[synthPage], axisY[synthPage], "Output · XY");
            }
            else if (filter())       pair (1, 2, "Response · Hz / dB");
            else if (comp()) pair (0, 1, "Compression · Input / Output (dB)");
            else if (id == "Delay") pair (v (0) > 0.5f ? 1 : 3, 5, "L / R Echoes · Guide");
            else if (id == "Auto Pan") pair (v (2) > 0.5f ? 3 : 1, 0, "Pan · Cycle");
            else if (id == "Phaser-Flanger") pair (juce::roundToInt (v (0)) == 2 ? 1 : 4, 2, "Notches · Hz");
            else if (id == "Chorus-Ensemble") pair (1, 2, "Voices · Relative Delay");
            else if (id == "Saturator") pair (0, 3, "Saturation Curve");
            else if (id == "Overdrive") pair (0, 1, "Distortion Stage");
            else if (id == "Redux") pair (1, 0, "Resolution · Guide");
            else if (id == "Transient") pair (0, 1, "Attack & Body · Guide");
            else if (id == "Gate") pair (0, 1, "Open / Close · dB");
            else if (id == "Utility") pair (1, 2, "Stereo Field");
            else if (id == "Limiter") pair (0, 1, "Ceiling · Input / Output (dB)");
            else if (! fxp && knobs.size() >= 6) pair (2, 4, "ADSR Envelope · Guide");
            else pair (0, 1, "XY Control");
        }

        void tick()
        {
            bool dirty = dragging;
            for (int i = 0; i < knobs.size(); ++i)
            {
                auto& prev = previous[(size_t) i];
                auto now = n (i);
                if (now != prev) { prev = now; dirty = true; }
            }
            if (! dragging) axes();
            if (id == "Delay")
            {
                const auto tempo = (float) audio.getBpm();
                dirty = dirty || tempo != bpm;
                bpm = tempo;
            }
            if (fxp)
            {
                const auto& d = fxp->displayState();
                auto now = juce::Time::getMillisecondCounter();
                auto stamp = d.frame.load (std::memory_order_acquire);
                if (stamp != frame)
                {
                    dirty = dirty || peak != d.peak.load() || gl != d.gLeft.load() || gr != d.gRight.load() || rate != d.sampleRate.load();
                    if (animated)
                    {
                        motion = d.motion.load(); second = d.secondary.load();
                        input = d.input.load(); lPeak = d.left.load(); rPeak = d.right.load();
                        reduction = fxp->getReductionDb();
                        history[(size_t) cursor] = d.peak.load();
                        dryHistory[(size_t) cursor] = input;
                        cursor = (cursor+1) % (int) history.size();
                        dirty = true;
                    }
                    frame = stamp; last = now;
                    rate = juce::jmax (8000.0f, d.sampleRate.load());
                    gl = d.gLeft.load(); gr = d.gRight.load();
                    peak = d.peak.load();
                }
                fresh = frame != 0 && now - last < 240 && ! fxp->isSleeping() && fxp->isEnabled();
            }
            if (! fresh || ! animated) { motion = second = reduction = 0; }
            if (dirty || wasFresh != fresh) repaint();
            wasFresh = fresh;
        }
        juce::Rectangle<float> plot() const
        {
            return getLocalBounds().toFloat().reduced (12, 0).withTrimmedTop (24).withTrimmedBottom (18);
        }
        static float hz (float t) { return 20.0f * std::pow (1000.0f, t); }
        static float logX (float f) { return std::log (juce::jmax (20.0f, f) / 20) / std::log (1000.0f); }
        static float unit (float u) { return juce::jlimit (0.0f, 1.0f, u); }
        float posX() const
        {
            if (filter() || (id == "Phaser-Flanger" && x == 4)) return logX (v (x));
            if (comp()) return (v (x) + 60) / 60;
            return n (x);
        }
        void finish()
        {
            if (! dragging) return;
            dragging = false;
            audio.endParameterGesture (param (y));
            audio.endParameterGesture (param (x));
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isLeftButtonDown() || ! plot().expanded (6).contains (e.position)) return;
            origin = { posX(), n (y) };
            param (x).getEdit().getUndoManager().beginNewTransaction (id + " XY");
            audio.beginParameterGesture (param (x));
            audio.beginParameterGesture (param (y));
            dragging = true;
            mouseDrag (e);
        }
        void mouseUp (const juce::MouseEvent&) override { finish(); }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging) return;
            const auto r = plot();
            float a = (e.position.x - r.getX()) / r.getWidth();
            float b = (r.getBottom() - e.position.y) / r.getHeight();
            if (e.mods.isShiftDown())
            {
                a = origin.x + e.getDistanceFromDragStartX() / (6 * r.getWidth());
                b = origin.y - e.getDistanceFromDragStartY() / (6 * r.getHeight());
            }
            auto assign = [&] (int i, float t)
            {
                auto& p = param (i);
                auto value = p.valueRange.convertFrom0to1 (unit (t));
                if (fxp && fxp->getSpecs()[(size_t) i].unit == fx::Unit::choice)
                    value = std::round (value);
                p.setParameter (value, juce::sendNotificationSync);
                knobs[i]->sync (true);
            };
            if (filter() || comp() || (id == "Phaser-Flanger" && x == 4))
            {
                const float f = ! comp() ? hz (unit (a)) : -60 + 60 * unit (a);
                assign (x, param (x).valueRange.convertTo0to1 (f));
            }
            else assign (x, a);
            assign (y, b);
            repaint();
        }

        // Función de transferencia del SVF con prewarping y mezcla en fase.
        float response (float f, float g) const
        {
            const float u = std::tan (juce::MathConstants<float>::pi * std::min (f / rate, 0.499f)) / g;
            const float k = 2.0f - 0.0196f * v (2), re = 1 - u*u, im = k*u;
            const int type = juce::roundToInt (v (0));
            const float nr = type == 0 ? 1 : type == 1 ? -u*u : type == 2 ? 0 : re;
            const float ni = type == 2 ? im : 0;
            const float wet = v (12) * 0.01f;
            const float a = re + wet * (nr - re), b = im + wet * (ni - im);
            return 10 * std::log10 (std::max (1.0e-9f, (a*a + b*b) / (re*re + im*im)));
        }
        float transfer (float t) const
        {
            if (id == "Phaser-Flanger")
            {
                const int mode = juce::roundToInt (v (0));
                const double lfo = std::sin (6.283185307 * motion);
                const double omega = 6.283185307 * std::min (0.49f, hz (t)/rate);
                double phase;
                if (mode == 0)
                {
                    constexpr int stages[] = {2,4,6,8,12};
                    const double fc = juce::jlimit (20., rate * 0.45, v (4) * std::exp2 (n (2)*2.5*lfo));
                    phase = 2 * stages[juce::jlimit (0,4,juce::roundToInt (v (5)))] *
                        std::atan (std::tan (omega/2) / std::tan (3.141592654 * fc / rate));
                }
                else
                {
                    const double ms = mode == 1 ? juce::jlimit (0.2,10.,1000./std::max (1.f,v (4))) * (1 + n (2)*0.9*lfo)
                                                : 20 + 10*n (2)*lfo;
                    phase = omega * ms * rate / 1000;
                }
                const double wet = n (7);
                return (float) (0.08 + 0.78 * std::sqrt (std::max (0., 1 - 2*wet*(1-wet)*(1-std::cos (phase)))));
            }
            if (comp())
            {
                const bool glue = id == "Glue Compressor";
                const float ratio = glue ? (v (1) < 0.5f ? 2 : v (1) < 1.5f ? 4 : 10) : v (1);
                const float knee = glue ? 4 : v (4), over = t * 60 - 60 - v (0);
                const float z = over + 0.5f * knee;
                const float depth = knee > 0 && std::abs (over) <= knee / 2 ? z*z / (2*knee) : std::max (0.0f, over);
                return t - std::min (glue ? -v (5) : 90.0f, depth * (1 - 1 / ratio)) / 60;
            }
            if (id == "Limiter") return std::min (t + v (0)/60, 1 + v (1)/60);
            if (id == "Gate") return (t*80 - 80 >= v (0)) != (v (6) > 0.5f) ? 0.86f : 0.86f + v (5)/100;
            if (id == "Redux")
            {
                const float q = std::exp2 (std::round (v (0)) - 1);
                const float bins = std::max (2.0f, 256 / v (1));
                return 0.5f + 0.46f * std::round (q * std::sin (12.56637f * std::floor (t*bins)/bins)) / q;
            }
            if (id == "Overdrive" || id == "Saturator")
            {
                float a = 2*t - 1;
                if (id == "Overdrive")
                {
                    a *= 1 + 0.004f * v (0)*v (0);
                    a = std::tanh (a + 0.15f*a*a/(1+a*a));
                }
                else
                {
                    a *= std::pow (10.0f, v (0)/20);
                    a += 0.0015f * v (3) * a*a;
                    switch (juce::roundToInt (v (1)))
                    {
                        case 0: a = std::tanh (a); break;
                        case 1: a = std::sin (juce::jlimit (-1.570796f, 1.570796f, a)); break;
                        case 2: a /= std::sqrt (1+a*a); break;
                        case 3: a = 1.5f*a - 0.5f*a*a*a; break;
                        case 4: a = std::sin (a); break;
                        default: break;
                    }
                }
                return 0.5f + juce::jlimit (-1.0f, 1.0f, a)*0.46f;
            }
            if (id == "Transient")
                return (0.1f + n (0)*0.8f)*std::exp (-t*(7+22*n (2))) + n (1)*0.52f*std::sin (3.14159f*t);
            if (! fxp && knobs.size() >= 6)
            {
                float a = 0.04f + 0.29f*n (2), b = a + 0.03f + 0.24f*n (3), c = 0.96f - 0.31f*n (5);
                return 0.93f * (t < a ? t/a : t < b ? 1 - (1-n (4))*(t-a)/(b-a) : t < c ? n (4) : n (4)*(1-t)/(1-c));
            }
            if (id == "Utility") return 0.1f + 0.8f * std::exp (-std::pow ((t-n (1))/(0.02f + (v (3) > 0.5f ? 0.0f : n (2)*0.52f)), 2.0f));
            const bool pan = id == "Auto Pan";
            const float phase = t * (pan ? 1 : 1 + 5*n (1)) + (pan ? v (6)/360 : 0);
            float wave = std::sin (phase * 6.283185f);
            if (pan)
            {
                float p = phase - std::floor (phase);
                switch (juce::roundToInt (v (4)))
                {
                    case 1: wave = 1 - 4*std::abs (p-0.5f); break;
                    case 2: wave = 2*p-1; break;
                    case 3: wave = p < 0.5f ? 1 : -1; break;
                    case 4: wave = 0; break; // la señal aleatoria no se predice
                    default: break;
                }
            }
            return 0.5f + 0.44f * n (y) * wave;
        }

        void paint (juce::Graphics& g) override
        {
            auto r = plot();
            if (r.isEmpty()) return;
            plotSurface (g, getLocalBounds().toFloat(), skin);
            g.setColour (graphite.withAlpha (0.82f));
            g.fillRect (0, 0, getWidth(), 21);
            g.setColour (pearl);
            g.setFont (juce::Font (Fonts::ui (11.5f, true)));
            auto label = [&] (int i) { return knobs[i]->name.getText() + "  " + param (i).getCurrentValueAsStringWithLabel(); };
            auto top = getLocalBounds().removeFromTop (21).reduced (8, 0);
            if (getWidth() >= 490)
                g.drawText (caption, top.removeFromRight (196), juce::Justification::centredRight, true);
            g.drawFittedText (txt ("↔ ") + label (x) + txt ("      ↕ ") + label (y), top, juce::Justification::centredLeft, 1);
            auto X = [r] (float t) { return r.getX() + t*r.getWidth(); };
            auto Y = [r] (float t) { return r.getBottom() - unit (t)*r.getHeight(); };
            g.setFont (juce::Font (Fonts::mono (10)));
            g.setColour (graphite.withAlpha (0.71f));
            g.fillRect (0, getHeight()-16, getWidth(), 16);
            for (int j = 0; j <= 4; ++j)
            {
                g.setColour (pearl.withAlpha (0.41f));
                g.drawHorizontalLine (int (Y (j/4.0f)), X (0), X (1));
            }
            auto tickAt = [&] (float u, juce::String s)
            {
                const int px = (int) X (u);
                g.setColour (pearl.withAlpha (0.38f));
                g.drawVerticalLine (px, Y (1), Y (0));
                g.setColour (pearl);
                g.drawText (s, juce::jlimit (0, getWidth()-44, px-22), getHeight()-16, 44, 16, juce::Justification::centred);
            };
            auto line = [&] (auto function, juce::Colour ink, float width)
            {
                juce::Path path;
                int steps = juce::jlimit (64, 640, (int) r.getWidth());
                for (int i = 0; i <= steps; ++i)
                {
                    float t = (float) i / steps, py = Y (function (t));
                    if (i == 0) path.startNewSubPath (X (t), py); else path.lineTo (X (t), py);
                }
                relief (g, path, r, skin.ink, 0.95f);
                g.setColour (pearl.withAlpha (0.84f));
                g.strokePath (path, juce::PathStrokeType (width + 1.8f));
                g.setColour (ink);
                g.strokePath (path, juce::PathStrokeType (width));
            };
            if (filter() || id == "Phaser-Flanger")
            {
                for (int f : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
                    tickAt (logX ((float) f), f < 1000 ? juce::String (f) : juce::String (f/1000)+"k");
            }
            if (fxp && (id == "ORIGIN" || id == "Granite Keys" || fxp->displayState().scopePos.load() != 0))
            {
                const auto& d = fxp->displayState();
                const auto pos = (d.scopePos.load (std::memory_order_acquire)+3u) >> 2;
                line ([&] (float t)
                {
                    const auto sampleIndex = (pos+unsigned(t*511)) & 511u;
                    return 0.5f + d.scope[sampleIndex].load (std::memory_order_relaxed)*0.46f;
                }, graphite, 1.65f);
                for (int i=0; i<=4; ++i)
                    tickAt (i*0.25f, juce::String (512000.f*i/rate, 1)+" ms");
            }
            else if (filter())
            {
                auto trace = [&] (float coeff, juce::Colour ink, float w)
                {
                    if (coeff > 0) line ([&] (float t) { return (response (hz (t), coeff)+48)/72; }, ink, w);
                };
                const auto base = std::tan (juce::MathConstants<float>::pi * std::min (0.45f, v (1)/rate));
                trace (base, graphite, 2.3f);
                if (animated && fresh && (v (3) > 0 || v (9) != 0))
                {
                    trace (gl, juce::Colour (0xff96521c), 1.6f);
                    if (std::abs (gr-gl) > 0.0001f) trace (gr, juce::Colour (0xff36597c), 1.6f);
                }
                g.setColour (graphite);
                for (int db : { -36, -12, 0, 12 })
                    if (r.getHeight() >= 100 || db == 0)
                        g.drawText (juce::String (db)+" dB", 15, (int) Y ((db+48)/72.f)-7, 45, 14, juce::Justification::centredLeft);
            }
            else
            {
                if (id == "Phaser-Flanger") {} // escala logarítmica superior
                else if (comp() || id == "Limiter" || id == "Gate")
                {
                    for (int j = 0; j <= 4; ++j)
                        tickAt (j/4.f, juce::String ((j-4)*(id == "Gate" ? 20 : 15)));
                }
                else
                {
                    g.setColour (pearl);
                    g.drawText (txt ("Drag the handle · Shift for fine adjustment"), 8, getHeight()-16, getWidth()-16, 16, juce::Justification::centred);
                }
                if (id == "Delay")
                {
                    static constexpr float beats[] = { 0.125f, 1.f/6, 0.25f, 1.f/3, 0.5f, 2.f/3, 1, 2, 4, 8, 16 };
                    auto timeMs = [&] (int channel)
                    {
                        return v (0) < 0.5f ? v (3+channel) :
                            beats[juce::jlimit (0,10,juce::roundToInt (v (1+channel)))] * 60000 / std::max (20.f,bpm);
                    };
                    const float span = std::max (timeMs (0),timeMs (1)) * 4.5f;
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const float step = timeMs (ch) / span;
                        g.setColour (ch == 0 ? graphite : pearl);
                        float h = 0.93f;
                        for (int i = 1; i <= 80 && i*step < 1 && h > 0.002f; ++i, h *= 0.0098f*v (5))
                            g.fillRoundedRectangle (X (i*step) + (ch == 0 ? -4 : 0), Y (h), 4, Y (0)-Y (h), 1);
                    }
                    g.setColour (graphite);
                    g.drawText ("L  " + juce::String (timeMs (0),1) + " ms    R  " + juce::String (timeMs (1),1) + " ms",
                                18, 26, 245, 17, juce::Justification::centredLeft);
                }
                else if (id == "Chorus-Ensemble")
                {
                    const int voices = v (0) < 0.5f ? 2 : v (0) < 1.5f ? 3 : 1;
                    for (int i = 0; i < voices; ++i)
                        for (int side = 0; side < 2; ++side)
                            line ([&] (float t) {
                                const float angle = t*(0.6f+3*n (1)) + motion + (float)i/voices + 0.25f*side;
                                return 0.5f + 0.34f*n (2)*std::sin (6.283185f*angle) + (side-0.5f)*0.18f*n (4);
                            }, side == 0 ? graphite : skin.ink, 1.35f);
                }
                else
                {
                    line ([&] (float t) { return transfer (t); }, graphite, 2.15f);
                    if (id == "Gate")
                    {
                        const float close = unit (1+(v (0)-v (1))/80);
                        g.setColour (skin.ink);
                        g.drawVerticalLine ((int) X (close), Y (1), Y (0));
                        g.drawText (txt ("Close ") + juce::String (v (0)-v (1),1) + " dB", 15,25,156,15,juce::Justification::centredLeft);
                    }
                }
            }

            if (animated && fresh)
            {
                auto dbY = [&] (float a) { return Y (1 + juce::Decibels::gainToDecibels (a,-60.f)/60); };
                if (id == "Transient" || id == "Limiter" || id == "Gate" || comp())
                {
                    for (int i = 0; i < (int) history.size(); ++i)
                    {
                        const auto j = ((size_t)cursor + (size_t)i) % history.size();
                        float xx = X ((float)i / (float)history.size());
                        g.setColour (juce::Colour (0xffa76739).withAlpha (0.32f));
                        g.drawVerticalLine ((int) xx, dbY (dryHistory[j]), Y (0));
                        g.setColour (graphite.withAlpha (0.40f));
                        g.drawVerticalLine ((int) xx+1, dbY (history[j]), Y (0));
                    }
                }
                if (comp() || id == "Limiter" || id == "Gate")
                {
                    const float gain = comp() ? juce::Decibels::decibelsToGain (reduction) : unit (motion);
                    const float inDb = juce::Decibels::gainToDecibels (input, -60.f);
                    const float px = X (unit (1 + inDb/60));
                    g.setColour (skin.ink.withAlpha (0.15f));
                    g.fillRect (r.withHeight (r.getHeight()*(1-unit (gain))));
                    g.setColour (graphite);
                    g.fillEllipse (px-4,dbY (peak)-4,8,8);
                    const auto reading = id == "Gate" ? juce::String (gain*100,1)+" %" :
                        "GR "+juce::String (juce::Decibels::gainToDecibels (gain,-90.f),1)+" dB";
                    g.drawText (reading, 16, getHeight()-35,130,16,juce::Justification::centredLeft);
                    if (id == "Glue Compressor")
                    {
                        auto pivot = juce::Point<float> (r.getRight()-52,r.getBottom()-5);
                        const float angle = juce::jmap (unit (-reduction/24),-0.95f,0.95f);
                        for (int i=0; i<=12; ++i)
                        {
                            const float a = -0.95f + i*1.9f/12;
                            g.drawLine (juce::Line<float> (pivot.getPointOnCircumference (32,a),pivot.getPointOnCircumference (36,a)));
                        }
                        g.drawLine (juce::Line<float> (pivot,pivot.getPointOnCircumference (32,angle)),2);
                    }
                }
                if (id == "Auto Pan" || id == "Utility")
                {
                    const float a = id == "Auto Pan" ? motion : lPeak;
                    const float b = id == "Auto Pan" ? second : rPeak;
                    g.setColour (skin.ink);
                    g.fillRoundedRectangle (X (0.5f)-unit (a)*r.getWidth()*0.46f, Y (0)-8,unit (a)*r.getWidth()*0.46f,5,2);
                    g.fillRoundedRectangle (X (0.5f),Y (0)-8,unit (b)*r.getWidth()*0.46f,5,2);
                    g.setColour (graphite);
                    g.fillEllipse (X ((b+0.001f)/(a+b+0.002f))-5,Y (0)-11,10,10);
                }
            }
            const float  cx = X (unit (posX())), cy = Y (n (y));
            g.setColour (graphite.withAlpha (0.52f));
            g.drawVerticalLine ((int) cx, r.getY(), r.getBottom());
            g.drawHorizontalLine ((int) cy, r.getX(), r.getRight());
            g.setColour (graphite);
            g.fillEllipse (cx-7, cy-7, 14, 14);
            g.setColour (pearl);
            g.fillEllipse (cx-5, cy-5, 10, 10);
            if (fresh && animated)
            {
                const float db = juce::Decibels::gainToDecibels (peak, -60.0f);
                g.setColour (graphite);
                g.fillRect (getWidth()-7, (int) Y (1), 5, (int) r.getHeight());
                g.setColour (db > 0 ? Colours::record : pearl);
                g.fillRect ((float) getWidth()-6, Y (1+db/60), 3.f, Y (0)-Y (1+db/60));
                if (getWidth() > 560 && r.getHeight() > 88)
                {
                    g.setColour (graphite.withAlpha (0.82f));
                    g.fillRoundedRectangle (X (1)-117, Y (1)+2, 114, 16, 3);
                    g.setColour (pearl);
                    g.drawText ("OUT  "+juce::String (db,1)+" dBFS", (int) X (1)-117, (int) Y (1)+2, 114, 16, juce::Justification::centred);
                }
            }
        }
    };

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
        int selectedBand = 2, dragAxis = 3;
        ~EqDisplay() override
        {
            if (dragBand >= 0)
            {
                audio.endParameterGesture (eq.getParam (dragBand * 5 + dragAxis));
                audio.endParameterGesture (eq.getParam (dragBand * 5 + 2));
            }
        }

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

        void refresh (bool animate)
        {
            if (! animate)
            {
                std::fill (spectrum.begin(), spectrum.end(), -120.f);
                repaint();
                return;
            }
            // Analizador: FFT con ventana de Hann y caída suave
            std::fill (data.begin(), data.end(), 0.0f);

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
            plotSurface (g, r, eqSkin);
            g.setColour (juce::Colours::white.withAlpha (0.08f));
            g.fillRect (r);

            // Rejilla: 100 Hz, 1 kHz, 10 kHz y ±6, ±12 dB
            g.setColour (pearl.withAlpha (0.50f));

            for (double f : { 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0, 5000.0, 10000.0 })
                g.drawVerticalLine ((int) freqToX (f), 0.0f, r.getBottom());

            for (double db : { -12.0, -6.0, 6.0, 12.0 })
                g.drawHorizontalLine ((int) dbToY (db), 0.0f, r.getRight());

            g.setColour (Colours::outline);
            g.drawHorizontalLine ((int) dbToY (0.0), 0.0f, r.getRight());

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

            const auto response = curve (-1);
            relief (g, response, r, eqSkin.ink);
            g.setColour (pearl.withAlpha (0.8f));
            g.strokePath (response, juce::PathStrokeType (4.0f));
            g.setColour (graphite);
            g.strokePath (response, juce::PathStrokeType (2.1f));

            g.setColour (graphite.withAlpha (0.76f));
            g.fillRect (0, getHeight()-15, getWidth(), 15);
            g.setColour (pearl);
            g.setFont (juce::Font (Fonts::mono (10)));
            for (int f : {20,50,100,200,500,1000,2000,5000,10000,20000})
                g.drawText (f < 1000 ? juce::String (f) : juce::String (f/1000)+"k",
                    juce::jlimit (0, getWidth()-36, (int) freqToX (f)-18), getHeight()-15,36,15,juce::Justification::centred);
            if (getHeight() > 115)
            {
                for (int db : {-12,-6,0,6,12})
                {
                    g.setColour (pearl.withAlpha (0.8f));
                    g.fillRect (2, (int) dbToY (db)-7, 26, 14);
                    g.setColour (graphite);
                    g.drawText (juce::String (db), 2,(int) dbToY (db)-7,26,14,juce::Justification::centred);
                }
            }
            const auto idx = selectedBand*5;
            const int shape = juce::roundToInt (bandValue (selectedBand, 1));
            auto summary = txt ("Band ") + juce::String (selectedBand+1) + "   "
                + eq.getParam (idx+2).getCurrentValueAsStringWithLabel() + "   "
                + ((shape == 2 || shape == 3 || shape == 5) ? eq.getParam (idx+3).getCurrentValueAsStringWithLabel() :
                   eq.getParam (idx+1).getCurrentValueAsStringWithLabel()) + "   Q "
                + juce::String (bandValue (selectedBand,4),2);
            const int labelX = bandPoint (selectedBand).x < getWidth()/2 ? getWidth()-265 : 6;
            g.setColour (graphite.withAlpha (0.82f));
            g.fillRoundedRectangle ((float) labelX,3,259,17,3);
            g.setColour (pearl);
            g.drawText (summary,labelX+4,3,251,17,juce::Justification::centred);
            // Bandas
            for (int b = 0; b < 8; ++b)
            {
                auto pt = bandPoint (b);
                const bool on = bandValue (b, 0) >= 0.5f, sel = b == selectedBand;
                auto dot = juce::Rectangle<float> (16.0f, 16.0f).withCentre (pt);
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
                g.setFont (juce::Font (Fonts::mono (10.0f)));
                g.drawText (juce::String (b + 1), dot, juce::Justification::centred);
            }
        }

        int bandAt (juce::Point<float> p) const
        {
            for (int b = 7; b >= 0; --b)
                if (bandPoint (b).getDistanceFrom (p) < 11.0f)
                    return b;

            return -1;
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            dragBand = bandAt (e.position);

            if (dragBand < 0)
                return;

            repaint();
            selectBand (dragBand);
            eq.edit.getUndoManager().beginNewTransaction (txt ("Move EQ Band"));
            audio.beginParameterGesture (eq.getParam (dragBand * 5 + 2));
            const int type = juce::roundToInt (bandValue (dragBand, 1));
            dragAxis = type == 2 || type == 3 || type == 5 ? 3 : 4;
            audio.beginParameterGesture (eq.getParam (dragBand * 5 + dragAxis));
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (dragBand < 0)
                return;

            if (bandValue (dragBand, 0) < 0.5f)
                eq.getParam (dragBand * 5).setParameter (1.0f, juce::sendNotificationSync);   // arrastrar la enciende

            eq.getParam (dragBand * 5 + 2).setParameter ((float) juce::jlimit (20.0, 20000.0, xToFreq (e.position.x)), juce::sendNotificationSync);
            if (dragAxis == 3)
                eq.getParam (dragBand * 5 + 3).setParameter ((float) juce::jlimit (-15.0, 15.0, yToDb (e.position.y)), juce::sendNotificationSync);
            else
                eq.getParam (dragBand * 5 + 4).setNormalisedParameter (juce::jlimit (0.f, 1.f, 1-e.position.y/getHeight()), juce::sendNotificationSync);
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (dragBand >= 0)
            {
                audio.endParameterGesture (eq.getParam (dragBand * 5 + dragAxis));
                audio.endParameterGesture (eq.getParam (dragBand * 5 + 2));
            }

            dragBand = -1;
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            // Doble clic en una banda: encenderla o apagarla
            const int b = bandAt (e.position);

            if (b >= 0)
            {
                eq.edit.getUndoManager().beginNewTransaction (txt ("EQ Band"));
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
            audio.beginParameterGesture (q);
            q.setParameter (v, juce::sendNotificationSync);
            audio.endParameterGesture (q);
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
        std::vector<float> data = std::vector<float> (fftSize * 2);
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
            g.setColour (graphite);
            g.setFont (juce::Font (Fonts::ui (10, true)));
            g.drawText ("GR", r.removeFromTop (16), juce::Justification::centred);
            const float bh = r.getHeight() - 14;
            auto bar = r.removeFromTop (bh).withSizeKeepingCentre (8.0f, bh);
            g.setColour (Colours::background);
            g.fillRoundedRectangle (bar, 2.0f);
            const float frac = juce::jlimit (0.0f, 1.0f, -shown / 24.0f);
            g.setColour (juce::Colour (0xffae6d35));
            g.fillRoundedRectangle (bar.withHeight (bar.getHeight() * frac), 2.0f);
            g.setColour (Colours::textDim);
            g.setFont (juce::Font (Fonts::mono (9.0f)));
            g.drawText (juce::String (shown, 1), r, juce::Justification::centred);
        }

        fx::Effect& effect;
        float shown = 0.0f;
    };

    struct TunerDisplay  : public juce::Component
    {
        TunerDisplay (AudioEngine& a, te::Plugin& p, ParamControl& c) : audio (a), plugin (&p), reference (c)
        {
            setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        }
        AudioEngine& audio;
        te::Plugin* plugin;
        ParamControl& reference;
        bool moving = false;
        ~TunerDisplay() override { if (moving) audio.endParameterGesture (*reference.param); }
        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isLeftButtonDown()) return;
            reference.param->getEdit().getUndoManager().beginNewTransaction (txt ("Calibrate Tuner"));
            audio.beginParameterGesture (*reference.param);
            moving = true;
            mouseDrag (e);
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! moving) return;
            reference.param->setParameter (std::round (410 + 70 * juce::jlimit (0.f, 1.f, (e.position.x-14)/(getWidth()-28.f))), juce::sendNotificationSync);
            reference.sync (true);
            repaint();
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (moving) audio.endParameterGesture (*reference.param);
            moving = false;
        }
        void mouseDoubleClick (const juce::MouseEvent&) override { reference.setValue (440); repaint(); }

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
            static const   auto tunerSkin = skinFor ("Tuner");
            plotSurface (g, r, tunerSkin);
            g.setColour (graphite.withAlpha (0.85f));
            auto strip = r.removeFromBottom (26);
            g.fillRect (strip);
            g.setColour (pearl);
            g.setFont (juce::Font (Fonts::ui (11, true)));
            g.drawText (txt ("↔  Reference   ") + reference.param->getCurrentValueAsStringWithLabel() +
                        txt ("     ·     Double-click  440 Hz"), strip, juce::Justification::centred);
            g.fillRect (14.f + (getWidth()-28.f)*reference.param->getCurrentNormalisedValue()-1, strip.getY(), 2.f, 5.f);
            const float centre = r.getX() + r.getWidth() * (0.5f + 0.009f * (float) juce::jlimit (-50., 50., shownCents));
            juce::Path pitch;
            pitch.startNewSubPath (r.getX(), r.getBottom());
            pitch.quadraticTo (centre, r.getY() - r.getHeight()*0.32f, r.getRight(), r.getBottom());
            if (reading.valid) relief (g, pitch, r, tunerSkin.ink);

            const bool inTune = reading.valid && lastValid > 0 && std::abs (shownCents) < 3.0;
            auto top = r.removeFromTop (r.getHeight() * 0.55f);
            g.setColour (reading.valid ? (inTune ? Colours::play : Colours::text) : Colours::textDim);
            g.setFont (juce::FontOptions (28.0f, juce::Font::bold));
            g.drawText (reading.valid ? fx::noteName (reading.midiNote) : txt ("No Signal"), top, juce::Justification::centred);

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

        fx::TunerReading reading;
        double shownCents = 0.0;
        juce::uint32 lastValid = 0;
    };

    /** Parámetros del instrumento que se muestran como mandos. */
#include "OriginEditor.inc"
    const std::pair<const char*, const char*> instrumentParams[] = {
        { "filterFreq",      "Cutoff" },
        { "filterResonance", "Resonance" },
        { "ampAttack",       "Attack" },
        { "ampDecay",        "Decay" },
        { "ampSustain",      "Sustain" },
        { "ampRelease",      "Release" },
        { "reverbMix",       "Reverb" },
        { "masterLevel",     "Volume" }
    };
}

//==============================================================================
/** Caja de un dispositivo: barra de título y sus controles. */
struct DeviceRack::Box  : public juce::Component
{
    Box (DeviceRack& o, te::Plugin& p, bool isEffect)  : owner (o), plugin (&p), effect (isEffect)
    {
        external = dynamic_cast<te::ExternalPlugin*> (&p);
        title.setText (effect ? p.getName() : txt ("Instrument · ") + p.getName(), juce::dontSendNotification);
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
            detail.setTooltip (txt ("Expand device to show all available controls"));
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
            open.setTooltip (txt ("Open plug-in window"));
            open.onClick = [this] { plugin->showWindowExplicitly(); };
            open.setWantsKeyboardFocus (false);
            addAndMakeVisible (open);

            const bool missing = external->isMissing() || external->getAudioPluginInstance() == nullptr;
            open.setEnabled (! missing);
            auto err = external->getLoadError();
            info.setText (missing ? txt ("Not found on this computer.") + (err.isNotEmpty() ? "\n" + err : juce::String())
                                    + txt ("\nSettings are preserved and will be restored when you reinstall it.")
                                  : juce::String (p.getAutomatableParameters().size()) + txt (" parameters. Open the plug-in and move a control. ")
                                    + txt ("It becomes the last touched automation target.")
                                    + (external->getLatencySeconds() > 0.0
                                         ? juce::String::formatted ("\nLatency %.1f ms (compensated)", external->getLatencySeconds() * 1000.0)
                                         : juce::String()),
                          juce::dontSendNotification);
            info.setFont (juce::FontOptions (12.0f));
            info.setColour (juce::Label::textColourId, missing ? juce::Colour (0xffe06c5a) : Colours::textDim);
            info.setJustificationType (juce::Justification::topLeft);
            addAndMakeVisible (info);
        }

        if (! effect)
        {
            change.setTooltip (txt ("Replace instrument with a native or external plug-in"));
            change.setWantsKeyboardFocus (false);
            change.onClick = [this] { owner.showInstrumentMenu (change); };
            addAndMakeVisible (change);
        }

        face = faces::create (owner.audio, p);
        if (face != nullptr)
        {
            // Con cara propia: sus mandos, su letra y sus colores, también en la cabecera
            addAndMakeVisible (*face);
            face->toBack();
            detail.setVisible (false);
            const auto look = face->header();
            title.setFont (look.title);
            if (! effect) title.setText (p.getName(), juce::dontSendNotification);
            for (auto* b : { static_cast<HeaderButton*> (&power), &left, &right, &remove })
                b->ink = look.ink;
        }

        if (effect)
        {
            power.setClickingTogglesState (true);
            power.setToggleState (p.isEnabled(), juce::dontSendNotification);
            power.setTooltip (txt ("Toggle Effect"));
            power.onClick = [this]
            {
                plugin->getUndoManager()->beginNewTransaction (txt ("Toggle Effect"));
                plugin->setEnabled (power.getToggleState());
                repaint();
            };

            left.setTooltip (txt ("Move Left"));
            right.setTooltip (txt ("Move Right"));
            remove.setTooltip (txt ("Remove Effect"));
            left.onClick   = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.moveEffect (*p, -1); }); };
            right.onClick  = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.moveEffect (*p, 1); }); };
            remove.onClick = [this] { auto& a = owner.audio; te::Plugin::Ptr p (plugin); juce::MessageManager::callAsync ([&a, p] { a.removeEffect (*p); }); };

            for (auto* b : { static_cast<HeaderButton*> (&power), &left, &right, &remove })
            {
                b->setWantsKeyboardFocus (false);
                addAndMakeVisible (b);
            }

            if (auto* e = dynamic_cast<fx::Effect*> (&p); e != nullptr && face == nullptr)
            {
                for (int i = 0; i < e->getNumParams() && ! dynamic_cast<fx::ImpulseEditor*> (e); ++i)
                    addAndMakeVisible (controls.add (new ParamControl (owner.audio, &e->getParam (i), e->getSpecs()[(size_t) i].name,
                                                                       &e->getSpecs()[(size_t) i])));

                if (fx::isTuner (p) && ! controls.isEmpty())
                {
                    tuner = std::make_unique<TunerDisplay> (owner.audio, p, *controls[0]);
                    addAndMakeVisible (*tuner);
                }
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
            }

            if (auto* e = dynamic_cast<fx::Effect*> (&p); e != nullptr && e->wantsSidechain())
            {
                sidechainBox = std::make_unique<juce::ComboBox>();
                sidechainBox->setTooltip (txt ("Sidechain compression from another track, such as a kick ducking a bass."));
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

                if (face != nullptr)
                {
                    // Sin caja: solo el texto y la flecha, con la tinta de la cara
                    const auto ink = face->header().ink;
                    sidechainBox->setColour (juce::ComboBox::backgroundColourId, juce::Colours::transparentBlack);
                    sidechainBox->setColour (juce::ComboBox::outlineColourId, juce::Colours::transparentBlack);
                    sidechainBox->setColour (juce::ComboBox::textColourId, ink.withAlpha (0.8f));
                    sidechainBox->setColour (juce::ComboBox::arrowColourId, ink.withAlpha (0.8f));
                    sidechainBox->setJustificationType (juce::Justification::centredRight);
                }
            }
        }
        else if (auto* instrument = dynamic_cast<fx::Effect*> (&p); instrument != nullptr && face == nullptr && dynamic_cast<origin2::Origin2*> (&p) == nullptr && dynamic_cast<chameleon::Chameleon*> (&p) == nullptr)
        {
            for (int i = 0; i < origin::performance; ++i)
            {
                auto& spec = instrument->getSpecs()[(size_t) i];
                addAndMakeVisible (controls.add (new ParamControl (owner.audio, &instrument->getParam (i), spec.name, &spec)));
            }
            pages.addItemList (juce::StringArray { "Macros", "OSC A", "OSC B", "OSC C", "Filter & FM", "ADSR", "Matrix", "Grains", "Filters" }, 1);
            pages.setSelectedId (1, juce::dontSendNotification);
            pages.onChange = [this]
            {
                if (live)
                {
                    live->synthPage = juce::jlimit (0,8,pages.getSelectedItemIndex());
                    live->axes();
                    live->repaint();
                }
                resized();
                owner.layoutBoxes();
            };
            addAndMakeVisible (pages);
            expandOrigin.setTooltip(txt("Open editor in a separate window"));
            addAndMakeVisible (expandOrigin);
            expandOrigin.onClick=[this,instrument]
            {
                if (!originWindow) originWindow=std::make_unique<OriginWindow>(owner.audio,*instrument,presets,owner.computerKeyboard);
                if(auto* track=owner.audio.getSelectedTrack())
                    originWindow->setName(instrument->getName()+"  /  "+track->getName()+"  /  Valley S");
                originWindow->setVisible(true);
                originWindow->toFront(true);
            };
            addAndMakeVisible (loadSound);
            loadSound.setTooltip (txt ("Sample or wavetable with 2048 samples per cycle. Up to 20 s."));
            loadSound.onClick = [this]
            {
                chooser = std::make_unique<juce::FileChooser> (txt ("ORIGIN Source"), juce::File{}, "*.wav;*.aif;*.aiff;*.flac");
                chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                    [safe=juce::Component::SafePointer<Box> (this)] (const juce::FileChooser& dialog)
                    {
                        auto file=dialog.getResult();
                        if (! safe || ! file.existsAsFile()) return;
                        auto* synth=dynamic_cast<fx::Effect*> (safe->plugin.get());
                        if (!synth || !synth->importSource (file))
                        {
                            safe->loadSound.setButtonText ("Error");
                            return;
                        }
                        safe->loadSound.setButtonText ("Audio");
                        safe->loadSound.setTooltip (file.getFullPathName());
                        const int page=safe->pages.getSelectedItemIndex();
                        const int first=page>=1 && page<=3 ? page*6 : 6;
                        auto& engine=synth->getParam(first);
                        if (engine.getCurrentValue()<4)
                        {
                            engine.setParameter(5,juce::sendNotificationSync);
                            synth->getParam(first+4).setParameter(0,juce::sendNotificationSync);
                        }
                        safe->pages.setSelectedId(first/6+1);
                    });
            };
            presets.addItemList (juce::StringArray { "Nerve", "Basalt", "Amber", "Orbit", "Threshold", "Pollen", "Jaw", "Sine", "Magma", "Riverbank", "Bronze", "Ash", "Cell", "Iris", "Clay", "Vault", "Copper", "Sap", "Cedar", "Forge", "Caldera", "Tide", "Mycelium", "Fault", "Silk", "Core", "Crucible", "Orbital", "Stratum", txt("Patina"), "Dune" },1);
            presets.setTextWhenNothingSelected ("Preset");
            presets.onChange = [this, instrument]
            {
                int id=presets.getSelectedId();
                if (id<=0) return;
                instrument->getUndoManager()->beginNewTransaction ("Origin");
                auto set=[&] (int i,float v) { instrument->getParam(i).setParameter (v,juce::sendNotificationSync); };
                for (int i=0;i<origin::end;++i)
                    if(i<origin::tuning || i>=origin::spectrum) set(i,instrument->getSpecs()[size_t(i)].def);
                set(6,0);set(12,0);set(18,1);set(35,-24);
                switch(id)
                {
                    case 29: case 30: case 31:
                    {
                        const bool bass=id==29;
                        const bool hit=id==30;
                        const int body=origin::body;
                        set(body,bass?115:165);
                        set(body+1,bass?2:-2);
                        set(body+3,bass?68:(hit?52:31));
                        set(body+4,hit?67:38);
                        set(body+5,bass?29:(hit?17:4));
                        set(body+6,bass?2100:3800);
                        set(body+7,hit?24:8);
                        set(body+8,bass?-6:-3);
                        set(body+9,90);
                        set(body+11,-1);
                        set(0,bass?82:27);
                        set(35,bass?-24:-12);
                        set(24,bass?1100:(hit?3700:1750));
                        set(25,bass?37:16);
                        set(3,bass?6:34);
                        set(30,bass?4:(hit?1:520));
                        set(31,hit?580:1400);
                        set(32,hit?4:78);
                        set(33,bass?160:(hit?780:3500));
                        set(origin::reactor,bass?75:(hit?64:24));
                        set(origin::reactor+1,bass?46:33);
                        set(origin::operators+6,hit?2.73f:2);
                        set(origin::operators+11,hit?270:0);
                        set(origin::links+1,bass?66:39);
                        set(134,1);set(135,28);set(136,bass?34:9);
                        set(137,13);set(138,0);set(139,42);
                        set(103,bass?1:8);
                        if(bass){set(54,2);set(55,63);}
                        break;
                    }
                    case 26: case 27: case 28:
                    {
                        const int rx=origin::reactor;
                        const int op=origin::operators;
                        const int grid=origin::links;
                        const bool bass=id==26;
                        set(rx,92);set(rx+1,bass?42:26);set(rx+2,24);set(rx+3,bass?27:13);
                        set(rx+4,bass?16:6);set(rx+5,bass?2:(id==27?0:1));
                        set(0,bass?73:7);set(35,bass?-24:-12);set(2,bass?44:12);
                        set(24,bass?1200:3850);set(25,27);set(26,bass?32:11);
                        set(3,bass?9:48);set(29,0);set(37,8);set(38,0);
                        set(30,bass?4:(id==27?1:450));set(32,86);set(33,bass?250:3100);
                        set(op+6,bass?1:2.01f);set(op+12,bass?2:3.47f);
                        set(op+18,1);set(op+19,7);set(op+21,bass?21:48);
                        set(op+24,3);set(op+30,1.5f);set(op+36,2);set(op+42,4.01f);
                        set(grid+1,56);set(grid+10,47);set(grid+18,19);set(grid+28,44);
                        set(grid+37,-30);set(grid+46,27);set(grid+55,29);set(grid+63,20);
                        set(134,1);set(135,28);set(136,bass?32:15);
                        set(137,13);set(138,28);set(139,24);
                        set(140,25);set(141,0);set(142,54);
                        set(103,bass?1:8);
                        if(bass){set(54,2);set(55,83);set(170,21);}
                        if(id==27)
                        {
                            set(op+5,4100);set(op+11,870);set(op+17,440);
                            set(op+23,3300);set(op+29,1760);set(32,14);set(31,2200);
                        }
                        if(id==28)
                        {
                            set(origin::organism,74);set(origin::organism+6,6);
                            set(143,30);set(144,28);set(145,16);set(171,25);
                            set(op+10,1300);set(op+28,2100);
                        }
                        break;
                    }
                    case 23: case 24: case 25:
                    {
                        const int org=origin::organism;
                        const bool bass=id==24;
                        set(org,88); set(org+1,bass?3.7f:.72f); set(org+2,57);
                        set(org+3,bass?182:870); set(org+4,62); set(org+5,bass?85:32);
                        set(org+6,bass?4:11); set(org+7,bass?66:48);
                        set(6,7); set(12,0); set(18,1); set(10,48); set(16,54);
                        set(0,bass?65:10); set(35,bass?-24:-12); set(13,44); set(19,22);
                        set(24,bass?870:1600); set(25,41); set(26,bass?45:17); set(28,16);
                        set(30,bass?6:420); set(32,84); set(33,bass?315:2800);
                        set(3,bass?10:48); set(37,0); set(38,0); set(46,0);
                        set(134,29); set(135,4); set(136,64);
                        set(137,30); set(138,3); set(139,bass?53:21);
                        set(140,31); set(141,2); set(142,46);
                        set(143,25); set(144,12); set(145,46);
                        if(bass){set(54,2);set(55,74);set(170,33);set(2,52);}
                        else {set(60,2);set(61,9);set(171,22);set(146,30);set(147,10);set(148,39);}
                        if(id==25)
                        {
                            set(org+1,.36f); set(org+6,7); set(org+7,27);
                            set(origin::matter,69); set(origin::matter+1,3);
                            set(origin::matter+7,24); set(origin::matter+8,46);
                            set(149,29); set(150,26); set(151,38);
                        }
                        break;
                    }
                    case 19: case 20: case 21: case 22:
                    {
                        const int m=origin::matter;
                        set(m,100);set(m+1,id-19);set(0,0);set(2,7);set(3,27);
                        set(24,5600);set(25,8);set(26,12);set(29,0);set(30,1);
                        set(32,100);set(33,2900);set(34,0);set(35,-12);set(37,0);
                        set(134,25);set(135,26);set(136,52);
                        set(137,13);set(138,27);set(139,45);
                        if(id==19){set(m+2,3200);set(m+3,24);set(m+4,18);set(m+5,58);set(m+10,1);set(170,19);}
                        if(id==20){set(m+2,5400);set(m+3,16);set(m+4,32);set(m+5,65);set(m+6,63);set(33,4100);set(3,45);set(171,16);}
                        if(id==21){set(m,90);set(m+2,1650);set(m+4,23);set(m+5,39);set(m+11,26);set(35,-24);set(26,52);set(3,9);set(0,36);set(31,630);set(32,0);set(33,740);set(24,1850);}
                        if(id==22){set(m,93);set(m+2,4700);set(m+4,24);set(m+5,32);set(m+6,9);set(m+7,37);set(m+8,49);set(6,7);set(12,1);set(30,470);set(33,4800);set(3,53);set(171,22);set(140,1);set(141,26);set(142,16);set(36,8);}
                        break;
                    }
                    case 15: case 16: case 17: case 18:
                    {
                        const bool bass=id==15 || id==18;
                        set(6,7);set(12,7);set(18,1);
                        set(0,bass?67:6);set(35,bass?-24:(id==17?0:-12));
                        set(10,32);set(16,54);set(13,36);set(15,6);set(19,17);
                        set(56,60);set(58,34);set(28,0);set(38,0);set(29,0);
                        set(24,bass?1340:3900);set(2,19);set(3,bass?12:58);
                        set(103,bass?2:8);set(107,bass?3:6);
                        set(134,1);set(135,4);set(136,38);
                        set(137,2);set(138,5);set(139,-33);
                        set(140,13);set(141,0);set(142,42);
                        set(143,25);set(144,4);set(145,53);
                        for(int h=1;h<=origin::harmonics;++h)
                        {
                            float low=80.f/h;
                            float high=75.f/h;
                            if(h%2==0) low*=.17f;
                            const float centre=id==15?6.f:(id==16?4.f:(id==17?9.f:11.f));
                            high+=53.f*std::exp(-.65f*(h-centre)*(h-centre));
                            if(h==3)low+=27;
                            if(h==7 && id==16)low+=19;
                            set(origin::spectrum+h-1,low);
                            set(origin::spectrum+origin::harmonics+h-1,high);
                        }
                        if(id==15){set(54,2);set(55,98);set(170,28);set(324,2);set(57,12);}
                        if(id==16){set(30,620);set(33,3200);set(171,43);set(172,31);set(60,2);set(61,9);}
                        if(id==17){set(30,3);set(31,540);set(32,12);set(33,970);set(172,29);set(134,9);set(86,1);set(87,414);set(88,0);set(136,65);}
                        if(id==18){set(102,5);set(103,1);set(2,74);set(49,720);set(50,72);set(51,1);set(35,-24);set(20,19);set(28,26);}
                        break;
                    }
                    case 9:
                        set(54,2); set(55,112); set(56,72); set(57,21); set(60,2); set(61,14);
                        set(20,19); set(28,38); set(2,47); set(324,1); set(325,1); set(170,27);
                        set(134,1);set(135,0);set(136,35);set(137,13);set(138,3);set(139,65);
                        break;
                    case 10:
                        set(35,-12);set(0,12);set(56,69);set(58,100);set(60,4);set(66,2);
                        set(15,4);set(30,415);set(33,2800);set(3,68);set(171,43);set(172,27);
                        set(24,1760);set(103,8);set(134,1);set(135,4);set(136,38);
                        set(137,2);set(138,10);set(139,45);set(107,4);set(182,29);
                        break;
                    case 11:
                        set(35,0);set(0,7);set(6,1);set(12,3);set(20,28);set(19,66);
                        set(32,13);set(33,860);set(3,56);set(172,32);set(178,26);
                        set(134,9);set(135,3);set(136,72);set(86,2);set(87,260);set(88,0);
                        set(314,3);set(315,3);set(318,12);set(317,1);set(321,2);
                        break;
                    case 12:
                        set(6,4);set(12,4);set(18,3);set(35,-12);set(0,24);set(56,82);
                        set(30,690);set(33,3300);set(3,81);set(171,50);set(182,40);set(107,4);
                        set(134,2);set(135,4);set(136,55);set(137,1);set(138,13);set(139,30);
                        break;
                    case 13:
                        set(6,1);set(12,2);set(14,12);set(20,24);set(19,64);set(56,55);
                        set(2,79);set(49,520);set(50,78);set(51,1);set(63,5);set(64,22);
                        set(102,5);set(103,2);set(134,1);set(135,3);set(136,54);
                        set(137,1);set(138,13);set(139,-28);set(140,25);set(141,14);set(142,50);
                        for(int j=0;j<16;++j) set(186+j,float((j*37)%120-60));
                        break;
                    case 14:
                        set(35,0);set(0,0);set(6,0);set(12,1);set(56,51);set(54,2);
                        set(55,94);set(24,2320);set(30,14);set(33,490);set(40,-50);set(3,37);
                        set(172,32);set(325,2);set(324,2);set(322,5);set(171,26);
                        break;
                    case 1:
                        set(2,62); set(36,1); set(28,39); set(20,19); set(19,58);
                        set(12,3); set(14,12); set(16,65); set(39,70);
                        break;
                    case 2: set(0,83);set(15,21);set(24,575);set(2,14);set(28,4);set(36,4);break;
                    case 3: set(35,0);set(0,0);set(40,-50);set(20,19);set(32,23);set(33,640);set(3,43);break;
                    case 4: set(35,0);set(6,1);set(0,0);set(20,28);set(32,5);set(33,1400);set(3,66);set(24,3800);break;
                    case 5: set(35,-12);set(0,23);set(6,4);set(12,3);set(30,670);set(33,2700);set(36,8);set(3,75);break;
                    case 6: set(35,0);set(6,4);set(12,4);set(18,4);set(0,0);set(3,50);set(30,165);set(33,1550);break;
                    case 7:
                        set(2,88); set(36,.5f); set(28,46); set(25,60); set(38,-30);
                        set(20,24); set(19,64); set(6,1); set(12,2); set(14,12);
                        set(49,620); set(50,81); set(51,1); set(24,1450);
                        break;
                    case 8: set(6,1);for(int i:{0,2,3,4,13,19,26,28,29,38,53}) set(i,0);set(35,0);set(24,9500);break;
                }
                instrument->state.setProperty("originSoundName",presets.getText(),instrument->getUndoManager());
                presets.setSelectedId(0,juce::dontSendNotification);
                for(auto* control:controls) control->sync(true);
            };
            addAndMakeVisible (presets);
        }
        else if (face == nullptr)
        {
            auto params = p.getAutomatableParameters();

            for (auto& [id, name] : instrumentParams)
                for (auto* param : params)
                    if (param->paramID == id)
                        addAndMakeVisible (controls.add (new ParamControl (owner.audio, param, txt (name), nullptr)));
        }
        if (external == nullptr)
        {
            if (auto* osc = dynamic_cast<te::FourOscPlugin*> (&p))
            {
                synthView = std::make_unique<SynthView> (owner.audio,*osc);
                addAndMakeVisible (*synthView);
            }
            else if (dynamic_cast<fx::ImpulseEditor*> (&p))
            {
                open.setComponentID ("openEstuario");
                auto& effectRef = dynamic_cast<fx::Effect&> (p);
                kickView = std::make_unique<EstuarioView> (owner.audio, effectRef, false);
                kickViewWidth = 906;
                addAndMakeVisible (*kickView);
                open.setTooltip (txt ("Open Estuario in a separate window"));
                open.setWantsKeyboardFocus (false);
                open.onClick = [this]
                {
                    for (auto* w : owner.reverbs)
                        if (static_cast<EstuarioWindow*> (w)->keep.get() == plugin.get())
                        {
                            w->setVisible (true);
                            w->toFront (true);
                            return;
                        }
                    auto* w = owner.reverbs.add (new EstuarioWindow (owner.audio, dynamic_cast<fx::Effect&> (*plugin)));
                    w->setVisible (true);
                    w->toFront (true);
                };
                addAndMakeVisible (open);
            }
            else if (auto* k = dynamic_cast<kick::Kickopotamus*> (&p))
            {
                kickView = createKickView (owner.audio, *k);
                addAndMakeVisible (*kickView);
                detail.setVisible (false);
                open.setTooltip (k->isCaja() ? txt ("Open Suricaja editor") : txt ("Open Kickopotamus editor"));
                open.onClick = [this] { plugin->showWindowExplicitly(); };
                open.setWantsKeyboardFocus (false);
                addAndMakeVisible (open);
            }
            else if (auto* o = dynamic_cast<origin2::Origin2*> (&p))
            {
                kickView = origin2::ui::createRackView (owner.audio, *o);
                kickViewWidth = 700;
                addAndMakeVisible (*kickView);
                detail.setVisible (false);
                open.setTooltip (txt ("Open ORIGIN 2 editor"));
                open.onClick = [this] { plugin->showWindowExplicitly(); };
                open.setWantsKeyboardFocus (false);
                addAndMakeVisible (open);
            }
            else if (auto* ch = dynamic_cast<chameleon::Chameleon*> (&p))
            {
                kickView = chameleon::ui::createRackView (owner.audio, *ch);
                kickViewWidth = 760;
                addAndMakeVisible (*kickView);
                detail.setVisible (false);
                open.setTooltip (txt ("Open Chameleon editor"));
                open.onClick = [this] { plugin->showWindowExplicitly(); };
                open.setWantsKeyboardFocus (false);
                addAndMakeVisible (open);
            }
            else if (auto* pe = dynamic_cast<percu::Percuspin*> (&p))
            {
                kickView = createPercuView (owner.audio, *pe);
                kickViewWidth = 800;
                addAndMakeVisible (*kickView);
                detail.setVisible (false);
                open.setTooltip (txt ("Open Percuspín editor"));
                open.onClick = [this] { plugin->showWindowExplicitly(); };
                open.setWantsKeyboardFocus (false);
                addAndMakeVisible (open);
            }
            else if (auto* g = dynamic_cast<grillo::Grillo*> (&p))
            {
                kickView = createGrilloView (owner.audio, *g);
                kickViewWidth = 900;
                addAndMakeVisible (*kickView);
                detail.setVisible (false);
                open.setTooltip (txt ("Open Grillo editor"));
                open.onClick = [this] { plugin->showWindowExplicitly(); };
                open.setWantsKeyboardFocus (false);
                addAndMakeVisible (open);
            }
            else if (! eqDisplay && ! tuner && controls.size() >= 2)
            {
                live = std::make_unique<LivePlot> (owner.audio, controls, p, landscape);
                addAndMakeVisible (*live);
            }
            if (face != nullptr) title.setColour (juce::Label::textColourId, face->header().ink);
            for (auto* control : controls)
            {
                control->value.setColour (juce::Label::textColourId, Colours::text);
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
        if (pages.getNumItems() > 0) return i / 6 == pages.getSelectedItemIndex();
        if (eqDisplay == nullptr)
            return detail.getToggleState() || ! owner.compactButton.getToggleState() || i < 3;

        return i == 40 || i / 5 == eqDisplay->selectedBand;
    }

    void fillSidechainBox()
    {
        if (sidechainBox == nullptr)
            return;

        sidechainBox->clear (juce::dontSendNotification);
        sidechainBox->addItem (txt ("Sidechain: Off"), 1);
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

        if (kickView != nullptr)
            return kickViewWidth;

        if (face != nullptr)
            return face->idealWidth (owner.compactButton.getToggleState());

        int w = 16 + (tuner != nullptr ? 220 : 0) + 0
                   + (reduction != nullptr ? 40 : 0) + (sidechainBox != nullptr ? 0 : 0);

        for (int i = 0; i < controls.size(); ++i)
            if (isControlShown (i))
                w += controls[i]->getPreferredWidth();

        if (synthView || pages.getNumItems()>0) w = juce::jmax (w, pages.getNumItems()>0 ? 684 : 574);
        if (detail.getToggleState())
            return juce::jmax (w + 96, juce::jlimit (700, 1120, owner.viewport.getWidth() - 24));
        return juce::jmax (w, eqDisplay ? 610 : (owner.compactButton.getToggleState() ? 425 : 510));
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
            if (face != nullptr)
                g.setColour (face->header().back);
            g.fillRect (r.withHeight (face != nullptr && isFolded() ? r.getHeight() : 30.0f));

            if (face == nullptr)
            {
                g.setColour (Colours::line);
                g.fillRect (r.getX(), 30.0f, r.getWidth(), 1.0f);
            }
        }


        const bool on = ! effect || plugin->isEnabled();
        g.setColour (on ? Colours::outline : Colours::line);
        g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f);

        if (external == nullptr && face == nullptr)
        {
            g.setColour (landscape.ink);
            g.fillRect (1.0f, 9.0f, 2.0f, 12.0f);
        }

        if (! on && face == nullptr)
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
            g.setColour (face != nullptr ? face->header().ink.withAlpha (on ? 1.0f : 0.6f) : on ? Colours::text : Colours::textDim);
            g.setFont (face != nullptr ? title.getFont() : juce::Font (Fonts::ui (11.5f, true)));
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

        detail.setVisible (! folded && external == nullptr && kickView == nullptr && face == nullptr);
        open.setVisible (! folded && (external != nullptr || kickView != nullptr));
        change.setVisible (! folded && ! effect);

        for (int i = 0; i < controls.size(); ++i)
            controls[i]->setVisible (! folded && isControlShown (i));

        for (juce::Component* c : { (juce::Component*) eqDisplay.get(), (juce::Component*) reduction.get(), (juce::Component*) sidechainBox.get() })
            if (c != nullptr)
                c->setVisible (! folded);

        if (synthView) synthView->setVisible (! folded);
        if (kickView) kickView->setVisible (! folded);
        if (live) live->setVisible (! folded);
        if (face) face->setVisible (! folded);
        if (tuner != nullptr)
            tuner->setVisible (! folded);

        pages.setVisible (! folded && pages.getNumItems() > 0);
        loadSound.setVisible (pages.isVisible());
        expandOrigin.setVisible(pages.isVisible());
        presets.setVisible (pages.isVisible());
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

        if (external != nullptr || kickView != nullptr)
        {
            open.setBounds (bar.removeFromRight (48));
            bar.removeFromRight (4);
        }

        if (external == nullptr && kickView == nullptr && face == nullptr)
        {
            detail.setBounds (bar.removeFromRight (62));
            bar.removeFromRight (4);
        }
        if (pages.getNumItems() > 0)
        {
            pages.setBounds (bar.removeFromRight (104));
            presets.setBounds (bar.removeFromRight (98));
            loadSound.setBounds (bar.removeFromRight (54));
            expandOrigin.setBounds(bar.removeFromRight(62));
        }
        title.setBounds (bar);

        if (face != nullptr)
        {
            face->setBounds (getLocalBounds());
            return;
        }

        r.removeFromTop (8);
        if (external != nullptr) { info.setBounds (r); return; }
        if (kickView != nullptr) { kickView->setBounds (r.withTrimmedBottom (6)); return; }
        r.removeFromBottom (6);
        if (reduction) reduction->setBounds (r.removeFromRight (36));
        if (tuner) tuner->setBounds (r.removeFromLeft (r.getWidth() - 100));
        auto row = r.removeFromBottom (juce::jlimit (74, 106, r.getHeight()/2));
        if (eqDisplay) eqDisplay->setBounds (r.withTrimmedBottom (4));
        if (synthView) synthView->setBounds (r.withTrimmedBottom (4));
        if (live) live->setBounds (r.withTrimmedBottom (4));
        int spare = row.getWidth(), count = 0;
        for (int i = 0; i < controls.size(); ++i)
            if (isControlShown (i)) { spare -= controls[i]->getPreferredWidth(); ++count; }
        const int extra = juce::jmax (0, spare) / juce::jmax (1, count);
        for (int i = 0; i < controls.size(); ++i)
            if (isControlShown (i))
            {
                auto slot = row.removeFromLeft (controls[i]->getPreferredWidth() + extra);
                controls[i]->setBounds (slot.withSizeKeepingCentre (juce::jmin (slot.getWidth(), 156), slot.getHeight()));
            }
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

        if (synthView && synthView->isShowing()) synthView->tick();
        const bool moving = owner.motionButton.getToggleState();
        if (live && live->isShowing())
        {
            if (live->animated != moving) { live->animated = moving; live->repaint(); }
            live->tick();
        }
        if (face != nullptr && face->isShowing())
            face->tick (moving);
        if (tuner != nullptr)
            tuner->refresh();

        if (eqDisplay != nullptr && eqDisplay->isVisible())
            eqDisplay->refresh (moving);

        if (reduction != nullptr && reduction->isVisible())
            reduction->refresh();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        // En la cabecera (o plegada): plegar / desplegar. En el cuerpo de un plugin: abrir su ventana
        if (e.y < 30 || isFolded())
            return setFolded (! isFolded());

        if (dynamic_cast<fx::ImpulseEditor*> (plugin.get())) return open.triggerClick();
        if (open.isEnabled() && (external != nullptr || kickView != nullptr))
            plugin->showWindowExplicitly();
    }

    DeviceRack& owner;
    te::Plugin::Ptr plugin;
    bool effect;
    te::ExternalPlugin* external = nullptr;
    Skin landscape {};
    juce::TextButton detail { "Detail" };
    juce::ComboBox pages, presets;
    juce::TextButton expandOrigin {"Open"};
    std::unique_ptr<OriginWindow> originWindow;
    juce::TextButton loadSound { "Audio" };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label title, info;
    PearlPower power;
    HeaderButton left { "left" }, right { "right" }, remove { "close" };
    juce::TextButton open { "Open" }, change { "Change" };
    juce::OwnedArray<ParamControl> controls;
    std::unique_ptr<TunerDisplay> tuner;
    std::unique_ptr<EqDisplay> eqDisplay;
    std::unique_ptr<faces::Face> face;              // la cara propia de un efecto (si no tiene, el panel general)
    std::unique_ptr<LivePlot> live;
    std::unique_ptr<SynthView> synthView;
    std::unique_ptr<juce::Component> kickView;      // la vista propia de Kickopotamus, Suricaja, Percuspín o Grillo
    int kickViewWidth = 560;
    std::unique_ptr<ReductionMeter> reduction;
    std::unique_ptr<juce::ComboBox> sidechainBox;
};

//==============================================================================
DeviceRack::DeviceRack (AudioEngine& a, juce::MidiKeyboardComponent* keyboard)
    : audio (a), computerKeyboard (keyboard)
{
    header.setFont (juce::Font (Fonts::ui (11.0f, true)));
    header.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (header);

    addButton.setTooltip (txt ("Add a pre-fader effect"));
    addButton.setWantsKeyboardFocus (false);
    addButton.onClick = [this] { showAddMenu(); };
    addAndMakeVisible (addButton);

    motionButton.setClickingTogglesState (true);
    motionButton.setToggleState (true, juce::dontSendNotification);
    motionButton.setWantsKeyboardFocus (false);
    motionButton.setTooltip (txt ("Animate the display with audio. Controls remain editable when paused."));
    motionButton.onClick = [this]
    {
        for (auto* box : boxes) box->sync();
        repaint();
    };
    addAndMakeVisible (motionButton);
    compactButton.setClickingTogglesState (true);
    compactButton.setWantsKeyboardFocus (false);
    compactButton.setTooltip (txt ("Show the first three controls. EQ keeps its active band."));
    compactButton.onClick = [this]
    {
        layoutBoxes();
        for (auto* box : boxes)
            box->resized();
    };
    addAndMakeVisible (compactButton);

    backButton.setButtonText (txt ("Show Track"));
    backButton.setTooltip (txt ("Back to Selected Track Devices"));
    backButton.setWantsKeyboardFocus (false);
    backButton.onClick = [this] { audio.selectTrack (audio.getSelectedTrack()); };
    addChildComponent (backButton);

    viewport.setViewedComponent (&content, false);
    viewport.setScrollBarsShown (true, true);
    addAndMakeVisible (viewport);

    rebuild();
    startTimerHz (25);
}

DeviceRack::~DeviceRack()
{
    stopTimer();
}

void DeviceRack::clear()
{
    reverbs.clear();
    floatingInstruments.clear();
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
    // Keep the controls and preset callback alive with their floating editor.
    for(int i=boxes.size();--i>=0;)
    {
        auto* box=boxes[i];
        if(box->originWindow && box->originWindow->isVisible())
        {
            content.removeChildComponent(box);
            floatingInstruments.add(boxes.removeAndReturn(i));
        }
    }
    boxes.clear();
    pruneFloatingInstruments();
    backButton.setVisible (master);

    auto* list = getTargetList();
    auto* track = audio.getSelectedTrack();

    if (master)
        header.setText (txt ("Master · Output Effects"), juce::dontSendNotification);
    else if (track != nullptr)
    {
        const auto kind = AudioEngine::getTrackKind (*track);
        header.setText (track->getName() + (kind == AudioEngine::TrackKind::audio ? txt ("  ·  audio track")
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
            {
                Box* existing=nullptr;
                for(int i=0;i<floatingInstruments.size();++i)
                {
                    if(floatingInstruments[i]->plugin.get()==inst)
                    {
                        existing=floatingInstruments.removeAndReturn(i);
                        break;
                    }
                }
                content.addAndMakeVisible(boxes.add(existing?existing:new Box(*this,*inst,false)));
            }

        for (auto* e : AudioEngine::getEffects (*list))
            content.addAndMakeVisible (boxes.add (new Box (*this, *e, true)));
    }

    addButton.setEnabled (list != nullptr);
    resized();
}

namespace
{
    constexpr int externalBase = 1000, scanItem = 999, valleySynthItem = 998, kickItem = 997, originItem = 996, graniteItem = 995, origin2Item = 990, chameleonItem = 989;

    /** Plugins agrupados por fabricante (ids externalBase + índice). */
    juce::PopupMenu externalMenu (const juce::Array<juce::PluginDescription>& list)
    {
        juce::PopupMenu m;

        if (list.isEmpty())
        {
            m.addItem (-1, txt ("(No plug-ins yet. Run a scan.)"), false);
            return m;
        }

        juce::PopupMenu sub;
        juce::String maker;

        for (int i = 0; i < list.size(); ++i)
        {
            const auto& d = list.getReference (i);
            auto name = d.manufacturerName.isNotEmpty() ? d.manufacturerName : txt ("Unknown Vendor");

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

    constexpr int grilloItem = 994, cajaItem = 993, percuItem = 992;
}

void DeviceRack::showAddMenu()
{
    showAddMenuAt (addButton);
}

void DeviceRack::showAddMenuAt (juce::Component& target)
{
    juce::PopupMenu m;
    const auto& types = fx::getEffectTypes();

    for (int group = 0; group < (int) fx::EffectFamily::count; ++group)
    {
        const auto family = (fx::EffectFamily) group;
        juce::PopupMenu submenu;

        for (size_t i = 0; i < types.size(); ++i)
            if (types[i].family == family)
                submenu.addItem ((int) i + 1, types[i].name);

        if (submenu.getNumItems() > 0)
            m.addSubMenu (fx::effectFamilyName (family), submenu);
    }

    auto externals = audio.getExternalPlugins (false);
    m.addSeparator();
    m.addSubMenu (txt ("External Plug-ins (VST3)"), externalMenu (externals));
    m.addItem (scanItem, txt ("Scan for Plug-ins..."));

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
    m.addItem (valleySynthItem, txt ("Valley S Synth"));
    m.addItem (originItem, "ORIGIN");
    m.addItem (origin2Item, origin2::Origin2::getPluginName());
    m.addItem (chameleonItem, "Chameleon (Sampler)");
    m.addItem (graniteItem, "Granite");
    m.addItem (kickItem, txt ("Kickopotamus (Kicks)"));
    m.addItem (cajaItem, txt ("Suricaja (Snares)"));
    m.addItem (percuItem, txt ("Percuspín (Percussion)"));
    m.addItem (grilloItem, "Grillo (Drum Machine & Sampler)");
    m.addSeparator();
    m.addSubMenu (txt ("External Instruments (VST3)"), externalMenu (instruments));
    m.addItem (scanItem, txt ("Scan for Plug-ins..."));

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
        else if (r == originItem || r == graniteItem)
            p = audio.setNativeInstrument (*t, r == originItem ? "valleyOrigin" : granite::Granite::xmlTypeName);
        else if (r == origin2Item)
            p = audio.setNativeInstrument (*t, origin2::Origin2::xmlTypeName);
        else if (r == chameleonItem)
            p = audio.setNativeInstrument (*t, chameleon::Chameleon::xmlTypeName);
        else if (r == kickItem)
            p = audio.setNativeInstrument (*t, kick::Kickopotamus::xmlTypeName);
        else if (r == cajaItem)
            p = audio.setNativeInstrument (*t, kick::Suricaja::xmlTypeName);
        else if (r == percuItem)
            p = audio.setNativeInstrument (*t, percu::Percuspin::xmlTypeName);
        else if (r == grilloItem)
            p = audio.setNativeInstrument (*t, grillo::Grillo::xmlTypeName);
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
    const int h = juce::jmax (222, viewport.getMaximumVisibleHeight());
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
    motionButton.setBounds (top.removeFromRight (108));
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

void DeviceRack::pruneFloatingInstruments()
{
    if (! reverbs.isEmpty())
    {
        const auto plugins = te::getAllPlugins (audio.getEdit(), false);
        for (int i = reverbs.size(); --i >= 0;)
        {
            auto* w = static_cast<EstuarioWindow*> (reverbs[i]);
            if (! w->isVisible() || ! plugins.contains (w->keep.get())) reverbs.remove (i);
        }
    }
    if(floatingInstruments.isEmpty())return;
    const auto tracks=audio.getTracks();
    for(int i=floatingInstruments.size();--i>=0;)
    {
        auto* box=floatingInstruments[i];
        const bool present=std::any_of(tracks.begin(),tracks.end(),[box](auto* track)
        {
            return AudioEngine::getInstrumentOf(*track)==box->plugin.get();
        });
        if(!present || !box->originWindow->isVisible())floatingInstruments.remove(i);
    }
}

void DeviceRack::timerCallback()
{
    pruneFloatingInstruments();
    if (! isShowing())
        return;

    // Cambios que no pasan por aquí (deshacer, abrir otro proyecto): se rehace la fila
    if (auto* list = getTargetList())
    {
        auto effects = AudioEngine::getEffects (*list);
        int n = 0;

        for (auto* b : boxes)
            if (b->effect)
                if (n < 0 || n >= effects.size() || effects[n++] != b->plugin.get())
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

    const auto visible = viewport.getViewArea();
    for (auto* b : boxes)
        if (visible.intersects (b->getBounds()) && ! b->isFolded())
            b->sync();
}

#include "OriginValidation.inc"
#include "OriginProbe.inc"
}
