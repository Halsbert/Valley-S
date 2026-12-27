// Saturator: un aparato esmaltado con mandos de baquelita. Tras el vidrio, el filamento tiene la forma de la curva y se
// pone al rojo solo en la parte que la señal está recorriendo, más cuanto más la dobla.
#include "Face.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    const juce::Colour ivory { 0xffe9eee8 }, mark { 0xfff1ead9 }, engraved { 0xff101a16 };
    enum { drive, type, output, color, softclip, mix };

    juce::Font words (float size)       { return face ("Franklin Gothic", "Medium", size * 1.13f); }

    /** El color de un metal caliente: apagado, rojo, naranja y casi blanco. */
    juce::Colour heat (float t)
    {
        const juce::Colour stops[] = { juce::Colour (0xff6d2010), juce::Colour (0xffb5341c), juce::Colour (0xffff6a20), juce::Colour (0xffffb45a), juce::Colour (0xfffff0d0) };
        const float x = juce::jlimit (0.0f, 3.999f, t * 4.0f);
        const int i = (int) x;
        return stops[i].interpolatedWith (stops[i + 1], x - (float) i);
    }

    /** La misma cuenta que el efecto (MixEffects.inc), sin compensar el volumen. */
    float curve (int kind, float x, float amount)
    {
        x += amount * 0.15f * x * x;

        switch (kind)
        {
            case 0:  return std::tanh (x);
            case 1:  return std::sin (juce::jlimit (-juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, x));
            case 2:  return x / std::sqrt (1.0f + x * x);
            case 3:  x = juce::jlimit (-1.0f, 1.0f, x); return 1.5f * x - 0.5f * x * x * x;
            case 4:  return std::sin (x);
            default: return juce::jlimit (-1.0f, 1.0f, x);
        }
    }

    /** Desenfoque de caja, tres pasadas: casi una campana. */
    void blur (std::vector<float>& d, int w, int h, int radius)
    {
        std::vector<float> line ((size_t) juce::jmax (w, h));
        const auto pass = [&] (float* p, int n, int stride)
        {
            float sum = 0.0f;
            const float scale = 1.0f / (float) (2 * radius + 1);
            for (int i = 0; i < n; ++i) line[(size_t) i] = p[i * stride];
            for (int i = 0; i <= radius && i < n; ++i) sum += line[(size_t) i];
            for (int i = 0; i < n; ++i)
            {
                p[i * stride] = sum * scale;
                if (i + radius + 1 < n) sum += line[(size_t) (i + radius + 1)];
                if (i - radius >= 0) sum -= line[(size_t) (i - radius)];
            }
        };
        for (int k = 0; k < 3; ++k)
        {
            for (int y = 0; y < h; ++y) pass (d.data() + y * w, w, 1);
            for (int x = 0; x < w; ++x) pass (d.data() + x, h, w);
        }
    }

    constexpr int numCurves = 6;
    const char* const curveNames[] = { "Analógica", "Seno", "Media", "Dura", "Pliegue", "Digital" };
}

class SaturatorFace final  : public Face
{
public:
    SaturatorFace (AudioEngine& a, fx::Effect& e)
        : Face (a, e), window (*this), knob (BinaryData::mando_baquelita_png, BinaryData::mando_baquelita_pngSize)
    {
        dial (drive, "Drive", [this] (juce::Graphics& g, Dial& d)
        {
            auto r = d.getLocalBounds().toFloat();
            const auto label = r.removeFromBottom (42.0f);
            const float size = driveSize();
            const auto c = r.getCentre();
            for (int i = 0; i <= 24; ++i)
            {
                const bool major = i % 4 == 0;
                const float at = -2.356194f + 4.712389f * (float) i / 24.0f, from = size * 0.5f + 7.0f;
                g.setColour (major ? ivory : ivory.withAlpha (0.5f));
                g.drawLine (juce::Line<float> (c.getPointOnCircumference (from, at), c.getPointOnCircumference (from + (major ? 7.0f : 4.0f), at)), major ? 1.6f : 1.0f);
            }
            drawKnob (g, knob, c, size, (float) d.getValue(), d.isHot() ? juce::Colours::white : mark, {}, {});
            g.setColour (ivory);
            g.setFont (words (21.0f));
            g.drawText (d.link.text(), label.withHeight (24.0f), juce::Justification::centred, false);
            g.setColour (ivory.withAlpha (0.72f));
            g.setFont (words (13.0f));
            g.drawText (d.getName(), label.withTrimmedTop (24.0f), juce::Justification::centredTop, false);
        });

        const auto small = [this] (juce::Graphics& g, Dial& d)
        {
            auto r = d.getLocalBounds().toFloat();
            const float size = juce::jlimit (24.0f, 38.0f, r.getHeight() - 13.0f);
            drawKnob (g, knob, { 26.0f, r.getCentreY() }, size, (float) d.getValue(), mark, engraved.withAlpha (0.5f), d.isHot() ? juce::Colours::white : ivory);
            label (g, r, d.getName(), d.link.text());
        };
        dial (color, "Color", small).setTooltip (txt ("Desigualdad de la curva: añade armónicos pares, como una válvula"));
        dial (output, "Salida", small);
        dial (mix, "Mezcla", small);
        addAndMakeVisible (window);

        auto& t = picker (type, "Curva");
        t.setTooltip (txt ("La forma de la curva"));
        t.cell = [&t] (int i)
        {
            const float w = (float) t.getWidth() / (float) numCurves;
            return juce::Rectangle<float> (w * (float) i, 0.0f, w, (float) t.getHeight());
        };
        t.draw = [] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
        {
            // Grabadas en el esmalte; la elegida, encendida
            const auto name = r.removeFromBottom (17.0f);
            const auto c = r.getCentre();
            juce::Path p;
            for (int k = 0; k <= 40; ++k)
            {
                const float x = 2.0f * (float) k / 40.0f - 1.0f;
                const juce::Point<float> at { c.x + x * 12.0f, c.y - juce::jmin (7.5f, r.getHeight() * 0.36f) * curve (i, x * (i == 4 ? 4.3f : i == 3 ? 1.0f : i == 1 ? 1.57f : 2.0f), 0.0f) };
                k == 0 ? p.startNewSubPath (at) : p.lineTo (at);
            }
            const juce::PathStrokeType thin (1.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
            if (chosen)
            {
                for (float w : { 11.0f, 8.0f, 5.0f })
                {
                    g.setColour (juce::Colour (0xffff8232).withAlpha (0.13f));
                    g.strokePath (p, juce::PathStrokeType (w, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                }
                g.setColour (juce::Colour (0xffffb980));
                g.strokePath (p, thin);
            }
            else
            {
                g.setColour (juce::Colours::white.withAlpha (0.13f));
                g.strokePath (p, thin, juce::AffineTransform::translation (0.0f, 1.0f));
                g.setColour (over ? ivory : engraved.withAlpha (0.88f));
                g.strokePath (p, thin);
            }
            g.setColour (ivory.withAlpha (chosen || over ? 1.0f : 0.72f));
            g.setFont (words (r.getWidth() < 48.0f ? 10.5f : 12.0f));
            g.drawFittedText (txt (curveNames[i]), name.toNearestInt(), juce::Justification::centred, 1, 0.75f);
        };

        auto& soft = picker (softclip, "Soft clip");
        soft.setTooltip (txt ("Redondea los picos a la salida"));
        soft.cell = [&soft] (int i) { return i == 0 ? soft.getLocalBounds().toFloat() : juce::Rectangle<float>(); };
        soft.draw = [&soft] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool, bool over)
        {
            if (i != 0) return;
            const bool on = soft.link.choice() == 1;
            const juce::Point<float> c { 26.0f, r.getCentreY() };
            const auto disc = [&] (float d) { return juce::Rectangle<float> (d, d).withCentre (c); };
            if (on)
            {
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffff8232).withAlpha (0.45f), c, juce::Colour (0x00ff8232), c.translated (17.0f, 0.0f), true));
                g.fillEllipse (disc (34.0f));
            }
            g.setColour (engraved.withAlpha (0.65f));
            g.fillEllipse (disc (19.0f));
            g.setGradientFill (juce::ColourGradient (on ? juce::Colour (0xffffe0b0) : juce::Colour (0xff8d8983).brighter (over ? 0.3f : 0.0f), c.translated (-3.0f, -3.5f),
                                                     on ? juce::Colour (0xfff07018) : juce::Colour (0xff3b3a38), c.translated (3.0f, 7.0f), true));
            g.fillEllipse (disc (15.2f));
            label (g, r, "Soft clip", on ? txt ("Sí") : juce::String ("No"));
        };
    }

    Header header() const override                  { return { juce::Colour (0xff405850), ivory, words (15.5f) }; }
    int idealWidth (bool compact) const override    { return compact ? 520 : 640; }

    void resized() override
    {
        const bool narrow = getWidth() < 580;
        auto r = getLocalBounds().withTrimmedTop (headerHeight).reduced (narrow ? 8 : 12, 8);
        dials[0]->setBounds (r.removeFromLeft (juce::jlimit (112, narrow ? 126 : 166, r.getHeight() - 30)));
        r.removeFromLeft (narrow ? 4 : 10);
        auto side = r.removeFromRight (118);
        r.removeFromRight (narrow ? 2 : 8);
        const int h = side.getHeight() / 4;
        for (int i = 1; i < 4; ++i) dials[i]->setBounds (side.removeFromTop (h));
        pickers[1]->setBounds (side);
        pickers[0]->setBounds (r.removeFromBottom (juce::jlimit (38, 50, r.getHeight() / 4)));
        r.removeFromBottom (4);
        window.setBounds (r);
    }

    void animate (bool fresh, bool changed) override
    {
        if (fresh)
            level = juce::jmax (signal.in (0), level * 0.88f);
        else if (! signal.live || ! animated)
            level = 0.0f;

        if (fresh || changed) repaint (window.getBounds());
    }

    void renderBackground (int width, int height, float scale) override
    {
        // Esmalte: una mano de pintura casi lisa, con la luz arriba a la izquierda
        enamel = px::blank (width, height);
        juce::Image::BitmapData to (enamel, juce::Image::BitmapData::writeOnly);
        const float w = (float) width, h = (float) height;

        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
            {
                const float X = (float) x / scale, Y = (float) y / scale, across = ((float) x * 0.35f * w / h + (float) y) / (h * (1.0f + 0.35f * w * w / (h * h)));
                auto c = across < 0.5f ? px::mix (px::Light { 98, 125, 114 }, px::Light { 75, 100, 90 }, across * 2.0f) : px::mix (px::Light { 75, 100, 90 }, px::Light { 54, 74, 67 }, across * 2.0f - 1.0f);
                const float away = std::sqrt ((X - 150.0f) * (X - 150.0f) + (Y - 20.0f) * (Y - 20.0f)) / 480.0f;
                c = c * (1.0f - 0.12f * away) + px::Light { 26, 26, 25 } * juce::jmax (0.0f, 1.0f - away * 1.6f);
                const float relief = 3.2f * (px::noise (X * 0.7f, Y * 0.7f) - px::noise (X * 0.7f + 0.5f, Y * 0.7f + 0.7f)) + 2.4f * (px::hash (x, y) - 0.5f);
                if (Y < (float) headerHeight) c = c * 0.72f;
                else if (Y < (float) headerHeight + 1.0f) c = c + px::Light { 14, 14, 14 };
                reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y))->setARGB (255, px::byte (c.r + relief), px::byte (c.g + relief), px::byte (c.b + relief));
            }

        pixelScale = scale;
    }

    void draw (juce::Graphics& g) override
    {
        g.drawImage (enamel, getLocalBounds().toFloat());

        // La sombra del marco sobre el esmalte
        const auto frame = window.getBounds().toFloat().reduced (1.0f);
        const float corner = juce::jmin (50.0f, frame.getHeight() * 0.34f);
        for (int i = 4; i > 0; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.055f));
            g.fillRoundedRectangle (frame.translated (0.8f, 2.0f).expanded ((float) i * 1.1f), corner + (float) i);
        }

        drawGlow (frame.reduced (5.0f), corner - 5.0f);

        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path hole;
            hole.addRoundedRectangle (frame.reduced (4.5f), corner - 4.5f);
            g.reduceClipRegion (hole);
            g.setOpacity (1.0f);
            g.drawImage (glow, frame.reduced (5.0f).expanded (1.0f));
            // El vidrio: un velo de luz arriba
            g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.10f), 0.0f, frame.getY(), juce::Colours::white.withAlpha (0.0f), 0.0f, frame.getCentreY() + 8.0f, false));
            g.fillRect (frame);
        }

        juce::ColourGradient steel (juce::Colour (0xffd9d6cf), 0.0f, frame.getY(), juce::Colour (0xffc4c1ba), 0.0f, frame.getBottom(), false);
        steel.addColour (0.12, juce::Colour (0xff8e8b85));
        steel.addColour (0.50, juce::Colour (0xff6c6a66));
        steel.addColour (0.88, juce::Colour (0xff8d8a84));
        g.setGradientFill (steel);
        g.drawRoundedRectangle (frame.reduced (2.5f), corner - 2.5f, 4.0f);
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.drawRoundedRectangle (frame.reduced (4.9f), corner - 4.9f, 1.0f);
        g.setColour (engraved.withAlpha (0.55f));
        g.drawRoundedRectangle (frame.reduced (0.3f), corner, 0.8f);
    }

private:
    float driveSize() const
    {
        return juce::jmin ((float) dials[0]->getWidth() - 30.0f, (float) dials[0]->getHeight() - 42.0f - 22.0f, 122.0f);
    }

    static void label (juce::Graphics& g, juce::Rectangle<float> r, const juce::String& name, const juce::String& value)
    {
        r = r.withTrimmedLeft (57.0f).withSizeKeepingCentre (r.getWidth() - 57.0f, 33.0f);
        g.setColour (ivory.withAlpha (0.72f));
        g.setFont (words (12.5f));
        g.drawText (name, r.removeFromTop (16.0f), juce::Justification::centredLeft, false);
        g.setColour (ivory);
        g.setFont (words (14.5f));
        g.drawFittedText (value, r.toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }

    /** El interior de la ventana: el filamento frío, el tramo encendido y la luz que da. */
    void drawGlow (juce::Rectangle<float> area, float corner)
    {
        const float s = pixelScale;
        const int w = juce::roundToInt (area.getWidth() * s), h = juce::roundToInt (area.getHeight() * s);
        if (w < 8 || h < 8) return;
        if (glow.isNull() || glow.getWidth() != w || glow.getHeight() != h) glow = px::blank (w, h);

        const float gain = std::pow (10.0f, v (drive) / 20.0f), amount = v (color) / 100.0f, now = juce::jlimit (0.0f, 1.0f, level);
        const int kind = juce::roundToInt (v (type));
        // Cuánto dobla la curva a la señal que suena: 0 si pasa recta
        const float in = now * gain, bent = in > 1.0e-4f ? juce::jlimit (0.0f, 1.0f, std::abs (in - curve (kind, in, amount)) / in) : 0.0f;
        const float warmth = now > 0.002f ? 0.34f + 0.66f * std::sqrt (bent) : 0.0f;

        constexpr int points = 240;
        const float margin = juce::jmax (16.0f, corner * 0.5f) * s;
        const auto part = [&] (float from, float to)
        {
            juce::Path p;
            for (int i = 0; i <= points; ++i)
            {
                const float x = from + (to - from) * (float) i / points;
                const juce::Point<float> at { (float) w * 0.5f + x * ((float) w * 0.5f - margin), (float) h * 0.5f - (float) h * 0.35f * juce::jlimit (-1.1f, 1.1f, curve (kind, x * gain, amount)) };
                i == 0 ? p.startNewSubPath (at) : p.lineTo (at);
            }
            return p;
        };
        const auto stroke = [s] (float width) { return juce::PathStrokeType (width * s, juce::PathStrokeType::curved, juce::PathStrokeType::rounded); };

        {
            juce::Graphics g (glow);
            g.fillAll (juce::Colour (0xff0b0a0a));
            const auto cold = part (-1.0f, 1.0f);
            g.setColour (juce::Colour (0xff4a4440));
            g.strokePath (cold, stroke (2.6f));
            g.setColour (juce::Colour (0xffd6c8ba).withAlpha (0.38f));
            g.strokePath (cold, stroke (0.8f));
        }

        if (warmth <= 0.0f) return;

        // El tramo encendido, en gris, y desenfocado a tres distancias: así se reparte la luz de verdad
        juce::Image hot (juce::Image::SingleChannel, w, h, true, juce::SoftwareImageType());
        {
            juce::Graphics g (hot);
            g.setColour (juce::Colours::white);
            g.strokePath (part (-now, now), stroke (3.0f));
        }
        std::vector<float> wire ((size_t) (w * h)), close, wide;
        {
            const juce::Image::BitmapData d (hot, juce::Image::BitmapData::readOnly);
            for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) wire[(size_t) (y * w + x)] = (float) *d.getPixelPointer (x, y) / 255.0f;
        }
        close = wire;
        blur (close, w, h, juce::jmax (1, juce::roundToInt (1.6f * s)));
        wide = close;
        blur (wide, w, h, juce::jmax (2, juce::roundToInt (5.0f * s)));

        const auto core = heat (juce::jmin (1.0f, warmth * 1.05f)), halo = heat (warmth * 0.62f), air = heat (warmth * 0.45f);
        const float reach = 1.0f / (0.55f * (float) w), power = warmth * std::sqrt (now);
        const juce::Image::BitmapData to (glow, juce::Image::BitmapData::readWrite);

        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
            {
                auto* p = reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y));
                const auto i = (size_t) (y * w + x);
                const float dx = ((float) x - 0.5f * (float) w) * reach, dy = ((float) y - 0.5f * (float) h) * reach, fall = juce::jmax (0.0f, 1.0f - (dx * dx + dy * dy) * 1.7f);
                const float a = juce::jmin (1.0f, wire[i]), b = 1.15f * close[i], c = 1.5f * wide[i] + 0.17f * power * fall * fall;
                const auto add = [&] (float base, float k, float l, float m) { return px::byte (base * (1.0f - a) + a * k + b * l + c * m); };
                p->setARGB (255, add (p->getRed(), core.getRed(), halo.getRed(), air.getRed()), add (p->getGreen(), core.getGreen(), halo.getGreen(), air.getGreen()),
                                 add (p->getBlue(), core.getBlue(), halo.getBlue(), air.getBlue()));
            }
    }

    /** Donde se arrastra la curva. */
    struct Window final  : public juce::Component, public juce::SettableTooltipClient
    {
        explicit Window (SaturatorFace& f)  : sideways (f.audio, f.effect, drive), upDown (f.audio, f.effect, color)
        {
            setTitle ("Curva");
            setTooltip (txt ("Arrastra: a los lados, Drive; arriba y abajo, Color"));
            setMouseCursor (juce::MouseCursor::DraggingHandCursor);
        }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isLeftButtonDown()) return;
            upDown.begin();
            sideways.begin (false);
            start = { sideways.normalised(), upDown.normalised() };
            dragging = true;
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (! dragging) return;
            const float fine = e.mods.isShiftDown() ? 6.0f : 1.0f;
            sideways.moveNormalised (juce::jlimit (0.0f, 1.0f, start.x + (float) e.getDistanceFromDragStartX() / (fine * (float) getWidth())));
            upDown.moveNormalised (juce::jlimit (0.0f, 1.0f, start.y - (float) e.getDistanceFromDragStartY() / (fine * (float) getHeight())));
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (! dragging) return;
            dragging = false;
            upDown.end();
            sideways.end();
        }

        Link sideways, upDown;
        juce::Point<float> start;
        bool dragging = false;
    };

    Window window;
    px::Sprite knob;
    juce::Image enamel, glow;
    float level = 0.0f, pixelScale = 1.0f;
};

std::unique_ptr<Face> createSaturator (AudioEngine& a, fx::Effect& e)   { return std::make_unique<SaturatorFace> (a, e); }
}
