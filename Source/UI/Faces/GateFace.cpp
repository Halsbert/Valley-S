// Gate: un instrumento de medida. La pantalla enseña en gris lo que entra y en verde lo que pasa, y las dos líneas (dónde
// se abre y dónde se cierra) se arrastran ahí mismo.
#include "Face.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    enum { threshold, giveBack, attack, hold, release, floorLevel, flip };
    const juce::Colour ink { 0xff1f2020 }, light { 0xfff3f1e6 }, glassInk { 0xffdee8e2 };

    juce::Font words (float size, bool bold = false)    { return sized ("Arial", bold ? "Bold" : "Regular", size); }
}

class GateFace final  : public Face
{
public:
    GateFace (AudioEngine& a, fx::Effect& e)
        : Face (a, e), matt (BinaryData::mando_mate_png, BinaryData::mando_mate_pngSize),
          scene (a, e, "Pantalla", txt ("Arrastra las líneas: la de arriba es el umbral; la de abajo, dónde se cierra (Retorno)"))
    {
        const std::pair<int, const char*> order[] = { { threshold, "Umbral" }, { giveBack, "Retorno" }, { floorLevel, "Suelo" }, { attack, "Ataque" }, { hold, "Mantener" }, { release, "Liberación" } };
        for (auto [index, name] : order)
            dial (index, txt (name), [this] (juce::Graphics& g, Dial& d)
            {
                paintKnob (g, d, { matt, words, ink, juce::Colour (0xfff1efe8), ink.withAlpha (0.17f), ink, 50.0f });
            });
        dials[1]->setTooltip (txt ("Cuánto por debajo del umbral se cierra: evita que tiemble"));
        dials[2]->setTooltip (txt ("Lo que se deja oír con la puerta cerrada"));

        auto& p = picker (flip, "Invertir");
        p.setTooltip (txt ("Deja pasar lo que queda por debajo del umbral, y corta lo demás"));
        p.cell = [&p] (int i) { return i == 0 ? p.getLocalBounds().toFloat() : juce::Rectangle<float>(); };
        p.draw = [&p] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool, bool over)
        {
            if (i == 0) lamp (g, { 12.0f, r.getCentreY() }, p.link.choice() == 1, "Invertir", over);
        };

        scene.axes = [this] (juce::Point<float> at)
        {
            const float y = at.y + (float) scene.getY(), perDb = 1.0f / (toY (-1.0f) - toY (0.0f));
            const float open = std::abs (y - toY (v (threshold))), close = std::abs (y - toY (closing()));
            const bool lower = close < 9.0f && close < open;
            return std::pair { DragArea::Axis(), lower ? DragArea::Axis { giveBack, -perDb / 24.0f } : DragArea::Axis { threshold, perDb / 80.0f } };
        };
        addAndMakeVisible (scene);
    }

    Header header() const override                  { return { juce::Colour (0xffc9c4b9), ink, words (14.5f, true) }; }
    int idealWidth (bool compact) const override    { return compact ? 540 : 660; }

    void resized() override
    {
        const bool narrow = getWidth() < 610;
        screen = { narrow ? 12.0f : 20.0f, 46.0f, narrow ? 276.0f : 356.0f, (float) getHeight() - 66.0f };
        scene.setBounds (screen.toNearestInt());
        auto r = getLocalBounds().withTrimmedTop (headerHeight + 4).withTrimmedBottom (6).withTrimmedLeft ((int) screen.getRight() + (narrow ? 10 : 14)).withTrimmedRight (narrow ? 8 : 12);
        const int row = juce::jmin (122, (r.getHeight() - 28) / 2), column = r.getWidth() / 3;
        r = r.withSizeKeepingCentre (r.getWidth(), row * 2 + 28);
        for (int i = 0; i < 6; ++i)
            dials[i]->setBounds (juce::Rectangle<int> (column, row).translated (r.getX() + column * (i % 3), r.getY() + row * (i / 3)));
        const auto foot = r.removeFromBottom (26);
        openLamp = { (float) foot.getX() + 24.0f, (float) foot.getCentreY() };
        pickers[0]->setBounds (foot.withTrimmedLeft (12 + (narrow ? 96 : 100)).withWidth (92));
    }

    void animate (bool fresh, bool changed) override
    {
        const auto& d = effect.displayState();
        const bool was = open;
        open = signal.live && animated && d.motion.load() > 0.5f;
        if (fresh || changed) repaint (scene.getBounds());
        if (was != open) repaint (juce::Rectangle<float> (110.0f, 30.0f).withCentre (openLamp.translated (30.0f, 0.0f)).toNearestInt());
    }

    void renderBackground (int width, int height, float s) override
    {
        base = px::blank (width, height);
        px::shade (base, s, getLocalBounds().toFloat(), [] (float x, float y, px::Layer& c, int i, int j)
        {
            const float l = (1.05f - 0.17f * std::hypot (x - 170.0f, y + 30.0f) / 620.0f), dim = y < (float) headerHeight ? 0.955f : 1.0f;
            const float n = (px::hash (i, j) - 0.5f) * 3.0f + 3.4f * (px::noise (x * 1.1f, y * 1.1f) - px::noise (x * 1.1f + 0.5f, y * 1.1f + 0.7f));
            c.over ((213.0f * l + n) * dim, (208.0f * l + n) * dim, (196.0f * l + n) * dim, 1.0f);
        });
        px::shade (base, s, screen.expanded (6.0f), [this] (float x, float y, px::Layer& c, int, int)
        {
            const float d = px::toEdge (x, y, screen, 7.0f);
            if (d > 0.0f)
            {
                const float t = std::exp (-d / 1.4f), up = px::smooth (screen.getBottom(), screen.getY(), y);
                c.dark (0.42f * t * up);
                c.over (255.0f, 255.0f, 252.0f, 0.55f * t * (1.0f - up));
                return;
            }
            const float v = (1.0f - 0.35f * (y - screen.getY()) / screen.getHeight()) * (1.0f - 0.5f * std::exp (d / 6.0f) * px::smooth (screen.getY() + 60.0f, screen.getY(), y));
            c.over (24.0f * v, 27.0f * v, 27.0f * v, px::clamp (-d * 1.6f));
        });

        juce::Graphics g (base);
        g.addTransform (juce::AffineTransform::scale (s));
        g.setColour (juce::Colours::black.withAlpha (0.13f));
        g.fillRect (0.0f, 29.6f, (float) getWidth(), 0.8f);
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        g.fillRect (0.0f, 30.4f, (float) getWidth(), 0.8f);
        for (int d = 0; d >= -80; d -= 20)
        {
            const float y = toY ((float) d);
            g.setColour (glassInk.withAlpha (0.09f));
            g.fillRect (from(), y - 0.4f, to() - from(), 0.8f);
            write (g, d == 0 ? juce::String ("0") : txt ("−") + juce::String (-d), { from() - 10.0f, y + 4.0f }, words (11.0f), glassInk.withAlpha (0.55f), juce::Justification::right);
        }
    }

    void draw (juce::Graphics& g) override
    {
        g.setOpacity (1.0f);
        g.drawImage (base, getLocalBounds().toFloat());
        drawTrace (g);

        const auto line = [&] (float db, const juce::String& name, float alpha, bool broken)
        {
            const float y = toY (juce::jmax (-80.0f, db)), x = to() + 4.0f;
            g.setColour (light.withAlpha (alpha));
            if (broken)
            {
                const float dash[] = { 3.0f, 3.0f };
                g.drawDashedLine ({ from(), y, x, y }, dash, 2, 1.1f);
            }
            else g.fillRect (from(), y - 0.55f, x - from(), 1.1f);
            juce::Path arrow;
            arrow.addTriangle (x, y, x + 6.0f, y - 4.0f, x + 6.0f, y + 4.0f);
            g.fillPath (arrow);
            write (g, name + txt (" −") + juce::String (juce::roundToInt (-db)), { x + 11.0f, y + 4.0f }, words (11.5f), light.withAlpha (alpha));
        };
        // Si van muy juntas, la de cierre baja su letra lo justo para no pisar la otra
        const float opens = v (threshold), closes = closing(), apart = toY (closes) - toY (opens);
        line (opens, "Abre", 1.0f, false);
        if (apart > 11.0f) line (closes, "Cierra", 0.66f, true);
        else
        {
            const float dash[] = { 3.0f, 3.0f }, y = toY (juce::jmax (-80.0f, closes));
            g.setColour (light.withAlpha (0.66f));
            g.drawDashedLine ({ from(), y, to() + 4.0f, y }, dash, 2, 1.1f);
            write (g, txt ("Cierra −") + juce::String (juce::roundToInt (-closes)), { to() + 15.0f, toY (opens) + 17.0f }, words (11.5f), light.withAlpha (0.66f));
        }

        // El cristal, con un reflejo en diagonal
        juce::Path pane, sheen;
        pane.addRoundedRectangle (screen, 7.0f);
        const float lean = screen.getHeight() * 0.55f;
        sheen.startNewSubPath (screen.getTopLeft());
        sheen.lineTo (screen.getX() + screen.getWidth() * 0.62f, screen.getY());
        sheen.lineTo (screen.getX() + screen.getWidth() * 0.62f - lean, screen.getBottom());
        sheen.lineTo (screen.getBottomLeft());
        sheen.closeSubPath();
        {
            juce::Graphics::ScopedSaveState save (g);
            g.reduceClipRegion (pane);
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.055f), screen.getTopLeft(), juce::Colours::white.withAlpha (0.016f), screen.getCentre(), false));
            g.fillPath (sheen);
        }
        lamp (g, openLamp, open, "Abierta", false);
    }

private:
    float from() const              { return screen.getX() + 44.0f; }
    float to() const                { return screen.getRight() - 82.0f; }
    float toY (float db) const      { return screen.getY() + 16.0f - db / 80.0f * (screen.getHeight() - 34.0f); }
    float closing() const           { return v (threshold) - v (giveBack); }

    static void lamp (juce::Graphics& g, juce::Point<float> c, bool on, const juce::String& name, bool over)
    {
        drawLamp (g, c, 4.5f, on, juce::Colour (0xffd8ffe2), juce::Colour (0xff3f8f5c));
        write (g, name, c.translated (13.0f, 4.5f), words (13.0f), over ? juce::Colours::black : ink);
    }

    void drawTrace (juce::Graphics& g)
    {
        // El efecto deja un punto cada 12 ms en un anillo de 256
        const auto& d = effect.displayState();
        const auto last = d.scopePos.load (std::memory_order_acquire);
        constexpr float step = 1.5f;
        const int n = juce::jmin (250, (int) ((to() - from()) / step), (int) juce::jmin (250u, last));
        if (n < 2) return;
        const float right = to(), bottom = toY (-80.0f);
        const auto make = [&] (int which, bool closed)
        {
            juce::Path p;
            const float left = right - step * (float) (n - 1);
            if (closed) p.startNewSubPath (left, bottom);
            for (int i = 0; i < n; ++i)
            {
                const float level = d.oscTrace[which][(last - (unsigned) (n - i)) & 255u].load (std::memory_order_relaxed);
                const juce::Point<float> at { left + step * (float) i, toY (juce::jlimit (-81.0f, 0.0f, juce::Decibels::gainToDecibels (level, -100.0f))) };
                i == 0 && ! closed ? p.startNewSubPath (at) : p.lineTo (at);
            }
            if (closed) { p.lineTo (right, bottom); p.closeSubPath(); }
            return p;
        };

        juce::Graphics::ScopedSaveState save (g);
        g.reduceClipRegion (juce::Rectangle<float>::leftTopRightBottom (from(), screen.getY(), right, bottom).getSmallestIntegerContainer());
        const juce::Colour grey (0xffc8d6ce), green (0xff96e2b2);
        g.setColour (grey.withAlpha (0.13f));
        g.fillPath (make (0, true));
        g.setColour (grey.withAlpha (0.36f));
        g.strokePath (make (0, false), juce::PathStrokeType (1.0f));
        g.setGradientFill (juce::ColourGradient (green.withAlpha (0.46f), 0.0f, toY (0.0f), juce::Colour (0xff6ebe8c).withAlpha (0.10f), 0.0f, bottom, false));
        g.fillPath (make (1, true));
        const auto passed = make (1, false);
        for (auto [width, alpha] : { std::pair<float, float> { 6.0f, 0.10f }, { 3.6f, 0.16f } })
        {
            g.setColour (green.withAlpha (alpha));
            g.strokePath (passed, juce::PathStrokeType (width, juce::PathStrokeType::curved));
        }
        g.setColour (juce::Colour (0xffd9f7e3));
        g.strokePath (passed, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved));
    }

    px::Sprite matt;
    DragArea scene;
    juce::Rectangle<float> screen { 0, 0, 200, 100 };
    juce::Point<float> openLamp;
    juce::Image base;
    bool open = false;
};

std::unique_ptr<Face> createGate (AudioEngine& a, fx::Effect& e)    { return std::make_unique<GateFace> (a, e); }
}
