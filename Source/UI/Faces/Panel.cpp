#include "Panel.h"

namespace valley::faces
{
void Matt::paint (juce::Image& image, float scale, juce::Rectangle<float> area) const
{
    px::shade (image, scale, area, [this] (float x, float y, px::Layer& c, int i, int j)
    {
        const float light = top - fall * std::hypot (x - lx, y - ly) / reach;
        float n = (px::hash (i, j) - 0.5f) * grain + relief * (px::noise (x * 1.1f, y * 1.1f) - px::noise (x * 1.1f + 0.5f, y * 1.1f + 0.7f));
        if (brush > 0.0f) n += ((px::noise (x * 0.012f, y * 3.1f) - 0.5f) * 13.0f + (px::noise (x * 0.05f + 7.0f, y * 6.0f) - 0.5f) * 9.0f) * brush;
        const float k = y < (float) Face::headerHeight ? head : 1.0f;
        c.over (juce::jmax (0.0f, (r * light + n) * k), juce::jmax (0.0f, (g * light + n) * k), juce::jmax (0.0f, (b * light + n) * k), 1.0f);
    });

    juce::Graphics gr (image);
    gr.addTransform (juce::AffineTransform::scale (scale));
    gr.setColour (juce::Colours::white.withAlpha (pale() ? 0.42f : 0.06f));
    gr.fillRect (0.0f, 30.2f, area.getWidth(), 0.9f);
    if (! pale()) return;
    gr.setColour (juce::Colours::black.withAlpha (0.14f));
    gr.fillRect (0.0f, 29.4f, area.getWidth(), 0.8f);
}

void sinkScreen (juce::Image& image, float scale, juce::Rectangle<float> r, juce::Colour colour, float corner)
{
    const float R = colour.getFloatRed() * 255.0f, G = colour.getFloatGreen() * 255.0f, B = colour.getFloatBlue() * 255.0f;
    px::shade (image, scale, r.expanded (6.0f), [=] (float x, float y, px::Layer& c, int, int)
    {
        const float d = px::toEdge (x, y, r, corner);
        if (d > 0.0f)
        {
            // El canto: en sombra por arriba, y recoge luz por abajo
            const float t = std::exp (-d / 1.4f), up = px::smooth (r.getBottom(), r.getY(), y), light = (c.r + c.g + c.b) / 765.0f;
            c.dark (0.45f * t * up);
            c.over (255.0f, 255.0f, 252.0f, (0.10f + 0.45f * light) * t * (1.0f - up));
            return;
        }
        const float v = (1.0f - 0.35f * (y - r.getY()) / r.getHeight()) * (1.0f - 0.5f * std::exp (d / 6.0f) * px::smooth (r.getY() + 60.0f, r.getY(), y));
        c.over (R * v, G * v, B * v, px::clamp (-d * 1.6f));
    });
}

void sheen (juce::Graphics& g, juce::Rectangle<float> r, float corner, float strength)
{
    juce::Graphics::ScopedSaveState state (g);
    juce::Path shape;
    shape.addRoundedRectangle (r, corner);
    g.reduceClipRegion (shape);
    juce::ColourGradient light (juce::Colours::white.withAlpha (strength), r.getTopLeft(), juce::Colours::transparentWhite, { r.getX() + r.getWidth() * 0.4f, r.getBottom() }, false);
    light.addColour (0.6, juce::Colours::white.withAlpha (strength * 0.3f));
    light.addColour (0.603, juce::Colours::transparentWhite);
    g.setGradientFill (light);
    g.fillRect (r);
}

void line (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
{
    g.setColour (c);
    g.strokePath (p, juce::PathStrokeType (width, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void dashed (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width)
{
    const float dash[] = { 3.0f, 3.0f };
    juce::Path d;
    juce::PathStrokeType (width).createDashedStroke (d, p, dash, 2);
    g.setColour (c);
    g.fillPath (d);
}

void glow (juce::Graphics& g, const juce::Path& p, juce::Colour c, float width, float spread)
{
    line (g, p, c.withMultipliedAlpha (0.07f), width + spread * 1.6f);
    line (g, p, c.withMultipliedAlpha (0.13f), width + spread * 0.8f);
    line (g, p, c, width);
}

void fillUnder (juce::Graphics& g, juce::Path p, float floorY, float topY, juce::Colour top, juce::Colour bottom)
{
    if (p.isEmpty()) return;
    const auto b = p.getBounds();
    p.lineTo (b.getRight(), floorY);
    p.lineTo (b.getX(), floorY);
    p.closeSubPath();
    g.setGradientFill (juce::ColourGradient (top, 0.0f, topY, bottom, 0.0f, floorY, false));
    g.fillPath (p);
}

void dot (juce::Graphics& g, juce::Point<float> at, float radius, juce::Colour fill, juce::Colour edge, float edgeWidth)
{
    const auto r = juce::Rectangle<float> (radius * 2.0f, radius * 2.0f).withCentre (at);
    g.setColour (fill);
    g.fillEllipse (r);
    if (edge.isTransparent()) return;
    g.setColour (edge);
    g.drawEllipse (r, edgeWidth);
}

juce::String hzText (float hz)
{
    const auto s = hz >= 1000.0f ? juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz" : juce::String (juce::roundToInt (hz)) + " Hz";
    return s.replaceCharacter ('.', ',');
}

float lfoShape (int shape, float p)
{
    p -= std::floor (p);
    switch (shape)
    {
        case 0:  return std::sin (juce::MathConstants<float>::twoPi * p);
        case 1:  return p < 0.5f ? 4.0f * p - 1.0f : 3.0f - 4.0f * p;
        case 2:  return 2.0f * p - 1.0f;
        case 3:  return p < 0.5f ? 1.0f : -1.0f;
        default: { constexpr float steps[] = { 0.7f, -0.4f, 0.2f, -0.9f }; return steps[juce::jlimit (0, 3, (int) (p * 4.0f))]; }
    }
}

//==============================================================================
int writeOptions (Picker& p, const Look& look, juce::StringArray names, float size, float gap)
{
    const auto font = look.words (size, true);
    std::vector<juce::Rectangle<float>> cells;
    float x = 2.0f;
    for (auto& n : names)
    {
        const float w = juce::GlyphArrangement::getStringWidth (font, n);
        cells.push_back ({ x - gap * 0.5f, 0.0f, w + gap, 24.0f });
        x += w + gap;
    }
    p.cell = [cells] (int i) { return cells[(size_t) i]; };
    p.draw = [names, font, gap, ink = look.ink, dim = look.dim(), accent = look.accent] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
    {
        const auto text = r.reduced (gap * 0.5f, 0.0f);
        write (g, names[i], { text.getX(), 15.0f }, font, chosen || over ? ink : dim);
        if (! chosen) return;
        g.setColour (accent);
        g.fillRect (text.getX(), 19.0f, text.getWidth(), 1.6f);
    };
    return juce::roundToInt (x - gap * 0.5f) + 2;
}

void lampSwitch (Picker& p, const Look& look, const juce::String& name, juce::Colour bright, juce::Colour deep, float size)
{
    p.cell = [&p] (int) { return p.getLocalBounds().toFloat(); };
    p.draw = [&p, name, bright, deep, font = look.words (size), ink = look.ink, dim = look.dim()] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool, bool over)
    {
        if (i == 0) return;     // un interruptor se dibuja una vez
        const bool on = p.link.choice() == 1;
        drawLamp (g, { 9.0f, r.getCentreY() }, 4.6f, on, bright, deep);
        write (g, name, { 20.0f, r.getCentreY() + 4.6f }, font, on || over ? ink : dim);
    };
}

void shapeIcons (Picker& p, const Look& look, float spacing, float width)
{
    p.cell = [&p, spacing] (int i) { return juce::Rectangle<float> (spacing * (float) i, 0.0f, spacing, (float) p.getHeight()); };
    p.draw = [spacing, width, accent = look.accent, dim = look.dim()] (juce::Graphics& g, int i, juce::Rectangle<float> r, bool chosen, bool over)
    {
        const float x = r.getX() + (spacing - width) * 0.5f, y = r.getCentreY();
        line (g, curve (48, [&] (float t) { return juce::Point<float> (x + t * width, y - 6.0f * lfoShape (i, i == 1 ? t + 0.25f : juce::jmin (t, 0.999f))); }),
              chosen ? accent : over ? dim.brighter (0.4f) : dim, chosen ? 2.0f : 1.5f);
    };
}

//==============================================================================
bool Wave::read (const fx::Effect& e, int count)
{
    const auto* t = e.getTraces();
    in.assign ((size_t) count, 0.0f);
    left = in;
    right = in;
    if (t == nullptr) return false;
    const auto end = t->write.load (std::memory_order_acquire);
    const auto late = (unsigned) e.latencyInSamples();
    constexpr auto mask = fx::Effect::Traces::size - 1;
    for (int i = 0; i < count; ++i)
    {
        const auto at = end - (unsigned) (count - i);
        in[(size_t) i] = t->in[(at - late) & mask].load (std::memory_order_relaxed);
        left[(size_t) i] = t->left[at & mask].load (std::memory_order_relaxed);
        right[(size_t) i] = t->right[at & mask].load (std::memory_order_relaxed);
    }
    return true;
}

int Wave::start() const
{
    // La subida con más pendiente: es la que menos salta entre lecturas
    int best = 0;
    float most = 0.0f;
    for (int i = 9; i < (int) in.size() / 2; ++i)
        if (in[(size_t) i - 1] <= 0.0f && in[(size_t) i] > 0.0f)
            if (const float rise = in[(size_t) i + 8] - in[(size_t) i - 9]; rise > most) { most = rise; best = i; }
    return best;
}

juce::Path trace (const std::vector<float>& s, int first, int count, juce::Rectangle<float> r, float gain)
{
    juce::Path p;
    count = juce::jmin (count, (int) s.size() - first);
    if (count < 2) return p;
    const auto y = [&] (float v) { return r.getCentreY() - juce::jlimit (-1.0f, 1.0f, v * gain) * r.getHeight() * 0.5f; };
    const int columns = (int) r.getWidth();
    if (count <= columns * 2)
        return curve (count - 1, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), y (s[(size_t) (first + juce::roundToInt (t * (float) (count - 1)))])); });

    for (int c = 0; c < columns; ++c)
    {
        const auto a = s.begin() + first + (int) ((juce::int64) c * count / columns), b = s.begin() + first + (int) ((juce::int64) (c + 1) * count / columns);
        auto [low, high] = std::minmax_element (a, b);
        if (high < low) std::swap (low, high);      // en el orden en que pasan
        const float x = r.getX() + (float) c;
        if (c == 0) p.startNewSubPath (x, y (*low)); else p.lineTo (x, y (*low));
        p.lineTo (x + 0.5f, y (*high));
    }
    return p;
}

void Scope::read (const fx::Effect& e, int samples, bool steady)
{
    count = samples;
    wave.read (e, steady ? samples * 2 : samples);
    for (size_t i = 0; i < wave.left.size(); ++i) wave.left[i] = 0.5f * (wave.left[i] + wave.right[i]);
    first = steady ? juce::jmin (samples, wave.start()) : 0;
    const auto fit = [] (const std::vector<float>& s, float gain)
    {
        float peak = 0.0f;
        for (auto x : s) peak = juce::jmax (peak, std::abs (x));
        const float wanted = 0.94f / juce::jmax (0.004f, peak);
        return wanted < gain ? wanted : gain + (wanted - gain) * 0.06f;     // baja en el acto y sube despacio
    };
    inGain = fit (wave.in, inGain);
    outGain = fit (wave.left, outGain);
}

void Spectrum::feed (const float* samples, double sampleRate)
{
    rate = sampleRate;
    std::fill (work.begin(), work.end(), 0.0f);
    for (int i = 0; i < size; ++i)
        work[(size_t) i] = samples[i] * (0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) (size - 1)));
    fft.performFrequencyOnlyForwardTransform (work.data());
    loudest = -120.0f;
    for (size_t i = 0; i < level.size(); ++i)
    {
        const float db = 20.0f * std::log10 (juce::jmax (1.0e-6f, work[i] / (float) size * 4.0f));
        level[i] = juce::jmax (db, level[i] - 2.5f);
        loudest = juce::jmax (loudest, level[i]);
    }
}

void Spectrum::fall (float db)
{
    loudest = -120.0f;
    for (auto& v : level) { v = juce::jmax (-120.0f, v - db); loudest = juce::jmax (loudest, v); }
}

float Spectrum::at (float hz) const
{
    const float bin = juce::jlimit (1.0f, (float) level.size() - 2.0f, hz / (float) rate * (float) size);
    const auto i = (size_t) bin;
    // Arriba, varios por punto: el más fuerte de un sexto de tono; abajo, entre dos
    if (const int reach = (int) (bin * 0.02f); reach > 0)
        return *std::max_element (level.begin() + juce::jmax (1, (int) i - reach), level.begin() + juce::jmin ((int) level.size(), (int) i + reach + 1));
    return px::mix (level[i], level[i + 1], bin - (float) i);
}

//==============================================================================
PanelFace::PanelFace (AudioEngine& a, fx::Effect& e, Look l, Matt m, const char* knobData, int knobSize, Widths w, const juce::String& tip)
    : Face (a, e), look (l), matt (m), piece (knobData, knobSize), widths (w), scene (a, e, "Pantalla", tip)
{
    addAndMakeVisible (scene);
    effect.watch (true);
}

PanelFace::~PanelFace()     { effect.watch (false); }

Face::Header PanelFace::header() const
{
    const auto k = [this] (float v) { return (juce::uint8) juce::jlimit (0.0f, 255.0f, v * (matt.top - 0.15f) * matt.head); };
    return { juce::Colour (k (matt.r), k (matt.g), k (matt.b)), look.ink, look.words (look.title, true) };
}

Dial& PanelFace::knob (int index, const juce::String& name, float from)
{
    return dial (index, name, [this, from] (juce::Graphics& g, Dial& d)
    {
        paintKnob (g, d, { piece, [this] (float size, bool bold) { return look.words (size, bold); }, look.ink, look.mark, look.track, look.amount, look.most, from, tight });
    });
}

void PanelFace::row (juce::Rectangle<int> r, std::initializer_list<juce::Component*> items)
{
    const float w = (float) r.getWidth() / (float) items.size();
    int i = 0;
    for (auto* c : items)
    {
        if (c != nullptr) c->setBounds (juce::Rectangle<float> ((float) r.getX() + w * (float) i, (float) r.getY(), w, (float) r.getHeight()).toNearestInt());
        ++i;
    }
}

juce::Rectangle<int> PanelFace::screenOverRow (float side)
{
    const int high = juce::jlimit (84, 118, juce::roundToInt ((float) getHeight() * 0.36f));
    screens = { { side, 46.0f, (float) getWidth() - side * 2.0f, (float) (getHeight() - 46 - high - 12) } };
    return { (int) side - 8, getHeight() - high - 5, getWidth() - 2 * ((int) side - 8), high };
}

void PanelFace::resized()
{
    arrange();
    if (! screens.empty()) scene.setBounds (sceneArea().toNearestInt());
}

void PanelFace::animate (bool, bool changed)
{
    const bool on = sounding(), moving = listen (on) || on;
    if (changed) repaint();
    else if (moving || wasMoving) for (auto& s : screens) repaint (s.expanded (3.0f).toNearestInt());
    wasMoving = moving;
}

void PanelFace::renderBackground (int width, int height, float s)
{
    scale = s;
    base = px::blank (width, height);
    material (base, s);
    if (sunk) for (auto& r : screens) sinkScreen (base, s, r, look.glass, corner);
    juce::Graphics g (base);
    g.addTransform (juce::AffineTransform::scale (s));
    still (g);
}

void PanelFace::rebuild()
{
    if (! base.isNull()) renderBackground (base.getWidth(), base.getHeight(), scale);
}

void PanelFace::draw (juce::Graphics& g)
{
    g.setOpacity (1.0f);
    g.drawImage (base, getLocalBounds().toFloat());
    {
        juce::Graphics::ScopedSaveState state (g);
        if (clip && ! screens.empty())
        {
            juce::Path shape;
            for (auto& r : screens) shape.addRoundedRectangle (r, corner);
            g.reduceClipRegion (shape);
        }
        live (g);
    }
    if (sunk) for (auto& r : screens) sheen (g, r, corner, shine);
}
}
