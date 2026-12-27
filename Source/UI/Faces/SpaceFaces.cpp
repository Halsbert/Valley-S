// Las caras de tiempo, espacio y espectro: Delay, Rift, Abyss, Vortex, Spectra y Morph.
#include "Panel.h"
#include "BinaryData.h"

namespace valley::faces
{
namespace
{
    constexpr float twoPi = juce::MathConstants<float>::twoPi;
    juce::String whole (float x)    { return juce::String (juce::roundToInt (x)).replaceCharacter ('-', (juce::juce_wchar) 0x2212); }
    juce::String signedWhole (float x)  { return (x >= 0.5f ? "+" : "") + whole (x); }
    juce::String beatsText (float x)
    {
        const auto n = juce::String (x, std::abs (x - std::round (x)) < 0.005f ? 0 : 2).replaceCharacter ('.', ',');
        return n + (std::abs (x - 1.0f) < 0.005f ? " pulso" : " pulsos");
    }
    /** Un nivel, de −60 a 0 dB, de 0 a 1. */
    float level01 (float amplitude)     { return juce::jlimit (0.0f, 1.0f, 1.0f + std::log10 (juce::jmax (1.0e-4f, amplitude)) / 3.0f); }
    constexpr double divisions[] = { 0.125, 1.0 / 6.0, 0.25, 1.0 / 3.0, 0.5, 2.0 / 3.0, 1.0, 2.0, 4.0, 8.0, 16.0 };
}

//==============================================================================
/** Delay: las repeticiones en el tiempo. La izquierda hacia arriba, la derecha hacia abajo. */
class DelayFace final  : public PanelFace
{
    enum { sync, divL, divR, msL, msR, feedback, pingpong, filter, freq, width, mod, mix };
    const juce::Colour left { 0xffffb648 }, right { 0xff6fc0d8 };
public:
    DelayFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Tahoma", "Regular", "Bold", 14.0f, juce::Colour (0xffe9edf0), juce::Colour (0xffffb648), juce::Colour (0xff131619),
                             juce::Colour (0x800c1014), juce::Colour (0xffffb648), juce::Colour (0xfff4f1ea), 48.0f },
                     { 70.0f, 82.0f, 92.0f, 300.0f, -20.0f, 1.22f, 0.52f },
                     BinaryData::mando_grafito_png, BinaryData::mando_grafito_pngSize, { 820, 640 },
                     txt ("Arrastra: a los lados, la Frecuencia del filtro; arriba y abajo, la Realimentación"))
    {
        shine = 0.04f;
        for (auto [i, name, c] : { std::tuple { divL, "Izquierda", left }, { divR, "Derecha", right }, { msL, "Izquierda", left }, { msR, "Derecha", right } })
            dial (i, name, [this, name = juce::String (name), c = c] (juce::Graphics& g, Dial& d)
            {
                const auto r = d.getLocalBounds().toFloat();
                write (g, name, { r.getX() + 10.0f, r.getCentreY() + 4.5f }, look.words (12.5f), d.isHot() ? look.ink : look.dim());
                write (g, d.amount(), { r.getRight() - 10.0f, r.getCentreY() + 5.0f }, look.words (14.0f, true), c, juce::Justification::right);
            });
        knob (feedback, "Realim."); knob (freq, "Frecuencia"); knob (width, "Anchura").words = [] (float x) { return juce::String (x, 1).replaceCharacter ('.', ',') + " oct"; };
        knob (mod, txt ("Modulación")); knob (mix, "Mezcla");
        for (auto [i, name] : { std::pair { sync, "Sincro" }, { pingpong, "Ping-pong" }, { filter, "Filtro" } })
            lampSwitch (picker (i, name), look, name, juce::Colour (0xfffff0d2), juce::Colour (0xffe08a1e));
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { freq, 1.0f / 400.0f, std::log2 (360.0f) }, DragArea::Axis { feedback, 1.0f / 150.0f } }; };
    }

    void arrange() override
    {
        const auto r = screenOverRow();
        const int side = 266, box = 126, y = r.getY() + juce::jmax (0, (r.getHeight() - 90) / 2);
        int x = 20;
        for (auto [i, w] : { std::pair { 0, 78 }, { 1, 98 }, { 2, 70 } }) { pickers[i]->setBounds (x, y, w, 24); x += w + 4; }
        for (int i = 0; i < 4; ++i) dials[i]->setBounds (20 + (i % 2) * (box + 8), y + 36, box, 40);
        row (r.withLeft (20 + side), { dials[4], dials[5], dials[6], dials[7], dials[8] });
    }

    void material (juce::Image& image, float s) override
    {
        PanelFace::material (image, s);
        for (int i = 0; i < 2; ++i)
        {
            const auto b = dials[i]->getBounds().toFloat().reduced (1.0f);
            px::shade (image, s, b.expanded (4.0f), [&] (float x, float y, px::Layer& c, int, int)
            {
                const float d = px::toEdge (x, y, b, 5.0f), e = px::clamp (0.5f - d * 1.6f);
                if (e > 0.0f) c.over (24.0f, 28.0f, 31.0f, e * (0.72f + 0.25f * px::smooth (b.getY() + 16.0f, b.getY(), y)));
                else c.over (255.0f, 0.16f * std::exp (-d / 1.2f) * px::smooth (b.getY(), b.getBottom(), y));
            });
        }
    }

    void still (juce::Graphics& g) override
    {
        const auto r = plot();
        g.setColour (juce::Colour (0x38dee8f0));
        g.fillRect (r.getX(), r.getCentreY() - 0.4f, r.getWidth(), 0.8f);
        write (g, "I", { screens[0].getX() + 16.0f, r.getCentreY() - 0.4f * r.getHeight() * 0.5f + 2.0f }, look.words (13.0f), look.ink.withAlpha (0.6f), juce::Justification::horizontallyCentred);
        write (g, "D", { screens[0].getX() + 16.0f, r.getCentreY() + 0.4f * r.getHeight() * 0.5f + 8.0f }, look.words (13.0f), look.ink.withAlpha (0.6f), juce::Justification::horizontallyCentred);
    }

    bool listen (bool on) override
    {
        const bool synced = v (sync) >= 0.5f;
        for (int i = 0; i < 4; ++i) dials[i]->setVisible ((i < 2) == synced);
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (on)
        {
            // Los golpes que entran, para que un cursor los siga
            wave.read (effect, 2048);
            for (int b = 0; b < 4; ++b)
            {
                float peak = 0.0f;
                for (int i = 0; i < 512; ++i) peak = juce::jmax (peak, std::abs (wave.in[(size_t) (b * 512 + i)]));
                if (peak > 0.05f && peak > slow * 1.7f && (hits.empty() || now - hits.back() > 110.0)) hits.push_back (now - (4.0 - b) * 10.7);
                slow = juce::jmax (peak, slow * 0.90f);
            }
        }
        while (! hits.empty() && (now - hits.front() > window() * 1000.0 || hits.size() > 6)) hits.erase (hits.begin());
        return ! hits.empty();
    }

    void live (juce::Graphics& g) override
    {
        const auto r = plot();
        const float middle = r.getCentreY(), half = r.getHeight() * 0.5f, span = (float) window(), wet = v (mix) / 100.0f, fb = v (feedback) / 100.0f * 0.98f;
        const int beats = beatsShown();
        for (int i = 0; i <= 16; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / 16.0f;
            g.setColour (juce::Colour (0xffdee8f0).withAlpha (i % 4 == 0 ? 0.15f : 0.05f));
            g.fillRect (x, r.getY(), 0.8f, r.getHeight());
            if (i % 4 == 0 && i < 16) write (g, juce::String (1 + i * beats / 16), { x + 5.0f, screens[0].getBottom() - 8.0f }, look.words (11.5f), look.ink.withAlpha (0.5f));
        }

        const float loudest = juce::jmax (wet, 1.0f - wet), dryLevel = (1.0f - wet) / loudest, wetLevel = wet / loudest;
        const auto now = juce::Time::getMillisecondCounterHiRes();
        const auto hit = [&] (float seconds, float level, float side, juce::Colour c)
        {
            const float x = r.getX() + seconds / span * r.getWidth(), high = half * 0.94f * level;
            if (x > r.getRight() || high < 0.6f) return;
            float lit = 0.0f;       // se enciende al pasar un cursor
            for (auto t : hits) if (const float since = (float) (now - t) * 0.001f - seconds; since >= -0.02f) lit = juce::jmax (lit, std::exp (-juce::jmax (0.0f, since) * 9.0f));
            const float strength = hits.empty() ? 0.75f : 0.42f + 0.58f * lit;
            auto shape = curve (30, [&] (float t) { return juce::Point<float> (x + t * 34.0f, middle - side * high * std::exp (-t * 3.4f)); });
            shape.lineTo (x + 34.0f, middle);
            shape.lineTo (x, middle);
            shape.closeSubPath();
            g.setColour (c.withAlpha (0.62f * strength));
            g.fillPath (shape);
            g.setColour (c.withAlpha (juce::jmin (1.0f, 1.2f * strength)));
            g.fillRect (x, side > 0.0f ? middle - high : middle, 1.6f, high);
        };

        const juce::Colour dry (0xffeef3f6);
        const float tl = seconds (0), tr = seconds (1);
        for (int k = 60; k >= 1; --k)
        {
            if (v (pingpong) >= 0.5f)
            {
                hit (tl + (float) (k - 1) * (tl + tr), wetLevel * std::pow (fb, 2.0f * (float) (k - 1)), 1.0f, left);
                hit ((float) k * (tl + tr), wetLevel * std::pow (fb, 2.0f * (float) k - 1.0f), -1.0f, right);
            }
            else
            {
                hit ((float) k * tl, wetLevel * std::pow (fb, (float) (k - 1)), 1.0f, left);
                hit ((float) k * tr, wetLevel * std::pow (fb, (float) (k - 1)), -1.0f, right);
            }
        }
        hit (0.0f, dryLevel, 1.0f, dry);
        hit (0.0f, dryLevel, -1.0f, dry);
        write (g, "Seco", { r.getX() + 8.0f, screens[0].getY() + 17.0f }, look.words (11.5f), dry.withAlpha (0.8f));
        for (auto t : hits)
        {
            const float x = r.getX() + (float) (now - t) * 0.001f / span * r.getWidth();
            g.setColour (juce::Colours::white.withAlpha (0.30f));
            if (x < r.getRight()) g.fillRect (x, r.getY(), 1.0f, r.getHeight());
        }
    }

private:
    float beatSeconds() const       { return 60.0f / (float) juce::jmax (20.0, audio.getBpm()); }
    float seconds (int side) const  { return v (sync) >= 0.5f ? (float) divisions[juce::jlimit (0, 10, juce::roundToInt (v (divL + side)))] * beatSeconds() : v (msL + side) * 0.001f; }
    int beatsShown() const          { const float most = 2.2f * juce::jmax (seconds (0), seconds (1)) / beatSeconds(); return most <= 4.0f ? 4 : most <= 8.0f ? 8 : most <= 16.0f ? 16 : 32; }
    double window() const           { return (double) beatsShown() * beatSeconds(); }
    juce::Rectangle<float> plot() const     { return screens[0].withTrimmedLeft (34.0f).withTrimmedRight (18.0f).withTrimmedTop (6.0f).withTrimmedBottom (20.0f); }
    Wave wave;
    std::vector<double> hits;
    float slow = 0.0f;
};

//==============================================================================
/** Rift: el ciclo, cortado en pasos sobre acero oscuro. */
class RiftFace final  : public PanelFace
{
    enum { cycle, steps, gate, reverse, mix };
public:
    RiftFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Bahnschrift", "SemiCondensed", "SemiBold SemiCondensed", 16.0f, juce::Colour (0xffe8e8e6), juce::Colour (0xffff6a3d), juce::Colour (0xff131314),
                             juce::Colour (0x80080808), juce::Colour (0xffff6a3d), juce::Colour (0xff17181a), 48.0f },
                     { 58.0f, 59.0f, 61.0f, 260.0f, -20.0f, 1.3f, 0.66f, 620.0f, 3.0f, 1.0f, 0.82f, 0.8f },
                     BinaryData::mando_acero_png, BinaryData::mando_acero_pngSize, { 660, 520 },
                     txt ("Arrastra: a los lados, la Reversa; arriba y abajo, la Puerta"))
    {
        corner = 3.0f;
        shine = 0.03f;
        knob (cycle, "Ciclo").words = beatsText;
        knob (steps, "Pasos").words = [] (float x) { return whole (x); };
        knob (gate, "Puerta"); knob (reverse, "Reversa"); knob (mix, "Mezcla");
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { reverse, 1.0f / 300.0f }, DragArea::Axis { gate, 1.0f / 120.0f } }; };
    }

    void arrange() override
    {
        row (screenOverRow(), { dials[0], dials[1], dials[2], dials[3], dials[4] });
        whole_ = screens[0];
        cut();
    }
    juce::Rectangle<float> sceneArea() const override   { return whole_; }

    bool listen (bool) override
    {
        // Al cambiar los pasos, los huecos del panel son otros
        if (count() != (int) screens.size()) { cut(); rebuild(); repaint(); }
        return false;
    }

    void live (juce::Graphics& g) override
    {
        const auto& d = effect.displayState();
        const bool on = sounding();
        const int n = (int) screens.size();
        const float b = juce::jmax (1.0f, v (steps)), at = on ? d.motion.load() : -1.0f, closed = v (gate) / 100.0f, wet = v (mix) / 100.0f;
        float peak = 0.05f;
        if (on) for (auto& x : d.oscTrace[0]) peak = juce::jmax (peak, x.load());
        const auto example = [] (float t)
        {
            const float q = t * 2.0f - std::floor (t * 2.0f), w = t * 8.0f - std::floor (t * 8.0f);
            return juce::jmin (1.0f, (0.95f * std::exp (-q * 4.5f) + 0.42f * std::exp (-w * 5.0f) * (t - 0.5f * std::floor (t * 2.0f) > 0.2f ? 1.0f : 0.5f)) * (0.72f + 0.34f * std::abs (px::noise (t * 420.0f, 4.0f) * 2.0f - 1.0f)));
        };

        for (int k = 0; k < n; ++k)
        {
            const auto s = screens[(size_t) k];
            const bool back = backwards (k), here = on && at * b >= (float) k && at * b < (float) (k + 1);
            const float along = at * b - (float) k, inner = s.getWidth() - 14.0f, middle = s.getCentreY() - 5.0f, half = s.getHeight() * 0.5f - 20.0f;
            if (here) { g.setColour (look.accent.withAlpha (0.10f)); g.fillRect (s); }
            const int bars = juce::jmax (3, (int) (inner / 2.2f));
            for (int i = 0; i < bars; ++i)
            {
                const float u = (float) i / (float) bars, t = juce::jmin (0.9999f, ((float) k + u) / b);
                float in, out;
                if (on)
                {
                    in = d.oscTrace[0][(size_t) (t * 256.0f)].load() / peak;
                    out = d.oscTrace[1][(size_t) (t * 256.0f)].load() / peak;
                }
                else
                {
                    in = example (t);
                    out = in + (example ((back ? 1.0f - u : u) / b) * (1.0f - closed * u) - in) * wet;
                }
                const float x = s.getX() + 7.0f + (float) i * 2.2f;
                const auto bar = [&] (float a, juce::Colour c) { a = juce::jlimit (0.02f, 1.0f, a) * half; g.setColour (c); g.fillRect (x, middle - a, 1.3f, a * 2.0f); };
                bar (in, juce::Colour (0x21e8e8e4));
                bar (out, here ? juce::Colour (0xffff8a62).withAlpha (u <= along ? 1.0f : 0.45f) : back ? juce::Colour (0xffd9b878) : juce::Colour (0xffcfd2d2).withAlpha (on ? 1.0f : 0.72f));
            }
            g.setColour (look.accent.withAlpha (0.75f));
            g.drawLine (s.getX() + 7.0f, s.getY() + 10.0f, s.getRight() - 7.0f, s.getY() + 10.0f + closed * half * 0.5f, 1.2f);
            write (g, juce::String (k + 1), { s.getX() + 8.0f, s.getBottom() - 8.0f }, look.words (12.5f), here ? juce::Colour (0xffff9d7a) : look.ink.withAlpha (0.5f));
            if (back)
            {
                // Flecha hacia atrás: este paso suena al revés
                const float x = s.getRight() - 7.0f, y = s.getBottom() - 12.0f, w = juce::jmin (12.0f, inner - 12.0f);
                juce::Path p;
                p.startNewSubPath (x, y);
                p.lineTo (x - w, y);
                p.startNewSubPath (x - w + 4.0f, y - 3.6f);
                p.lineTo (x - w, y);
                p.lineTo (x - w + 4.0f, y + 3.6f);
                line (g, p, juce::Colour (0xffd9b878), 1.4f);
            }
            if (here)
            {
                g.setColour (juce::Colours::white);
                g.fillRect (s.getX() + 7.0f + inner * along, s.getY() + 6.0f, 1.2f, s.getHeight() - 24.0f);
            }
        }
    }

private:
    int count() const       { return juce::jlimit (2, 16, (int) std::ceil (v (steps) - 0.001f)); }
    /** La misma cuenta que el motor (Atelier.inc). */
    bool backwards (int k) const
    {
        const float d = v (reverse) * 0.01f;
        return std::floor ((float) (k + 1) * d + 1.0e-4f) > std::floor ((float) k * d + 1.0e-4f);
    }
    void cut()
    {
        const int n = count();
        const float gap = n > 10 ? 3.0f : 5.0f, w = (whole_.getWidth() - gap * (float) (n - 1)) / (float) n;
        screens.clear();
        for (int i = 0; i < n; ++i) screens.push_back ({ whole_.getX() + (float) i * (w + gap), whole_.getY(), w, whole_.getHeight() });
    }
    juce::Rectangle<float> whole_;
};

//==============================================================================
/** Abyss: el golpe subgrave, tal como suena, y el nivel que lo dispara. */
class AbyssFace final  : public PanelFace
{
    enum { tone, fall, threshold, attack, mix };
    static constexpr float meter = 92.0f;
public:
    AbyssFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Corbel", "Regular", "Bold", 16.0f, juce::Colour (0xffeceae6), juce::Colour (0xff8fa9ff), juce::Colour (0xff0b0c0f),
                             juce::Colour (0x1fffffff), juce::Colour (0xff8fa9ff), juce::Colour (0xfff4f1ea), 46.0f },
                     { 27.0f, 28.0f, 31.0f, 300.0f, -20.0f, 1.15f, 0.60f, 560.0f, 1.8f, 0.0f, 0.72f },
                     BinaryData::mando_mate_png, BinaryData::mando_mate_pngSize, { 660, 520 },
                     txt ("Arrastra: a los lados, la Caída; arriba y abajo, el Tono. En el medidor de la izquierda, el Umbral"))
    {
        shine = 0.045f;
        knob (tone, "Tono"); knob (fall, txt ("Caída")); knob (threshold, "Umbral").words = [] (float x) { return juce::String (x, x < 9.95f ? 1 : 0).replaceCharacter ('.', ','); };
        knob (attack, "Ataque"); knob (mix, "Mezcla");
        scene.axes = [] (juce::Point<float> at)
        {
            if (at.x < meter - 10.0f) return std::pair { DragArea::Axis {}, DragArea::Axis { threshold, 1.0f / 110.0f } };
            return std::pair { DragArea::Axis { fall, 1.0f / 300.0f }, DragArea::Axis { tone, 1.0f / 200.0f } };
        };
    }

    void arrange() override     { row (screenOverRow(), { dials[0], dials[1], dials[2], dials[3], dials[4] }); }

    void material (juce::Image& image, float s) override
    {
        // Laca negra, con un reflejo largo en diagonal
        px::shade (image, s, getLocalBounds().toFloat(), [this] (float x, float y, px::Layer& c, int i, int j)
        {
            const float light = matt.top - matt.fall * std::hypot (x - matt.lx, y - matt.ly) / matt.reach, q = x - y * 1.1f - 330.0f,
                        shineHere = 16.0f * std::exp (-q * q / 14000.0f), n = (px::hash (i, j) - 0.5f) * matt.grain, k = y < 30.0f ? matt.head : 1.0f;
            c.over (juce::jmax (0.0f, (matt.r * light + shineHere + n) * k), juce::jmax (0.0f, (matt.g * light + shineHere + n) * k), juce::jmax (0.0f, (matt.b * light + shineHere * 1.06f + n) * k), 1.0f);
        });
        juce::Graphics g (image);
        g.addTransform (juce::AffineTransform::scale (s));
        g.setColour (juce::Colours::white.withAlpha (0.08f));
        g.fillRect (0.0f, 30.2f, (float) getWidth(), 0.9f);
    }

    bool listen (bool on) override
    {
        const auto& d = effect.displayState();
        level = on ? juce::jmax (d.secondary.load(), level * 0.8f) : level * 0.7f;
        decay = on ? d.motion.load() : 0.0f;
        return level > 0.001f;
    }

    void live (juce::Graphics& g) override
    {
        const auto s = screens[0];
        const juce::Rectangle<float> r (s.getX() + meter, s.getY() + 8.0f, s.getWidth() - meter - 16.0f, s.getHeight() - 32.0f);
        const float length = v (fall), ms = length < 200.0f ? 300.0f : length < 520.0f ? 600.0f : length < 1050.0f ? 1200.0f : 2400.0f, begin = ms * 0.05f;
        const float middle = r.getCentreY(), half = r.getHeight() * 0.5f - 3.0f;
        const auto toX = [&] (float t) { return r.getX() + t / ms * r.getWidth(); };
        for (int i = 0; i <= 6; ++i)
        {
            const float x = r.getX() + r.getWidth() * (float) i / 6.0f;
            g.setColour (juce::Colour (0x14e2e6f0));
            g.fillRect (x, r.getY(), 0.8f, r.getHeight() + 4.0f);
            if (i == 5 && r.getWidth() < 440.0f) continue;      // no caben los dos últimos
            write (g, whole (ms * (float) i / 6.0f) + (i == 6 ? " ms" : ""), { x + (i == 6 ? 0.0f : 4.0f), s.getBottom() - 8.0f }, look.words (12.0f), juce::Colour (0x80e2e6f0), i == 6 ? juce::Justification::right : juce::Justification::left);
        }

        // La misma cuenta que el motor, a menos muestras por segundo
        constexpr double rate = 6000.0;
        const int count = (int) (rate * ms / 1000.0);
        juce::Path wave, above, below;
        double phase = 0.0;
        float d = 0.0f;
        for (int i = 0; i < count; ++i)
        {
            const float t = (float) (i * 1000.0 / rate);
            if (i == (int) (rate * begin / 1000.0)) { d = 1.0f; phase = 0.0; }
            phase += v (tone) * (1.0 + d * d * v (attack) * 0.023) / rate;
            d *= (float) std::exp (-4600.0 / (rate * length));
            const float x = toX (t), y = middle - d * (float) std::sin (juce::MathConstants<double>::twoPi * phase) * half;
            if (i == 0) wave.startNewSubPath (x, y); else wave.lineTo (x, y);
            if (d <= 0.0f || i % 8 != 0) continue;
            if (above.isEmpty()) { above.startNewSubPath (x, middle - d * half); below.startNewSubPath (x, middle + d * half); }
            else { above.lineTo (x, middle - d * half); below.lineTo (x, middle + d * half); }
        }
        const float lit = decay > 0.02f ? 1.0f : 0.72f;
        auto fill = wave;
        fill.lineTo (r.getRight(), middle);
        fill.lineTo (r.getX(), middle);
        juce::ColourGradient deep (look.accent.withAlpha (0.42f * lit), 0.0f, middle - half, look.accent.withAlpha (0.42f * lit), 0.0f, middle + half, false);
        deep.addColour (0.5, look.accent.withAlpha (0.10f));
        g.setGradientFill (deep);
        g.fillPath (fill);
        dashed (g, above, juce::Colour (0x57e2e6f0), 1.0f);
        dashed (g, below, juce::Colour (0x57e2e6f0), 1.0f);
        glow (g, wave, juce::Colour (0xffd6e0ff).withAlpha (lit), 1.7f, 5.0f);
        if (decay > 0.02f)
        {
            const float x = toX (begin - std::log (decay) * length / 4.6f);
            g.setColour (juce::Colours::white.withAlpha (0.85f));
            if (x < r.getRight()) g.fillRect (x - 0.6f, r.getY(), 1.2f, r.getHeight());
        }

        // El medidor, en la misma escala que su umbral
        const auto place = [] (float x) { return std::sqrt (juce::jlimit (0.0f, 1.0f, x / 0.6f)); };
        const juce::Rectangle<float> m (s.getX() + 18.0f, s.getY() + 12.0f, 13.0f, s.getHeight() - 28.0f);
        const float now = place (level);
        for (int i = 0; i < 24; ++i)
        {
            g.setColour ((float) i < now * 24.0f - 0.2f ? juce::Colour (0xffc9d5ff) : juce::Colour (0x1ae2e6f0));
            g.fillRect (m.getX(), m.getBottom() - (float) (i + 1) * m.getHeight() / 24.0f + 0.8f, m.getWidth(), m.getHeight() / 24.0f - 1.6f);
        }
        const float y = m.getBottom() - place (v (threshold) * 0.01f) * m.getHeight();
        const juce::Colour amber (0xffffcf7a);
        g.setColour (amber);
        g.fillRect (m.getX() - 3.0f, y - 0.8f, 19.0f, 1.6f);
        juce::Path arrow;
        arrow.addTriangle (m.getX() + 17.0f, y, m.getX() + 23.0f, y - 4.0f, m.getX() + 23.0f, y + 4.0f);
        g.fillPath (arrow);
        write (g, "Umbral", { m.getX() + 26.0f, juce::jlimit (s.getY() + 14.0f, s.getBottom() - 8.0f, y + 4.0f) }, look.words (12.0f), amber);
    }

private:
    float level = 0.0f, decay = 0.0f;
};

//==============================================================================
/** Vortex: los picos del resonador, a cada lado, separados por la desafinación. */
class VortexFace final  : public PanelFace
{
    enum { tone, back, absorb, cents, mix };
    static constexpr float low = 40.0f, high = 5000.0f;
    const juce::Colour left { 0xffffd08a }, right { 0xff9fe0d0 };
public:
    VortexFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Gadugi", "Regular", "Bold", 14.5f, juce::Colour (0xffeef0f7), juce::Colour (0xffc9cff2), juce::Colour (0xff101118),
                             juce::Colour (0x800a0b16), juce::Colour (0xffc9cff2), juce::Colour (0xff26283a), 46.0f },
                     { 72.0f, 76.0f, 108.0f, 198.0f, -20.0f, 1.22f, 0.58f, 620.0f, 3.0f, 1.5f, 0.82f, 0.5f },
                     BinaryData::mando_blanco_png, BinaryData::mando_blanco_pngSize, { 660, 520 },
                     txt ("Arrastra: a los lados, el Tono; arriba y abajo, el Retorno"))
    {
        shine = 0.045f;
        knob (tone, "Tono"); knob (back, "Retorno").words = whole; knob (absorb, txt ("Absorción")); knob (cents, "Cents").words = whole; knob (mix, "Mezcla");
        scene.axes = [this] (juce::Point<float>) { return std::pair { DragArea::Axis { tone, 1.0f / plot().getWidth(), std::log2 (high / low) }, DragArea::Axis { back, 1.0f / 150.0f } }; };
    }

    void arrange() override     { row (screenOverRow(), { dials[0], dials[1], dials[2], dials[3], dials[4] }); }

    void still (juce::Graphics& g) override
    {
        const auto r = plot();
        for (int hz : { 50, 100, 200, 500, 1000, 2000, 4000 })
        {
            const float x = hzToX ((float) hz, r.getX(), r.getWidth(), low, high);
            g.setColour (juce::Colour (0x14e2e6f6));
            g.fillRect (x, r.getY(), 0.8f, r.getHeight());
            write (g, hz < 1000 ? juce::String (hz) : juce::String (hz / 1000) + " k", { x, screens[0].getBottom() - 8.0f }, look.words (11.5f), juce::Colour (0x80e2e6f6), juce::Justification::horizontallyCentred);
        }
    }

    bool listen (bool on) override
    {
        const auto& d = effect.displayState();
        bool moving = false;
        for (auto [now, shown] : { std::pair { on ? d.left.load() : 0.0f, &levels[0] }, { on ? d.right.load() : 0.0f, &levels[1] } })
        {
            *shown = juce::jmax (level01 (now), *shown - 0.05f);
            moving = moving || *shown > 0.0f;
        }
        return moving;
    }

    void live (juce::Graphics& g) override
    {
        const auto r = plot();
        const float rate = juce::jmax (44100.0f, effect.displayState().sampleRate.load()), keep = 0.0096f * v (absorb), q = v (back) * 0.0098f;
        // Lo que hace el motor: retardo, un filtro suave y vuelta
        const auto response = [&] (float hz, float centre)
        {
            const auto z = std::polar (1.0f, -twoPi * hz / rate), damp = (1.0f - keep) / (1.0f - keep * z), turn = std::polar (1.0f, -twoPi * hz / centre) * damp;
            return 20.0f * std::log10 (juce::jmax (1.0e-4f, std::abs (turn / (1.0f - q * turn))));
        };
        for (int s : { 1, 0 })
        {
            const float centre = v (tone) * std::exp2 ((s == 0 ? -1.0f : 1.0f) * v (cents) / 1200.0f);
            const auto c = s == 0 ? left : right;
            const auto path = curve (juce::jmin (1600, (int) r.getWidth() * 2), [&] (float t)
            {
                return juce::Point<float> (r.getX() + t * r.getWidth(), r.getBottom() - juce::jlimit (0.0f, 1.02f, (response (xToHz (t, low, high), centre) + 14.0f) / 42.0f) * r.getHeight());
            });
            fillUnder (g, path, r.getBottom(), r.getY(), c.withAlpha (0.22f + 0.45f * levels[s]), c.withAlpha (0.02f));
            glow (g, path, c, 1.4f, 3.0f + 4.0f * levels[s]);
        }
        write (g, "Izquierda", { screens[0].getX() + 14.0f, screens[0].getY() + 18.0f }, look.words (12.0f), left);
        write (g, "Derecha", { screens[0].getX() + 76.0f, screens[0].getY() + 18.0f }, look.words (12.0f), right);
    }

private:
    juce::Rectangle<float> plot() const     { return screens[0].reduced (14.0f, 0.0f).withTrimmedTop (8.0f).withTrimmedBottom (24.0f); }
    float levels[2] {};
};

//==============================================================================
/** Spectra: veinticuatro bandas que se vuelven a tocar como tonos, y se pueden congelar. */
class SpectraFace final  : public PanelFace
{
    enum { base, smooth, freeze, bright, mix };
    static constexpr int bands = 24;
public:
    SpectraFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Yu Gothic UI", "Regular", "Bold", 15.0f, juce::Colour (0xff1f2a33), juce::Colour (0xff2f7fae), juce::Colour (0xff0e1419),
                             juce::Colour (0x331f2a33), juce::Colour (0xff2f7fae), juce::Colour (0xff1f2a33), 46.0f },
                     { 186.0f, 199.0f, 208.0f, 198.0f, -20.0f, 1.12f, 0.28f, 620.0f, 3.0f, 2.4f, 0.94f },
                     BinaryData::mando_blanco_png, BinaryData::mando_blanco_pngSize, { 660, 540 },
                     txt ("Arrastra: a los lados, la Suavidad; arriba y abajo, el Brillo"))
    {
        knob (base, "Base"); knob (smooth, "Suavidad"); knob (bright, "Brillo", 0.5f); knob (mix, "Mezcla");
        auto& p = picker (freeze, "Congelar");
        p.cell = [&p] (int) { return p.getLocalBounds().toFloat(); };
        p.draw = [this, &p] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool, bool over)
        {
            if (i == 0) return;
            const bool on = p.link.choice() == 1;
            auto& patch = ice[on ? 1 : 0];
            const auto k = r.reduced (8.0f, 7.0f);
            if (patch.image.isNull()) patch = makeIce (k, on);
            patch.draw (g);
            write (g, on ? "Congelado" : "Congelar", { k.getCentreX(), k.getCentreY() + 5.0f }, look.words (15.0f, true), over ? juce::Colours::black : juce::Colour (0xff0f2733), juce::Justification::horizontallyCentred);
        };
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { smooth, 1.0f / 300.0f }, DragArea::Axis { bright, 1.0f / 150.0f } }; };
    }

    void arrange() override
    {
        auto r = screenOverRow();
        const auto button = r.removeFromRight (getWidth() < 600 ? 136 : 158);
        pickers[0]->setBounds (button.getX(), button.getCentreY() - 32, button.getWidth() - 2, 60);
        row (r, { dials[0], dials[1], dials[2], dials[3] });
        ice = {};
        column = {};
    }

    bool listen (bool on) override
    {
        const auto& d = effect.displayState();
        bool moving = false;
        for (size_t j = 0; j < bands; ++j)
        {
            const float now = on ? level01 (d.oscTrace[0][j].load() * (1.0f + v (bright) * 0.009f * ((float) j / 12.0f - 1.0f)) * 1.6f) : 0.0f;
            shown[j] = juce::jmax (now, shown[j] - 0.06f);
            peaks[j] = juce::jmax (shown[j], peaks[j] - 0.012f);
            moving = moving || peaks[j] > 0.0f;
        }
        return moving;
    }

    void live (juce::Graphics& g) override
    {
        const auto s = screens[0];
        const float bottom = s.getBottom() - 24.0f, high = s.getHeight() - 40.0f, bw = (s.getWidth() - 32.0f) / (float) bands, w = std::floor ((bw - 4.0f) * scale) / scale;
        const bool frozen = v (freeze) >= 0.5f;
        if (column.image.isNull())
            column = px::Patch::make ({ 0.0f, bottom - high, w, high }, scale, [&] (float x, float y, px::Layer& c, int, int)
            {
                // Un tubo de vidrio, con la luz a la izquierda
                const float u = x / w * 2.0f - 1.0f, z = std::sqrt (juce::jmax (0.0f, 1.0f - u * u * 0.92f)), t = (bottom - y) / high, k = 0.30f + 0.72f * z + 0.35f * std::exp (-(u + 0.45f) * (u + 0.45f) / 0.03f);
                c.over (juce::jmin (255.0f, (60.0f + 95.0f * t) * k), juce::jmin (255.0f, (128.0f + 70.0f * t) * k), juce::jmin (255.0f, (168.0f + 62.0f * t) * k), 1.0f);
            });

        for (int j = 0; j < bands; ++j)
        {
            const float x = std::round ((s.getX() + 16.0f + (float) j * bw + 2.0f) * scale) / scale, h = shown[(size_t) j] * high;
            g.setColour (juce::Colour (0x0fc8e0ee));
            g.fillRect (x, bottom - high, w, high);
            if (h > 0.5f)
            {
                juce::Graphics::ScopedSaveState state (g);
                g.reduceClipRegion (juce::Rectangle<float> (x, bottom - h, w, h).getSmallestIntegerContainer());
                column.draw (g, { x, 0.0f });
                if (frozen) { g.setColour (juce::Colours::white.withAlpha (0.30f)); g.fillRect (x, bottom - h, w, h); }
            }
            if (peaks[(size_t) j] > 0.01f)
            {
                g.setColour (juce::Colour (0xffe8f6ff));
                g.fillRect (x, bottom - peaks[(size_t) j] * high - 1.0f, w, 1.8f);
            }
            if (j % 3 != 0) continue;
            const float hz = v (base) * std::exp2 ((float) j / 3.0f);
            write (g, hz < 1000.0f ? whole (hz) : juce::String (hz / 1000.0f, 1).replaceCharacter ('.', ',') + " k", { x + w * 0.5f, s.getBottom() - 8.0f }, look.words (11.5f), juce::Colour (0x8cd6e8f4), juce::Justification::horizontallyCentred);
        }
    }

private:
    px::Patch makeIce (juce::Rectangle<float> k, bool down) const
    {
        return px::Patch::make (k.expanded (8.0f, 7.0f), scale, [=] (float x, float y, px::Layer& c, int, int)
        {
            c.dark (0.38f * px::smooth (7.0f, -3.0f, px::toEdge (x - 1.0f, y - (down ? 1.5f : 3.0f), k, 7.0f)));
            const float d = px::toEdge (x, y, k, 7.0f), e = px::clamp (0.5f - d * 1.6f);
            if (e <= 0.0f) return;
            const float t = (y - k.getY()) / k.getHeight(), a = (x - k.getCentreX()) / 52.0f, b = (y - k.getCentreY()) / 16.0f,
                        light = ((1.05f - 0.30f * t) * (d > -2.0f ? (y - k.getY() < 4.0f ? 1.10f : 0.86f) : 1.0f) + (down ? 0.42f : 0.10f) * std::exp (-(a * a + b * b))) * (down ? 1.04f : 0.94f);
            c.over (juce::jmin (255.0f, (down ? 150.0f : 126.0f) * light), juce::jmin (255.0f, (down ? 214.0f : 186.0f) * light), juce::jmin (255.0f, (down ? 240.0f : 214.0f) * light), e);
        });
    }
    std::array<px::Patch, 2> ice;
    px::Patch column;
    std::array<float, bands> shown {}, peaks {};
};

//==============================================================================
/** Morph: esta pista (arriba) le da su forma a la otra (abajo), banda a banda. */
class MorphFace final  : public PanelFace
{
    enum { cross, shift, threshold, source, mix };
    static constexpr int bands = 24;
    const juce::Colour mine { 0xfff3c98b }, other { 0xffb9c4d6 };
public:
    MorphFace (AudioEngine& a, fx::Effect& e)
        : PanelFace (a, e, { "Nirmala UI", "Regular", "Bold", 15.0f, juce::Colour (0xfff3efe9), juce::Colour (0xfff3c98b), juce::Colour (0xff151313),
                             juce::Colour (0x7314100e), juce::Colour (0xfff3c98b), juce::Colour (0xfff4f1ea), 46.0f },
                     { 112.0f, 103.0f, 98.0f, 198.0f, -20.0f, 1.18f, 0.50f, 620.0f, 3.0f, 4.0f },
                     BinaryData::mando_grafito_png, BinaryData::mando_grafito_pngSize, { 660, 520 },
                     txt ("Arrastra: a los lados, las Bandas; arriba y abajo, el Cruce"))
    {
        shine = 0.045f;
        knob (cross, "Cruce"); knob (shift, "Bandas", 0.5f).words = signedWhole; knob (threshold, "Umbral"); knob (source, "Fuente"); knob (mix, "Mezcla");
        scene.axes = [] (juce::Point<float>) { return std::pair { DragArea::Axis { shift, 1.0f / 300.0f }, DragArea::Axis { cross, 1.0f / 150.0f } }; };
        readName();
    }

    void arrange() override     { row (screenOverRow(), { dials[0], dials[1], dials[2], dials[3], dials[4] }); }

    bool listen (bool on) override
    {
        if (++reads % 12 == 0 && readName()) repaint();
        const auto& d = effect.displayState();
        bool moving = false;
        for (size_t j = 0; j < bands; ++j)
        {
            top[j] = juce::jmax (on ? d.oscTrace[0][j].load() : 0.0f, top[j] * 0.80f);
            low[j] = juce::jmax (on ? d.oscTrace[1][j].load() : 0.0f, low[j] * 0.80f);
            moving = moving || top[j] > 1.0e-3f || low[j] > 1.0e-3f;
        }
        idle = ! moving;
        return moving;
    }

    void live (juce::Graphics& g) override
    {
        const auto s = screens[0];
        const float left = s.getX() + 100.0f, bw = (s.getWidth() - 116.0f) / (float) bands, middle = s.getCentreY(), half = s.getHeight() * 0.5f - 20.0f;
        const int by = juce::roundToInt (v (shift));
        const auto up = [&] (int j) { return idle ? 0.30f * std::pow (0.5f * (std::exp (-(float) ((j - 3) * (j - 3)) / 7.0f) + 0.6f * std::exp (-(float) ((j - 11) * (j - 11)) / 9.0f) + 0.3f * std::exp (-(float) ((j - 18) * (j - 18)) / 10.0f)) * 2.0f, 2.0f) + 0.002f : top[(size_t) j]; };
        const auto down = [&] (int j) { return idle ? 0.05f * (1.0f + 0.6f * std::sin ((float) j * 1.1f)) * std::exp (-(float) j * 0.05f) : low[(size_t) j]; };
        const float alpha = idle ? 0.70f : 1.0f;
        for (int j = 0; j < bands; ++j)
        {
            const float x = left + (float) j * bw + 2.0f, w = bw - 4.0f;
            const int target = juce::jlimit (0, bands - 1, j + by);
            // La cuenta del motor: cuánto se sube esta banda para parecerse a la otra
            const float amount = juce::jmin (6.0f, up (target) / (down (j) + 0.0001f + v (threshold) * 0.0001f)), out = down (j) * (1.0f + v (cross) * 0.01f * (amount - 1.0f)) + up (j) * v (source) * 0.01f;
            const float a = level01 (up (j) * 2.0f) * half, b = level01 (down (j) * 2.0f) * half, c = level01 (out * 2.0f) * half;
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xffffe3b8).withAlpha (alpha), 0.0f, middle - 10.0f - half, juce::Colour (0xffb98544).withAlpha (alpha), 0.0f, middle - 10.0f, false));
            g.fillRect (x, middle - 10.0f - a, w, a);
            g.setColour (other.withAlpha (0.20f));
            g.fillRect (x, middle + 10.0f, w, b);
            g.setGradientFill (juce::ColourGradient (juce::Colour (0xff6f7c92).withAlpha (alpha), 0.0f, middle + 10.0f, juce::Colour (0xffdbe4f2).withAlpha (alpha), 0.0f, middle + 10.0f + half, false));
            g.fillRect (x, middle + 10.0f, w, c);
            if (j + by != target) continue;
            g.setColour (look.ink.withAlpha (0.40f));
            g.drawLine (left + ((float) target + 0.5f) * bw, middle - 9.0f, x + w * 0.5f, middle + 9.0f, 1.0f);
        }
        const auto font = look.words (12.5f);
        write (g, "Esta pista", { s.getX() + 14.0f, middle - half * 0.5f }, font, mine);
        g.setFont (font);
        g.setColour (other);
        g.drawFittedText (name, juce::Rectangle<float> (s.getX() + 14.0f, middle + half * 0.5f - 10.0f, 80.0f, 34.0f).toNearestInt(), juce::Justification::centredLeft, 2, 0.8f);
    }

private:
    /** La pista del sidechain; sin ninguna, el efecto cruza un lado con el otro. */
    bool readName()
    {
        juce::String now = "El otro lado";
        const auto id = effect.getSidechainSourceID();
        if (id.isValid()) for (auto* t : audio.getTracks()) if (t->itemID == id) now = t->getName();
        return std::exchange (name, now) != now;
    }
    std::array<float, bands> top {}, low {};
    juce::String name;
    int reads = 0;
    bool idle = true;
};

std::unique_ptr<Face> createDelay (AudioEngine& a, fx::Effect& e)       { return std::make_unique<DelayFace> (a, e); }
std::unique_ptr<Face> createRift (AudioEngine& a, fx::Effect& e)        { return std::make_unique<RiftFace> (a, e); }
std::unique_ptr<Face> createAbyss (AudioEngine& a, fx::Effect& e)       { return std::make_unique<AbyssFace> (a, e); }
std::unique_ptr<Face> createVortex (AudioEngine& a, fx::Effect& e)      { return std::make_unique<VortexFace> (a, e); }
std::unique_ptr<Face> createSpectra (AudioEngine& a, fx::Effect& e)     { return std::make_unique<SpectraFace> (a, e); }
std::unique_ptr<Face> createMorph (AudioEngine& a, fx::Effect& e)       { return std::make_unique<MorphFace> (a, e); }
}
