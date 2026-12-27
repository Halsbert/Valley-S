// Compressor: un tablero de grafito y un fleje de acero doblado contra un pivote. El fleje es la curva, el pivote es el
// umbral y la bola, la señal. La línea amarilla es lo que se está reduciendo en ese momento.
#include "Face.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    enum { threshold, ratio, attack, release, knee, makeup, detector, sideFilter, mix };
    const juce::Colour ink { 0xffeef0ee }, faint { 0xffe2e7e8 }, yellow { 0xfff2c84b };
    constexpr float half = 3.4f, pinRadius = 9.5f, ballRadius = 5.6f;      // el medio grueso del fleje, el pivote y la bola

    juce::Font words (float size, bool bold = false)    { return sized ("Calibri", bold ? "Bold" : "Regular", size); }
}

class CompressorFace final  : public Face
{
public:
    CompressorFace (AudioEngine& a, fx::Effect& e)
        : Face (a, e), steel (BinaryData::mando_acero_png, BinaryData::mando_acero_pngSize),
          scene (a, e, "Curva", txt ("Arrastra: a los lados, Umbral; arriba y abajo, Ratio"))
    {
        const std::pair<int, const char*> order[] = { { threshold, "Umbral" }, { ratio, "Ratio" }, { knee, "Codo" }, { makeup, "Ganancia" },
                                                      { attack, "Ataque" }, { release, "Liberación" }, { sideFilter, "Filtro SC" }, { mix, "Mezcla" } };
        for (auto [index, name] : order)
            dial (index, txt (name), [this, from = index == makeup ? 12.0f / 36.0f : 0.0f] (juce::Graphics& g, Dial& d)
            {
                paintKnob (g, d, { steel, words, ink, juce::Colour (0xff16181b), juce::Colour (0x80080a0d), yellow, 50.0f, from });
            });
        dials[6]->setTooltip (txt ("Quita graves al detector, para que el bombo no lo mueva todo"));

        auto& p = picker (detector, "Detector");
        p.setTooltip (txt ("Pico: reacciona a cada golpe. RMS: al volumen medio"));
        p.cell = [&p] (int i) { return juce::Rectangle<float> (42.0f * (float) i, 0.0f, 42.0f, (float) p.getHeight()); };
        p.draw = [] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
        {
            const auto text = i == 0 ? "Pico" : "RMS";
            const auto font = words (14.0f);
            write (g, text, { r.getX() + 4.0f, 14.0f }, font, chosen || over ? ink : faint.withAlpha (0.55f));
            if (! chosen) return;
            g.setColour (yellow);
            g.fillRect (juce::Rectangle<float> (r.getX() + 4.0f, 18.0f, juce::GlyphArrangement::getStringWidth (font, text), 1.4f));
        };

        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { threshold, 1.0f / board.getWidth() }, DragArea::Axis { ratio, -1.0f / board.getHeight() } }; };
        addAndMakeVisible (scene);
    }

    Header header() const override                  { return { juce::Colour (0xff30343a), ink, words (16.5f, true) }; }
    int idealWidth (bool compact) const override    { return compact ? 540 : 680; }

    void resized() override
    {
        const bool narrow = getWidth() < 620;
        board = { narrow ? 16.0f : 24.0f, 52.0f, narrow ? 208.0f : 300.0f, (float) getHeight() - 76.0f };
        scene.setBounds (board.toNearestInt());
        auto r = getLocalBounds().withTrimmedTop (headerHeight + 4).withTrimmedBottom (4).withTrimmedLeft ((int) board.getRight() + (narrow ? 14 : 20)).withTrimmedRight (narrow ? 8 : 14);
        const int row = juce::jmin (122, (r.getHeight() - 24) / 2), column = r.getWidth() / 4;
        r = r.withSizeKeepingCentre (r.getWidth(), row * 2 + 24);
        for (int i = 0; i < 8; ++i)
            dials[i]->setBounds (juce::Rectangle<int> (column, row).translated (r.getX() + column * (i % 4), r.getY() + row * (i / 4)));
        pickers[0]->setBounds (r.getX() + juce::jmax (68, column), r.getBottom() - 23, 90, 22);
    }

    void animate (bool, bool changed) override
    {
        const bool on = signal.live && animated;
        const float wasLevel = level, wasReduction = reduction;
        level = on ? juce::jmax (signal.in (0), level * 0.86f) : 0.0f;
        const float now = on ? juce::jmax (0.0f, -effect.getReductionDb()) : 0.0f;
        reduction = now > reduction ? now : now + (reduction - now) * 0.72f;
        if (reduction < 0.05f) reduction = 0.0f;
        if (changed || level != wasLevel || reduction != wasReduction) repaint (scene.getBounds().expanded (26, 24));
    }

    void renderBackground (int width, int height, float s) override
    {
        scale = s;
        base = px::blank (width, height);
        px::shade (base, s, getLocalBounds().toFloat(), [] (float x, float y, px::Layer& c, int i, int j)
        {
            const float l = 1.18f - 0.55f * std::hypot (x - 150.0f, y + 30.0f) / 620.0f;
            const float n = (px::hash (i, j) - 0.5f) * 3.4f + 5.0f * (px::noise (x * 0.9f, y * 0.9f) - px::noise (x * 0.9f + 0.6f, y * 0.9f + 0.7f)), k = y < (float) headerHeight ? 0.80f : 1.0f;
            c.over ((54.0f * l + n) * k, (59.0f * l + n) * k, (65.0f * l + n) * k, 1.0f);
        });

        juce::Graphics g (base);
        g.addTransform (juce::AffineTransform::scale (s));
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.fillRect (0.0f, (float) headerHeight, (float) getWidth(), 1.0f);
        for (int k = 0; k <= 5; ++k)
        {
            const float d = -60.0f + 12.0f * (float) k;
            for (int pass = 0; pass < 2; ++pass)       // grabadas: la luz por debajo
            {
                g.setColour (pass == 0 ? juce::Colours::white.withAlpha (0.055f) : juce::Colour (0x8c080a0d));
                const float o = pass == 0 ? 1.0f : 0.0f;
                g.fillRect (toX (d) - 0.4f + o, board.getY() + o, 0.8f, board.getHeight());
                g.fillRect (board.getX() + o, toY (d) - 0.4f + o, board.getWidth(), 0.8f);
            }
            if (k > 0 && k < 5) write (g, txt ("−") + juce::String ((int) -d), { toX (d) + 4.0f, board.getBottom() - 5.0f }, words (11.0f), faint.withAlpha (0.5f));
        }
        juce::Path straight, dashed;
        straight.startNewSubPath (toX (-60.0f), toY (-60.0f));
        straight.lineTo (toX (0.0f), toY (0.0f));
        const float dash[] = { 3.0f, 4.0f };
        juce::PathStrokeType (1.0f).createDashedStroke (dashed, straight, dash, 2);
        g.setColour (juce::Colour (0xffecf0f0).withAlpha (0.38f));
        g.fillPath (dashed);

        // El pivote y la bola, sueltos: se mueven
        pin = px::Patch::make ({ -26.0f, -26.0f, 56.0f, 56.0f }, s, [] (float x, float y, px::Layer& c, int, int)
        {
            c.dark (0.55f * px::smooth (pinRadius + 7.0f, pinRadius - 4.0f, std::hypot (x - 4.0f, y - 6.0f)));
            const float r = std::hypot (x, y), e = px::clamp (pinRadius + 0.5f - r);
            if (e <= 0.0f || r < 0.01f) return;
            const float edge = px::smooth (0.80f, 0.95f, r / pinRadius), nx = x / r, ny = -y / r;
            const float bevel = edge > 0.0f ? px::mirror (nx * 0.6f * edge, ny * 0.6f * edge, std::sqrt (1.0f - 0.36f * edge * edge), 0.4f) : 0.0f;
            const float fan = 0.25f + 0.85f * std::pow (std::abs (nx * -0.5f + ny * 0.866f), 6.0f), v = px::film (px::mix (fan, 0.15f + 0.6f * bevel, edge));
            c.over (v, v * 0.985f, v * 0.95f, e);
        });
        ball = px::Patch::make ({ -14.0f, -14.0f, 32.0f, 32.0f }, s, [] (float x, float y, px::Layer& c, int, int)
        {
            c.dark (0.5f * px::smooth (ballRadius + 5.0f, ballRadius - 3.0f, std::hypot (x - 2.5f, y - 3.5f)));
            const float r = std::hypot (x, y) / ballRadius, e = px::clamp ((1.0f - r) * ballRadius + 0.5f);
            if (e <= 0.0f) return;
            const float v = 0.10f + 0.75f * px::mirror (x / ballRadius, -y / ballRadius, std::sqrt (juce::jmax (0.0f, 1.0f - r * r)), 0.25f);
            c.over (px::film (v), px::film (v * 0.80f), px::film (v * 0.34f), e);
        });
        shape = {};
    }

    void draw (juce::Graphics& g) override
    {
        g.setOpacity (1.0f);
        g.drawImage (base, getLocalBounds().toFloat());

        const std::array<float, 6> wanted { v (threshold), v (ratio), v (knee), board.getWidth(), board.getHeight(), scale };
        if (wanted != shape) { shape = wanted; bend(); }

        const float db = juce::Decibels::gainToDecibels (level, -100.0f), thr = v (threshold);
        const bool audible = db > -60.0f;
        const float at = juce::jmin (0.0f, db);

        if (audible && reduction > 0.05f)
        {
            const float x = toX (at), top = toY (at), bottom = toY (juce::jmax (-60.0f, at - reduction));
            g.setColour (yellow);
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x - 0.8f, top, x + 0.8f, bottom));
            g.fillRect (x - 5.0f, top - 0.8f, 10.0f, 1.6f);
        }

        // El número, donde no pasa el fleje: abajo a la derecha o, si va muy bajo, arriba a la izquierda
        const bool narrow = board.getWidth() < 260.0f, low = output (0.0f) < -29.0f;
        const float size = narrow ? 30.0f : 38.0f, right = low ? board.getX() + (narrow ? 72.0f : 90.0f) : board.getRight() - 30.0f, y = low ? board.getY() + size : toY (-41.0f);
        write (g, juce::String (reduction, 1).replaceCharacter ('.', ','), { right, y }, sized ("Calibri", "Light", size), ink, juce::Justification::right);
        write (g, "dB", { right + 5.0f, y }, words (14.0f), faint.withAlpha (0.68f));
        write (g, txt ("reducción"), { right, y + 17.0f }, words (13.0f), faint.withAlpha (0.68f), juce::Justification::right);

        strip.draw (g);
        const juce::Point<float> hold { toX (thr) - pinRadius * 0.45f - 1.5f, toY (output (thr)) - pinRadius - half + 0.5f };
        pin.draw (g, hold);
        const bool left = hold.x - 70.0f > board.getX();
        write (g, dials[0]->link.text(), hold.translated (left ? -15.0f : 13.0f, left ? 1.0f : -10.0f), words (13.0f), ink, left ? juce::Justification::right : juce::Justification::left);

        if (audible)
        {
            const float slope = (output (at + 0.2f) - output (at - 0.2f)) / 0.4f * board.getHeight() / board.getWidth(), l = std::hypot (1.0f, slope);
            ball.draw (g, { toX (at) - slope / l * (half + ballRadius), toY (output (at)) - (half + ballRadius) / l });
        }

        const auto choice = pickers[0]->getPosition().toFloat();
        write (g, "Detector", { choice.x - 8.0f, choice.y + 14.0f }, words (14.0f), faint.withAlpha (0.68f), juce::Justification::right);
    }

private:
    float toX (float db) const      { return board.getX() + (db + 60.0f) / 60.0f * board.getWidth(); }
    float toY (float db) const      { return board.getY() - db / 60.0f * board.getHeight(); }

    /** La misma curva que el efecto (GainComputer), en dB. */
    float output (float in) const
    {
        const float over = in - v (threshold), k = v (knee), slope = 1.0f - 1.0f / juce::jmax (1.0f, v (ratio));
        if (k > 0.0f && std::abs (over) <= k * 0.5f) return in - slope * (over + k * 0.5f) * (over + k * 0.5f) / (2.0f * k);
        return over > 0.0f ? in - slope * over : in;
    }

    /** El fleje: cada píxel mira a qué distancia está de la curva, y de ahí sale su redondez y lo que refleja. */
    void bend()
    {
        constexpr int points = 400;
        std::array<juce::Point<float>, points + 1> p;
        for (int i = 0; i <= points; ++i)
        {
            const float db = -60.0f + 60.0f * (float) i / points;
            p[(size_t) i] = { toX (db), toY (output (db)) };
        }

        const float perPoint = board.getWidth() / points;
        const int reach = (int) std::ceil (16.0f / perPoint);
        struct Near { float distance, tx, ty; int at; };
        const auto near = [&] (float x, float y)
        {
            const int c = juce::roundToInt ((x - board.getX()) / perPoint);
            int k = juce::jlimit (0, points, c);
            float best = 1.0e9f;
            for (int i = juce::jmax (0, c - reach); i <= juce::jmin (points, c + reach); ++i)
                if (const float q = p[(size_t) i].getDistanceSquaredFrom ({ x, y }); q < best) { best = q; k = i; }
            const auto t = p[(size_t) juce::jmin (points, k + 1)] - p[(size_t) juce::jmax (0, k - 1)];
            const float l = t.getDistanceFromOrigin();
            const auto o = juce::Point<float> (x, y) - p[(size_t) k];
            return Near { (o.x * t.y - o.y * t.x) / l, t.x / l, t.y / l, k };
        };

        strip = px::Patch::make (board.expanded (1.0f, 4.0f), scale, [&] (float x, float y, px::Layer& c, int, int)
        {
            const int column = juce::jlimit (0, points, juce::roundToInt ((x - board.getX()) / perPoint));
            const float away = y - p[(size_t) column].y;
            if (away < -14.0f || away > 28.0f) return;
            c.dark (0.62f * px::smooth (9.0f, -1.0f, std::abs (near (x - 3.2f, y - 5.5f).distance) - half + 2.0f));
            const auto n = near (x, y);
            const float e = px::clamp (half + 0.5f - std::abs (n.distance));
            if (e <= 0.0f) return;
            const float u = juce::jlimit (-1.0f, 1.0f, n.distance / half), nx = n.ty * u * 0.75f, ny = n.tx * u * 0.75f;
            const float m = px::mirror (nx + (px::noise ((float) n.at * 0.7f, 1.0f) - 0.5f) * 0.05f, ny, std::sqrt (1.0f - nx * nx - ny * ny), 0.5f);
            const float shade = px::film ((0.22f + 0.55f * m) * (0.92f + 0.16f * px::noise ((float) n.at * 0.9f, std::round (n.distance * 2.0f))));
            c.over (shade * 0.985f, shade, juce::jmin (255.0f, shade * 1.02f), e);
        });
    }

    px::Sprite steel;
    DragArea scene;
    juce::Rectangle<float> board { 0, 0, 1, 1 };
    juce::Image base;
    px::Patch strip, pin, ball;
    std::array<float, 6> shape {};
    float level = 0.0f, reduction = 0.0f, scale = 1.0f;
};

std::unique_ptr<Face> createCompressor (AudioEngine& a, fx::Effect& e)      { return std::make_unique<CompressorFace> (a, e); }
}
