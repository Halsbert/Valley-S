// Limiter: un tubo de vidrio con mercurio y un tope de acero. El mercurio sube con la señal hasta el tope (el techo) y lo
// que sobra pasa al otro lado, en rojo: es lo que se está reduciendo.
#include "Face.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    enum { gain, ceiling, release, lookahead };
    const juce::Colour ink { 0xff1d2022 }, red { 0xffc3261d };
    constexpr float outer = 21.0f, inner = 15.5f, stopHalf = 9.0f;      // el tubo por fuera y por dentro, y el medio ancho del tope

    juce::Font words (float size, bool bold = false)    { return sized ("Segoe UI", bold ? "Semibold" : "Regular", size); }
}

class LimiterFace final  : public Face
{
public:
    LimiterFace (AudioEngine& a, fx::Effect& e)
        : Face (a, e), black (BinaryData::mando_negro_png, BinaryData::mando_negro_pngSize),
          scene (a, e, "Tubo", txt ("Arrastra: a los lados, el Techo; arriba y abajo, la Ganancia"))
    {
        for (auto [index, name] : { std::pair<int, const char*> { gain, "Ganancia" }, { ceiling, "Techo" }, { release, "Liberación" } })
            dial (index, txt (name), [this] (juce::Graphics& g, Dial& d)
            {
                paintKnob (g, d, { black, words, ink, juce::Colour (0xfff4f4f2), ink.withAlpha (0.22f), ink, 64.0f });
            });

        auto& p = picker (lookahead, txt ("Anticipación"));
        p.setTooltip (txt ("Cuánto ve venir los picos: más, más suave"));
        p.cell = [&p] (int i) { const float x[] = { 0.0f, 34.0f, 58.0f, 82.0f }; return juce::Rectangle<float> (x[i], 0.0f, x[i + 1] - x[i], (float) p.getHeight()); };
        p.draw = [&p] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
        {
            const auto text = p.link.spec().choices[i].upToFirstOccurrenceOf (" ", false, false);
            const auto font = words (18.0f, chosen);
            write (g, text, { r.getX() + 3.0f, 19.0f }, font, chosen || over ? ink : ink.withAlpha (0.52f));
            if (! chosen) return;
            g.setColour (red);
            g.fillRect (r.getX() + 2.0f, 24.0f, juce::GlyphArrangement::getStringWidth (font, text) + 2.0f, 2.0f);
        };

        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { ceiling, 1.0f / (toX (0.0f) - toX (-24.0f)) }, DragArea::Axis { gain, 1.0f / 150.0f } }; };
        addAndMakeVisible (scene);
    }

    Header header() const override                  { return { juce::Colour (0xffbcbdbe), ink, words (15.0f, true) }; }
    int idealWidth (bool compact) const override    { return compact ? 500 : 600; }

    void resized() override
    {
        const bool narrow = getWidth() < 550;
        const float side = narrow ? 18.0f : 30.0f;
        const int high = juce::jlimit (72, 144, getHeight() - 150);
        const float spare = (float) (getHeight() - 150 - high) * 0.5f;
        tube = { side, 84.0f + spare * 0.7f - outer, (float) getWidth() - 2.0f * side, outer * 2.0f };
        scene.setBounds (tube.expanded (0.0f, 16.0f).withTrimmedBottom (-10.0f).toNearestInt());
        juce::Rectangle<int> r (narrow ? 8 : 14, (int) (142.0f + spare * 1.2f), getWidth() - (narrow ? 16 : 28), high);
        const int column = narrow ? 84 : 104;
        for (auto* d : dials) d->setBounds (r.removeFromLeft (column));
        r.removeFromLeft (narrow ? 14 : 22);
        pickers[0]->setBounds (r.getX(), r.getCentreY() - 14, 84, 30);
        number = { (float) r.getRight() - (narrow ? 20.0f : 24.0f), (float) r.getCentreY() + 14.0f };
    }

    void animate (bool, bool changed) override
    {
        const bool on = signal.live && animated;
        const float wasLevel = level, wasReduction = reduction;
        level = on ? juce::jmax (signal.in (0) * juce::Decibels::decibelsToGain (v (gain)), level * 0.86f) : 0.0f;
        const float now = on ? -juce::Decibels::gainToDecibels (juce::jmax (1.0e-3f, effect.displayState().motion.load())) : 0.0f;
        reduction = now > reduction ? now : now + (reduction - now) * 0.78f;
        if (reduction < 0.05f) reduction = 0.0f;
        if (level != wasLevel || reduction != wasReduction || changed) repaint();
    }

    void renderBackground (int width, int height, float s) override
    {
        scale = s;
        base = px::blank (width, height);
        const float h = (float) getHeight(), x0 = tube.getX(), x1 = tube.getRight(), cy = tube.getCentreY();
        px::shade (base, s, getLocalBounds().toFloat(), [h] (float x, float y, px::Layer& c, int i, int j)
        {
            // Aluminio cepillado a lo largo
            const float brush = (px::noise (x * 0.012f, y * 3.1f) - 0.5f) * 13.0f + (px::noise (x * 0.05f + 7.0f, y * 6.0f) - 0.5f) * 9.0f + (px::hash (i >> 3, j) - 0.5f) * 5.0f, k = x - 180.0f - (y - 60.0f) * 0.4f;
            const float v = (203.0f * (1.04f - 0.16f * y / h - 0.10f * std::abs (x - 210.0f) / 400.0f + 0.05f * std::exp (-k * k / 16000.0f)) + brush * 0.62f) * (y < (float) headerHeight ? 0.93f : 1.0f);
            c.over (v, v * 1.002f, v * 1.004f, 1.0f);
        });
        px::shade (base, s, tube.expanded (16.0f, 20.0f).translated (6.0f, 6.0f), [&] (float x, float y, px::Layer& c, int, int)
        {
            const auto along = [&] (float at) { return at - juce::jlimit (x0 + outer, x1 - outer, at); };
            c.dark (0.40f * px::smooth (outer + 11.0f, outer - 9.0f, std::hypot (along (x - 4.0f), y - cy - 9.0f)));
            c.over (20.0f, 26.0f, 28.0f, 0.20f * px::clamp (outer + 0.5f - std::hypot (along (x), y - cy)));
        });

        // Por delante de lo que hay dentro: las paredes del vidrio, que refractan en oscuro, y dos reflejos
        glass = px::Patch::make (tube.expanded (1.0f), s, [&] (float x, float y, px::Layer& c, int, int)
        {
            const float e = px::clamp (outer + 0.5f - std::hypot (x - juce::jlimit (x0 + outer, x1 - outer, x), y - cy));
            if (e <= 0.0f) return;
            const float u = px::clamp ((y - cy) / outer, -1.0f, 1.0f), wall = 0.55f * px::smooth (0.62f, 0.80f, std::abs (u)) * (1.0f - 0.6f * px::smooth (0.93f, 1.0f, std::abs (u)));
            c.over (67.7f, wall * 0.62f * e);
            const float top = 0.85f * std::exp (-(u + 0.56f) * (u + 0.56f) / 0.006f) * px::smooth (x0 + 10.0f, x0 + 26.0f, x) * px::smooth (x1 - 8.0f, x1 - 26.0f, x), low = 0.42f * std::exp (-(u - 0.74f) * (u - 0.74f) / 0.004f);
            c.over (255.0f, juce::jmin (1.0f, top + low) * e);
        });

        // El tope, suelto: se mueve con el techo
        stop = px::Patch::make ({ -22.0f, -outer - 22.0f, 54.0f, 2.0f * outer + 54.0f }, s, [] (float x, float y, px::Layer& c, int, int)
        {
            const juce::Rectangle<float> body (-stopHalf, -outer - 8.0f, stopHalf * 2.0f, 2.0f * outer + 16.0f);
            c.dark (0.45f * px::smooth (9.0f, -3.0f, px::toEdge (x - 4.0f, y - 7.0f, body, 2.0f)));
            const float e = px::clamp (0.5f - px::toEdge (x, y, body, 2.0f) * 1.5f);
            if (e > 0.0f)
            {
                const float b = juce::jlimit (-1.0f, 1.0f, y / (outer + 8.0f)), m = px::mirror (0.0f, -b * 0.98f, std::sqrt (1.0f - b * b * 0.96f), 0.55f);
                const float v = px::film ((0.035f + 0.30f * m) * (std::abs (x) > stopHalf - 1.6f ? 0.5f : 1.0f) * (0.94f + 0.12f * px::hash (juce::roundToInt (x * 4.0f), 1)));
                c.over (v, v, juce::jmin (255.0f, v * 1.02f), e);
            }
            if (std::abs (y) < outer + 5.0f) c.over (195.0f, 38.0f, 29.0f, px::clamp (1.3f - std::abs (x)));
        });

        juce::Graphics g (base);
        g.addTransform (juce::AffineTransform::scale (s));
        g.setColour (juce::Colours::white.withAlpha (0.55f));
        g.fillRect (0.0f, 30.5f, (float) getWidth(), 0.8f);
        g.setColour (juce::Colours::black.withAlpha (0.14f));
        g.fillRect (0.0f, 29.7f, (float) getWidth(), 0.8f);
        for (int d = -36; d <= 0; d += 3)
        {
            const bool major = d % 12 == 0;
            const float w = major ? 1.4f : 0.9f, x = toX ((float) d) - w * 0.5f, y = cy + outer + 12.0f;
            g.setColour (juce::Colours::white.withAlpha (0.7f));
            g.fillRect (x + 0.8f, y + 1.0f, w, major ? 8.0f : 4.0f);
            g.setColour (juce::Colour (0xff14181a).withAlpha (0.75f));
            g.fillRect (x, y, w, major ? 8.0f : 4.0f);
            if (major) write (g, d == 0 ? juce::String ("0") : txt ("−") + juce::String (-d), { toX ((float) d), cy + outer + 34.0f }, words (12.5f), ink.withAlpha (0.68f), juce::Justification::horizontallyCentred);
        }
    }

    void draw (juce::Graphics& g) override
    {
        g.setOpacity (1.0f);
        g.drawImage (base, getLocalBounds().toFloat());

        const float stopX = toX (v (ceiling)), cy = tube.getCentreY();
        fill (g, stopX);
        glass.draw (g);
        stop.draw (g, { stopX, cy });
        write (g, dials[1]->link.text(), { stopX, cy - outer - 13.0f }, words (13.0f, true), ink, juce::Justification::horizontallyCentred);

        const auto p = pickers[0]->getBounds().toFloat();
        write (g, txt ("Anticipación"), { p.getX() + 3.0f, p.getY() - 5.0f }, words (13.0f), ink.withAlpha (0.68f));
        write (g, "ms", { p.getRight() + 1.0f, p.getY() + 19.0f }, words (13.0f), ink.withAlpha (0.68f));
        write (g, juce::String (reduction, 1).replaceCharacter ('.', ','), number, sized ("Segoe UI", "Light", getWidth() < 550 ? 40.0f : 54.0f), red, juce::Justification::right);
        write (g, "dB", number.translated (5.0f, 0.0f), words (14.0f), ink.withAlpha (0.68f));
        write (g, txt ("reducción"), number.translated (0.0f, 23.0f), words (13.0f), ink.withAlpha (0.68f), juce::Justification::right);
    }

private:
    float toX (float db) const      { return tube.getX() + 14.0f + (db + 36.0f) / 36.0f * tube.getWidth() * 0.696f; }

    /** El mercurio y lo que sobra: columnas con su menisco. El color depende de la altura, y se calcula una vez por fila. */
    void fill (juce::Graphics& g, float stopX)
    {
        const float db = juce::Decibels::gainToDecibels (level, -100.0f), x0 = tube.getX(), cy = tube.getCentreY();
        const float full = db > -36.0f ? juce::jmin (toX (juce::jmin (db, 0.0f)), stopX - stopHalf - 1.0f) : 0.0f, end = tube.getRight() - 14.0f;
        const float spill = reduction > 0.05f ? juce::jmin (end, stopX + stopHalf + 1.0f + reduction / 12.0f * (end - stopX - stopHalf - 1.0f)) : 0.0f;
        if (full <= x0 && spill <= 0.0f) return;

        struct Row { float round = 0, light = 0, front = 0, overR = 0, overG = 0, overB = 0; };
        std::map<int, Row> rows;
        const auto liquid = px::Patch::make ({ x0, cy - inner - 1.0f, juce::jmax (full, spill) - x0 + 2.0f, inner * 2.0f + 2.0f }, scale, [&] (float x, float y, px::Layer& c, int, int j)
        {
            const float b = (y - cy) / inner, e = px::clamp (inner + 0.5f - std::hypot (x - juce::jmax (x, x0 + outer), y - cy));
            if (e <= 0.0f) return;
            auto [it, isNew] = rows.try_emplace (j);
            auto& row = it->second;
            if (isNew)
            {
                row.round = std::sqrt (juce::jmax (0.0f, 1.0f - b * b));
                row.light = 0.03f + 1.25f * px::smooth (-0.80f, -0.62f, b) * px::smooth (-0.26f, -0.40f, b) + 0.10f * px::smooth (-0.3f, 0.1f, b) + 0.42f * px::smooth (0.18f, 0.52f, b) * px::smooth (0.92f, 0.66f, b);
                row.front = 0.5f * px::smooth (0.7f, -0.5f, b);
                const float q = 0.20f + 0.55f * std::pow (row.round, 1.2f) * (1.0f - 0.35f * px::smooth (0.4f, -0.9f, b)) + 0.55f * px::smooth (0.15f, 0.85f, b) * px::smooth (1.02f, 0.8f, b);
                row.overR = juce::jmin (255.0f, 214.0f * q + 14.0f); row.overG = 26.0f * q + 3.0f; row.overB = 20.0f * q + 3.0f;
            }

            if (const float in = full + 6.0f * (row.round - 1.0f) - x; in > -0.5f && x < stopX)
            {
                const float k = px::clamp (1.0f - in / 7.0f);
                const float v = px::film ((row.light * (1.0f - 0.75f * k * k) + (k > 0.0f ? row.front * std::exp (-(k - 0.55f) * (k - 0.55f) / 0.01f) : 0.0f)) * (0.93f + 0.14f * px::noise (x * 0.05f, 5.0f)));
                c.over (v * 0.98f, v, juce::jmin (255.0f, v * 1.02f), e * px::clamp (in + 0.5f));
            }
            if (const float in = spill + 4.0f * (row.round - 1.0f) - x; in > -0.5f && x > stopX)
                c.over (row.overR, row.overG, row.overB, e * px::clamp (in + 0.5f));
        });
        liquid.draw (g);
    }

    px::Sprite black;
    DragArea scene;
    juce::Rectangle<float> tube { 0, 0, 100, 42 };
    juce::Point<float> number;
    juce::Image base;
    px::Patch glass, stop;
    float level = 0.0f, reduction = 0.0f, scale = 1.0f;
};

std::unique_ptr<Face> createLimiter (AudioEngine& a, fx::Effect& e)     { return std::make_unique<LimiterFace> (a, e); }
}
