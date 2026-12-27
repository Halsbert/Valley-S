// Glue Compressor: el medidor de aguja de una mesa de mezclas, sobre esmalte granate. Lo que se elige por pasos es una
// clavija de marfil que se cambia de agujero.
#include "Face.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    enum { threshold, ratio, attack, release, makeup, range, mix, softclip };
    const juce::Colour ink { 0xfff3e8d8 }, print { 0xff2a1c14 };

    juce::Font words (float size, bool bold = false)    { return sized ("Constantia", bold ? "Bold" : "Regular", size); }
    juce::Font slanted (float size)                     { return sized ("Constantia", "Italic", size); }
}

class GlueFace final  : public Face
{
public:
    GlueFace (AudioEngine& a, fx::Effect& e)
        : Face (a, e), ivory (BinaryData::mando_marfil_png, BinaryData::mando_marfil_pngSize),
          scene (a, e, "Medidor", txt ("Arrastra la aguja: a la derecha, más compresión (baja el umbral)"))
    {
        const std::pair<int, const char*> order[] = { { threshold, "Umbral" }, { makeup, "Ganancia" }, { range, "Rango" }, { mix, "Mezcla" } };
        for (auto [index, name] : order)
            dial (index, txt (name), [this] (juce::Graphics& g, Dial& d)
            {
                paintKnob (g, d, { ivory, words, ink, juce::Colour (0xff3a120f), juce::Colour (0x801e0606), ink, 52.0f });
            });
        dials[2]->setTooltip (txt ("Lo máximo que puede llegar a comprimir"));

        for (auto [index, name] : { std::pair<int, const char*> { ratio, "Ratio" }, { attack, "Ataque" }, { release, "Liberación" } })
        {
            auto& p = picker (index, txt (name));
            p.cell = [&p] (int i) { const float w = (float) p.getWidth() / 7.0f; return juce::Rectangle<float> (w * (float) i, 0.0f, w, (float) p.getHeight()); };
            p.draw = [this, &p] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
            {
                const juce::Point<float> c { r.getCentreX(), r.getBottom() - 11.0f };
                write (g, p.link.spec().choices[i].upToFirstOccurrenceOf (" ", false, false), { c.x, c.y - 12.0f }, words (12.5f, chosen), chosen || over ? juce::Colour (0xfffff6e6) : ink.withAlpha (0.70f), juce::Justification::horizontallyCentred);
                (chosen ? peg : hole).draw (g, c);
            };
        }

        auto& clip = picker (softclip, "Soft clip");
        clip.setTooltip (txt ("Redondea los picos a la salida"));
        clip.cell = [&clip] (int i) { return i == 0 ? clip.getLocalBounds().toFloat() : juce::Rectangle<float>(); };
        clip.draw = [&clip] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool, bool over)
        {
            if (i != 0) return;
            drawLamp (g, { 17.0f, r.getCentreY() }, 7.2f, clip.link.choice() == 1, juce::Colour (0xffffe9c4), juce::Colour (0xfff08024));
            write (g, "Soft clip", { 33.0f, r.getCentreY() + 4.5f }, words (14.5f), over ? juce::Colours::white : ink);
        };

        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { threshold, -1.0f / (float) scene.getWidth() }, DragArea::Axis() }; };
        addAndMakeVisible (scene);
    }

    Header header() const override                  { return { juce::Colour (0xff4a1a1a), ink, words (15.5f, true) }; }
    int idealWidth (bool compact) const override    { return compact ? 540 : 660; }

    void resized() override
    {
        const bool narrow = getWidth() < 610;
        const float left = narrow ? 12.0f : 20.0f, room = narrow ? 226.0f : 312.0f, high = juce::jmin ((float) getHeight() - 46.0f - 42.0f, room * 0.72f);
        const float wide = juce::jmin (room, high * 1.75f), top = 46.0f + juce::jmax (0.0f, ((float) getHeight() - 88.0f - high) * 0.5f);
        meter = { left + (room - wide) * 0.5f, top, wide, high };
        k = juce::jmin (wide / 312.0f, high / 182.0f);
        pivot = { meter.getCentreX(), meter.getBottom() + 44.0f * k };
        scene.setBounds (meter.toNearestInt());
        pickers[3]->setBounds ((int) meter.getCentreX() - 54, (int) meter.getBottom() + 8, 108, 26);

        auto r = getLocalBounds().withTrimmedTop (headerHeight + 6).withTrimmedBottom (4).withTrimmedLeft ((int) (left + room) + (narrow ? 14 : 22)).withTrimmedRight (narrow ? 8 : 12);
        const int row = juce::jlimit (35, 50, r.getHeight() / 6), knobs = juce::jmin (124, r.getHeight() - 3 * row);
        r = r.withSizeKeepingCentre (r.getWidth(), 3 * row + knobs);
        names = r.getX();
        for (int i = 0; i < 3; ++i)
            pickers[i]->setBounds (r.removeFromTop (row).withTrimmedLeft (narrow ? 80 : 84).withSizeKeepingCentre (r.getWidth() - (narrow ? 80 : 84), 34));
        const int column = r.getWidth() / 4;
        for (auto* d : dials) d->setBounds (r.removeFromLeft (column));
    }

    void animate (bool, bool changed) override
    {
        // La aguja pesa: sube en una décima y vuelve algo más despacio, como las de verdad
        const float to = signal.live && animated ? juce::jlimit (0.0f, 21.0f, -effect.getReductionDb()) : 0.0f, was = needle;
        needle += (to - needle) * (to > needle ? 0.65f : 0.30f);
        if (std::abs (to - needle) < 0.01f) needle = to;
        if (changed || needle != was) repaint (scene.getBounds());
    }

    void renderBackground (int width, int height, float s) override
    {
        base = px::blank (width, height);
        px::shade (base, s, getLocalBounds().toFloat(), [] (float x, float y, px::Layer& c, int i, int j)
        {
            const float l = 1.24f - 0.78f * std::hypot (x - 190.0f, y + 40.0f) / 640.0f, dim = y < (float) headerHeight ? 0.74f : 1.0f;
            const float n = (px::hash (i, j) - 0.5f) * 2.4f + 3.6f * (px::noise (x * 0.7f, y * 0.7f) - px::noise (x * 0.7f + 0.5f, y * 0.7f + 0.7f));
            c.over ((88.0f * l + n + 7.0f) * dim, (24.0f * l + n + 4.0f) * dim, (25.0f * l + n + 4.0f) * dim, 1.0f);
        });

        const auto paper = meter.reduced (13.0f * k);
        const float reach = 26000.0f * k * k, rise = 15000.0f * k * k;
        px::shade (base, s, meter.expanded (14.0f, 14.0f).translated (4.0f, 6.0f), [&] (float x, float y, px::Layer& c, int, int)
        {
            c.dark (0.62f * px::smooth (12.0f, -4.0f, px::toEdge (x - 2.0f, y - 6.0f, meter, 14.0f)));
            const float d = px::toEdge (x, y, meter, 14.0f), e = px::clamp (0.5f - d * 1.4f);
            if (e <= 0.0f) return;
            const float in = px::toEdge (x, y, paper, 5.0f);

            if (in > 0.0f)
            {
                // Bisel de baquelita negra: el canto de arriba coge la luz
                const float edge = juce::jmin (1.0f, -d / 5.0f);
                const float v = px::film (0.030f + 0.30f * (1.0f - edge) * (1.0f - edge) * (px::smooth (meter.getY() + 40.0f, meter.getY(), y) + 0.12f)
                                           + 0.10f * px::smooth (4.0f, 0.0f, in) * px::smooth (meter.getBottom() - 30.0f, meter.getBottom() - 8.0f, y));
                c.over (v * 1.02f, v * 0.98f, v * 0.95f, e);
                return;
            }

            // Papel marfil, con la lámpara detrás y la sombra del bisel
            const float dx = x - pivot.x, dy = y - meter.getBottom() + 4.0f, light = std::exp (-(dx * dx / reach + dy * dy / rise));
            float v = (0.24f + 0.62f * light) * (1.0f + 0.02f * (px::noise (x * 2.2f, y * 2.2f) - 0.5f) + 0.012f * (px::hash ((int) (x * 7.0f), (int) (y * 7.0f)) - 0.5f));
            v *= 1.0f - 0.60f * std::exp (in / 7.0f) * px::smooth (meter.getY() + 80.0f, meter.getY() + 10.0f, y);
            v *= 1.0f - 0.28f * std::exp (in / 5.0f);
            c.over (px::film (v * 1.24f), px::film (v), px::film (v * 0.62f), 1.0f);
        });

        juce::Graphics g (base);
        g.addTransform (juce::AffineTransform::scale (s));
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.fillRect (0.0f, (float) headerHeight, (float) getWidth(), 1.0f);
        const float radius = 168.0f * k;
        juce::Path arc;
        arc.addCentredArc (pivot.x, pivot.y, radius - 6.0f * k, radius - 6.0f * k, 0.0f, angle (0.0f), angle (20.0f), true);
        g.setColour (print);
        g.strokePath (arc, juce::PathStrokeType (1.1f));
        for (int i = 0; i <= 20; ++i)
        {
            const bool major = i % 4 == 0;
            const float a = angle ((float) i), from = radius - 6.0f * k;
            g.setColour (print);
            g.drawLine (juce::Line<float> (pivot.getPointOnCircumference (from, a), pivot.getPointOnCircumference (from + (major ? 12.0f : i % 2 == 0 ? 7.0f : 5.0f) * k, a)), major ? 1.8f : 1.0f);
            if (major) write (g, juce::String (i), pivot.getPointOnCircumference (radius + 17.0f * k, a).translated (0.0f, 4.0f), words (juce::jmax (11.0f, 15.0f * k)), print, juce::Justification::horizontallyCentred);
        }
        write (g, txt ("dB de compresión"), { pivot.x, pivot.y - radius + 58.0f * k }, slanted (juce::jmax (11.0f, 14.0f * k)), print.withAlpha (0.82f), juce::Justification::horizontallyCentred);

        // Por delante de la aguja: la tapa del eje y el reflejo del cristal
        const float capY = meter.getBottom() + 4.0f * k, capTop = meter.getBottom() - 46.0f * k;
        glass = px::Patch::make (paper, s, [&] (float x, float y, px::Layer& c, int, int)
        {
            if (px::toEdge (x, y, paper, 5.0f) > 0.0f) return;
            const float q = std::hypot ((x - pivot.x) / (64.0f * k), (y - capY) / (36.0f * k));
            c.over (40.0f, 18.0f, 6.0f, 0.55f * px::smooth (1.30f, 0.95f, q));
            const float t = px::clamp ((y - capTop) / (33.0f * k));
            const auto cap = t < 0.12f ? px::mix (px::Light { 74, 69, 66 }, px::Light { 38, 34, 32 }, t / 0.12f) : px::mix (px::Light { 38, 34, 32 }, px::Light { 15, 13, 12 }, (t - 0.12f) / 0.88f);
            c.over (cap.r, cap.g, cap.b, px::clamp ((1.0f - q) * 36.0f * k + 0.5f));
            const float along = ((x - meter.getX()) * 70.0f + (y - meter.getY()) * meter.getHeight()) / (4900.0f + meter.getHeight() * meter.getHeight());
            c.over (255.0f, px::mix (0.17f, 0.05f, px::clamp (along / 0.52f)) * px::smooth (0.53f, 0.52f, along));
        });

        hole = px::Patch::make ({ -10.0f, -9.0f, 20.0f, 20.0f }, s, [] (float x, float y, px::Layer& c, int, int)
        {
            const float r = std::hypot (x, y - 1.0f), e = px::clamp (4.4f - r);
            c.over (20.0f, 6.0f, 6.0f, e * 0.86f * (1.0f - 0.3f * px::smooth (-2.0f, 4.0f, y)));
            c.over (255.0f, 214.0f, 196.0f, 0.26f * std::exp (-(r - 4.6f) * (r - 4.6f) / 0.5f) * px::smooth (-1.0f, 3.0f, y));
        });
        peg = px::Patch::make ({ -11.0f, -10.0f, 24.0f, 21.0f }, s, [] (float x, float y, px::Layer& c, int, int)
        {
            c.dark (0.6f * px::smooth (10.0f, 3.0f, std::hypot (x - 1.5f, y - 3.5f)));
            const float r = std::hypot (x, y - 1.0f), e = px::clamp (6.4f - r), q = r / 6.4f;
            if (e <= 0.0f) return;
            const float l = (0.34f + 0.30f * px::clamp ((-0.5f * x - 0.8f * (y - 1.0f)) / 6.4f + 0.3f) + 0.7f * std::exp (-((x + 2.0f) * (x + 2.0f) + (y + 1.4f) * (y + 1.4f)) / 2.2f)) * std::sqrt (juce::jmax (0.0f, 1.0f - q * q * 0.8f));
            c.over (px::film (l * 1.1f), px::film (l * 0.95f), px::film (l * 0.70f), e);
        });
    }

    void draw (juce::Graphics& g) override
    {
        g.setOpacity (1.0f);
        g.drawImage (base, getLocalBounds().toFloat());

        {
            juce::Graphics::ScopedSaveState save (g);
            juce::Path window;
            window.addRoundedRectangle (meter.reduced (13.0f * k), 5.0f);
            g.reduceClipRegion (window);
            const auto tip = pivot.getPointOnCircumference (171.0f * k, angle (needle));
            const juce::Line<float> line (pivot, tip);
            for (float w : { 7.0f, 5.0f, 3.0f })
            {
                g.setColour (juce::Colour (0xff321808).withAlpha (0.13f));
                g.drawLine (juce::Line<float> (line.getStart().translated (3.5f, 5.0f), tip.translated (3.5f, 5.0f)), w);
            }
            g.setColour (juce::Colour (0xff17100c));
            g.drawLine (line, 1.7f);
        }
        glass.draw (g);

        for (int i = 0; i < 3; ++i)
        {
            const auto* p = pickers[i];
            const float y = (float) p->getBottom() - 9.0f;
            write (g, p->getName(), { (float) names, y }, words (14.0f), ink);
            if (i > 0) write (g, i == 1 ? "ms" : "s", { (float) names, y - 14.5f }, slanted (12.0f), ink.withAlpha (0.70f));
        }
    }

private:
    static float angle (float db)       { return (db / 20.0f - 0.5f) * 1.42f; }

    px::Sprite ivory;
    DragArea scene;
    juce::Rectangle<float> meter { 0, 0, 1, 1 };
    juce::Point<float> pivot;
    juce::Image base;
    px::Patch glass, hole, peg;
    float needle = 0.0f, k = 1.0f;
    int names = 0;
};

std::unique_ptr<Face> createGlue (AudioEngine& a, fx::Effect& e)    { return std::make_unique<GlueFace> (a, e); }
}
