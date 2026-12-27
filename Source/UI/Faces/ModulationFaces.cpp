// Las caras de la familia de modulación: Auto Filter, Auto Pan, Chorus-Ensemble, Phaser-Flanger y Flux.
#include "Panel.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    juce::Colour grey (juce::uint32 c, float a)     { return juce::Colour (c).withAlpha (a); }

    /** Rejilla de frecuencias con su letrero. */
    void hzGrid (juce::Graphics& g, juce::Rectangle<float> s, float x, float w, const juce::Font& font, juce::Colour c)
    {
        for (auto [hz, name] : { std::pair<float, const char*> { 100.0f, "100" }, { 1000.0f, "1 k" }, { 10000.0f, "10 k" } })
        {
            const float at = hzToX (hz, x, w);
            g.setColour (c.withAlpha (0.09f));
            g.fillRect (at, s.getY() + 4.0f, 0.8f, s.getHeight() - 8.0f);
            write (g, name, { at + 4.0f, s.getBottom() - 8.0f }, font, c.withAlpha (0.48f));
        }
    }

    /** El mando de velocidad del LFO: en Hz o, con Sincro, la división. Los dos ocupan el mismo sitio. */
    void swapRate (Dial& hertz, Dial& division, bool sync)
    {
        hertz.setVisible (! sync);
        division.setVisible (sync);
    }
}

//==============================================================================
/** Auto Filter: la curva del filtro y el recorrido que le da el LFO. */
class AutoFilterFace final  : public PanelFace
{
    enum { type, freq, res, lfoAmt, lfoRate, sync, division, shape, spread, envAmt, envAttack, envRelease, mix };
public:
    AutoFilterFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Bahnschrift", "Regular", "SemiBold", 15.0f, juce::Colour (0xffe6efee), juce::Colour (0xff7fd6cc), juce::Colour (0xff0f1617),
                             juce::Colour (0x8c060e0e), juce::Colour (0xff7fd6cc), juce::Colour (0xfff4f1ea), 36.0f },
                     { 34.0f, 56.0f, 58.0f, 240.0f, -20.0f, 1.2f, 0.6f, 620.0f, 3.0f, 4.0f },
                     BinaryData::mando_grafito_png, BinaryData::mando_grafito_pngSize, { 830, 640 },
                     txt ("Arrastra: a los lados, la Frecuencia; arriba y abajo, la Resonancia"))
    {
        tight = true;
        knob (freq, "Frecuencia"); knob (res, "Resonancia"); knob (mix, "Mezcla");
        knob (lfoAmt, "Cantidad"); rate = &knob (lfoRate, "Velocidad"); beats = &knob (division, "Velocidad"); knob (spread, txt ("Fase estéreo"));
        knob (envAmt, "Cantidad", 0.5f); knob (envAttack, "Ataque"); knob (envRelease, txt ("Liberación"));

        auto& t = picker (type, "Tipo");
        t.cell = [&t] (int i) { const float w = (float) t.getWidth() / 4.0f; return juce::Rectangle<float> (w * (float) i, 0.0f, w, (float) t.getHeight()); };
        t.draw = [this] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
        {
            const float x = r.getCentreX() - 15.0f;
            line (g, curve (48, [&] (float u)
            {
                const float y = i == 0 ? (u < 0.55f ? 0.0f : -(u - 0.55f) * 30.0f) : i == 1 ? (u > 0.45f ? 0.0f : -(0.45f - u) * 30.0f)
                              : i == 2 ? 2.0f - std::abs (u - 0.5f) * 26.0f : -12.0f * std::exp (-(u - 0.5f) * (u - 0.5f) / 0.006f);
                return juce::Point<float> (x + u * 30.0f, 7.0f - y * 0.9f);
            }), chosen ? look.accent : look.dim(), chosen ? 2.0f : 1.5f);
            write (g, link (type).spec().choices[i], { r.getCentreX(), 32.0f }, look.words (12.5f), chosen || over ? look.ink : look.dim(), juce::Justification::horizontallyCentred);
        };
        lampSwitch (picker (sync, "Sincro"), look, "Sincro", juce::Colour (0xffdffcf6), juce::Colour (0xff3fa99b), 12.5f);
        shapeIcons (picker (shape, "Forma"), look, 19.0f, 14.0f);
        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { freq, 1.0f / plotW, std::log2 (1000.0f) }, DragArea::Axis { res, 1.0f / 150.0f } }; };
    }

    void arrange() override
    {
        const bool narrow = getWidth() < 740;
        const int right = narrow ? 300 : 442;
        screens = { { 20.0f, 44.0f, (float) right - 40.0f, (float) getHeight() - 44.0f - 54.0f } };
        plotX = 34.0f; plotW = screens[0].getWidth() - 28.0f;
        pickers[0]->setBounds (20, getHeight() - 46, right - 40, 38);
        const int label = narrow ? 104 : 112, row = juce::jmin (92, (getHeight() - 38) / 3), top = 33 + (getHeight() - 36 - row * 3) / 2;
        block = { (float) right, (float) top, (float) (getWidth() - right - 12), (float) row };
        const auto line3 = [&] (int k) { return juce::Rectangle<int> (right + label, top + row * k, getWidth() - right - label - 10, row); };
        PanelFace::row (line3 (0), { dials[0], dials[1], dials[2] });
        PanelFace::row (line3 (1), { dials[3], dials[4], dials[6] });
        dials[5]->setBounds (dials[4]->getBounds());
        PanelFace::row (line3 (2), { dials[7], dials[8], dials[9] });
        pickers[1]->setBounds (right, top + row + 18, 76, 20);
        pickers[2]->setBounds (right - 2, top + row + 39, 97, 20);
    }

    void still (juce::Graphics& g) override     { hzGrid (g, screens[0], plotX, plotW, look.words (11.5f), juce::Colour (0xffd6e8e6)); }

    bool listen (bool on) override
    {
        swapRate (*rate, *beats, choice (sync) == 1);
        const auto& d = effect.displayState();
        const auto now = [&] (const std::atomic<float>& gain) { return on ? juce::jlimit (20.0f, 20000.0f, std::atan (gain.load()) * d.sampleRate.load() / juce::MathConstants<float>::pi) : 0.0f; };
        left = now (d.gLeft);
        right = now (d.gRight);
        return false;
    }

    void live (juce::Graphics& g) override
    {
        const auto s = screens[0];
        const float centre = v (freq), amount = v (lfoAmt) / 100.0f;
        const auto path = [&] (float fc) { return curve (200, [&] (float t) { return juce::Point<float> (plotX + t * plotW, toY (response (xToHz (t), fc))); }); };
        g.setColour (juce::Colour (0x1ad6e8e6));
        g.fillRect (plotX, toY (0.0f), plotW, 0.8f);

        // El recorrido del LFO: más marcado en los extremos, donde pasa más tiempo
        if (amount > 0.005f)
            for (int i = 0; i <= 20; ++i)
            {
                const float p = lfoShape (juce::jmin (1, choice (shape)), ((float) i / 20.0f - 0.5f) * 0.5f);
                line (g, path (centre * std::exp2 (p * 3.0f * amount)), look.accent.withAlpha (0.05f + 0.05f * std::pow (std::abs (p), 6.0f)), 1.6f);
            }

        if (left > 0.0f)
        {
            if (std::abs (std::log2 (left / juce::jmax (20.0f, right))) > 0.05f) line (g, path (right), look.accent.withAlpha (0.55f), 1.4f);
            const auto now = path (left);
            fillUnder (g, now, s.getBottom(), s.getY(), look.accent.withAlpha (0.26f), look.accent.withAlpha (0.02f));
            glow (g, now, juce::Colour (0xffc9fff7), 1.8f);
            dashed (g, path (centre), juce::Colour (0x66e6f0ee), 1.0f);
        }
        else
        {
            const auto set = path (centre);
            fillUnder (g, set, s.getBottom(), s.getY(), look.accent.withAlpha (0.20f), look.accent.withAlpha (0.02f));
            glow (g, set, juce::Colour (0xffc9fff7), 1.8f);
        }

        const juce::Point<float> at { hzToX (centre, plotX, plotW), juce::jlimit (s.getY() + 8.0f, s.getBottom() - 12.0f, toY (response (centre, centre))) };
        dot (g, at, 4.6f, juce::Colour (0xffeef7f5), juce::Colour (0xb20a1414));
        const bool side = at.x - s.getX() > 90.0f;
        write (g, hzText (centre), at.translated (side ? -9.0f : 9.0f, at.y < s.getY() + 24.0f ? 16.0f : -9.0f), look.words (13.0f), juce::Colour (0xffeef7f5), side ? juce::Justification::right : juce::Justification::left);
    }

    void draw (juce::Graphics& g) override
    {
        PanelFace::draw (g);
        const char* const names[] = { "Filtro", "LFO", "Envolvente" };
        for (int k = 0; k < 3; ++k)
        {
            const float y = block.getY() + block.getHeight() * (float) k;
            write (g, names[k], { block.getX() + 2.0f, y + (k == 1 ? 14.0f : block.getHeight() * 0.5f + 1.0f) }, look.words (14.0f, true), look.accent);
            if (k == 0) continue;
            g.setColour (juce::Colours::black.withAlpha (0.30f));
            g.fillRect (block.getX(), y - 0.9f, block.getWidth(), 0.9f);
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillRect (block.getX(), y, block.getWidth(), 0.9f);
        }
    }

private:
    int choice (int i) const                    { return juce::roundToInt (v (i)); }
    Link link (int i) const                     { return { audio, effect, i }; }
    float toY (float db) const                  { return screens[0].getY() + screens[0].getHeight() * 0.36f - db * screens[0].getHeight() / 78.0f; }

    /** La respuesta del mismo filtro (Svf), en dB. */
    float response (float hz, float fc) const
    {
        const float x = hz / fc, k = 2.0f - 1.96f * v (res) / 100.0f, a = 1.0f - x * x, den = a * a + k * k * x * x;
        const float top = choice (type) == 0 ? 1.0f : choice (type) == 1 ? x * x * x * x : choice (type) == 2 ? k * k * x * x : a * a;
        return juce::jlimit (-60.0f, 30.0f, 10.0f * std::log10 (juce::jmax (1.0e-7f, top / den)));
    }

    Dial* rate = nullptr;
    Dial* beats = nullptr;
    juce::Rectangle<float> block;
    float plotX = 0, plotW = 1, left = 0, right = 0;
};

//==============================================================================
/** Auto Pan: las dos ondas impresas en el panel blanco. */
class AutoPanFace final  : public PanelFace
{
    enum { amount, rate, sync, division, shape, phase, offset };
    static constexpr int cycles = 3;
    const juce::Colour blue { 0xff1f5fa8 }, orange { 0xffd2572b };
public:
    AutoPanFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Corbel", "Regular", "Bold", 16.0f, juce::Colour (0xff22262b), juce::Colour (0xff1f5fa8), juce::Colours::white,
                             juce::Colour (0x2e22262b), juce::Colour (0xff22262b), juce::Colour (0xff22262b), 46.0f },
                     { 222.0f, 223.0f, 221.0f, 190.0f, -20.0f, 1.06f, 0.16f, 620.0f, 2.4f, 2.4f, 0.955f },
                     BinaryData::mando_blanco_png, BinaryData::mando_blanco_pngSize, { 640, 520 },
                     txt ("Arrastra: a los lados, la Fase; arriba y abajo, la Cantidad"))
    {
        sunk = clip = false;
        knob (amount, "Cantidad"); hertz = &knob (rate, "Velocidad"); beats = &knob (division, "Velocidad"); knob (phase, "Fase"); knob (offset, "Desfase");
        shapeIcons (picker (shape, "Forma"), look, 32.0f, 20.0f);
        lampSwitch (picker (sync, "Sincro"), look, "Sincro", juce::Colour (0xffdcecff), juce::Colour (0xff2a6fc0), 14.0f);
        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { phase, 1.0f / 260.0f }, DragArea::Axis { amount, 1.0f / 120.0f } }; };
    }

    void arrange() override
    {
        auto r = screenOverRow (24.0f);
        screens[0] = screens[0].withTrimmedLeft (40.0f).withTrimmedTop (10.0f).withTrimmedBottom (6.0f);
        const int pick = 170;
        const auto side = r.removeFromRight (pick);
        PanelFace::row (r, { dials[0], dials[1], dials[3], dials[4] });
        dials[2]->setBounds (dials[1]->getBounds());
        pickers[0]->setBounds (side.getX() + 4, side.getCentreY() - 22, 160, 24);
        pickers[1]->setBounds (side.getX() + 6, side.getCentreY() + 14, 80, 22);
    }

    void still (juce::Graphics& g) override
    {
        const auto s = screens[0];
        for (int i = 0; i <= cycles * 4; ++i)
        {
            g.setColour (look.ink.withAlpha (i % 4 == 0 ? 0.26f : 0.10f));
            g.fillRect (s.getX() + s.getWidth() * (float) i / (cycles * 4.0f), s.getY(), 0.8f, s.getHeight());
        }
        g.setColour (look.ink.withAlpha (0.22f));
        g.fillRect (s.getX(), toY (1.0f), s.getWidth(), 0.8f);
        g.fillRect (s.getX(), toY (0.0f), s.getWidth(), 0.8f);
        write (g, "100 %", { s.getX() - 8.0f, toY (1.0f) + 4.0f }, look.words (12.0f), look.dim(), juce::Justification::right);
        write (g, "0 %", { s.getX() - 8.0f, toY (0.0f) + 4.0f }, look.words (12.0f), look.dim(), juce::Justification::right);
        for (auto [x, name, c] : { std::tuple { 128.0f, "Izq.", blue }, { 58.0f, "Der.", orange } })
        {
            g.setColour (c);
            g.fillRect (s.getRight() - x, 45.0f, 18.0f, 2.4f);
            write (g, name, { s.getRight() - x + 22.0f, 49.5f }, look.words (13.5f, true), c);
        }
    }

    bool listen (bool on) override
    {
        swapRate (*hertz, *beats, v (sync) >= 0.5f);
        const float now = effect.displayState().motion.load();
        if (now < at - 0.02f) turn = (turn + 1) % cycles;
        at = now;
        playing = on;
        return false;
    }

    void live (juce::Graphics& g) override
    {
        const auto s = screens[0];
        const float apart = v (phase) / 360.0f, start = v (offset) / 360.0f, depth = v (amount) / 100.0f;
        const auto gain = [&] (float t, float p) { return 1.0f - depth * (0.5f - 0.5f * lfoShape ((int) v (shape), t * cycles + p + start)); };
        const auto wave = [&] (float p) { return curve (360, [&] (float t) { return juce::Point<float> (s.getX() + t * s.getWidth(), toY (gain (juce::jmin (t, 0.9999f), p))); }); };
        auto left = wave (0.0f), right = wave (apart);

        auto between = left;
        for (int i = 120; i >= 0; --i) between.lineTo (s.getX() + (float) i / 120.0f * s.getWidth(), toY (gain (juce::jmin ((float) i / 120.0f, 0.9999f), apart)));
        between.closeSubPath();
        between.setUsingNonZeroWinding (false);
        g.setColour (look.ink.withAlpha (0.055f));
        g.fillPath (between);
        line (g, right, orange, 2.4f);
        line (g, left, blue, 2.4f);

        if (! playing) return;
        const auto& d = effect.displayState();
        float t = (at - start + (float) turn) / cycles;
        t -= std::floor (t);
        const float x = s.getX() + t * s.getWidth();
        g.setColour (look.ink);
        g.fillRect (x - 0.6f, s.getY(), 1.2f, s.getHeight());
        dot (g, { x, toY (d.gRight.load()) }, 5.4f, juce::Colour (0xfff3f3f1), orange, 2.2f);
        dot (g, { x, toY (d.gLeft.load()) }, 5.4f, juce::Colour (0xfff3f3f1), blue, 2.2f);
    }

private:
    float toY (float gain) const    { return screens[0].getBottom() - 8.0f - gain * (screens[0].getHeight() - 16.0f); }
    Dial* hertz = nullptr;
    Dial* beats = nullptr;
    float at = 0;
    int turn = 0;
    bool playing = false;
};

//==============================================================================
/** Chorus-Ensemble: un sintetizador de los 80. Tres botones y las voces moviéndose en el tiempo. */
class ChorusFace final  : public PanelFace
{
    enum { mode, rate, amount, feedback, width, mix };
    const juce::Colour left { 0xfff0a35a }, right { 0xff7fb7d6 };
public:
    ChorusFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Trebuchet MS", "Regular", "Bold", 14.5f, juce::Colour (0xff2b2925), juce::Colour (0xffb8452f), juce::Colour (0xff141312),
                             juce::Colour (0x332b2925), juce::Colour (0xffb8452f), juce::Colour (0xfff4f1ea), 48.0f },
                     { 205.0f, 198.0f, 178.0f, 198.0f, -20.0f, 1.1f, 0.24f, 620.0f, 4.0f, 5.0f, 0.95f },
                     BinaryData::mando_mate_png, BinaryData::mando_mate_pngSize, { 660, 540 },
                     txt ("Arrastra: a los lados, la Velocidad; arriba y abajo, la Cantidad"))
    {
        corner = 5.0f;
        knob (rate, "Velocidad"); knob (amount, "Cantidad"); knob (feedback, txt ("Realimentación")); knob (width, "Anchura", 0.0f); knob (mix, "Mezcla");
        auto& p = picker (mode, "Modo");
        p.cell = [&p] (int i) { const float w = (float) p.getWidth() / 3.0f; return juce::Rectangle<float> (w * (float) i, 0.0f, w, (float) p.getHeight()); };
        p.draw = [this] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
        {
            drawLamp (g, { r.getCentreX(), 9.0f }, 4.2f, chosen, juce::Colour (0xffffd9c9), juce::Colour (0xffe0371c));
            const auto key = keyArea (r);
            auto& patch = keys[(size_t) i][chosen ? 1 : 0];
            if (patch.image.isNull() || patch.area.getWidth() < 1.0f) patch = makeKey (key, i, chosen);
            patch.draw (g);
            write (g, link (mode).spec().choices[i], { r.getCentreX(), key.getBottom() + 18.0f }, look.words (12.5f, chosen), chosen || over ? look.ink : look.dim(), juce::Justification::horizontallyCentred);
        };
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { rate, 1.0f / 300.0f }, DragArea::Axis { amount, 1.0f / 120.0f } }; };
    }

    void arrange() override
    {
        auto r = screenOverRow (20.0f);
        const float x = getWidth() < 600 ? 204.0f : 232.0f;
        screens[0] = screens[0].withLeft (x).withTop (52.0f);
        pickers[0]->setBounds (14, 48, (int) x - 26, (int) screens[0].getBottom() - 44);
        PanelFace::row (r, { dials[0], dials[1], dials[2], dials[3], dials[4] });
        keys = {};
    }

    void still (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff38424b));
        g.fillRect (0.0f, 31.0f, (float) getWidth(), 7.0f);
        g.setColour (juce::Colour (0xffb8452f));
        g.fillRect (0.0f, 38.0f, (float) getWidth(), 2.4f);
        const auto s = screens[0];
        write (g, "Izquierda", { s.getX() + 12.0f, s.getBottom() - 8.0f }, look.words (11.5f), left);
        write (g, "Derecha", { s.getX() + 74.0f, s.getBottom() - 8.0f }, look.words (11.5f), right);
    }

    void live (juce::Graphics& g) override
    {
        const auto s = screens[0];
        const int m = juce::roundToInt (v (mode)), voices = m == 1 ? 3 : m == 0 ? 2 : 1;
        const float base = m == 2 ? 3.0f : m == 1 ? 9.0f : 7.0f, depth = (m == 2 ? 3.0f : 6.0f) * v (amount) / 100.0f;
        const float now = sounding() ? effect.displayState().motion.load() : 0.0f;
        const float middle = s.getY() + (s.getHeight() - 22.0f) * 0.5f + 2.0f, reach = (s.getHeight() - 34.0f) * 0.5f;
        for (int n = 0; n < voices; ++n)
            for (int c = 0; c < 2; ++c)
                glow (g, curve (120, [&] (float t)
                {
                    // Lo que se ha retrasado cada voz, de hace dos vueltas a ahora
                    const float ph = now - (1.0f - t) * 1.8f + (float) n / (float) voices + (c == 1 ? 0.25f : 0.0f), ms = 0.5f * (1.0f + std::sin (twoPi * ph));
                    return juce::Point<float> (s.getX() + 12.0f + t * (s.getWidth() - 24.0f), middle + (1.0f - 2.0f * ms) * reach * depth / 6.0f);
                }), (c == 1 ? right : left).withAlpha (0.95f - 0.22f * (float) n), 1.5f, 4.0f);
        const auto ms = [] (float x) { return juce::String (x, x < 10.0f && std::abs (x - std::round (x)) > 0.05f ? 1 : 0).replaceCharacter ('.', ','); };
        write (g, depth < 0.05f ? ms (base) + " ms" : ms (base) + " a " + ms (base + depth) + " ms", { s.getRight() - 12.0f, s.getBottom() - 8.0f }, look.words (11.5f), juce::Colour (0x99ebe4d2), juce::Justification::right);
    }

private:
    Link link (int i) const     { return { audio, effect, i }; }
    static juce::Rectangle<float> keyArea (juce::Rectangle<float> r)
    {
        const float w = juce::jmin (56.0f, r.getWidth() - 10.0f), h = juce::jlimit (24.0f, 58.0f, r.getHeight() - 46.0f);
        return { r.getCentreX() - w * 0.5f, 22.0f, w, h };
    }
    px::Patch makeKey (juce::Rectangle<float> k, int i, bool down) const
    {
        const juce::Colour c (i == 0 ? 0xffe2b93f : i == 1 ? 0xffd97a34 : 0xff4f86a8);
        return px::Patch::make (k.expanded (8.0f, 6.0f).withTrimmedBottom (-10.0f), scale, [=] (float x, float y, px::Layer& l, int a, int b)
        {
            l.dark (0.5f * px::smooth (7.0f, -3.0f, px::toEdge (x - 1.5f, y - (down ? 2.5f : 5.0f), k, 4.0f)));
            const float d = px::toEdge (x, y, k, 3.5f), e = px::clamp (0.5f - d * 1.6f);
            if (e <= 0.0f) return;
            const float light = (down ? 0.80f : 1.0f) * (1.10f - 0.24f * (y - k.getY()) / k.getHeight()) + (d > -2.0f ? (y - k.getY() < 3.0f ? 0.20f : -0.16f) : 0.0f) + (px::hash (a / 2, b / 2) - 0.5f) * 0.02f;
            l.over (juce::jmin (255.0f, c.getRed() * light), juce::jmin (255.0f, c.getGreen() * light), juce::jmin (255.0f, c.getBlue() * light), e);
        });
    }
    std::array<std::array<px::Patch, 2>, 3> keys;
};

//==============================================================================
/** Phaser-Flanger: aluminio azul, con las muescas recorriendo el espectro. */
class PhaserFace final  : public PanelFace
{
    enum { mode, rate, amount, feedback, freq, stages, spin, mix };
public:
    PhaserFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Segoe UI", "Regular", "Semibold", 14.5f, juce::Colour (0xffeaf1fa), juce::Colour (0xffa9d0ff), juce::Colour (0xff0b0f16),
                             juce::Colour (0x80050c18), juce::Colour (0xffa9d0ff), juce::Colour (0xfff1f6ff), 46.0f },
                     { 44.0f, 74.0f, 116.0f, 260.0f, -20.0f, 1.25f, 0.62f, 620.0f, 4.0f, 1.0f, 0.80f, 0.75f },
                     BinaryData::mando_azul_png, BinaryData::mando_azul_pngSize, { 720, 580 },
                     txt ("Arrastra: a los lados, la Frecuencia; arriba y abajo, la Cantidad"))
    {
        knob (rate, "Velocidad"); knob (amount, "Cantidad"); knob (freq, "Frecuencia");
        knob (feedback, txt ("Realimentación"), 0.5f); knob (spin, txt ("Giro estéreo")); knob (mix, "Mezcla");
        modesWide = writeOptions (picker (mode, "Modo"), look, { "Phaser", "Flanger", "Doubler" }, 13.5f, 18.0f);
        stagesWide = writeOptions (picker (stages, "Muescas"), look, { "2", "4", "6", "8", "12" }, 13.5f, 13.0f);
        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { freq, 1.0f / plotW, std::log2 (1000.0f) }, DragArea::Axis { amount, 1.0f / 150.0f } }; };
    }

    void arrange() override
    {
        const int half = getWidth() < 660 ? 316 : 424;
        screens = { { 20.0f, 46.0f, (float) half - 24.0f, (float) getHeight() - 46.0f - 42.0f } };
        plotX = 32.0f; plotW = screens[0].getWidth() - 24.0f;
        const int y = getHeight() - 32;
        pickers[0]->setBounds (18, y, modesWide, 25);
        pickers[1]->setBounds (half - 4 - stagesWide + 4, y, stagesWide, 25);
        const int row = juce::jmin (118, (getHeight() - 40) / 2), top = 34 + (getHeight() - 38 - row * 2) / 2;
        PanelFace::row ({ half + 6, top, getWidth() - half - 14, row }, { dials[0], dials[1], dials[2] });
        PanelFace::row ({ half + 6, top + row, getWidth() - half - 14, row }, { dials[3], dials[4], dials[5] });
    }

    void draw (juce::Graphics& g) override
    {
        const bool phaser = juce::roundToInt (v (mode)) == 0;
        pickers[1]->setAlpha (phaser ? 1.0f : 0.4f);
        PanelFace::draw (g);
        if (getWidth() >= 660)
            write (g, "Muescas", { (float) pickers[1]->getX() - 8.0f, (float) pickers[1]->getY() + 15.0f }, look.words (13.0f), look.dim().withMultipliedAlpha (phaser ? 1.0f : 0.5f), juce::Justification::right);
    }

    void live (juce::Graphics& g) override
    {
        const auto s = screens[0];
        const int m = juce::roundToInt (v (mode));
        const float phase = sounding() ? effect.displayState().motion.load() : 0.0f, depth = v (amount) / 100.0f, wet = v (mix) / 100.0f, back = v (feedback) / 100.0f;
        const auto lfo = [&] (float p) { return std::sin (twoPi * p); };

        if (m == 2)
        {
            // Doubler: la voz seca y su doble, en milisegundos
            const auto x = [&] (float ms) { return plotX + 16.0f + ms / 34.0f * (plotW - 32.0f); };
            for (int t = 0; t <= 30; t += 10)
            {
                g.setColour (juce::Colour (0x17d6e4f8));
                g.fillRect (x ((float) t), s.getY() + 4.0f, 0.8f, s.getHeight() - 24.0f);
                write (g, juce::String (t) + (t == 30 ? " ms" : ""), { x ((float) t), s.getBottom() - 8.0f }, look.words (11.5f), juce::Colour (0x7ad6e4f8), juce::Justification::horizontallyCentred);
            }
            const float floorY = s.getBottom() - 26.0f, high = floorY - s.getY() - 16.0f;
            const auto hit = [&] (float ms, float level, juce::Colour c)
            {
                const auto p = curve (40, [&] (float t) { return juce::Point<float> (x (ms) + t * 34.0f, floorY - high * level * std::exp (-t * 4.0f)); });
                fillUnder (g, p, floorY, floorY - high, c.withAlpha (0.4f), c.withAlpha (0.05f));
                line (g, p, c, 1.6f);
            };
            hit (0.0f, 1.0f - wet * 0.9f, juce::Colour (0xffdcebff));
            hit (20.0f + 10.0f * depth * lfo (phase), wet, look.accent);
            hit (20.0f + 10.0f * depth * lfo (phase + v (spin) / 360.0f), wet * 0.86f, juce::Colour (0xff6f9ee0));
            return;
        }

        static constexpr int counts[] = { 2, 4, 6, 8, 12 };
        const int n = counts[juce::jlimit (0, 4, juce::roundToInt (v (stages)))];
        // La misma suma que hace el efecto: original + desfasado, con su realimentación
        const auto response = [&] (float hz, float centre)
        {
            const float turnBy = m == 0 ? -2.0f * (float) n * std::atan (hz / centre) : -twoPi * hz / centre;
            const std::complex<float> z = std::polar (1.0f, turnBy), y = z / (1.0f - back * z);
            return 20.0f * std::log10 (juce::jmax (3.0e-3f, std::abs (1.0f + (y - 1.0f) * wet)));
        };
        const auto centreAt = [&] (float p) { return m == 0 ? juce::jlimit (20.0f, 20000.0f, v (freq) * std::exp2 (depth * 2.5f * lfo (p))) : juce::jlimit (100.0f, 5000.0f, v (freq)) / juce::jmax (0.05f, 1.0f + depth * 0.9f * lfo (p)); };
        const auto path = [&] (float centre) { return curve (m == 0 ? 260 : 460, [&] (float t) { return juce::Point<float> (plotX + t * plotW, toY (response (xToHz (t), centre))); }); };
        hzGrid (g, s, plotX, plotW, look.words (11.5f), juce::Colour (0xffd6e4f8));

        if (m == 0)
            for (int i = 6; i > 0; --i) line (g, path (centreAt (phase - 0.018f * (float) i)), juce::Colour (0xff78aaeb).withAlpha (0.20f * (1.0f - (float) i / 7.0f)), 1.2f);
        const auto now = path (centreAt (phase));
        fillUnder (g, now, s.getBottom(), s.getY(), juce::Colour (0x4d82b4f5), juce::Colour (0x0882b4f5));
        glow (g, now, juce::Colour (0xffdcebff), 1.7f);
    }

private:
    float toY (float db) const      { return screens[0].getY() + screens[0].getHeight() * 0.24f - juce::jlimit (-46.0f, 12.0f, db) * screens[0].getHeight() / 56.0f; }
    float plotX = 0, plotW = 1;
    int modesWide = 0, stagesWide = 0;
};

//==============================================================================
/** Flux: un ciclo entero. La altura es la puerta; la línea, el corte del filtro. */
class FluxFace final  : public PanelFace
{
    enum { cycle, cutoff, sweep, gate, mix };
public:
    FluxFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Candara", "Regular", "Bold", 15.5f, juce::Colour (0xff1f2620), juce::Colour (0xffd8ee9a), juce::Colour (0xff121713),
                             juce::Colour (0x331f2620), juce::Colour (0xff1f2620), juce::Colour (0xfff4f1ea), 46.0f },
                     { 142.0f, 154.0f, 140.0f, 192.0f, -20.0f, 1.14f, 0.36f, 620.0f, 3.0f, 3.5f, 0.92f },
                     BinaryData::mando_mate_png, BinaryData::mando_mate_pngSize, { 640, 500 },
                     txt ("Arrastra: a los lados, el Corte; arriba y abajo, el Barrido"))
    {
        knob (cycle, "Ciclo").words = [] (float x)
        {
            const auto n = juce::String (x, std::abs (x - std::round (x)) < 0.005f ? 0 : 2).replaceCharacter ('.', ',');
            return n + (std::abs (x - 1.0f) < 0.005f ? " pulso" : " pulsos");
        };
        knob (cutoff, "Corte"); knob (sweep, "Barrido"); knob (gate, "Puerta"); knob (mix, "Mezcla");
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { cutoff, 1.0f / 300.0f, 5.0f }, DragArea::Axis { sweep, 1.0f / 120.0f } }; };
    }

    void arrange() override     { PanelFace::row (screenOverRow(), { dials[0], dials[1], dials[2], dials[3], dials[4] }); }

    void still (juce::Graphics& g) override
    {
        const auto s = screens[0];
        for (int i = 0; i <= 8; ++i)
        {
            g.setColour (juce::Colour (0xffdcebd7).withAlpha (i % 2 == 0 ? 0.13f : 0.05f));
            g.fillRect (plot().getX() + plot().getWidth() * (float) i / 8.0f, s.getY() + 8.0f, 0.8f, s.getHeight() - 16.0f);
        }
    }

    void live (juce::Graphics& g) override
    {
        const auto r = plot();
        const auto& d = effect.displayState();
        const bool on = sounding();
        const float at = on ? d.motion.load() : 1.0f, middle = r.getCentreY(), half = r.getHeight() * 0.5f - 6.0f, closed = v (gate) / 100.0f, wet = v (mix) / 100.0f;
        const auto lfo = [] (float t) { return 0.5f - 0.5f * std::cos (t * twoPi); };
        float peak = 0.05f;
        if (on) for (auto& x : d.oscTrace[0]) peak = juce::jmax (peak, x.load());
        const int bars = juce::jmin (256, (int) (r.getWidth() / 2.5f));

        for (int i = 0; i < bars; ++i)
        {
            const float t = (float) i / (float) bars, x = r.getX() + t * r.getWidth();
            float in, out;
            if (on)
            {
                const auto bin = (size_t) (t * 256.0f);
                in = d.oscTrace[0][bin].load() / peak;
                out = d.oscTrace[1][bin].load() / peak;
            }
            else
            {
                // Quieto: un ejemplo, con la puerta de verdad
                const float b = t * 4.0f - std::floor (t * 4.0f), q = t * 8.0f + 0.5f - std::floor (t * 8.0f + 0.5f);
                in = juce::jmin (1.0f, 0.9f * std::exp (-b * 2.2f) * (0.6f + 0.4f * std::abs (px::noise (t * 130.0f, 2.0f) * 2.0f - 1.0f)) + 0.25f * std::exp (-q * 3.0f));
                out = in * (1.0f - wet * closed * (1.0f - lfo (t)));
            }
            g.setColour (juce::Colour (0x26cddcc8));
            g.fillRect (x, middle - in * half, 1.5f, juce::jmax (0.8f, in * half * 2.0f));
            g.setColour (juce::Colour (0xffb9cf86).withAlpha (! on ? 0.62f : t <= at ? 1.0f : 0.40f));
            g.fillRect (x, middle - juce::jmin (1.1f, out) * half, 1.5f, juce::jmax (0.8f, juce::jmin (1.1f, out) * half * 2.0f));
        }

        const float reach = half * v (sweep) / 100.0f;
        const auto toY = [&] (float t) { return middle + reach - lfo (t) * reach * 2.0f; };
        glow (g, curve (160, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), toY (t)); }), juce::Colour (0xfff2ffcf), 1.9f, 6.0f);
        const auto font = look.words (12.5f);
        const float low = v (cutoff), high = juce::jmin (20000.0f, low * std::exp2 (v (sweep) * 0.05f));
        write (g, hzText (high), { r.getRight() + 9.0f, middle - juce::jmax (8.0f, reach) + 4.0f }, font, juce::Colour (0xfff2ffcf));
        if (reach > 3.0f) write (g, hzText (low), { r.getRight() + 9.0f, middle + juce::jmax (8.0f, reach) + 4.0f }, font, juce::Colour (0xfff2ffcf));
        if (! on) return;
        const float x = r.getX() + at * r.getWidth();
        g.setColour (juce::Colour (0xfff6f9ee));
        g.fillRect (x - 0.6f, r.getY(), 1.2f, r.getHeight());
        dot (g, { x, toY (at) }, 4.2f, juce::Colour (0xfff6f9ee));
    }

private:
    juce::Rectangle<float> plot() const     { return screens[0].reduced (16.0f, 6.0f).withTrimmedRight (54.0f); }
};

std::unique_ptr<Face> createAutoFilter (AudioEngine& a, fx::Effect& e)  { return std::make_unique<AutoFilterFace> (a, e); }
std::unique_ptr<Face> createAutoPan (AudioEngine& a, fx::Effect& e)     { return std::make_unique<AutoPanFace> (a, e); }
std::unique_ptr<Face> createChorus (AudioEngine& a, fx::Effect& e)      { return std::make_unique<ChorusFace> (a, e); }
std::unique_ptr<Face> createPhaser (AudioEngine& a, fx::Effect& e)      { return std::make_unique<PhaserFace> (a, e); }
std::unique_ptr<Face> createFlux (AudioEngine& a, fx::Effect& e)        { return std::make_unique<FluxFace> (a, e); }
}
