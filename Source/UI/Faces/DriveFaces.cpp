// Las caras de la familia de saturación: Overdrive, Redux, Mutation y Strata.
#include "Panel.h"
#include "Engine/Effects/MutationCapture.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    constexpr float pi = juce::MathConstants<float>::pi, twoPi = juce::MathConstants<float>::twoPi;
}

//==============================================================================
/** Overdrive: un pedal de chapa con pintura martilleada. */
class OverdriveFace final  : public PanelFace
{
    enum { drive, tone, lowCut, output, mix };
public:
    OverdriveFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Franklin Gothic", "Medium", "Medium", 16.0f, juce::Colour (0xff1d1a12), juce::Colour (0xffffc75e), juce::Colour (0xff1a150e),
                             juce::Colour (0x381d1a12), juce::Colour (0xff1d1a12), juce::Colour (0xfff6efdc), 50.0f },
                     { 208.0f, 158.0f, 46.0f, 190.0f, -30.0f, 1.16f, 0.44f, 620.0f, 3.0f, 0.0f, 0.90f },
                     BinaryData::mando_baquelita_png, BinaryData::mando_baquelita_pngSize, { 620, 530 },
                     txt ("Drag horizontally for Pitch, vertically for Drive."))
    {
        corner = 6.0f;
        dial (drive, "Drive", [this] (juce::Graphics& g, Dial& d) { paintBig (g, d); });
        knob (tone, "Tone"); knob (lowCut, "Low Cut"); knob (output, "Volume", 0.667f); knob (mix, "Dry/Wet");
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { tone, 1.0f / 300.0f }, DragArea::Axis { drive, 1.0f / 150.0f } }; };
    }

    void arrange() override
    {
        const int left = getWidth() < 580 ? 190 : 226;
        dials[0]->setBounds (24, 36, left - 34, getHeight() - 40);
        const int high = juce::jlimit (84, 118, juce::roundToInt ((float) getHeight() * 0.37f));
        screens = { { (float) left + 6.0f, 50.0f, (float) (getWidth() - left - 36), (float) (getHeight() - 50 - high - 12) } };
        row ({ left, getHeight() - high - 5, getWidth() - left - 24, high }, { dials[1], dials[2], dials[3], dials[4] });
    }

    void material (juce::Image& image, float s) override
    {
        const auto cell = [] (float x, float y)
        {
            const int i = (int) std::floor (x / 7.0f), j = (int) std::floor (y / 7.0f);
            float best = 81.0f;
            for (int a = -1; a < 2; ++a)
                for (int b = -1; b < 2; ++b)
                {
                    const float dx = x - ((float) (i + a) + px::hash (i + a, j + b)) * 7.0f, dy = y - ((float) (j + b) + px::hash (j + b + 91, i + a)) * 7.0f;
                    best = juce::jmin (best, dx * dx + dy * dy);
                }
            return std::sqrt (best);
        };
        px::shade (image, s, getLocalBounds().toFloat(), [&, this] (float x, float y, px::Layer& c, int i, int j)
        {
            const float light = matt.top - matt.fall * std::hypot (x - matt.lx, y - matt.ly) / matt.reach, dent = cell (x + 0.9f, y + 1.2f) - cell (x, y),
                        n = (px::hash (i, j) - 0.5f) * 3.0f, k = y < 30.0f ? matt.head : 1.0f;
            c.over (juce::jmin (255.0f, (matt.r * light + dent * 4.2f + n) * k), (matt.g * light + dent * 3.4f + n) * k, juce::jmax (0.0f, (matt.b * light + dent * 2.0f + n) * k), 1.0f);
        });
        const float w = (float) getWidth(), h = (float) getHeight();
        int q = 0;
        for (auto at : { juce::Point<float> (14.0f, 44.0f), { w - 14.0f, 44.0f }, { 14.0f, h - 14.0f }, { w - 14.0f, h - 14.0f } })
        {
            const float turn = 0.6f + (float) q++ * 0.8f;
            px::shade (image, s, juce::Rectangle<float> (20.0f, 20.0f).withCentre (at), [=] (float x, float y, px::Layer& c, int, int)
            {
                c.dark (0.4f * px::smooth (7.5f, 3.0f, std::hypot (x - at.x - 1.0f, y - at.y - 1.6f)));
                const float e = px::clamp (5.0f - std::hypot (x - at.x, y - at.y));
                if (e <= 0.0f) return;
                const float slot = std::abs ((x - at.x) * std::sin (turn) - (y - at.y) * std::cos (turn)) < 0.8f ? 0.25f : 1.0f;
                const float v = px::film ((0.20f + 0.5f * px::clamp (0.5f - (x - at.x) * 0.06f - (y - at.y) * 0.10f)) * slot);
                c.over (v, v * 0.98f, v * 0.94f, e);
            });
        }
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (s));
        g.setColour (juce::Colours::black.withAlpha (0.16f));
        g.fillRect (0.0f, 29.4f, w, 0.9f);
        g.setColour (juce::Colours::white.withAlpha (0.26f));
        g.fillRect (0.0f, 30.3f, w, 0.9f);
    }

    bool listen (bool on) override
    {
        if (on) scope.read (effect, 1200);
        return false;
    }

    void live (juce::Graphics& g) override
    {
        const auto r = screens[0].reduced (12.0f, 10.0f);
        g.setColour (juce::Colour (0x1fffebbe));
        g.fillRect (r.getX(), r.getCentreY() - 0.4f, r.getWidth(), 0.8f);
        const juce::Colour dry (0x5cffebbe);
        if (sounding())
        {
            line (g, scope.input (r), dry, 1.1f);
            glow (g, scope.output (r), look.accent, 1.9f, 6.0f);
            return;
        }
        // Quieto: un ejemplo con la misma curva del efecto
        const float d = v (drive) / 100.0f, k = 1.0f + d * d * 40.0f, half = r.getHeight() * 0.5f;
        const auto src = [] (float t) { return (0.62f * std::sin (t * 7.0f * pi) + 0.38f * std::sin (t * 14.0f * pi + 0.6f)) * (0.55f + 0.45f * std::sin (t * pi)); };
        const auto shape = [k] (float x) { x *= k; return std::tanh (x + 0.15f * x * x / (1.0f + x * x)); };
        const float level = 0.92f / shape (1.0f);
        dashed (g, curve (200, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), r.getCentreY() - 0.88f * half * src (t)); }), dry, 1.2f);
        glow (g, curve (320, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), r.getCentreY() - half * level * shape (src (t))); }), look.accent.withAlpha (0.78f), 1.9f, 6.0f);
    }

private:
    void paintBig (juce::Graphics& g, Dial& d)
    {
        const auto r = d.getLocalBounds().toFloat();
        const float size = juce::jlimit (80.0f, 132.0f, juce::jmin (r.getWidth() - 34.0f, r.getHeight() - 74.0f)), high = size + 60.0f;
        const juce::Point<float> c { r.getCentreX(), r.getCentreY() - high * 0.5f + size * 0.5f + 12.0f };
        g.setColour (look.ink);
        for (int i = 0; i <= 10; ++i)
        {
            const float a = pi * (0.75f + 1.5f * (float) i / 10.0f), in = size * 0.5f + 7.0f, out = in + (i % 5 == 0 ? 7.0f : 4.0f);
            g.drawLine (c.x + std::cos (a) * in, c.y + std::sin (a) * in, c.x + std::cos (a) * out, c.y + std::sin (a) * out, i % 5 == 0 ? 2.0f : 1.3f);
        }
        drawKnob (g, piece, c, size, d.link.normalised(), look.mark, juce::Colours::transparentBlack, juce::Colours::transparentBlack);
        write (g, d.amount(), { c.x, c.y + size * 0.5f + 28.0f }, look.words (19.0f), look.ink, juce::Justification::horizontallyCentred);
        write (g, "Drive", { c.x, c.y + size * 0.5f + 44.0f }, look.words (14.0f), d.isHot() ? look.ink : look.dim(), juce::Justification::horizontallyCentred);
    }
    Scope scope;
};

//==============================================================================
/** Redux: una pantalla de cristal líquido, con los escalones que hace de verdad. */
class ReduxFace final  : public PanelFace
{
    enum { bits, downsample, mix };
    static constexpr int samples = 512;
    const juce::Colour on { 0xff1a2218 };
public:
    ReduxFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Verdana", "Regular", "Bold", 13.0f, juce::Colour (0xff24272a), juce::Colour (0xff24272a), juce::Colour (0xff9eac8e),
                             juce::Colour (0x3324272a), juce::Colour (0xff24272a), juce::Colour (0xfff4f1ea), 50.0f },
                     { 172.0f, 174.0f, 172.0f, 180.0f, -20.0f, 1.10f, 0.24f, 620.0f, 5.0f, 2.0f, 0.94f },
                     BinaryData::mando_negro_png, BinaryData::mando_negro_pngSize, { 600, 440 },
                     txt ("Drag horizontally for Downsample, vertically for Bit Depth."))
    {
        sunk = false;
        corner = 3.0f;
        knob (bits, "Bits").words = [] (float x) { return juce::String (juce::roundToInt (x)); };
        knob (downsample, "Downsample").words = [] (float x) { return juce::String (x, x < 10.0f ? 1 : 0) + txt ("×"); };
        knob (mix, "Dry/Wet");
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { downsample, 1.0f / 300.0f }, DragArea::Axis { bits, 1.0f / 120.0f } }; };
    }

    void arrange() override
    {
        auto r = screenOverRow (26.0f);
        screens[0] = screens[0].withTrimmedTop (6.0f).withTrimmedBottom (6.0f);
        row (r.reduced (juce::jmax (0, (getWidth() - 440) / 4), 0), { dials[0], dials[1], dials[2] });
    }

    void material (juce::Image& image, float s) override
    {
        PanelFace::material (image, s);
        // La celda, en un número entero de píxeles: así todos los puntos salen iguales
        unit = juce::jmax (2.0f, std::round (2.5f * s)) / s;
        const auto p = screens[0];
        px::shade (image, s, p.expanded (12.0f), [&] (float x, float y, px::Layer& c, int, int)
        {
            const float e = px::clamp (0.5f - px::toEdge (x, y, p.expanded (8.0f), 8.0f) * 1.5f);
            if (e <= 0.0f) return;
            const float d = px::toEdge (x, y, p, 3.0f), f = 30.0f + (d < 4.0f ? 10.0f * px::smooth (4.0f, 0.0f, d) * px::smooth (p.getY(), p.getBottom(), y) : 0.0f);
            c.over (f, f + 1.0f, f + 3.0f, e);
        });
        px::shade (image, s, p, [&] (float x, float y, px::Layer& c, int, int)
        {
            const float light = (1.03f - 0.10f * (x - p.getX()) / p.getWidth() - 0.05f * (y - p.getY()) / p.getHeight())
                                 * (1.0f - 0.42f * std::exp (-(y - p.getY()) / 4.0f) - 0.22f * std::exp (-(x - p.getX()) / 4.0f));
            c.over (158.0f * light, 172.0f * light, 142.0f * light, 1.0f);
        });
        columns = juce::jmax (8, (int) (p.getWidth() / unit));
        rows = juce::jmax (8, (int) ((p.getHeight() - 20.0f) / unit));
        lcd = juce::Image (juce::Image::ARGB, columns, rows, true, juce::SoftwareImageType());
    }

    bool listen (bool sound) override
    {
        if (sound) scope.read (effect, samples);
        return false;
    }

    void live (juce::Graphics& g) override
    {
        if (lcd.isNull()) return;
        lcd.clear (lcd.getBounds());
        const float middle = (float) rows * 0.5f, reach = middle - 2.0f;
        {
            juce::Image::BitmapData data (lcd, juce::Image::BitmapData::readWrite);
            const auto dot = [&] (int x, int y, float a)
            {
                if (juce::isPositiveAndBelow (x, columns) && juce::isPositiveAndBelow (y, rows) && data.getPixelColour (x, y).getFloatAlpha() < a)
                    data.setPixelColour (x, y, on.withAlpha (a));
            };
            const auto run = [&] (int x, int from, int to, float a) { for (int y = juce::jmin (from, to); y <= juce::jmax (from, to); ++y) dot (x, y, a); };
            for (int i = 0; i < columns; i += 4) dot (i, (int) middle, 0.28f);

            const bool sound = sounding();
            const float levels = (float) (1 << (juce::roundToInt (v (bits)) - 1)), hold = juce::jmax (1.0f, v (downsample)), wet = v (mix) / 100.0f;
            const auto example = [] (float s) { const float t = s / (float) samples; return 0.86f * std::sin (t * pi * 3.2f + 0.3f) * (0.75f + 0.25f * std::sin (t * pi * 9.0f)); };
            int lastIn = 0, lastOut = 0;
            for (int i = 0; i < columns; ++i)
            {
                const float s = (float) i / (float) columns * (float) samples;
                float in = 0.0f, out = 0.0f;
                if (sound)
                {
                    const auto at = (size_t) juce::jmin ((int) scope.wave.in.size() - 1, scope.first + (int) s);
                    in = scope.wave.in[at] * scope.inGain;
                    out = scope.wave.left[at] * scope.outGain;
                }
                else
                {
                    in = example (s);
                    const float held = example (std::floor (s / hold) * hold);
                    out = in + ((levels > 30000.0f ? held : std::round (held * levels) / levels) - in) * wet;
                }
                const int a = juce::roundToInt (middle - in * reach), b = juce::roundToInt (middle - out * reach);
                run (i, i == 0 ? a : lastIn, a, 0.26f);
                run (i, i == 0 ? b : lastOut, b, 0.88f);
                dot (i, b + 1, 0.88f);
                lastIn = a;
                lastOut = b;
            }
        }
        const auto p = screens[0];
        juce::Graphics::ScopedSaveState state (g);
        g.setImageResamplingQuality (juce::Graphics::lowResamplingQuality);
        const auto place = [&] (float dx, float dy) { return juce::AffineTransform::scale (unit).translated (p.getX() + dx, p.getY() + dy); };
        g.setOpacity (0.22f);
        g.drawImageTransformed (lcd, place (1.0f, 1.2f));
        g.setOpacity (1.0f);
        g.drawImageTransformed (lcd, place (0.0f, 0.0f));
        // Los huecos entre los puntos
        g.setColour (juce::Colour (0xff9caa8c).withAlpha (0.55f));
        const float gap = 1.0f / scale;
        for (int i = 1; i <= columns; ++i) g.fillRect (p.getX() + (float) i * unit - gap, p.getY(), gap, (float) rows * unit);
        for (int j = 1; j <= rows; ++j) g.fillRect (p.getX(), p.getY() + (float) j * unit - gap, (float) columns * unit, gap);

        const auto font = sized ("Lucida Console", "Regular", 12.0f);
        const float hz = juce::jmax (8000.0f, sampleRate()) / juce::jmax (1.0f, v (downsample));
        write (g, juce::String (juce::roundToInt (v (bits))) + (v (bits) < 1.5f ? " bit" : " bits"), { p.getX() + 8.0f, p.getBottom() - 7.0f }, font, on.withAlpha (0.9f));
        write (g, hzText (hz), { p.getRight() - 8.0f, p.getBottom() - 7.0f }, font, on.withAlpha (0.9f), juce::Justification::right);
        juce::Path shine;
        shine.addQuadrilateral (p.getX(), p.getY(), p.getX() + p.getWidth() * 0.38f, p.getY(), p.getX() + p.getWidth() * 0.27f, p.getBottom(), p.getX(), p.getBottom());
        g.setColour (juce::Colours::white.withAlpha (0.09f));
        g.fillPath (shine);
    }

private:
    float sampleRate() const    { const float r = effect.displayState().sampleRate.load(); return r > 1000.0f ? r : 48000.0f; }
    juce::Image lcd;
    float unit = 2.5f;
    int columns = 8, rows = 8;
    Scope scope;
};

//==============================================================================
#include "MutationStrip.inc"
/** Mutation: a la izquierda, la curva que pliega; a la derecha, la onda ya plegada. */
class MutationFace final  : public PanelFace
{
    MutationStrip strip;
    enum { fold, back, cut, downsample, mix };
public:
    MutationFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Ebrima", "Regular", "Bold", 14.5f, juce::Colour (0xfff0e9f1), juce::Colour (0xffe08fc0), juce::Colour (0xff140f15),
                             juce::Colour (0x8c0c060e), juce::Colour (0xffe08fc0), juce::Colour (0xfff4f1ea), 46.0f },
                     { 62.0f, 44.0f, 66.0f, 330.0f, -20.0f, 1.24f, 0.66f },
                     BinaryData::mando_grafito_png, BinaryData::mando_grafito_pngSize, { 660, 520 },
                     txt ("Drag horizontally for Cutoff, vertically for Fold.")), strip (a,e,look)
    {
        addAndMakeVisible (strip);
        strip.layout=[this] { resized(); repaint(); };
        for (int j=5;j<mutation::count;++j) shown.insert (j);
        knob (fold, "Fold"); knob (back, "Feedback").words = [] (float x) { return juce::String (juce::roundToInt (x)); }; knob (cut, "Cutoff");
        knob (downsample, "Downsample").words = [] (float x) { return juce::String (juce::jmax (1, (int) x)); };
        knob (mix, "Dry/Wet");
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { cut, 1.0f / 300.0f }, DragArea::Axis { fold, 1.0f / 150.0f } }; };
    }

    void arrange() override
    {
        row (screenOverRow(), { dials[0], dials[1], dials[2], dials[3], dials[4] });
        strip.setBounds (12,35,getWidth()-24,strip.expanded() ? getHeight()-40 : 27);
        strip.toFront (false);
        auto all = screens[0].withTrimmedTop (20.f);
        const float square = juce::jmin (all.getHeight() + 10.0f, all.getWidth() * 0.32f);
        const auto left = all.removeFromLeft (square);
        all.removeFromLeft (12.0f);
        screens = { all, left };
    }

    bool listen (bool on) override
    {
        strip.repaint();
        if (on) scope.read (effect, 6000, false);
        float peak = 0.0f;
        if (on) for (size_t i = scope.wave.in.size() - 1200; i < scope.wave.in.size(); ++i) peak = juce::jmax (peak, std::abs (scope.wave.in[i]));
        level = peak > level ? peak : level * 0.86f;
        if (level < 0.002f) level = 0.0f;
        return level > 0.0f;
    }

    void live (juce::Graphics& g) override
    {
        const auto a = screens[1].reduced (14.0f), b = screens[0].reduced (12.0f, 14.0f);
        const int circuit = juce::roundToInt (v (mutation::model));
        const float gain = circuit ? std::exp2 (v (fold)*.054f) : 1.0f + v (fold) * 0.047f, wet = v (mix) / 100.0f;
        const juce::Colour faint = look.ink.withAlpha (0.10f), hot (0xfff3b3d6);
        g.setColour (faint);
        g.fillRect (a.getX(), a.getCentreY(), a.getWidth(), 0.8f);
        g.fillRect (a.getCentreX(), a.getY(), 0.8f, a.getHeight());
        g.fillRect (b.getX(), b.getCentreY(), b.getWidth(), 0.8f);

        juce::Path straight;
        straight.startNewSubPath (a.getBottomLeft());
        straight.lineTo (a.getTopRight());
        dashed (g, straight, look.ink.withAlpha (0.30f), 1.0f);
        const auto at = [&] (float x) { return juce::Point<float> (a.getCentreX() + x * a.getWidth() * 0.5f, a.getCentreY() - mutation::curve (circuit,x * gain) * a.getHeight() * 0.46f); };
        glow (g, curve (240, [&] (float t) { return at (2.0f * t - 1.0f); }), hot, 2.0f, 6.0f);
        if (level > 0.0f)
        {
            const float x = juce::jmin (1.0f, level);
            dot (g, at (x), 4.0f, juce::Colours::white);
            dot (g, at (-x), 4.0f, juce::Colours::white);
        }

        if (sounding())
        {
            line (g, scope.input (b), look.ink.withAlpha (0.30f), 1.0f);
            glow (g, scope.output (b), hot, 1.3f, 4.0f);
        }
        else
        {
            const auto s = [] (float t) { const float q = t * 2.0f; return std::exp (-(q - std::floor (q)) * 2.1f) * (0.95f - 0.35f * std::floor (juce::jmin (q, 1.9f))) * std::sin (t * 24.0f * twoPi); };
            const float half = b.getHeight() * 0.5f;
            line (g, curve (600, [&] (float t) { return juce::Point<float> (b.getX() + t * b.getWidth(), b.getCentreY() - half * s (t)); }), look.ink.withAlpha (0.24f), 1.0f);
            line (g, curve (1000, [&] (float t) { return juce::Point<float> (b.getX() + t * b.getWidth(), b.getCentreY() - half * (s (t) + (0.70f * mutation::curve (circuit,s (t) * gain) + 0.26f * s (t) - s (t)) * wet)); }), hot.withAlpha (0.72f), 1.3f);
        }
        write (g, "In", { screens[0].getRight() - 52.0f, screens[0].getY() + 17.0f }, look.words (12.0f), look.ink.withAlpha (0.55f), juce::Justification::right);
        write (g, "Out", { screens[0].getRight() - 14.0f, screens[0].getY() + 17.0f }, look.words (12.0f), hot, juce::Justification::right);
    }

private:
    Scope scope;
    float level = 0.0f;
};

//==============================================================================
/** Strata: el sonido, en capas. Abajo los graves, sin tocar; por encima del cruce, el calor. */
class StrataFace final  : public PanelFace
{
    enum { cross, heat, body, cut, mix };
public:
    StrataFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Sitka Text", "Regular", "Bold", 14.5f, juce::Colour (0xfff4e9dc), juce::Colour (0xfff0a868), juce::Colour (0xff18120f),
                             juce::Colour (0x80100804), juce::Colour (0xfff0a868), juce::Colour (0xff24140a), 46.0f },
                     { 74.0f, 56.0f, 45.0f, 198.0f, -20.0f, 1.24f, 0.62f, 620.0f, 3.0f, 2.0f, 0.82f, 0.35f },
                     BinaryData::mando_bronce_png, BinaryData::mando_bronce_pngSize, { 660, 520 },
                     txt ("Drag horizontally for crossover or cutoff, vertically for warmth."))
    {
        knob (cross, "Crossover"); knob (heat, "Warmth"); knob (body, "Body"); knob (cut, "Cutoff"); knob (mix, "Dry/Wet");
        scene.axes = [this] (juce::Point<float> at)
        {
            const auto r = plot();
            const float x = at.x + screens[0].getX();
            const bool first = std::abs (x - hzToX (v (cross), r.getX(), r.getWidth())) < std::abs (x - hzToX (v (cut), r.getX(), r.getWidth()));
            return std::pair { DragArea::Axis { first ? cross : cut, 1.0f / r.getWidth(), std::log2 (1000.0f) }, DragArea::Axis { heat, 1.0f / 150.0f } };
        };
    }

    void arrange() override     { row (screenOverRow(), { dials[0], dials[1], dials[2], dials[3], dials[4] }); }

    void still (juce::Graphics& g) override
    {
        const auto r = plot();
        for (auto [hz, name] : { std::pair<float, const char*> { 100.0f, "100" }, { 1000.0f, "1 k" }, { 10000.0f, "10 k" } })
            write (g, name, { hzToX (hz, r.getX(), r.getWidth()), screens[0].getBottom() - 8.0f }, look.words (11.0f), look.ink.withAlpha (0.55f), juce::Justification::horizontallyCentred);
    }

    bool listen (bool on) override
    {
        if (on)
        {
            wave.read (effect, Spectrum::size);
            for (size_t i = 0; i < wave.left.size(); ++i) wave.left[i] = 0.5f * (wave.left[i] + wave.right[i]);
            const float rate = effect.displayState().sampleRate.load();
            before.feed (wave.in.data(), rate);
            after.feed (wave.left.data(), rate);
        }
        else { before.fall (3.0f); after.fall (3.0f); }
        const bool loud = ! after.silent() || ! before.silent();
        rest = loud ? 0.0f : juce::jmin (1.0f, rest + 0.12f);
        return loud || rest < 1.0f;
    }

    void live (juce::Graphics& g) override
    {
        const auto r = plot();
        const float base = r.getBottom(), high = r.getHeight();
        const float xc = hzToX (v (cross), r.getX(), r.getWidth()), xt = hzToX (v (cut), r.getX(), r.getWidth());
        const float warm = v (heat) / 100.0f;
        const auto over = [&] (float t) { return 1.0f - 1.0f / (1.0f + std::pow (10.0f, (t * r.getWidth() + r.getX() - xc) / r.getWidth() * 16.0f)); };
        const auto layer = [&] (auto&& f, juce::Colour top, juce::Colour bottom, float alpha)
        {
            fillUnder (g, curve (300, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), base - juce::jlimit (0.0f, 1.0f, f (t)) * high); }), base, r.getY(), top.withMultipliedAlpha (alpha), bottom.withMultipliedAlpha (alpha));
        };
        // Tres mantos, cada vez más calientes: con más Calor, el de dentro llega más arriba. Con el tipo escrito y fuera de la
        // lambda: Visual Studio 2026 no lo deduce dentro de una genérica
        const std::pair<float, juce::Colour> heats[] = { { 1.0f, juce::Colour (0xff8e3416) }, { 0.45f + 0.45f * warm, juce::Colour (0xffcf5f22) }, { 0.10f + 0.62f * warm, juce::Colour (0xffffb35e) } };
        const auto coats = [&] (auto&& in, auto&& out, float alpha)
        {
            layer ([&] (float t) { return out (t) * (1.0f - over (t)); }, juce::Colour (0xebd6c8b8), juce::Colour (0xbf968878), alpha);
            for (auto [k, c] : heats)
                layer ([&, k = k] (float t) { return out (t) * over (t) * k; }, c, c, alpha);
            dashed (g, curve (300, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), base - juce::jlimit (0.0f, 1.0f, in (t)) * high); }), look.ink.withAlpha (0.46f * alpha), 1.0f);
        };

        if (rest > 0.0f)
        {
            const auto env = [] (float t) { return (0.55f + 0.45f * std::exp (-(t - 0.22f) * (t - 0.22f) / 0.02f)) * (1.0f - 0.55f * t) + 0.10f * (px::noise (t * 60.0f, 3.0f) - 0.5f) + 0.06f * (px::noise (t * 170.0f, 8.0f) - 0.5f); };
            const auto low = [&] (float t) { return 1.0f / (1.0f + std::pow (10.0f, (t * r.getWidth() + r.getX() - xt) / r.getWidth() * 9.0f)); };
            coats (env, [&] (float t) { return px::mix (env (t), env (t) * low (t) + 0.20f * warm * (px::noise (t * 110.0f, 5.0f) - 0.3f) * low (t) * over (t), v (mix) / 100.0f * over (t)); }, rest * 0.72f);
        }
        if (rest < 1.0f)
        {
            // 3 dB por octava de inclinación: una mezcla se ve plana, como en los analizadores
            const auto show = [] (const Spectrum& s) { return [&s] (float t) { const float hz = xToHz (t); return (s.at (hz) + 3.0f * std::log2 (hz / 1000.0f) + 76.0f) / 64.0f; }; };
            coats (show (before), show (after), 1.0f);
        }

        const auto font = look.words (12.0f);
        const auto ink = juce::Colour (0xfff8efe4);
        for (auto [x, words, turn] : { std::tuple { xc, juce::String ("Crossover ") + hzText (v (cross)), xt - xc < 124.0f && xc > screens[0].getX() + 116.0f }, { xt, juce::String ("Cutoff ") + hzText (v (cut)), xt > screens[0].getRight() - 120.0f } })
        {
            const float y = screens[0].getY() + 14.0f;
            g.setColour (ink);
            g.fillRect (x - 0.6f, screens[0].getY() + 8.0f, 1.2f, screens[0].getHeight() - 30.0f);
            dot (g, { x, y }, 4.0f, ink);
            write (g, words, { x + (turn ? -9.0f : 9.0f), y + 4.0f }, font, ink, turn ? juce::Justification::right : juce::Justification::left);
        }
    }

private:
    juce::Rectangle<float> plot() const     { return screens[0].reduced (14.0f, 0.0f).withTrimmedTop (18.0f).withTrimmedBottom (24.0f); }
    Wave wave;
    Spectrum before, after;
    float rest = 1.0f;
};

std::unique_ptr<Face> createOverdrive (AudioEngine& a, fx::Effect& e)   { return std::make_unique<OverdriveFace> (a, e); }
std::unique_ptr<Face> createRedux (AudioEngine& a, fx::Effect& e)       { return std::make_unique<ReduxFace> (a, e); }
std::unique_ptr<Face> createMutation (AudioEngine& a, fx::Effect& e)    { return std::make_unique<MutationFace> (a, e); }
std::unique_ptr<Face> createStrata (AudioEngine& a, fx::Effect& e)      { return std::make_unique<StrataFace> (a, e); }
}
