#include "OriginStyle.h"

namespace valley::origin2::ui
{
using namespace faces;

juce::Font font (float size, bool bold)                             { return juce::Font (Fonts::ui (size, bold)); }
juce::Font font (const juce::Graphics& g, float size, bool bold)    { return font (isSmall (g) ? size * 1.1f : size, bold); }
bool isSmall (const juce::Graphics& g)                              { return const_cast<juce::Graphics&> (g).getInternalContext().getPhysicalPixelScaleFactor() < 0.9f; }
float widthOf (const juce::Font& f, const juce::String& text)       { return juce::GlyphArrangement::getStringWidth (f, text); }

//==============================================================================
void metal (juce::Image& image, float scale, juce::Rectangle<float> area)
{
    juce::Image::BitmapData d (image, juce::Image::BitmapData::readWrite);
    const int x1 = juce::jmin (d.width, (int) std::ceil (area.getRight() * scale)), y1 = juce::jmin (d.height, (int) std::ceil (area.getBottom() * scale));
    // El cepillado casi no cambia a lo ancho: se calcula cada 16 puntos y se une en línea recta
    constexpr float step = 16.0f;
    std::vector<float> streak ((size_t) (area.getWidth() / step) + 3);
    for (int y = 0; y < y1; ++y)
    {
        const float Y = ((float) y + 0.5f) / scale;
        for (size_t i = 0; i < streak.size(); ++i)
        {
            const float X = (float) i * step;
            streak[i] = (px::noise (X * 0.010f, Y * 2.7f) - 0.5f) * 4.6f + (px::noise (X * 0.045f + 9.0f, Y * 5.0f) - 0.5f) * 3.0f;
        }
        auto* p = reinterpret_cast<juce::PixelARGB*> (d.getLinePointer (y));
        for (int x = 0; x < x1; ++x, ++p)
        {
            // La luz entra por arriba a la izquierda
            const float X = ((float) x + 0.5f) / scale, at = X / step, part = at - std::floor (at);
            const float light = 1.035f - 0.10f * (0.45f * X / area.getWidth() + 0.55f * Y / area.getHeight());
            const float n = (px::hash (x, y) - 0.5f) * 2.2f + streak[(size_t) at] + (streak[(size_t) at + 1] - streak[(size_t) at]) * part;
            p->setARGB (255, px::byte (211.0f * light + n), px::byte (203.0f * light + n), px::byte (196.0f * light + n));
        }
    }
}

void panel (juce::Image& image, float scale, juce::Rectangle<float> r, float corner)
{
    const auto edge = [r, corner] (float x, float y, px::Layer& c, int, int)
    {
        const float d = px::toEdge (x, y, r, corner);
        if (d > 0.0f)
        {
            // Por fuera, un surco: sombra pegada al borde y un filo de luz por debajo
            c.over (62.0f, 52.0f, 45.0f, 0.42f * std::exp (-d * 1.6f));
            c.over (255.0f, 251.0f, 246.0f, 0.55f * std::exp (-std::abs (d - 1.4f) * 2.2f) * px::smooth (r.getCentreY(), r.getBottom(), y));
            return;
        }
        const float t = (y - r.getY()) / r.getHeight();
        c.over (255.0f, 250.0f, 245.0f, 0.20f * (1.0f - t));
        c.over (120.0f, 104.0f, 92.0f, 0.07f * t);
        c.over (255.0f, 253.0f, 250.0f, 0.75f * std::exp (d * 1.5f) * px::smooth (r.getBottom(), r.getY(), y));
    };
    // El canto se calcula punto a punto; dentro no hay más que un degradado. Las tiras acaban en píxeles enteros, para que no se vean
    const auto whole = [scale] (float v) { return std::round (v * scale) / scale; };
    const auto outer = r.expanded (3.0f);
    const float left = whole (r.getX() + 8.0f), right = whole (r.getRight() - 8.0f), top = whole (r.getY() + 8.0f), bottom = whole (r.getBottom() - 8.0f);
    px::shade (image, scale, outer.withBottom (top), edge);
    px::shade (image, scale, outer.withTop (bottom), edge);
    px::shade (image, scale, { outer.getX(), top, left - outer.getX(), bottom - top }, edge);
    px::shade (image, scale, { right, top, outer.getRight() - right, bottom - top }, edge);
    px::shade (image, scale, { left, top, right - left, bottom - top }, [r] (float, float y, px::Layer& c, int, int)
    {
        const float t = (y - r.getY()) / r.getHeight();
        c.over (255.0f, 250.0f, 245.0f, 0.20f * (1.0f - t));
        c.over (120.0f, 104.0f, 92.0f, 0.07f * t);
    });
}

void screen (juce::Image& image, float scale, juce::Rectangle<float> r, float corner)
{
    sinkScreen (image, scale, r, tone::screen, corner);
}

//==============================================================================
void knobBody (juce::Graphics& g, juce::Point<float> centre, float diameter)
{
    static std::map<int, juce::Image> made;
    const float scale = juce::jmax (0.5f, g.getInternalContext().getPhysicalPixelScaleFactor());
    const int px_ = juce::jmax (8, juce::roundToInt (diameter * scale));
    auto& image = made[px_];
    const int size = px_ * 8 / 5;

    if (image.isNull())
    {
        image = px::blank (size, size);
        const float c = (float) size * 0.5f, radius = (float) px_ * 0.5f, soft = 0.9f / radius;
        px::shade (image, 1.0f, { (float) size, (float) size }, [=] (float x, float y, px::Layer& l, int i, int j)
        {
            const float dx = (x - c) / radius, dy = (y - c) / radius, d = std::hypot (dx, dy);
            // Sombra: una ancha hacia abajo y otra pegada al canto
            l.over (44.0f, 34.0f, 28.0f, 0.46f * (1.0f - px::smooth (0.72f, 1.50f, std::hypot (dx - 0.05f, dy - 0.24f))));
            l.over (30.0f, 24.0f, 20.0f, 0.55f * (1.0f - px::smooth (0.98f, 1.10f, std::hypot (dx, dy - 0.03f))));

            // El canto, casi negro, con un hilo de luz arriba
            const float inside = 1.0f - px::smooth (1.0f - soft, 1.0f + soft, d);
            const float rim = 62.0f + 74.0f * px::smooth (0.4f, -1.0f, dy) * px::smooth (0.90f, 1.0f, d);
            l.over (rim, rim * 0.93f, rim * 0.88f, inside);

            // La cúpula: mira hacia fuera según se aleja del centro
            const float r = d / 0.925f;
            if (r < 1.0f + soft * 2.0f)
            {
                const float body = 1.0f - px::smooth (1.0f - soft, 1.0f + soft, r), lean = px::clamp (r) * px::clamp (r);
                const float nx = d > 0.0f ? dx / juce::jmax (1.0e-4f, d) * 0.80f * lean : 0.0f, ny = d > 0.0f ? dy / juce::jmax (1.0e-4f, d) * 0.80f * lean : 0.0f, nz = std::sqrt (juce::jmax (0.05f, 1.0f - nx * nx - ny * ny));
                const float lit = juce::jmax (0.0f, nx * -0.42f + ny * -0.62f + nz * 0.66f);
                const float shine = std::pow (juce::jmax (0.0f, nx * -0.30f + ny * -0.44f + nz * 0.846f), 26.0f);
                const float grain = (px::hash (i, j) - 0.5f) * 3.0f;
                const float v = 74.0f + 158.0f * lit + 26.0f * shine + grain;
                l.over (juce::jmin (250.0f, v), juce::jmin (246.0f, v * 0.965f), juce::jmin (241.0f, v * 0.930f), body);
            }
        });
    }
    const float drawn = (float) size / scale;
    g.setOpacity (1.0f);
    g.drawImage (image, juce::Rectangle<float> (drawn, drawn).withCentre (centre));
}

juce::Path arc (juce::Point<float> c, float radius, float a, float b)
{
    juce::Path p;
    if (std::abs (a - b) < 1.0e-4f) return p;
    p.addCentredArc (c.x, c.y, radius, radius, 0.0f, angleOf (juce::jmin (a, b)), angleOf (juce::jmax (a, b)), true);
    return p;
}

//==============================================================================
void plate (juce::Graphics& g, juce::Rectangle<float> r, bool pressed, bool hot, float corner)
{
    r = r.reduced (0.5f);
    if (pressed)
    {
        g.setGradientFill (juce::ColourGradient::vertical (tone::amber.interpolatedWith (juce::Colour (0xffd98440), 0.35f), r.getY(), tone::amber.brighter (0.12f), r.getBottom()));
        g.fillRoundedRectangle (r, corner);
        g.setColour (juce::Colour (0xff7a3d12));
        g.drawRoundedRectangle (r, corner, 1.0f);
        return;
    }
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (hot ? 0xfff3ece6 : 0xffe6ded7), r.getY(), juce::Colour (hot ? 0xffd9d0c8 : 0xffcbc2ba), r.getBottom()));
    g.fillRoundedRectangle (r, corner);
    g.setColour (juce::Colours::white.withAlpha (0.65f));
    g.fillRect (r.getX() + corner, r.getY() + 0.6f, r.getWidth() - 2.0f * corner, 0.8f);
    g.setColour (tone::line);
    g.drawRoundedRectangle (r, corner, 1.0f);
}

void well (juce::Graphics& g, juce::Rectangle<float> r, bool active, bool hot)
{
    r = r.reduced (0.5f);
    g.setColour (active ? tone::groove : juce::Colour (hot ? 0xffe2dad3 : 0xffc6bdb5));
    g.fillRoundedRectangle (r, 3.0f);
    g.setColour (active ? juce::Colour (0xff1a1715) : juce::Colour (0xffa1978e));
    g.drawRoundedRectangle (r, 3.0f, 0.9f);
}

void clipTo (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    juce::Path p;
    p.addRoundedRectangle (r, corner);
    g.reduceClipRegion (p);
}

void axisText (juce::Graphics& g, const juce::String& t, juce::Rectangle<float> r, juce::Justification j)
{
    g.setFont (font (g, 11.5f));
    g.setColour (tone::text);
    g.drawText (t, r, j, false);
}

void focusRing (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    g.setColour (tone::light);
    g.drawRoundedRectangle (r.reduced (0.6f), corner, 2.6f);
    g.setColour (tone::text);
    g.drawRoundedRectangle (r.reduced (1.0f), corner, 1.3f);
}

//==============================================================================
void icon (juce::Graphics& g, Icon which, juce::Rectangle<float> box, juce::Colour colour, float width)
{
    const float s = juce::jmin (box.getWidth(), box.getHeight());
    const auto at = [c = box.getCentre(), s] (float x, float y) { return juce::Point<float> (c.x + x * s, c.y + y * s); };
    juce::Path p;
    const auto lines = [&] (std::initializer_list<juce::Point<float>> points)
    {
        bool first = true;
        for (auto q : points) { if (first) p.startNewSubPath (at (q.x, q.y)); else p.lineTo (at (q.x, q.y)); first = false; }
    };
    const auto wave = [&] (int shape) { for (int i = 0; i <= 40; ++i) { const float t = (float) i / 40.0f; const auto q = at (t - 0.5f, -0.30f * Engine::lfoWave (shape, t)); if (i == 0) p.startNewSubPath (q); else p.lineTo (q); } };
    g.setColour (colour);

    switch (which)
    {
        case Icon::power:
            p.addCentredArc (box.getCentreX(), box.getCentreY(), 0.36f * s, 0.36f * s, 0.0f, 0.62f, juce::MathConstants<float>::twoPi - 0.62f, true);
            lines ({ { 0.0f, -0.50f }, { 0.0f, -0.08f } });
            break;
        case Icon::left:        lines ({ { 0.16f, -0.32f }, { -0.16f, 0.0f }, { 0.16f, 0.32f } }); break;
        case Icon::right:       lines ({ { -0.16f, -0.32f }, { 0.16f, 0.0f }, { -0.16f, 0.32f } }); break;
        case Icon::down:
        {
            p.addTriangle (at (-0.34f, -0.18f), at (0.34f, -0.18f), at (0.0f, 0.24f));
            g.fillPath (p);
            return;
        }
        case Icon::expand:
            lines ({ { 0.08f, -0.40f }, { 0.40f, -0.40f }, { 0.40f, -0.08f } });
            lines ({ { -0.08f, 0.40f }, { -0.40f, 0.40f }, { -0.40f, 0.08f } });
            lines ({ { 0.38f, -0.38f }, { 0.08f, -0.08f } });
            lines ({ { -0.38f, 0.38f }, { -0.08f, 0.08f } });
            break;
        case Icon::shrink:
            lines ({ { 0.06f, -0.38f }, { 0.06f, -0.06f }, { 0.38f, -0.06f } });
            lines ({ { -0.06f, 0.38f }, { -0.06f, 0.06f }, { -0.38f, 0.06f } });
            lines ({ { 0.08f, -0.08f }, { 0.42f, -0.42f } });
            lines ({ { -0.08f, 0.08f }, { -0.42f, 0.42f } });
            break;
        case Icon::play:        p.addTriangle (at (-0.26f, -0.36f), at (-0.26f, 0.36f), at (0.38f, 0.0f)); g.fillPath (p); return;
        case Icon::stop:        g.fillRect (juce::Rectangle<float> (at (-0.28f, -0.28f), at (0.28f, 0.28f))); return;
        case Icon::star:
        case Icon::starred:
            p.addStar (at (0.0f, 0.04f), 5, 0.20f * s, 0.48f * s);
            if (which == Icon::starred) { g.fillPath (p); return; }
            break;
        case Icon::dice:
            p.addRoundedRectangle (juce::Rectangle<float> (at (-0.42f, -0.42f), at (0.42f, 0.42f)), 0.14f * s);
            for (auto q : { at (-0.19f, -0.19f), at (0.0f, 0.0f), at (0.19f, 0.19f) }) g.fillEllipse (juce::Rectangle<float> (0.18f * s, 0.18f * s).withCentre (q));
            break;
        case Icon::copy:
            p.addRoundedRectangle (juce::Rectangle<float> (at (-0.42f, -0.16f), at (0.18f, 0.42f)), 1.2f);
            lines ({ { -0.16f, -0.42f }, { 0.42f, -0.42f }, { 0.42f, 0.16f } });
            break;
        case Icon::grip:
            for (int y = -1; y <= 1; ++y)
                for (int x = 0; x < 2; ++x)
                    g.fillEllipse (juce::Rectangle<float> (0.17f * s, 0.17f * s).withCentre (at (x == 0 ? -0.17f : 0.17f, 0.32f * (float) y)));
            return;
        case Icon::undo:
        case Icon::redo:
        {
            const float side = which == Icon::undo ? 1.0f : -1.0f;
            lines ({ { side * -0.12f, -0.46f }, { side * -0.40f, -0.20f }, { side * -0.12f, 0.06f } });
            p.startNewSubPath (at (side * -0.38f, -0.20f));
            p.cubicTo (at (side * 0.12f, -0.20f), at (side * 0.44f, -0.10f), at (side * 0.44f, 0.16f));
            p.cubicTo (at (side * 0.44f, 0.40f), at (side * 0.10f, 0.42f), at (side * -0.18f, 0.42f));
            break;
        }
        case Icon::more:        for (int x = -1; x <= 1; ++x) g.fillEllipse (juce::Rectangle<float> (0.18f * s, 0.18f * s).withCentre (at (0.32f * (float) x, 0.0f))); return;
        case Icon::close:       lines ({ { -0.28f, -0.28f }, { 0.28f, 0.28f } }); lines ({ { 0.28f, -0.28f }, { -0.28f, 0.28f } }); break;
        case Icon::sine:        wave (sine); break;
        case Icon::triangle:    wave (triangle); break;
        case Icon::sawUp:       lines ({ { -0.5f, 0.3f }, { 0.0f, -0.3f }, { 0.0f, 0.3f }, { 0.5f, -0.3f } }); break;
        case Icon::sawDown:     lines ({ { -0.5f, -0.3f }, { 0.0f, 0.3f }, { 0.0f, -0.3f }, { 0.5f, 0.3f } }); break;
        case Icon::square:      lines ({ { -0.5f, 0.3f }, { -0.5f, -0.3f }, { 0.0f, -0.3f }, { 0.0f, 0.3f }, { 0.5f, 0.3f }, { 0.5f, -0.3f } }); break;
        case Icon::hold:        lines ({ { -0.5f, 0.1f }, { -0.25f, 0.1f }, { -0.25f, -0.3f }, { 0.0f, -0.3f }, { 0.0f, 0.3f }, { 0.25f, 0.3f }, { 0.25f, -0.08f }, { 0.5f, -0.08f } }); break;
        case Icon::wander:
            p.startNewSubPath (at (-0.5f, 0.12f));
            p.cubicTo (at (-0.36f, -0.40f), at (-0.22f, -0.36f), at (-0.10f, 0.02f));
            p.cubicTo (at (0.02f, 0.40f), at (0.16f, 0.34f), at (0.24f, -0.02f));
            p.cubicTo (at (0.32f, -0.30f), at (0.42f, -0.26f), at (0.5f, -0.06f));
            break;
    }
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}
}
