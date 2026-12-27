// Las caras de las herramientas: EQ Eight, Tuner y Utility.
#include "Panel.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    enum EqType { lowCut48, lowCut12, lowShelf, bell, notch, highShelf, highCut12, highCut48 };
    bool hasGain (int type)     { return type == lowShelf || type == bell || type == highShelf; }

    /** La forma de cada tipo, en un dibujo de 0 a 1 de ancho y unos 7 puntos de alto. */
    float eqShape (int type, float t)
    {
        switch (type)
        {
            case lowCut48:  return t < 0.36f ? -(0.36f - t) * 50.0f : 0.0f;
            case lowCut12:  return t < 0.46f ? -(0.46f - t) * 22.0f : 0.0f;
            case lowShelf:  return 5.0f * (1.0f - px::smooth (0.25f, 0.7f, t));
            case bell:      return 7.0f * std::exp (-(t - 0.5f) * (t - 0.5f) / 0.02f);
            case notch:     return -11.0f * std::exp (-(t - 0.5f) * (t - 0.5f) / 0.006f);
            case highShelf: return 5.0f * px::smooth (0.3f, 0.75f, t);
            case highCut12: return t > 0.54f ? -(t - 0.54f) * 22.0f : 0.0f;
            default:        return t > 0.64f ? -(t - 0.64f) * 50.0f : 0.0f;
        }
    }
}

//==============================================================================
/** EQ Eight: la curva a todo lo ancho, con el espectro detrás. Los puntos se arrastran. */
class EqFace final  : public PanelFace
{
    static constexpr int bands = 8, output = 40;
    static constexpr int on (int b) { return b * 5; }
    static constexpr int type (int b) { return b * 5 + 1; }
    static constexpr int freq (int b) { return b * 5 + 2; }
    static constexpr int gain (int b) { return b * 5 + 3; }
    static constexpr int q (int b) { return b * 5 + 4; }

    /** La gráfica, para el ratón: arrastrar un punto, doble clic para encenderlo y la rueda para su Q. */
    struct Graph final  : juce::Component, juce::SettableTooltipClient
    {
        explicit Graph (EqFace& f)  : face (f)
        {
            setName ("Pantalla");
            setMouseCursor (juce::MouseCursor::PointingHandCursor);
            setTooltip (txt ("Arrastra un punto: a los lados, su frecuencia; arriba y abajo, su ganancia (en los cortes, su Q). Doble clic: encender o apagar. Rueda: Q"));
        }
        ~Graph() override   { mouseUp (dummy()); }
        juce::MouseEvent dummy()
        {
            const auto now = juce::Time::getCurrentTime();
            return { juce::Desktop::getInstance().getMainMouseSource(), {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, this, this, now, {}, now, 1, false };
        }
        int at (juce::Point<float> p) const
        {
            p += getPosition().toFloat();
            int best = -1;
            float near = 13.0f;
            for (int b = 0; b < bands; ++b)
            {
                const float d = face.point (b).getDistanceFrom (p) - (b == face.selected ? 3.0f : 0.0f);
                if (d < near) { near = d; best = b; }
            }
            return best;
        }
        void mouseDown (const juce::MouseEvent& e) override
        {
            held = e.mods.isLeftButtonDown() ? at (e.position) : -1;
            if (held < 0) return;
            face.select (held);
            const int t = face.choice (type (held));
            other = hasGain (t) ? gain (held) : q (held);
            across = std::make_unique<Link> (face.audio, face.effect, freq (held));
            upward = std::make_unique<Link> (face.audio, face.effect, other);
            across->begin();
            upward->begin (false);
            offset = face.point (held) - (e.position + getPosition().toFloat());
            startQ = upward->value();
        }
        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (across == nullptr || ! e.mouseWasDraggedSinceMouseDown()) return;
            const auto p = e.position + getPosition().toFloat() + offset;
            // Arrastrar un punto apagado lo enciende
            if (face.v (on (held)) < 0.5f) face.effect.getParam (on (held)).setParameter (1.0f, juce::sendNotificationSync);
            const auto r = face.plot();
            across->move (juce::jlimit (20.0f, 20000.0f, xToHz ((p.x - r.getX()) / r.getWidth())));
            const float db = face.toDb (p.y);
            if (other == gain (held)) upward->move (juce::jlimit (-15.0f, 15.0f, db));
            else if (face.choice (type (held)) == notch) upward->move (juce::jlimit (0.1f, 18.0f, startQ * std::exp2 (-(float) e.getDistanceFromDragStartY() / 40.0f)));
            else upward->move (juce::jlimit (0.1f, 18.0f, std::pow (10.0f, db / 20.0f)));      // en un corte, la altura del punto es su Q
        }
        void mouseUp (const juce::MouseEvent&) override
        {
            if (across != nullptr) { upward->end(); across->end(); }
            across.reset();
            upward.reset();
            held = -1;
        }
        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            if (const int b = at (e.position); b >= 0) Link (face.audio, face.effect, on (b)).set (face.v (on (b)) >= 0.5f ? 0.0f : 1.0f);
        }
        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const int b = at (e.position) >= 0 ? at (e.position) : face.selected;
            Link l (face.audio, face.effect, q (b));
            l.set (juce::jlimit (0.1f, 18.0f, l.value() * (w.deltaY > 0 ? 1.12f : 1.0f / 1.12f)));
            face.select (b);
        }
        EqFace& face;
        std::unique_ptr<Link> across, upward;
        juce::Point<float> offset;
        float startQ = 1.0f;
        int held = -1, other = 0;
    };

    /** Los números de las bandas: elegir una. El piloto de debajo la enciende. */
    struct Tabs final  : juce::Component, juce::SettableTooltipClient
    {
        explicit Tabs (EqFace& f)  : face (f)   { setTooltip (txt ("Elegir la banda")); }
        void mouseDown (const juce::MouseEvent& e) override     { face.select (juce::jlimit (0, bands - 1, (int) (e.position.x * (float) bands / (float) getWidth()))); }
        EqFace& face;
    };

public:
    EqFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Segoe UI", "Regular", "Semibold", 14.5f, juce::Colour (0xffeceef0), juce::Colour (0xffffd34d), juce::Colour (0xff111315),
                             juce::Colour (0x8c06080a), juce::Colour (0xffffd34d), juce::Colour (0xfff4f1ea), 40.0f },
                     { 52.0f, 55.0f, 59.0f, 330.0f, -20.0f, 1.22f, 0.46f, 800.0f },
                     BinaryData::mando_grafito_png, BinaryData::mando_grafito_pngSize, { 900, 640 }, {}),
          graph (*this), tabs (*this)
    {
        tight = true;
        shine = 0.035f;
        scene.setVisible (false);
        addAndMakeVisible (graph);
        addAndMakeVisible (tabs);
        for (int b = 0; b < bands; ++b)
        {
            const auto n = " " + juce::String (b + 1);
            for (auto [i, name, from] : { std::tuple { freq (b), "Frecuencia", 0.0f }, { gain (b), "Ganancia", 0.5f }, { q (b), "Q", 0.0f } }) knob (i, name, from).setTitle (juce::String (name) + n);

            auto& t = picker (type (b), "Tipo" + n);
            t.cell = [&t] (int i) { const float w = (float) t.getWidth() / 4.0f; return juce::Rectangle<float> (w * (float) (i % 4), i < 4 ? 0.0f : 23.0f, w, 23.0f); };
            t.draw = [this] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
            {
                if (chosen) { g.setColour (look.accent.withAlpha (0.14f)); g.fillRoundedRectangle (r.reduced (1.0f), 4.0f); }
                icon (g, i, r.withSizeKeepingCentre (20.0f, r.getHeight()), chosen ? look.accent : look.ink.withAlpha (over ? 0.95f : 0.55f));
            };

            auto& p = picker (on (b), "Banda" + n);
            p.cell = [&p] (int) { return p.getLocalBounds().toFloat(); };
            p.draw = [&p] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool, bool) { if (i == 1) drawLamp (g, r.getCentre(), 3.8f, p.link.choice() == 1, juce::Colour (0xfffff6d6), juce::Colour (0xffd9a81e)); };
            p.toFront (false);
        }
        knob (output, "Salida", 0.5f);
        select (2);
    }

    void arrange() override
    {
        const bool narrow = getWidth() < 780;
        const int low = 72, y = getHeight() - low - 4;
        screens = { { 16.0f, 40.0f, (float) getWidth() - 32.0f, (float) (y - 48) } };
        graph.setBounds (screens[0].toNearestInt());
        const int cell = narrow ? 33 : 46;
        strip = { 18.0f, (float) y, (float) (cell * bands), (float) low };
        tabs.setBounds (strip.toNearestInt());
        for (int b = 0; b < bands; ++b)
        {
            pickers[b * 2 + 1]->setBounds (18 + b * cell + (cell - 32) / 2, y + low - 22, 32, 20);
            pickers[b * 2]->setBounds ((int) strip.getRight() + 14, y + 22, 116, 46);
        }
        const juce::Rectangle<int> r { (int) strip.getRight() + 136, y - 4, getWidth() - (int) strip.getRight() - 144, low + 6 };
        for (int b = 0; b < bands; ++b) row (r, { dials[b * 3], dials[b * 3 + 1], dials[b * 3 + 2], dials[dials.size() - 1] });
    }

    void select (int b)
    {
        selected = b;
        for (int i = 0; i < bands; ++i)
        {
            pickers[i * 2]->setVisible (i == b);
            for (int k = 0; k < 3; ++k) dials[i * 3 + k]->setVisible (i == b);
        }
        repaint();
    }

    bool listen (bool moving) override
    {
        if (moving && fx::eqReadSpectrum (effect, samples.data(), Spectrum::size) == Spectrum::size) spectrum.feed (samples.data(), (float) fx::eqSampleRate (effect));
        else spectrum.fall (3.0f);
        dials[selected * 3 + 1]->setAlpha (hasGain (choice (type (selected))) ? 1.0f : 0.4f);
        return ! spectrum.silent();
    }

    void still (juce::Graphics& g) override
    {
        const auto r = plot();
        const auto c = juce::Colour (0xffe2e8ee);
        const auto font = look.words (11.5f);
        for (int hz : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
        {
            const float x = hzToX ((float) hz, r.getX(), r.getWidth());
            g.setColour (c.withAlpha (0.075f));
            g.fillRect (x, r.getY(), 0.8f, r.getHeight());
            write (g, hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + " k", { x, screens[0].getBottom() - 6.0f }, font, c.withAlpha (0.5f),
                   hz == 20 ? juce::Justification::left : hz == 20000 ? juce::Justification::right : juce::Justification::horizontallyCentred);
        }
        for (int db : { 12, 6, 0, -6, -12 })
        {
            g.setColour (c.withAlpha (db == 0 ? 0.20f : 0.06f));
            g.fillRect (r.getX(), toY ((float) db) - 0.4f, r.getWidth(), 0.8f);
            if (r.getHeight() < 90.0f && std::abs (db) == 6) continue;
            write (g, (db > 0 ? "+" : db < 0 ? juce::String::charToString ((juce::juce_wchar) 0x2212) : juce::String()) + juce::String (std::abs (db)), { r.getX() - 8.0f, toY ((float) db) + 4.0f }, font, c.withAlpha (0.5f), juce::Justification::right);
        }
    }

    void live (juce::Graphics& g) override
    {
        const auto r = plot();
        {
            juce::Graphics::ScopedSaveState state (g);
            g.reduceClipRegion (r.toNearestInt());
            const int points = (int) (r.getWidth() / 1.5f);
            if (! spectrum.silent())
                fillUnder (g, curve (points, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), r.getBottom() - juce::jlimit (0.0f, 1.0f, (spectrum.at (xToHz (t)) + 90.0f) / 86.0f) * r.getHeight()); }),
                           r.getBottom(), r.getY() + 20.0f, juce::Colour (0x6b96b0c4), juce::Colour (0x1a96b0c4));

            const auto response = [&] (int band) { return curve (points, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), toY (juce::jlimit (-40.0f, 40.0f, (float) fx::eqResponseDb (effect, xToHz (t), band)))); }); };
            if (v (on (selected)) >= 0.5f)
            {
                auto fill = response (selected);
                fill.lineTo (r.getRight(), toY (0.0f));
                fill.lineTo (r.getX(), toY (0.0f));
                fill.closeSubPath();
                g.setColour (look.accent.withAlpha (0.18f));
                g.fillPath (fill);
            }
            glow (g, response (-1), juce::Colour (0xfff6f8fa), 2.0f, 4.0f);
        }
        const auto font = look.words (11.5f, true);
        for (int k = 0; k <= bands; ++k)
        {
            // La elegida, encima de las demás
            const int b = k == bands ? selected : k;
            if (k == selected) continue;
            const bool lit = v (on (b)) >= 0.5f, chosen = b == selected;
            const auto p = point (b);
            dot (g, p, chosen ? 9.5f : 8.5f, chosen ? look.accent.withMultipliedSaturation (lit ? 1.0f : 0.5f) : juce::Colour (lit ? 0xff2b3035 : 0xff1c1f22),
                 chosen ? juce::Colour (0xfffff4cf) : juce::Colour (0xffdfe4e8).withAlpha (lit ? 1.0f : 0.35f), 1.4f);
            write (g, juce::String (b + 1), p.translated (0.0f, 4.0f), font, chosen ? juce::Colour (0xff1a1606) : juce::Colour (0xffeef1f3).withAlpha (lit ? 1.0f : 0.45f), juce::Justification::horizontallyCentred);
        }
    }

    void draw (juce::Graphics& g) override
    {
        PanelFace::draw (g);
        const float w = strip.getWidth() / (float) bands;
        for (int b = 0; b < bands; ++b)
        {
            const bool lit = v (on (b)) >= 0.5f, chosen = b == selected;
            const juce::Rectangle<float> r (strip.getX() + w * (float) b, strip.getY(), w, strip.getHeight());
            if (chosen)
            {
                const auto box = r.reduced (1.5f, 0.5f);
                g.setColour (look.accent.withAlpha (0.14f));
                g.fillRoundedRectangle (box, 5.0f);
                g.setColour (look.accent.withAlpha (0.65f));
                g.drawRoundedRectangle (box, 5.0f, 1.0f);
            }
            write (g, juce::String (b + 1), { r.getCentreX(), r.getY() + 18.0f }, look.words (14.0f, true), chosen ? look.accent : look.ink.withAlpha (lit ? 1.0f : 0.35f), juce::Justification::horizontallyCentred);
            icon (g, choice (type (b)), { r.getCentreX() - 11.0f, r.getY() + 23.0f, 22.0f, 22.0f }, chosen ? look.accent : look.ink.withAlpha (lit ? 0.66f : 0.25f));
        }
        write (g, Link (audio, effect, type (selected)).spec().choices[choice (type (selected))], { (float) pickers[0]->getBounds().getCentreX(), strip.getY() + 16.0f }, look.words (13.0f, true), look.ink, juce::Justification::horizontallyCentred);
    }

private:
    int choice (int i) const    { return juce::roundToInt (v (i)); }
    juce::Rectangle<float> plot() const     { return screens[0].withTrimmedLeft (34.0f).withTrimmedRight (12.0f).withTrimmedTop (4.0f).withTrimmedBottom (20.0f); }
    float toY (float db) const  { const auto r = plot(); return r.getCentreY() - db * r.getHeight() / 34.0f; }
    float toDb (float y) const  { const auto r = plot(); return (r.getCentreY() - y) * 34.0f / r.getHeight(); }
    /** El punto de una banda: a la altura de su ganancia; en los cortes, sobre su curva. */
    juce::Point<float> point (int b) const
    {
        const auto r = plot();
        const int t = choice (type (b));
        const float db = hasGain (t) ? v (gain (b)) : t == notch ? 0.0f : 20.0f * std::log10 (v (q (b)));
        return { hzToX (v (freq (b)), r.getX(), r.getWidth()), toY (juce::jlimit (-15.5f, 15.5f, db)) };
    }
    static void icon (juce::Graphics& g, int type, juce::Rectangle<float> r, juce::Colour c)
    {
        juce::Graphics::ScopedSaveState state (g);
        g.reduceClipRegion (r.expanded (1.0f, 0.0f).getSmallestIntegerContainer());
        const float middle = type == lowShelf || type == highShelf || type == bell ? r.getCentreY() + 2.5f : r.getCentreY() - 3.0f;
        line (g, curve (44, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), juce::jmin (r.getBottom() - 3.0f, middle - eqShape (type, t))); }), c, 1.6f);
    }

    Graph graph;
    Tabs tabs;
    int selected = 2;
    juce::Rectangle<float> strip;
    std::vector<float> samples = std::vector<float> ((size_t) Spectrum::size);
    Spectrum spectrum;
};

//==============================================================================
/** Tuner: un galvanómetro. La escala impresa, la aguja y la nota. */
class TunerFace final  : public PanelFace
{
    const juce::Colour print { 0xff1d1b17 }, green { 0xff2f7d4f };
public:
    TunerFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Bahnschrift", "Regular", "SemiBold", 15.0f, juce::Colour (0xffece8df), juce::Colour (0xffece8df), juce::Colours::black,
                             juce::Colour (0x21ffffff), juce::Colour (0xffece8df), juce::Colour (0xff2a2015) },
                     { 38.0f, 40.0f, 39.0f, 200.0f, -20.0f, 1.2f, 0.6f, 520.0f, 2.0f, 2.5f, 0.75f },
                     BinaryData::mando_marfil_png, BinaryData::mando_marfil_pngSize, { 560, 440 },
                     txt ("Arrastra a los lados: la referencia (La 4). Doble clic: 440 Hz"))
    {
        sunk = false;
        corner = 6.0f;
        dial (0, "Referencia", [this] (juce::Graphics& g, Dial& d)
        {
            const float y = (float) d.getHeight() * 0.5f;
            drawKnob (g, piece, { 34.0f, y }, juce::jmin (46.0f, (float) d.getHeight() - 14.0f), d.link.normalised(), look.mark, look.track, look.amount, 0.0f, 0.36f, 0.68f);
            write (g, juce::String (d.link.value(), 1).replaceCharacter ('.', ',') + " Hz", { 74.0f, y - 1.0f }, look.words (16.0f, true), look.ink);
            write (g, "Referencia", { 74.0f, y + 16.0f }, look.words (13.0f), d.isHot() ? look.ink : look.dim());
        });
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { 0, 1.0f / 400.0f }, DragArea::Axis {} }; };
    }

    void arrange() override
    {
        const int high = juce::jlimit (62, 84, juce::roundToInt ((float) getHeight() * 0.28f));
        screens = { { 22.0f, 48.0f, (float) getWidth() - 44.0f, (float) (getHeight() - 48 - high - 10) } };
        dials[0]->setBounds (22, getHeight() - high - 2, 170, high);
    }

    void material (juce::Image& image, float s) override
    {
        PanelFace::material (image, s);
        const auto p = screens[0];
        // La ventana: papel iluminado desde abajo
        px::shade (image, s, p.expanded (8.0f), [p] (float x, float y, px::Layer& c, int, int)
        {
            const float d = px::toEdge (x, y, p, 6.0f);
            if (d > 0.0f)
            {
                const float t = std::exp (-d / 1.8f);
                c.dark (0.6f * t * px::smooth (p.getBottom(), p.getY(), y));
                c.over (255.0f, 0.16f * t * px::smooth (p.getY(), p.getBottom(), y));
                return;
            }
            const float a = (x - p.getCentreX()) / (p.getWidth() * 0.64f), b = (y - p.getBottom() - 10.0f) / p.getHeight(),
                        light = (0.26f + 0.62f * std::exp (-(a * a + b * b))) * (1.0f + 0.02f * (px::noise (x * 2.0f, y * 2.0f) - 0.5f)),
                        shade = 1.0f - 0.55f * std::exp (d / 7.0f) * px::smooth (p.getY() + 70.0f, p.getY() + 8.0f, y) - 0.2f * std::exp (d / 5.0f);
            c.over (px::film (light * shade * 1.12f), px::film (light * shade * 1.05f), px::film (light * shade * 0.86f), px::clamp (-d * 1.6f));
        });
    }

    void still (juce::Graphics& g) override
    {
        const float base = scaleY();
        g.setColour (green.withAlpha (0.26f));
        g.fillRect (toX (-3.0f), screens[0].getY() + 12.0f, toX (3.0f) - toX (-3.0f), base - screens[0].getY() - 12.0f);
        for (int c = -50; c <= 50; ++c)
        {
            const bool ten = c % 10 == 0, five = c % 5 == 0;
            const float w = ten ? 1.8f : 0.9f, h = ten ? 20.0f : five ? 14.0f : 8.0f;
            g.setColour (print);
            g.fillRect (toX ((float) c) - w * 0.5f, base - h, w, h);
            if (ten) write (g, (c > 0 ? "+" : c < 0 ? juce::String::charToString ((juce::juce_wchar) 0x2212) : juce::String()) + juce::String (std::abs (c)), { toX ((float) c), base + 16.0f }, look.words (13.0f), c == 0 ? green : print, juce::Justification::horizontallyCentred);
        }
    }

    bool listen (bool on) override
    {
        if (on && ++reads % 2 == 0)
        {
            const auto now = fx::readTuner (effect);
            if (now.valid) { reading = now; since = 0; }
        }
        if (++since > 30) reading.valid = false;       // algo más de un segundo sin nota
        const float target = reading.valid ? (float) juce::jlimit (-52.0, 52.0, reading.cents) : -54.0f, before = needle;
        needle += (target - needle) * (reading.valid ? 0.4f : 0.15f);
        const bool heard = reading.valid;
        if (std::exchange (wasValid, heard) != heard) repaint();
        return std::abs (needle - before) > 0.05f;
    }

    void live (juce::Graphics& g) override
    {
        const auto p = screens[0];
        const float low = p.getBottom() - 13.0f;
        if (reading.valid)
        {
            static const char* const names[] = { "Do", "Do", "Re", "Re", "Mi", "Fa", "Fa", "Sol", "Sol", "La", "La", "Si" };
            const int n = ((reading.midiNote % 12) + 12) % 12;
            const bool sharp = juce::String ("010100101010")[n] == '1', good = std::abs (reading.cents) < 3.0;
            const float size = juce::jlimit (28.0f, 72.0f, (p.getBottom() - scaleY() - 28.0f) * 0.92f);
            write (g, names[n], { p.getCentreX() + 2.0f, low }, sized ("Bahnschrift", "Light", size), print, juce::Justification::right);
            write (g, (sharp ? txt ("♯ ") : juce::String()) + juce::String (reading.midiNote / 12 - 1), { p.getCentreX() + 8.0f, low }, sized ("Bahnschrift", "Light", size * 0.56f), print);
            write (g, juce::String (reading.frequency, 1).replaceCharacter ('.', ',') + " Hz", { p.getX() + 20.0f, low - 2.0f }, look.words (16.0f), print.withAlpha (0.78f));
            const int cents = juce::roundToInt (reading.cents);
            write (g, (cents > 0 ? "+" : cents < 0 ? juce::String::charToString ((juce::juce_wchar) 0x2212) : juce::String()) + juce::String (std::abs (cents)) + " cents", { p.getRight() - 20.0f, low - 2.0f }, look.words (16.0f), good ? green : juce::Colour (0xffa8321f), juce::Justification::right);
        }
        else
            write (g, "Toca una nota", { p.getCentreX(), low - 6.0f }, look.words (16.0f), print.withAlpha (0.55f), juce::Justification::horizontallyCentred);

        const float x = toX (needle), end = scaleY() + 4.0f;
        for (float w : { 5.0f, 3.4f, 1.8f }) { g.setColour (juce::Colour (0x24321808)); g.fillRect (x + 3.0f - w * 0.5f + 1.0f, p.getY(), w, end - p.getY() + 3.0f); }
        g.setColour (juce::Colour (0xffc1281c));
        g.fillRect (x - 1.1f, p.getY(), 2.2f, end - p.getY());
    }

    void draw (juce::Graphics& g) override
    {
        PanelFace::draw (g);
        sheen (g, screens[0], corner, 0.20f);
        // Las cuerdas de una guitarra
        const float from = (float) dials[0]->getRight() + 40.0f, step = ((float) getWidth() - 44.0f - from) / 5.0f, y = (float) dials[0]->getBounds().getCentreY();
        int i = 0;
        for (auto [midi, name] : { std::pair { 40, "Mi 2" }, { 45, "La 2" }, { 50, "Re 3" }, { 55, "Sol 3" }, { 59, "Si 3" }, { 64, "Mi 4" } })
        {
            const bool now = reading.valid && reading.midiNote == midi;
            const float x = from + step * (float) i++;
            drawLamp (g, { x, y - 7.0f }, 5.0f, now, juce::Colour (0xffd8ffe2), juce::Colour (0xff2f9a5c));
            write (g, name, { x, y + 18.0f }, look.words (13.0f), now ? look.ink : look.dim(), juce::Justification::horizontallyCentred);
        }
    }

private:
    float scaleY() const            { return screens[0].getY() + juce::jlimit (28.0f, 60.0f, screens[0].getHeight() * 0.33f); }
    float toX (float cents) const   { return screens[0].getCentreX() + cents * (screens[0].getWidth() - 56.0f) / 100.0f; }
    fx::TunerReading reading;
    float needle = -54.0f;
    int reads = 0, since = 100;
    bool wasValid = false;
};

//==============================================================================
/** Utility: lo justo. La imagen estéreo y sus mandos. */
class UtilityFace final  : public PanelFace
{
    enum { gain, pan, width, mono, invertL, invertR };
public:
    UtilityFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Corbel", "Regular", "Bold", 16.0f, juce::Colour (0xff23282c), juce::Colour (0xff1f7a6d), juce::Colour (0xff141919),
                             juce::Colour (0x3323282c), juce::Colour (0xff1f7a6d), juce::Colour (0xfff4f1ea), 54.0f },
                     { 172.0f, 181.0f, 184.0f, 156.0f, -20.0f, 1.12f, 0.28f, 620.0f, 3.0f, 2.2f, 0.94f },
                     BinaryData::mando_negro_png, BinaryData::mando_negro_pngSize, { 520, 480 },
                     txt ("Arrastra: a los lados, el Panorama; arriba y abajo, la Anchura"))
    {
        sunk = clip = false;
        knob (gain, "Ganancia", 0.5f);
        knob (pan, "Panorama", 0.5f).words = [] (float x) { const int n = juce::roundToInt (x); return n == 0 ? juce::String ("C") : juce::String (std::abs (n)) + (n < 0 ? " I" : " D"); };
        knob (width, "Anchura");
        for (auto [i, name] : { std::pair { mono, "Mono" }, { invertL, "Invertir I" }, { invertR, "Invertir D" } })
            lampSwitch (picker (i, name), look, name, juce::Colour (0xffd5fff4), juce::Colour (0xff1f8a78), 14.0f);
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { pan, 1.0f / 200.0f }, DragArea::Axis { width, 1.0f / 200.0f } }; };
    }

    void arrange() override
    {
        const float d = juce::jmin ((float) getHeight() - 62.0f, (float) getWidth() * (getWidth() < 500 ? 0.36f : 0.40f));
        screens = { { 22.0f, 34.0f + ((float) getHeight() - 34.0f - d) * 0.5f, d, d } };
        const int x = (int) screens[0].getRight() + 26, w = getWidth() - x - 12, high = juce::jlimit (92, 116, getHeight() - 124), top = 34 + (getHeight() - 34 - high - 44) / 2;
        row ({ x, top, w, high }, { dials[0], dials[1], dials[2] });
        int at = x + 4;
        const int extra = juce::jmax (0, (w - 246) / 3);
        for (auto [i, size] : { std::pair { 0, 62 }, { 1, 88 }, { 2, 90 } }) { pickers[i]->setBounds (at, top + high + 16, size, 24); at += size + extra; }
    }

    void material (juce::Image& image, float s) override
    {
        PanelFace::material (image, s);
        const auto c = screens[0].getCentre();
        const float R = screens[0].getWidth() * 0.5f;
        px::shade (image, s, screens[0].expanded (8.0f), [=] (float x, float y, px::Layer& l, int, int)
        {
            const float d = std::hypot (x - c.x, y - c.y) - R;
            if (d > 0.0f)
            {
                const float t = std::exp (-d / 1.6f);
                l.dark (0.5f * t * px::smooth (c.y + R, c.y - R, y));
                l.over (255.0f, 0.5f * t * px::smooth (c.y - R, c.y + R, y));
                return;
            }
            const float v = (1.0f - 0.3f * (y - c.y + R) / (2.0f * R)) * (1.0f - 0.5f * std::exp (d / 7.0f) * px::smooth (c.y, c.y - R, y));
            l.over (20.0f * v, 25.0f * v, 25.0f * v, px::clamp (-d * 1.6f));
        });
    }

    void still (juce::Graphics& g) override
    {
        const auto c = screens[0].getCentre();
        const float R = screens[0].getWidth() * 0.5f, a = R * 0.94f, q = R * 0.66f;
        g.setColour (juce::Colour (0x21d6e8e4));
        for (float k : { 1.0f / 3.0f, 2.0f / 3.0f }) g.drawEllipse (juce::Rectangle<float> (a * k * 2.0f, a * k * 2.0f).withCentre (c), 0.9f);
        g.drawLine (c.x - q, c.y - q, c.x + q, c.y + q, 0.9f);
        g.drawLine (c.x + q, c.y - q, c.x - q, c.y + q, 0.9f);
        g.drawLine (c.x, c.y - a, c.x, c.y + a, 0.9f);
        write (g, "I", { c.x - R * 0.70f - 8.0f, c.y - R * 0.70f + 2.0f }, look.words (14.0f, true), look.dim(), juce::Justification::right);
        write (g, "D", { c.x + R * 0.70f + 8.0f, c.y - R * 0.70f + 2.0f }, look.words (14.0f, true), look.dim());
    }

    bool listen (bool on) override
    {
        if (on)
        {
            wave.read (effect, 3000);
            float peak = 0.0f;
            for (size_t i = 0; i < wave.left.size(); ++i) peak = juce::jmax (peak, std::abs (wave.left[i]), std::abs (wave.right[i]));
            const float wanted = 0.70f / juce::jmax (0.05f, peak);
            size = wanted < size ? wanted : size + (wanted - size) * 0.05f;
        }
        return false;
    }

    void live (juce::Graphics& g) override
    {
        const auto c = screens[0].getCentre();
        const float R = screens[0].getWidth() * 0.5f;
        juce::Graphics::ScopedSaveState state (g);
        juce::Path round;
        round.addEllipse (screens[0].reduced (1.5f));
        g.reduceClipRegion (round);
        const bool on = sounding();
        const int count = on ? (int) wave.left.size() : 2600, groups = 5;
        const float level = juce::Decibels::decibelsToGain (juce::jlimit (-60.0f, 2.0f, v (gain))), side = v (mono) >= 0.5f ? 0.0f : v (width) / 100.0f, p = v (pan) / 100.0f;
        juce::RectangleList<float> dots[groups];
        for (int i = 0; i < count; ++i)
        {
            float l, r;
            if (on) { l = wave.left[(size_t) i] * size; r = wave.right[(size_t) i] * size; }
            else
            {
                // Quieto: un ejemplo que pasa por los mismos mandos
                const float t = (float) i / (float) count * 40.0f, e = 0.35f + 0.65f * std::abs (std::sin (t * 0.8f));
                const float m = (0.38f * std::sin (t * 3.1f) + 0.22f * std::sin (t * 7.7f + 1.0f) + (px::hash (i, 1) - 0.5f) * 0.10f) * e, d = (0.17f * std::sin (t * 4.3f + 0.8f) + 0.08f * std::sin (t * 11.3f) + (px::hash (i, 2) - 0.5f) * 0.09f) * e * side;
                l = (m + d) * level * (p > 0.0f ? 1.0f - p : 1.0f) * (v (invertL) >= 0.5f ? -1.0f : 1.0f);
                r = (m - d) * level * (p < 0.0f ? 1.0f + p : 1.0f) * (v (invertR) >= 0.5f ? -1.0f : 1.0f);
            }
            dots[i * groups / count].addWithoutMerging ({ c.x + (r - l) * R * 0.92f - 0.6f, c.y - (l + r) * R * 0.92f * (on ? 0.71f : 0.9f) - 0.6f, 1.2f, 1.2f });
        }
        for (int k = 0; k < groups; ++k)
        {
            const float age = (float) (k + 1) / (float) groups;
            g.setColour (juce::Colour (0xff94f0d6).withAlpha ((0.10f + 0.50f * age * age) * (on ? 1.0f : 0.62f)));
            g.fillRectList (dots[k]);
        }
        juce::ColourGradient light (juce::Colours::white.withAlpha (0.09f), screens[0].getTopLeft(), juce::Colours::transparentWhite, screens[0].getTopLeft() + juce::Point<float> (R * 1.4f, R * 2.0f), false);
        light.addColour (0.5, juce::Colours::white.withAlpha (0.02f));
        light.addColour (0.505, juce::Colours::transparentWhite);
        g.setGradientFill (light);
        g.fillRect (screens[0]);
    }

private:
    Wave wave;
    float size = 1.0f;
};

std::unique_ptr<Face> createEq (AudioEngine& a, fx::Effect& e)          { return std::make_unique<EqFace> (a, e); }
std::unique_ptr<Face> createTuner (AudioEngine& a, fx::Effect& e)       { return std::make_unique<TunerFace> (a, e); }
std::unique_ptr<Face> createUtility (AudioEngine& a, fx::Effect& e)     { return std::make_unique<UtilityFace> (a, e); }
}
