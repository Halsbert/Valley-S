// Topobajo: un corte de tierra. La profundidad es la nota (más hondo, más grave): el topo se arrastra para afinar, y el
// túnel que deja detrás es el bajo que ha sonado. Encima, los golpes de la batería.
#include "Face.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    const juce::Colour night { 0xff1b1816 }, bone { 0xffefe6da }, rose { 0xffd8a39a };
    enum { bajo, nota, estilo, tono1, tono2, color, caida, movimiento, pegada, afinar, libre };
    constexpr float highest = 61.0f, lowest = 18.5f;    // notas MIDI: cerca de la superficie y al fondo
    constexpr int firstNote = 24, numNotes = 37;
    constexpr float surface = 54.0f, step = 5.0f;       // dónde empieza la tierra, y lo que avanza el túnel en cada lectura

    juce::Font words (float size, bool bold = false)    { return face ("Candara", bold ? "Bold" : "Regular", size * 1.12f); }

    float edgeAt (float x)
    {
        return surface + 7.0f * (px::noise (x * 0.03f, 2.0f) - 0.5f) + 2.2f * (px::noise (x * 0.21f, 5.0f) - 0.5f) + 1.2f * (px::noise (x * 0.7f, 7.0f) - 0.5f);
    }
}

class TopobajoFace final  : public Face
{
public:
    TopobajoFace (AudioEngine& a, fx::Effect& e)
        : Face (a, e), scene (*this), knob (BinaryData::mando_piedra_png, BinaryData::mando_piedra_pngSize)
    {
        moles.reserve (5);
        moles.emplace_back (BinaryData::topo1_png, BinaryData::topo1_pngSize);
        moles.emplace_back (BinaryData::topo2_png, BinaryData::topo2_pngSize);
        moles.emplace_back (BinaryData::topo3_png, BinaryData::topo3_pngSize);
        moles.emplace_back (BinaryData::topo4_png, BinaryData::topo4_pngSize);
        moles.emplace_back (BinaryData::topo5_png, BinaryData::topo5_pngSize);
        shown.insert (nota);
        shown.insert (libre);
        addAndMakeVisible (scene);

        const auto paint = [this] (juce::Graphics& g, Dial& d)
        {
            auto r = d.getLocalBounds().toFloat();
            const auto name = r.removeFromBottom (15.0f), amount = r.removeFromBottom (16.0f);
            const float size = juce::jlimit (24.0f, 42.0f, juce::jmin (r.getHeight() - 14.0f, r.getWidth() - 18.0f));
            drawKnob (g, knob, { r.getCentreX(), r.getBottom() - 6.0f - size * 0.5f }, size, (float) d.getValue(), bone, bone.withAlpha (0.16f), d.isHot() ? rose.brighter (0.35f) : rose);
            g.setColour (bone);
            g.setFont (words (13.0f, true));
            g.drawFittedText (d.link.text(), amount.toNearestInt(), juce::Justification::centred, 1, 0.75f);
            g.setColour (bone.withAlpha (0.7f));
            g.setFont (words (12.5f));
            g.drawFittedText (d.getName(), name.toNearestInt(), juce::Justification::centredTop, 1, 0.75f);
        };
        dial (bajo, "Bajo", paint).setTooltip (txt ("Mezcla: cuánto bajo y cuánta batería original"));
        dial (tono1, "Tono 1", paint).setTooltip (txt ("Qué parte de la batería mueve el bajo: solo el bombo, o también la caja y los platos"));
        dial (tono2, "Tono 2", paint).setTooltip ("Brillo del bajo");
        dial (color, "Color", paint).setTooltip (txt ("Saturación"));
        dial (caida, txt ("Caída"), paint).setTooltip (txt ("Cuánto dura el bajo después de cada golpe"));
        dial (movimiento, "Movimiento", paint).setTooltip (txt ("Cuánto abre los filtros cada golpe"));
        dial (pegada, "Pegada", paint).setTooltip ("Cuánto baja el tono en el ataque de cada golpe");

        auto& s = picker (estilo, "Estilo");
        s.cell = [&s] (int i)
        {
            const float h = (float) s.getHeight() / 7.0f;
            return juce::Rectangle<float> (0.0f, h * (float) i, (float) s.getWidth(), h);
        };
        s.draw = [&s] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
        {
            if (chosen)
            {
                g.setColour (rose);
                g.fillRect (r.withWidth (2.0f).withSizeKeepingCentre (2.0f, juce::jmin (21.0f, r.getHeight() - 4.0f)));
            }
            g.setColour (bone.withAlpha (chosen || over ? 1.0f : 0.66f));
            g.setFont (words (14.0f, chosen));
            g.drawFittedText (s.link.spec().choices[i], r.withTrimmedLeft (juce::jmin (18.0f, r.getWidth() * 0.15f)).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
        };

        auto& t = picker (afinar, "Afinar");
        t.setTooltip (txt ("Por notas, o en tono libre (en Hz) para automatizar subidas y bajadas"));
        t.cell = [&t] (int i) { return i == 0 ? juce::Rectangle<float> (0.0f, 0.0f, 68.0f, (float) t.getHeight()) : juce::Rectangle<float> (68.0f, 0.0f, 42.0f, (float) t.getHeight()); };
        t.draw = [] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
        {
            const juce::String text (i == 0 ? "Por notas" : "Libre");
            const auto font = words (13.0f);
            g.setColour (bone.withAlpha (chosen || over ? 1.0f : 0.6f));
            g.setFont (font);
            g.drawText (text, r, juce::Justification::centredLeft, false);
            if (chosen)
            {
                g.setColour (rose);
                g.fillRect (r.getX(), r.getBottom() - 1.4f, juce::GlyphArrangement::getStringWidth (font, text), 1.4f);
            }
        };
    }

    Header header() const override                  { return { night, bone, words (16.0f, true) }; }
    int idealWidth (bool compact) const override    { return compact ? 540 : 660; }

    void resized() override
    {
        auto r = getLocalBounds().withTrimmedTop (headerHeight);
        pickers[0]->setBounds (r.removeFromRight (columnWidth()).reduced (0, 6));
        scene.setBounds (r);
        pickers[1]->setBounds (r.getRight() - 124, headerHeight + 3, 112, 18);
        auto row = r.removeFromBottom (dialHeight()).reduced (8, 0).withTrimmedBottom (5);
        const int w = row.getWidth() / dials.size();
        for (auto* d : dials) d->setBounds (row.removeFromLeft (w));
    }

    void animate (bool fresh, bool changed) override
    {
        if (fresh)
        {
            for (size_t i = trail.size() - 1; i > 0; --i) trail[i] = trail[i - 1];
            trail[0] = { midi(), signal.second (0), signal.in (0) };
            ++steps;
        }
        else if (changed && ! signal.live)
            trail[0].midi = midi();

        if (fresh || changed) refresh();
    }

    void renderBackground (int width, int height, float scale) override
    {
        const auto soil = px::piece (BinaryData::tierra_png, BinaryData::tierra_pngSize);
        const float w = (float) getWidth(), h = (float) getHeight(), cover = juce::jmax (w * 1.25f / (float) soil.getWidth(), (h - surface + 8.0f) / (float) soil.getHeight());
        const auto earth = px::reduced (soil, juce::roundToInt ((float) soil.getWidth() * cover * scale), juce::roundToInt ((float) soil.getHeight() * cover * scale));
        ground = px::blank (width, height);
        const juce::Image::BitmapData from (earth, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData to (ground, juce::Image::BitmapData::writeOnly);
        const float knobs = h - (float) dialHeight(), column = w - (float) columnWidth();

        for (int x = 0; x < width; ++x)
        {
            const float X = (float) x / scale, edge = edgeAt (X);

            for (int y = 0; y < height; ++y)
            {
                const float Y = (float) y / scale;
                px::Light c;

                if (Y < edge)
                {
                    const float t = px::clamp ((Y - 24.0f) / 34.0f);
                    c = px::mix (px::Light { 27, 24, 22 }, px::Light { 58, 53, 48 }, t);
                }
                else
                {
                    const auto* p = reinterpret_cast<const juce::PixelARGB*> (from.getPixelPointer (juce::jmin (x, from.width - 1), juce::jlimit (0, from.height - 1, y - juce::roundToInt ((surface - 6.0f) * scale))));
                    c = { (float) p->getRed(), (float) p->getGreen(), (float) p->getBlue() };
                    const float grey = 0.3f * c.r + 0.59f * c.g + 0.11f * c.b;
                    c = px::mix (px::Light { grey, grey, grey }, c, 0.88f) * (0.74f * 0.86f) + px::Light { 13, 13, 13 };
                    // La luz se queda arriba: abajo, donde van los mandos, casi negro
                    const float dark = 0.18f * px::smooth (surface, knobs - 30.0f, Y) + 0.79f * px::smooth (knobs - 34.0f, knobs + 16.0f, Y);
                    c = px::mix (c, px::Light { 17, 14, 12 }, dark);
                    c = px::mix (px::Light { 200, 178, 150 }, c, 0.55f + 0.45f * px::clamp ((Y - edge) / 1.2f));    // el filo coge la luz
                }

                if (X >= column) c = px::mix (c, px::Light { 18, 15, 13 }, 0.80f);
                reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y))->setARGB (255, px::byte (c.r), px::byte (c.g), px::byte (c.b));
            }
        }

        pixelScale = scale;
        dirty = true;
    }

    void draw (juce::Graphics& g) override
    {
        if (dirty) dig();
        g.drawImage (picture, getLocalBounds().toFloat());
        const float w = (float) scene.getWidth(), now = nowX(), size = moleScale();

        // Los golpes de la batería
        for (int i = 0; i < numSteps(); ++i)
            if (const float hit = juce::jmin (1.0f, trail[(size_t) i].hit); hit > 0.02f)
            {
                const float x = now - step * (float) i, length = 17.0f * std::sqrt (hit);
                g.setColour (juce::Colour (0xffe9d6bc).withAlpha (0.8f * (1.0f - (float) i / (float) numSteps()) * juce::jmin (1.0f, hit * 2.2f)));
                g.fillRect (x - 0.6f, edgeAt (x) - 1.0f - length, 1.2f, length);
            }

        g.setFont (words (12.0f));
        for (int m = 24; m <= 60; m += 12)
        {
            g.setColour (bone.withAlpha (0.8f));
            g.drawText ("C" + juce::String (m / 12 - 1), juce::Rectangle<float> (12.0f, yFor ((float) m) - 8.0f, 24.0f, 16.0f), juce::Justification::centredLeft, false);
        }

        // El topo: la pala se mueve con el bajo
        const float m = midi(), y = moleY(), level = signal.live && animated ? juce::jlimit (0.0f, 1.0f, trail[0].level) : 0.0f;
        const int pose = level > 0.03f ? juce::jlimit (0, 4, 2 + juce::roundToInt (2.2f * juce::jmin (1.0f, 0.4f + level) * std::sin ((float) steps * 1.25f))) : 3;
        auto& mole = moles[(size_t) pose];
        const float mw = 122.0f * size;
        const auto place = juce::Rectangle<float> (now - 34.0f * size, y - 29.0f * size, mw, mw * mole.aspect());
        mole.draw (g, place);

        // La nota, delante
        const int nearest = juce::roundToInt (m);
        static const char* const names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        auto box = juce::Rectangle<float> (now + 98.0f * size, 0.0f, w - now - 98.0f * size - 2.0f, 50.0f).withY (juce::jlimit (surface + 6.0f, bottom() - 44.0f, y - 27.0f));
        g.setColour (bone);
        g.setFont (face ("Candara", "Light", 38.0f));
        g.drawText (names[((nearest % 12) + 12) % 12] + juce::String (nearest / 12 - 1), box.removeFromTop (33.0f), juce::Justification::centredLeft, false);
        juce::String under (440.0f * std::exp2 ((m - 69.0f) / 12.0f), 1);
        under << " Hz";
        if (const int cents = juce::roundToInt ((m - (float) nearest) * 100.0f); cents != 0)
            under << (cents > 0 ? " +" : " ") << cents;
        g.setColour (bone.withAlpha (0.78f));
        g.setFont (words (13.0f));
        g.drawFittedText (under, box.toNearestInt(), juce::Justification::topLeft, 1, 0.7f);
    }

private:
    struct Step { float midi = 33.0f, level = 0.0f, hit = 0.0f; };

    int dialHeight() const      { return juce::jlimit (76, 96, getHeight() * 33 / 100); }
    int columnWidth() const     { return juce::jlimit (92, 112, getWidth() / 6); }
    float bottom() const        { return (float) (getHeight() - dialHeight()); }
    float nowX() const          { return (float) scene.getWidth() - 66.0f - 94.0f * moleScale(); }
    float moleScale() const     { return juce::jlimit (0.6f, 1.15f, (bottom() - surface) / 142.0f); }
    float yFor (float m) const  { return juce::jmap (juce::jlimit (lowest, highest, m), highest, lowest, surface + 14.0f, bottom() - 8.0f); }
    /** El topo cabe entero en la tierra aunque la nota esté en un extremo. */
    float moleY() const         { return juce::jlimit (surface + 34.0f * moleScale(), juce::jmax (surface + 35.0f * moleScale(), bottom() - 26.0f * moleScale()), yFor (midi())); }
    int numSteps() const        { return juce::jmin ((int) trail.size(), (int) ((nowX() - 40.0f) / step)); }

    float midi() const
    {
        return v (afinar) >= 0.5f ? 69.0f + 12.0f * std::log2 (juce::jmax (20.0f, v (libre)) / 440.0f) : (float) firstNote + v (nota);
    }

    void refresh()
    {
        dirty = true;
        repaint (juce::Rectangle<int> (0, headerHeight, scene.getWidth(), juce::roundToInt (bottom()) - headerHeight + 8));
    }

    /** El túnel, píxel a píxel: hueco en sombra por arriba, y el suelo de tierra iluminado. */
    void dig()
    {
        dirty = false;
        if (picture.isNull() || picture.getBounds() != ground.getBounds()) picture = ground.createCopy();
        const juce::Image::BitmapData from (ground, juce::Image::BitmapData::readOnly);
        juce::Image::BitmapData to (picture, juce::Image::BitmapData::writeOnly);
        const float scale = pixelScale * (float) ground.getHeight() / juce::jmax (1.0f, (float) getHeight() * pixelScale), size = moleScale(), now = nowX();
        const int top = juce::jlimit (0, to.height, juce::roundToInt ((surface + 5.0f) * scale)), end = juce::jlimit (top, to.height, juce::roundToInt ((bottom() + 4.0f) * scale));
        for (int y = top; y < end; ++y) std::memcpy (to.getLinePointer (y), from.getLinePointer (y), (size_t) (to.width * to.pixelStride));

        // Ancho y altura del túnel en cada lectura, suavizados: sin picos
        const int num = numSteps();
        std::array<float, 140> half {}, centre {};
        const auto level = [&] (int i) { return 8.0f + 14.0f * std::sqrt (juce::jlimit (0.0f, 1.0f, trail[(size_t) juce::jlimit (0, (int) trail.size() - 1, i)].level)); };
        const auto height = [&] (int i) { return i <= 0 ? moleY() : yFor (trail[(size_t) juce::jmin (i, (int) trail.size() - 1)].midi); };
        for (int i = 0; i < num + 2; ++i)
        {
            half[(size_t) i] = size * (level (i - 2) + 2.0f * level (i - 1) + 3.0f * level (i) + 2.0f * level (i + 1) + level (i + 2)) / 9.0f;
            for (int k = -3; k <= 3; ++k) centre[(size_t) i] += height (i + k) / 7.0f;
        }

        const float ahead = 88.0f * size, pocket = 31.0f * size;
        const int last = juce::jmin (to.width, juce::roundToInt ((now + ahead) * scale));

        for (int x = 0; x < last; ++x)
        {
            const float X = (float) x / scale, k = juce::jmax (0.0f, (now - X) / step);
            const int i = (int) k;
            if (i >= num) continue;
            const float f = px::smooth (0.0f, 1.0f, k - (float) i), old = px::smooth ((float) num, (float) num * 0.66f, k);
            float yc = px::mix (centre[(size_t) i], centre[(size_t) i + 1], f), hw = px::mix (half[(size_t) i], half[(size_t) i + 1], f) * old + 3.0f * (px::noise (X * 0.16f, 3.0f) - 0.5f);
            const float near = px::smooth (now - 62.0f * size, now - 18.0f * size, X);
            hw = px::mix (hw, pocket, near);
            yc = px::mix (yc, moleY(), near);
            if (const float past = X - now - 30.0f * size; past > 0.0f)
                hw = pocket * std::pow (px::clamp (1.0f - (past / (58.0f * size)) * (past / (58.0f * size))), 0.42f) + 1.2f * (px::noise (X * 0.4f, 3.0f) - 0.5f);
            if (hw < 1.2f) continue;
            const float up = hw + 3.2f * (px::noise (X * 0.33f, 11.0f) - 0.5f), down = hw + 3.2f * (px::noise (X * 0.29f, 17.0f) - 0.5f);

            for (int y = juce::jmax (top, (int) ((yc - up - 7.0f) * scale)); y < juce::jmin (end, (int) ((yc + down + 7.0f) * scale)); ++y)
            {
                const float Y = (float) y / scale - yc, t = Y < 0 ? Y / up : Y / down, d = (std::abs (t) - 1.0f) * (Y < 0 ? up : down);
                auto* q = reinterpret_cast<juce::PixelARGB*> (to.getPixelPointer (x, y));
                const auto* p = reinterpret_cast<const juce::PixelARGB*> (from.getPixelPointer (x, y));

                if (d < 0.0f)
                {
                    const float nz = std::sqrt (juce::jmax (0.0f, 1.0f - t * t)), light = 0.09f + 0.62f * px::smooth (-0.05f, 1.0f, t) * (1.0f - 0.55f * nz) + 0.05f * nz, in = px::smooth (0.0f, 1.2f, -d);
                    const auto* s = reinterpret_cast<const juce::PixelARGB*> (from.getPixelPointer (x, juce::jlimit (top, end - 1, y + juce::roundToInt (Y * 1.5f))));
                    q->setARGB (255, px::byte (px::mix (p->getRed(), 1.05f * light * s->getRed(), in)), px::byte (px::mix (p->getGreen(), 0.96f * light * s->getGreen(), in)), px::byte (px::mix (p->getBlue(), 0.90f * light * s->getBlue(), in)));
                }
                else if (d < 7.0f)
                {
                    const float m = Y < 0 ? 1.0f - 0.42f * std::exp (-d / 2.6f) : 1.0f + 0.55f * std::exp (-d / 1.3f);
                    q->setARGB (255, px::byte (m * p->getRed()), px::byte (m * p->getGreen()), px::byte (m * p->getBlue()));
                }
            }
        }
    }

    //==============================================================================
    /** Donde se arrastra el topo. */
    struct Scene final  : public juce::Component, public juce::SettableTooltipClient
    {
        explicit Scene (TopobajoFace& f)  : owner (f)
        {
            setTitle ("Nota");
            setTooltip (txt ("Arrastra arriba o abajo para cambiar la nota. Con Mayúsculas, más fino. Doble clic: valor por defecto"));
            setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
        }

        int target() const      { return owner.v (afinar) >= 0.5f ? (int) libre : (int) nota; }

        void mouseDown (const juce::MouseEvent& e) override
        {
            if (! e.mods.isLeftButtonDown()) return;
            link = std::make_unique<Link> (owner.audio, owner.effect, target());
            link->begin();
            start = owner.midi();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (link == nullptr) return;
            const float perSemitone = juce::jmax (2.5f, (owner.bottom() - surface - 22.0f) / (highest - lowest)) * (e.mods.isShiftDown() ? 6.0f : 1.0f);
            const float m = start - (float) e.getDistanceFromDragStartY() / perSemitone;
            if (link->index == nota)
                link->move ((float) juce::jlimit (0, numNotes - 1, juce::roundToInt (m) - firstNote));
            else
                link->move (juce::jlimit (link->spec().min, link->spec().max, 440.0f * std::exp2 ((m - 69.0f) / 12.0f)));
            owner.trail[0].midi = owner.midi();
            owner.refresh();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (link != nullptr) link->end();
            link.reset();
        }

        void mouseDoubleClick (const juce::MouseEvent&) override
        {
            Link (owner.audio, owner.effect, target()).reset();
            owner.trail[0].midi = owner.midi();
            owner.refresh();
        }

        TopobajoFace& owner;
        std::unique_ptr<Link> link;
        float start = 0.0f;
    };

    Scene scene;
    px::Sprite knob;
    std::vector<px::Sprite> moles;
    std::array<Step, 128> trail;
    juce::Image ground, picture;
    float pixelScale = 1.0f;
    bool dirty = true;
    int steps = 0;
};

std::unique_ptr<Face> createTopobajo (AudioEngine& a, fx::Effect& e)    { return std::make_unique<TopobajoFace> (a, e); }
}
