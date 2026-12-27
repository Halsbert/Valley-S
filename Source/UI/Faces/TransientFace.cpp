// Transient: un aparato de masterización con dos mandos grandes, el ataque y la cola. El arco brillante de cada uno es lo
// que está actuando en ese momento; en el centro, un golpe antes y después, con la misma cuenta que el efecto.
#include "Face.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    enum { attack, tail, speed, output, mix };
    const juce::Colour ink { 0xffe8ecf0 }, faint { 0xffd6dee7 }, copper { 0xffe59a62 }, bright { 0xffffc08c };
    constexpr float quarter = 2.356194f;       // tres cuartos de media vuelta: el recorrido a cada lado

    juce::Font words (float size, bool bold = false)    { return sized ("Leelawadee UI", bold ? "Bold" : "Regular", size); }
}

class TransientFace final  : public Face
{
public:
    TransientFace (AudioEngine& a, fx::Effect& e)
        : Face (a, e), graphite (BinaryData::mando_grafito_png, BinaryData::mando_grafito_pngSize),
          scene (a, e, "Golpe", txt ("Arrastra: arriba y abajo, el Ataque; a los lados, la Cola"))
    {
        dial (attack, "Ataque", [this] (juce::Graphics& g, Dial& d) { large (g, d, acting[0]); }).setTooltip (txt ("Más o menos golpe al principio de cada sonido"));
        dial (tail, "Cola", [this] (juce::Graphics& g, Dial& d) { large (g, d, acting[1]); }).setTooltip (txt ("Alarga o recorta lo que queda sonando"));
        for (auto [index, name, from] : { std::tuple<int, const char*, float> { speed, "Velocidad", 0.0f }, { output, "Salida", 24.0f / 36.0f }, { mix, "Mezcla", 0.0f } })
            dial (index, name, [this, from = from] (juce::Graphics& g, Dial& d)
            {
                paintKnob (g, d, { graphite, words, ink, juce::Colour (0xfff4f1ea), juce::Colour (0x8c080b0f), copper, 38.0f, from });
            });
        dials[2]->setTooltip (txt ("Lo que dura un golpe: corta para hi-hats, larga para bombos"));

        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { tail, 0.6f / (float) scene.getWidth() }, DragArea::Axis { attack, 0.6f / (float) scene.getHeight() } }; };
        addAndMakeVisible (scene);
    }

    Header header() const override                  { return { juce::Colour (0xff1d252f), ink, words (14.5f, true) }; }
    int idealWidth (bool compact) const override    { return compact ? 520 : 640; }

    void resized() override
    {
        const bool narrow = getWidth() < 580;
        auto r = getLocalBounds().withTrimmedTop (headerHeight + 2).withTrimmedBottom (4).reduced (narrow ? 6 : 14, 0);
        r = r.withSizeKeepingCentre (r.getWidth(), juce::jmin (r.getHeight(), 330));
        const int wide = narrow ? 150 : 180, high = juce::jmin (r.getHeight(), 236);
        dials[0]->setBounds (r.removeFromLeft (wide).withSizeKeepingCentre (wide, high));
        dials[1]->setBounds (r.removeFromRight (wide).withSizeKeepingCentre (wide, high));
        r.reduce (narrow ? 4 : 14, 0);
        auto low = r.removeFromBottom (juce::jlimit (74, 88, r.getHeight() * 2 / 5));
        const int column = low.getWidth() / 3;
        for (int i = 2; i < 5; ++i) dials[i]->setBounds (low.removeFromLeft (column));
        r.removeFromTop (14);
        r.removeFromBottom (8);
        scene.setBounds (r);
        sound = {};
    }

    void animate (bool, bool changed) override
    {
        const bool on = signal.live && animated;
        const auto& d = effect.displayState();
        // Con 12 dB de golpe (o de cola) actúa del todo
        const float now[] = { on ? juce::jlimit (0.0f, 1.0f, d.motion.load() / 12.0f) : 0.0f, on ? juce::jlimit (0.0f, 1.0f, d.secondary.load() / 12.0f) : 0.0f };
        for (int i = 0; i < 2; ++i)
        {
            const float was = acting[i];
            acting[i] = now[i] > was ? now[i] : now[i] + (was - now[i]) * 0.72f;
            if (acting[i] < 0.005f) acting[i] = 0.0f;
            if (acting[i] != was) dials[i]->repaint();
        }
        if (changed) repaint();
    }

    void renderBackground (int width, int height, float s) override
    {
        base = px::blank (width, height);
        const float middle = (float) getWidth() * 0.5f;
        px::shade (base, s, getLocalBounds().toFloat(), [middle] (float x, float y, px::Layer& c, int i, int j)
        {
            const float l = 1.25f - 0.72f * juce::jmin (1.2f, std::hypot (x - middle, y - 20.0f) / 430.0f), dim = y < (float) headerHeight ? 0.80f : 1.0f;
            const float n = (px::hash (i, j) - 0.5f) * 3.2f + 2.6f * (px::noise (x * 1.2f, y * 1.2f) - px::noise (x * 1.2f + 0.5f, y * 1.2f + 0.7f));
            c.over ((33.0f * l + n) * dim, (41.0f * l + n) * dim, (52.0f * l + n) * dim, 1.0f);
        });
        juce::Graphics g (base);
        g.addTransform (juce::AffineTransform::scale (s));
        g.setColour (juce::Colours::white.withAlpha (0.055f));
        g.fillRect (0.0f, (float) headerHeight, (float) getWidth(), 1.0f);
    }

    void draw (juce::Graphics& g) override
    {
        g.setOpacity (1.0f);
        g.drawImage (base, getLocalBounds().toFloat());

        if (const std::array<float, 5> wanted { v (attack), v (tail), v (speed), v (output), v (mix) }; wanted != sound) { sound = wanted; strike(); }

        const auto r = scene.getBounds().toFloat();
        g.setColour (ink.withAlpha (0.16f));
        g.fillRect (r.getX(), r.getBottom(), r.getWidth(), 1.0f);
        auto area = after;
        area.lineTo (r.getBottomRight());
        area.lineTo (r.getBottomLeft());
        area.closeSubPath();
        g.setGradientFill (juce::ColourGradient (copper.withAlpha (0.34f), 0.0f, r.getY(), copper.withAlpha (0.02f), 0.0f, r.getBottom(), false));
        g.fillPath (area);
        juce::Path dashed;
        const float dash[] = { 2.0f, 3.0f };
        juce::PathStrokeType (1.1f).createDashedStroke (dashed, before, dash, 2);
        g.setColour (ink.withAlpha (0.55f));
        g.fillPath (dashed);
        g.setColour (bright);
        g.strokePath (after, juce::PathStrokeType (1.8f, juce::PathStrokeType::curved));

        const float right = r.getRight(), y = r.getY() + 12.0f;
        const auto font = words (12.0f);
        write (g, "Sale", { right - 2.0f, y }, font, bright, juce::Justification::right);
        g.setColour (bright);
        g.fillRect (right - 47.0f, y - 4.9f, 16.0f, 1.8f);
        write (g, "Entra", { right - 64.0f, y }, font, ink.withAlpha (0.62f), juce::Justification::right);
        g.setColour (ink.withAlpha (0.62f));
        g.drawDashedLine ({ right - 114.0f, y - 4.0f, right - 97.0f, y - 4.0f }, dash, 2, 1.1f);
    }

private:
    void large (juce::Graphics& g, Dial& d, float now)
    {
        auto r = d.getLocalBounds().toFloat();
        const auto low = r.removeFromBottom (44.0f);
        const float size = juce::jlimit (50.0f, 124.0f, juce::jmin (r.getWidth(), r.getHeight()) - 44.0f), amount = v (d.link.index) / 100.0f;
        const auto c = r.getCentre();
        for (int i = -10; i <= 10; ++i)
        {
            const bool major = i % 5 == 0;
            const float a = quarter * (float) i / 10.0f, from = size * 0.5f + 14.0f;
            g.setColour (ink.withAlpha (major ? 0.85f : 0.36f));
            g.drawLine (juce::Line<float> (c.getPointOnCircumference (from, a), c.getPointOnCircumference (from + (major ? 7.0f : 4.0f), a)), major ? 1.5f : 1.0f);
        }
        const auto arc = [&] (float a, float b, juce::Colour colour, float width)
        {
            juce::Path p;
            p.addCentredArc (c.x, c.y, size * 0.5f + 8.0f, size * 0.5f + 8.0f, 0.0f, juce::jmin (a, b), juce::jmax (a, b), true);
            g.setColour (colour);
            g.strokePath (p, juce::PathStrokeType (width));
        };
        arc (-quarter, quarter, juce::Colour (0x99080b0f), 2.0f);
        if (amount != 0.0f) arc (0.0f, quarter * amount, copper.withAlpha (d.isHot() ? 0.85f : 0.58f), 2.0f);
        if (const float lit = quarter * amount * now; std::abs (lit) > 0.01f)
        {
            for (float w : { 10.0f, 7.0f, 4.5f }) arc (0.0f, lit, copper.withAlpha (0.14f), w);
            arc (0.0f, lit, bright, 2.4f);
        }

        const float whole = size / 0.70f, a = quarter * amount;
        graphite.draw (g, juce::Rectangle<float> (whole, whole).withCentre (c));
        const auto top = c.translated (0.0f, -size * 0.03f);
        juce::Path line;
        line.startNewSubPath (top.getPointOnCircumference (size * 0.286f, a));
        line.lineTo (top.getPointOnCircumference (size * 0.41f, a));
        g.setColour (juce::Colour (0xfff4f1ea));
        g.strokePath (line, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const int percent = juce::roundToInt (amount * 100.0f);
        const auto text = (percent > 0 ? juce::String ("+") : percent < 0 ? txt ("−") : juce::String()) + juce::String (std::abs (percent)) + " %";
        write (g, text, { c.x, low.getY() + 20.0f }, sized ("Leelawadee UI", "Semilight", 21.0f), ink, juce::Justification::horizontallyCentred);
        write (g, d.getName(), { c.x, low.getY() + 38.0f }, words (13.0f), faint.withAlpha (0.68f), juce::Justification::horizontallyCentred);
    }

    /** Un golpe de prueba por la misma cuenta que el efecto (MixEffects.inc). */
    void strike()
    {
        constexpr double rate = 8000.0;
        constexpr int length = 4480;
        const auto pole = [] (double ms) { return (float) (1.0 - std::exp (-1.0 / (ms * 0.001 * rate))); };
        const auto apart = [] (float a, float b) { return juce::jmax (0.0f, 20.0f * std::log10 (juce::jmax (1.0e-6f, a) / juce::jmax (1.0e-6f, b))); };
        const float fast = pole (0.5), slow = pole (sound[2]), shorter = pole (sound[2] * 1.5), longer = pole (sound[2] * 10.0), smoothing = pole (1.0);
        const float out = juce::Decibels::decibelsToGain (sound[3]), wet = sound[4] / 100.0f;
        float e1 = 0, e2 = 0, e3 = 0, e4 = 0, db = 0, top = 0.7f;
        std::vector<std::pair<float, float>> points;

        for (int i = 0; i < length; ++i)
        {
            const float t = (float) (i / rate) - 0.03f, x = t < 0.0f ? 0.0f : 0.52f * (1.0f - std::exp (-t / 0.0012f)) * (0.45f * std::exp (-t / 0.018f) + 0.55f * std::exp (-t / 0.13f));
            e1 += (x - e1) * (x > e1 ? fast : longer);
            e2 += (x - e2) * (x > e2 ? slow : longer);
            e3 += (x - e3) * (x > e3 ? fast : shorter);
            e4 += (x - e4) * (x > e4 ? fast : longer);
            db += (juce::jlimit (-24.0f, 24.0f, sound[0] * 0.008f * apart (e1, e2) + sound[1] * 0.006f * apart (e4, e3)) - db) * smoothing;
            const float y = x * (1.0f - wet + juce::Decibels::decibelsToGain (db) * out * wet);
            top = juce::jmax (top, y);
            if (i % 8 == 0) points.push_back ({ x, y });
        }

        const auto r = scene.getBounds().toFloat();
        before.clear();
        after.clear();
        for (size_t i = 0; i < points.size(); ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / (float) (points.size() - 1);
            const auto at = [&] (float level) { return juce::Point<float> (x, r.getBottom() - std::sqrt (level / top) * (r.getHeight() - 6.0f)); };
            if (i == 0) { before.startNewSubPath (at (points[i].first)); after.startNewSubPath (at (points[i].second)); }
            else        { before.lineTo (at (points[i].first)); after.lineTo (at (points[i].second)); }
        }
    }

    px::Sprite graphite;
    DragArea scene;
    juce::Image base;
    juce::Path before, after;
    std::array<float, 5> sound {};
    float acting[2] {};
};

std::unique_ptr<Face> createTransient (AudioEngine& a, fx::Effect& e)   { return std::make_unique<TransientFace> (a, e); }
}
