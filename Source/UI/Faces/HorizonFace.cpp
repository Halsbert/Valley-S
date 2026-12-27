// Horizon: un lago en calma al anochecer. Cada reflexión del efecto es un poste, plantado más lejos cuanto más tarda y más
// bajo cuanto menos suena; la bruma son los agudos que se pierden. Cuando una reflexión vuelve, su poste se enciende.
#include "Face.h"

namespace valley::faces
{
namespace
{
    const juce::Colour ink { 0xfff5f6f3 };
    enum { tiempo, retorno, absorcion, cruce, mezcla };
    constexpr px::Light haze { 0.66f, 0.64f, 0.61f };

    juce::Font words (float size)       { return face ("Bahnschrift", "Light", size * 1.17f); }

    px::Light skyAt (float x, float up)     // up: 0 en el horizonte, 1 arriba
    {
        const float sun = std::exp (-(x - 0.5f) * (x - 0.5f) * 3.61f);
        const auto c = px::mix (px::mix (px::Light { 0.78f, 0.70f, 0.62f } * (0.62f + 0.38f * sun), px::Light { 0.33f, 0.42f, 0.48f }, px::smooth (0.0f, 0.42f, up)),
                                px::Light { 0.115f, 0.175f, 0.235f }, px::smooth (0.25f, 1.15f, up));
        const float far = 1.0f / (up + 0.16f), cloud = px::smooth (0.50f, 0.80f, px::fbm (x * 1.6f * far + 4.0f, far * 2.6f, 5));
        return px::mix (c, px::mix (px::Light { 0.85f, 0.76f, 0.68f }, px::Light { 0.52f, 0.57f, 0.62f }, up), 0.42f * cloud * px::smooth (0.03f, 0.25f, up));
    }

    px::Light above (float x, float up)     // el cielo, con los montes del fondo
    {
        const auto c = skyAt (x, up);
        if (up > 0.11f) return c;
        const float ridge = 0.030f + 0.075f * std::pow (px::fbm (x * 3.0f + 11.0f, 0.5f, 5), 1.3f) * px::smooth (0.0f, 0.22f, std::abs (x - 0.5f));
        return up < ridge ? px::mix (c, px::Light { 0.235f, 0.285f, 0.335f }, 0.46f * px::smooth (ridge, ridge - 0.008f, up)) : c;
    }

    /** De luz a pantalla, con la respuesta de una película. */
    juce::uint8 film (float v)
    {
        static const auto table = []
        {
            std::array<juce::uint8, 2049> t {};
            for (size_t i = 0; i < t.size(); ++i)
            {
                float a = 0.74f * 3.0f * (float) i / 2048.0f;
                a = a * (2.51f * a + 0.03f) / (a * (2.43f * a + 0.59f) + 0.14f);
                t[i] = px::byte (255.0f * std::pow (px::clamp (a), 1.0f / 2.2f));
            }
            return t;
        }();
        return table[(size_t) juce::jlimit (0, 2048, (int) (v * (2048.0f / 3.0f) + 0.5f))];
    }
}

class HorizonFace final  : public Face
{
public:
    HorizonFace (AudioEngine& a, fx::Effect& e)  : Face (a, e), lake (*this)
    {
        addAndMakeVisible (lake);

        // Sin mandos: el número es el control, con una línea que dice cuánto hay
        const auto number = [] (juce::Graphics& g, Dial& d)
        {
            auto r = d.getLocalBounds().toFloat().reduced (8.0f, 0.0f);
            const auto line = r.removeFromTop (4.0f);
            g.setColour (ink.withAlpha (0.24f));
            g.fillRect (line.withSizeKeepingCentre (line.getWidth(), 1.0f));
            g.setColour (ink);
            g.fillRect (line.withWidth (line.getWidth() * (float) d.getValue()).withSizeKeepingCentre (line.getWidth() * (float) d.getValue(), d.isHot() ? 3.4f : 2.0f));
            const auto text = d.link.spec().unit == fx::Unit::plain ? juce::String (juce::roundToInt (d.link.value())) : d.link.text();
            const auto digits = text.initialSectionContainingOnly ("-0123456789.,");
            const auto unit = text.substring (digits.length()).trim();
            auto row = r.removeFromTop (32.0f);
            const auto big = words (25.0f);
            g.setFont (big);
            g.drawText (digits, row, juce::Justification::bottomLeft, false);
            row.removeFromLeft (juce::GlyphArrangement::getStringWidth (big, digits) + 4.0f);
            g.setColour (ink.withAlpha (0.8f));
            g.setFont (words (12.5f));
            g.drawText (unit, row.withTrimmedBottom (3.5f), juce::Justification::bottomLeft, false);
            g.drawText (d.getName(), r.withTrimmedTop (1.0f), juce::Justification::topLeft, false);
        };
        dial (tiempo, "Tiempo", number).setTooltip (txt ("Lo que tarda en volver la última reflexión de cada vuelta"));
        dial (retorno, "Retorno", number).setTooltip (txt ("Cuánto vuelve a entrar: con más, el sonido tarda más en irse"));
        dial (absorcion, txt ("Absorción"), number).setTooltip ("Los agudos que se pierden en cada vuelta");
        dial (cruce, "Cruce", number).setTooltip ("Cuánto pasa de un lado al otro");
        dial (mezcla, "Mezcla", number);
    }

    Header header() const override                  { return { juce::Colour (0xff4d6478), ink, words (15.5f) }; }
    int idealWidth (bool compact) const override    { return compact ? 480 : 620; }

    void resized() override
    {
        lake.setBounds (getLocalBounds().withTrimmedTop (headerHeight));
        auto row = getLocalBounds().removeFromBottom (rowHeight).reduced (14, 0);
        const int w = row.getWidth() / dials.size();
        for (auto* d : dials) d->setBounds (row.removeFromLeft (w).withTrimmedBottom (4));
    }

    void animate (bool fresh, bool changed) override
    {
        if (! fresh && ! changed) return;
        dirty = true;
        repaint();
    }

    void renderBackground (int width, int height, float) override
    {
        base.resize ((size_t) (width * height));
        imageWidth = width;
        imageHeight = height;
        const float w = (float) width, h = (float) height, hz = std::round (h * horizon);
        const auto row = [&] (int y)
        {
            for (int x = 0; x < width; ++x)
            {
                const float X = (float) x / w;
                auto& c = base[(size_t) (y * width + x)];

                if ((float) y < hz)
                {
                    c = above (X, (hz - (float) y) / hz);
                }
                else
                {
                    // El agua devuelve el cielo; las ondas, más finas cuanto más lejos, mueven el reflejo
                    const float t = ((float) y - hz + 0.5f) / (h - hz), depth = 1.0f / (t + 0.02f), rx = (X - 0.5f) * depth * 9.0f;
                    const float ripple = px::fbm (rx * 1.3f, depth * 9.0f, 4) - 0.47f, fine = px::fbm (rx * 5.0f, depth * 34.0f, 3) - 0.44f;
                    const float up = px::clamp (t * 0.97f + (ripple * 0.16f + fine * 0.06f) * t, 0.001f, 1.0f);
                    const auto bed = px::Light { 0.20f, 0.235f, 0.25f } * (0.85f + 0.5f * px::fbm (rx * 0.6f, depth * 2.2f, 4));
                    c = px::mix (bed, above (X + ripple * 0.012f * t, up), 0.90f - 0.42f * t);
                }

                // Esquinas y fondo más oscuros: ahí van los números y la cabecera
                const float side = X - 0.5f, down = (float) y / h;
                c = c * ((1.0f - 0.7f * side * side) * (1.0f - 0.42f * px::smooth (0.62f, 1.0f, down)));
                c = px::mix (c, px::Light { 0.010f, 0.020f, 0.032f }, 0.46f * px::smooth (0.13f, 0.0f, down) + 0.62f * px::smooth (0.60f, 1.0f, down));
                c = c * (1.0f + 0.03f * (px::hash (x, y) - 0.5f));
            }
        };

        // Repartido entre varios hilos: es lo único caro, y solo al cambiar de tamaño
        std::atomic<int> next { 0 };
        std::vector<std::thread> helpers;
        const auto work = [&] { for (int y; (y = next++) < height;) row (y); };
        for (int i = juce::jlimit (0, 5, juce::SystemStats::getNumCpus() / 2 - 1); --i >= 0;) helpers.emplace_back (work);
        work();
        for (auto& t : helpers) t.join();
        dirty = true;
    }

    void draw (juce::Graphics& g) override
    {
        if (dirty) plant();
        g.drawImage (picture, getLocalBounds().toFloat());
    }

private:
    static constexpr int rowHeight = 68;
    static constexpr float horizon = 0.40f;

    struct Post { float ms, gain; bool right; };

    /** Los postes, sus reflejos y la bruma, sobre el paisaje ya calculado. */
    void plant()
    {
        dirty = false;
        const int width = imageWidth, height = imageHeight;
        if (width <= 0 || height <= 0) return;
        if (picture.isNull() || picture.getWidth() != width || picture.getHeight() != height) picture = px::blank (width, height);
        work = base;
        const float w = (float) width, h = (float) height, hz = std::round (h * horizon);
        const float time = v (tiempo), feedback = v (retorno) * 0.0098f, damp = v (absorcion) / 100.0f, cross = v (cruce) / 100.0f, wet = v (mezcla) / 100.0f;
        const float solid = 0.55f + 0.45f * std::sqrt (wet);

        // Las tomas del efecto (Atelier.inc): 0,391, 0,617 y 1 veces el tiempo, a la derecha un 13 % más tarde, y cada vuelta
        // multiplicada por el retorno
        std::vector<Post> posts;
        posts.reserve (64);
        float gain = 1.0f;
        for (int turn = 0; turn < 10 && gain > 0.03f; ++turn, gain *= feedback)
            for (bool right : { false, true })
            {
                const float full = time * (right ? 1.13f : 1.0f), from = full * (float) turn;
                posts.push_back ({ from + 0.391f * full, 0.35f * gain, right });
                posts.push_back ({ from + 0.617f * full, 0.47f * gain, right });
                posts.push_back ({ from + full, gain, right });
            }
        std::sort (posts.begin(), posts.end(), [] (const Post& a, const Post& b) { return a.ms > b.ms; });   // de lejos a cerca

        for (const auto& p : posts)
        {
            const float near = 1.0f / (1.0f + p.ms / 210.0f);
            const float x0 = w * 0.5f + (p.right ? 1.0f : -1.0f) * w * (0.62f - 0.36f * cross) * near, y0 = hz + (h - hz) * 0.62f * near;
            const float tall = h * 0.74f * near * (0.25f + 0.75f * std::sqrt (p.gain)), half = juce::jmax (0.55f, h * 0.0105f * near), tip = y0 - tall;
            const float fog = px::clamp (1.0f - std::pow (1.0f - 0.45f * damp, 0.10f + p.ms / 420.0f), 0.0f, 0.92f);

            // El golpe llega a cada poste cuando de verdad vuelve esa reflexión
            float lit = 0.0f;
            if (signal.live && animated)
                if (const float ago = p.ms / 40.0f; ago < (float) (Signal::size - 2))
                    lit = juce::jlimit (0.0f, 1.0f, 1.3f * px::mix (signal.in ((int) ago), signal.in ((int) ago + 1), ago - std::floor (ago))) * std::sqrt (juce::jmin (1.0f, 1.8f * p.gain));

            const float light = lit > 0.02f ? lit * (1.0f - 0.6f * fog) : 0.0f, reach = half * (light > 0.0f ? 22.0f : 5.0f);
            const int left = juce::jmax (0, (int) (x0 - reach)), right = juce::jmin (width, (int) (x0 + reach) + 1);

            for (int y = juce::jmax (0, (int) (tip - (light > 0.0f ? reach : 1.0f))); y < juce::jmin (height, (int) (y0 + tall * 1.05f)); ++y)
            {
                const bool water = (float) y + 0.5f > y0;
                const float up = water ? ((float) y - y0) / tall : (y0 - (float) y) / tall, t = juce::jmax (0.0f, ((float) y - hz) / (h - hz));   // up: 0 en la base, 1 en la punta
                const float shift = water ? (px::fbm (3.0f + x0 / w * 4.0f, (float) y * 0.32f / (0.5f + t), 3) - 0.44f) * half * 3.6f * juce::jmin (1.0f, up * 5.0f) : 0.0f;
                const float fade = solid * (water ? 0.72f * (1.0f - 0.55f * up) : 1.0f), dy = (up - 1.0f) * tall;
                const float warm = light * 0.55f * std::exp (-std::abs (dy) / (10.0f * half));

                for (int x = left; x < right; ++x)
                {
                    auto& q = work[(size_t) (y * width + x)];
                    const float dx = (float) x + 0.5f - x0 - shift, cover = up <= 1.0f ? px::clamp (half + 0.5f - std::abs (dx)) : 0.0f;

                    if (cover > 0.0f)
                    {
                        // Acero mate: los lados recogen la luz del horizonte
                        const float u = px::clamp (dx / half, -1.0f, 1.0f), edge = u * u * 0.55f, face = 0.05f * juce::jmax (0.0f, -u);
                        const px::Light body { 0.030f + 0.30f * edge + face + warm, 0.036f + 0.27f * edge + face + 0.42f * warm, 0.042f + 0.24f * edge + face + 0.16f * warm };
                        q = px::mix (q, px::mix (body, haze, fog), cover * fade);
                    }

                    if (light > 0.0f)
                    {
                        const float d = std::sqrt (dx * dx + dy * dy * (water ? 0.35f : 1.0f)) / half;
                        if (d < 22.0f)
                        {
                            const float k = light * (water ? 0.6f : 1.0f) * ((d < 4.0f ? 0.95f * std::exp (-d * d * 0.55f) : 0.0f) + 0.20f * std::exp (-d * 0.26f) * (1.0f - d / 22.0f));
                            q = q + px::Light { 1.6f, 0.78f, 0.36f } * k;
                        }
                    }
                }
            }
        }

        juce::Image::BitmapData to (picture, juce::Image::BitmapData::writeOnly);
        for (int y = 0; y < height; ++y)
        {
            const float d = ((float) y - hz) / h, mist = 0.55f * damp * std::exp (-d * d / (d < 0.0f ? 0.012f : 0.004f));
            auto* p = reinterpret_cast<juce::PixelARGB*> (to.getLinePointer (y));
            const auto* c = &work[(size_t) (y * width)];
            for (int x = 0; x < width; ++x)
            {
                const auto l = px::mix (c[x], haze, mist);
                p[x].setARGB (255, film (l.r), film (l.g), film (l.b));
            }
        }
    }

    /** Donde se arrastra el paisaje. */
    struct Lake final  : public juce::Component, public juce::SettableTooltipClient
    {
        explicit Lake (HorizonFace& f)  : sideways (f.audio, f.effect, tiempo), upDown (f.audio, f.effect, retorno)
        {
            setTitle ("Horizonte");
            setTooltip (txt ("Arrastra: a los lados, Tiempo; arriba y abajo, Retorno"));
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
            upDown.moveNormalised (juce::jlimit (0.0f, 1.0f, start.y - (float) e.getDistanceFromDragStartY() / (fine * (float) (getHeight() - rowHeight))));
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

    Lake lake;
    std::vector<px::Light> base, work;
    juce::Image picture;
    int imageWidth = 0, imageHeight = 0;
    bool dirty = true;
};

std::unique_ptr<Face> createHorizon (AudioEngine& a, fx::Effect& e)     { return std::make_unique<HorizonFace> (a, e); }
}
