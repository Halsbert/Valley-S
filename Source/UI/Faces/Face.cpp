#include "Face.h"
#include "Engine/Granite/Granite.h"

namespace valley::faces
{
juce::Font face (const juce::String& family, const juce::String& style, float size)
{
    // Se mira una vez por letra: preguntar a Windows en cada dibujo sería lento
    static std::map<juce::String, bool> known;
    const auto key = family + "/" + style;
    auto it = known.find (key);

    if (it == known.end())
        it = known.emplace (key, juce::Font::findAllTypefaceNames().contains (family) && juce::Font::findAllTypefaceStyles (family).contains (style)).first;

    if (it->second)
        return juce::Font (juce::FontOptions (family, style, size));

    const bool heavy = style.contains ("Bold") || style.contains ("Black") || style.contains ("Medium");
    return juce::Font (juce::FontOptions (size, heavy ? juce::Font::bold : juce::Font::plain));
}

juce::Font sized (const juce::String& family, const juce::String& style, float points)
{
    return face (family, style, points).withPointHeight (points);
}

void write (juce::Graphics& g, const juce::String& text, juce::Point<float> base, const juce::Font& font, juce::Colour colour, juce::Justification side)
{
    // Desde la línea de base: un signo que no está en la letra (−, ♯) llega de otra, y no debe mover el renglón
    juce::GlyphArrangement line;
    line.addLineOfText (font, text, 0.0f, 0.0f);
    const float width = side.testFlags (juce::Justification::left) ? 0.0f : line.getBoundingBox (0, -1, true).getWidth();
    g.setColour (colour);
    line.draw (g, juce::AffineTransform::translation (base.x - (side.testFlags (juce::Justification::right) ? width : width * 0.5f), base.y));
}

//==============================================================================
namespace
{
    /** Tracktion guarda los valores sin apuntarlos para deshacer: el gesto entero se apunta aquí. */
    struct ValueChange final  : public juce::UndoableAction
    {
        ValueChange (te::Plugin::Ptr p, te::AutomatableParameter::Ptr a, float from, float to)
            : keep (std::move (p)), param (std::move (a)), before (from), after (to) {}

        bool perform() override     { param->setParameter (after, juce::sendNotificationSync); return true; }
        bool undo() override        { param->setParameter (before, juce::sendNotificationSync); return true; }

        te::Plugin::Ptr keep;
        te::AutomatableParameter::Ptr param;
        float before, after;
    };
}

void Link::begin (bool newStep)
{
    if (newStep)
        param->getEdit().getUndoManager().beginNewTransaction (param->getParameterName());

    before = value();
    together = std::make_shared<te::Edit::UndoTransactionInhibitor> (param->getEdit());
    audio.beginParameterGesture (*param);
}

void Link::end()
{
    audio.endParameterGesture (*param);

    if (const float now = value(); now != before)
        param->getEdit().getUndoManager().perform (new ValueChange (keep, param, before, now));
    together.reset();
}

void Link::reset()
{
    if (auto def = param->getDefaultValue())
        set (*def);
}

//==============================================================================
Dial::Dial (AudioEngine& a, fx::Effect& e, int index, const juce::String& name)  : link (a, e, index)
{
    setName (name);
    setTitle (name);
    setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setRange (0.0, 1.0);
    setValue (link.normalised(), juce::dontSendNotification);
    setMouseClickGrabsKeyboardFocus (false);
    setWantsKeyboardFocus (false);
    textFromValueFunction = [this] (double) { return link.text(); };

    if (auto def = link.param->getDefaultValue())
        setDoubleClickReturnValue (true, link.param->valueRange.convertTo0to1 (*def));

    onDragStart = [this] { link.begin(); };
    onDragEnd = [this] { link.end(); };
    onValueChange = [this] { link.moveNormalised ((float) getValue()); repaint(); };
    onRightClick = [this] (const juce::MouseEvent&)
    {
        juce::PopupMenu m;
        m.addItem (1, txt ("Default Value"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this),
                         [safe = juce::Component::SafePointer<Dial> (this)] (int r)
                         {
                             if (r == 1 && safe != nullptr) { safe->link.reset(); safe->sync(); }
                         });
    };
}

bool Dial::sync()
{
    const auto now = (double) link.normalised();
    if (std::abs (now - getValue()) < 1.0e-4 || isMouseButtonDown()) return false;
    setValue (now, juce::dontSendNotification);
    repaint();
    return true;
}

//==============================================================================
Picker::Picker (AudioEngine& a, fx::Effect& e, int index, const juce::String& name)  : link (a, e, index)
{
    setName (name);
    setTitle (name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

int Picker::at (juce::Point<float> p) const
{
    for (int i = 0; i < numChoices(); ++i)
        if (cell && cell (i).contains (p)) return i;
    return -1;
}

void Picker::paint (juce::Graphics& g)
{
    if (draw && cell)
        for (int i = 0; i < numChoices(); ++i)
            draw (g, i, cell (i), i == link.choice(), i == hover);
}

void Picker::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    // Un interruptor cambia se pulse donde se pulse
    const int i = link.spec().unit == fx::Unit::toggle ? 1 - link.choice() : at (e.position);
    if (i >= 0 && i != link.choice()) link.set ((float) i);
    repaint();
}

void Picker::mouseMove (const juce::MouseEvent& e)
{
    const int i = at (e.position);
    if (i != hover) { hover = i; repaint(); }
}

bool Picker::sync()
{
    if (link.choice() == last) return false;
    last = link.choice();
    repaint();
    return true;
}

//==============================================================================
void drawKnob (juce::Graphics& g, px::Sprite& sprite, juce::Point<float> c, float size, float value, juce::Colour mark, juce::Colour track, juce::Colour amount,
               float from, float inner, float outer)
{
    constexpr float begin = -2.356194f, end = 2.356194f;
    const float angle = begin + (end - begin) * value, radius = size * 0.5f;
    const auto arc = [&] (float a, float b, juce::Colour colour)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, radius + 4.5f, radius + 4.5f, 0.0f, juce::jmin (a, b), juce::jmax (a, b), true);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.6f));
    };
    arc (begin, end, track);
    if (std::abs (value - from) > 0.002f) arc (begin + (end - begin) * from, angle, amount);

    const float whole = size / 0.70f;       // la pieza lleva alrededor sitio para su sombra
    sprite.draw (g, juce::Rectangle<float> (whole, whole).withCentre (c));
    const auto top = c.translated (0.0f, -size * 0.03f);
    juce::Path line;
    line.startNewSubPath (top.getPointOnCircumference (radius * inner, angle));
    line.lineTo (top.getPointOnCircumference (radius * outer, angle));
    g.setColour (mark);
    g.strokePath (line, juce::PathStrokeType (juce::jmax (1.6f, size * 0.028f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
}

void paintKnob (juce::Graphics& g, Dial& d, const KnobStyle& s)
{
    auto r = d.getLocalBounds().toFloat();
    const auto name = r.removeFromBottom (s.tight ? 13.5f : 15.0f), amount = r.removeFromBottom (s.tight ? 13.5f : 16.0f);
    const float size = juce::jlimit (20.0f, s.most, juce::jmin (r.getHeight() - (s.tight ? 10.0f : 13.0f), r.getWidth() - 18.0f));
    drawKnob (g, s.piece, { r.getCentreX(), r.getBottom() - (s.tight ? 4.5f : 6.0f) - size * 0.5f }, size, (float) d.getValue(), s.mark, s.track, d.isHot() ? s.amount.brighter (0.35f) : s.amount, s.from, 0.36f, 0.68f);
    g.setColour (s.ink);
    g.setFont (s.words (s.tight ? 12.5f : 13.5f, true));
    g.drawFittedText (d.amount(), amount.toNearestInt(), juce::Justification::centred, 1, 0.75f);
    g.setColour (s.ink.withMultipliedAlpha (0.68f));
    auto font = s.words (s.tight ? 12.0f : 12.75f, false);
    if (const float wide = juce::GlyphArrangement::getStringWidth (font, d.getName()); wide > name.getWidth()) font = font.withHorizontalScale (juce::jmax (0.75f, name.getWidth() / wide));
    // Por la línea de base, para que lo que baja de ella (g, p, j) no se corte
    write (g, d.getName(), { name.getCentreX(), name.getBottom() - 4.4f }, font, s.ink.withMultipliedAlpha (0.68f), juce::Justification::horizontallyCentred);
}

void drawLamp (juce::Graphics& g, juce::Point<float> c, float radius, bool on, juce::Colour bright, juce::Colour deep)
{
    const auto disc = [&] (float r) { return juce::Rectangle<float> (r * 2.0f, r * 2.0f).withCentre (c); };
    if (on)
    {
        g.setGradientFill (juce::ColourGradient (deep.withAlpha (0.5f), c, deep.withAlpha (0.0f), c.translated (radius * 2.4f, 0.0f), true));
        g.fillEllipse (disc (radius * 2.4f));
    }
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillEllipse (disc (radius * 1.25f));
    g.setGradientFill (juce::ColourGradient (on ? bright : juce::Colour (0xff918e87), c.translated (-radius * 0.35f, -radius * 0.42f),
                                             on ? deep : juce::Colour (0xff45443f), c.translated (radius * 0.4f, radius * 0.9f), true));
    g.fillEllipse (disc (radius));
}

//==============================================================================
DragArea::DragArea (AudioEngine& a, fx::Effect& e, const juce::String& name, const juce::String& tip)  : audio (a), effect (e)
{
    setTitle (name);
    setTooltip (tip);
    setMouseCursor (juce::MouseCursor::DraggingHandCursor);
}

void DragArea::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isLeftButtonDown() || ! axes) return;
    const auto [x, y] = axes (e.position);
    bool first = true;
    const auto hold = [&] (Held& h, Axis a)
    {
        h.link.reset();
        if (a.index < 0) return;
        h.link = std::make_unique<Link> (audio, effect, a.index);
        h.link->begin (std::exchange (first, false));
        h.perPoint = a.perPoint;
        h.octaves = a.octaves;
        h.start = h.link->normalised();
    };
    hold (across, x);
    hold (upward, y);
}

void DragArea::mouseDrag (const juce::MouseEvent& e)
{
    const float fine = e.mods.isShiftDown() ? 0.16f : 1.0f;
    const auto move = [fine] (Held& h, int distance)
    {
        if (h.link == nullptr) return;
        const float way = (float) distance * h.perPoint * fine;
        const auto& range = h.link->param->valueRange;
        h.link->moveNormalised (h.octaves > 0.0f ? range.convertTo0to1 (juce::jlimit (range.start, range.end, range.convertFrom0to1 (h.start) * std::exp2 (way * h.octaves)))
                                                 : juce::jlimit (0.0f, 1.0f, h.start + way));
    };
    move (across, e.getDistanceFromDragStartX());
    move (upward, -e.getDistanceFromDragStartY());
}

void DragArea::mouseUp (const juce::MouseEvent&)
{
    for (auto* h : { &across, &upward })
        if (h->link != nullptr) { h->link->end(); h->link.reset(); }
}

void DragArea::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! axes) return;
    const auto [x, y] = axes (e.position);
    for (auto a : { x, y }) if (a.index >= 0) Link (audio, effect, a.index).reset();
}

//==============================================================================
bool Signal::read (const fx::Effect& e)
{
    const auto& d = e.displayState();
    const auto stamp = d.frame.load (std::memory_order_acquire);
    const auto now = juce::Time::getMillisecondCounter();
    const bool fresh = stamp != frame && ! e.isSleeping();
    if (stamp != frame) { frame = stamp; last = now; }

    if (fresh)
    {
        cursor = (cursor + 1) % size;
        input[(size_t) cursor] = d.input.load();
        secondary[(size_t) cursor] = d.secondary.load();
    }

    live = frame != 0 && now - last < 240 && ! e.isSleeping();
    return fresh;
}

//==============================================================================
Dial& Face::dial (int index, const juce::String& name, std::function<void (juce::Graphics&, Dial&)> draw)
{
    auto* d = dials.add (new Dial (audio, effect, index, name));
    d->draw = std::move (draw);
    shown.insert (index);
    addAndMakeVisible (d);
    return *d;
}

Picker& Face::picker (int index, const juce::String& name)
{
    auto* p = pickers.add (new Picker (audio, effect, index, name));
    shown.insert (index);
    addAndMakeVisible (p);
    return *p;
}

void Face::paint (juce::Graphics& g)
{
    const float scale = juce::jmax (0.5f, g.getInternalContext().getPhysicalPixelScaleFactor());

    if (rendered != getLocalBounds() || renderedScale != scale)
    {
        // La primera vez, ya; al arrastrar el borde se estira lo que hay y se rehace al soltar (en tick)
        if (rendered.isEmpty())
        {
            rendered = getLocalBounds();
            renderedScale = scale;
            renderBackground (juce::roundToInt ((float) getWidth() * scale), juce::roundToInt ((float) getHeight() * scale), scale);
        }

        wantedScale = scale;
    }

    juce::Path shape;
    shape.addRoundedRectangle (getLocalBounds().toFloat(), 4.0f);
    g.reduceClipRegion (shape);
    draw (g);
}

void Face::tick (bool moving)
{
    bool changed = animated != moving;

    if (! rendered.isEmpty() && (rendered != getLocalBounds() || renderedScale != wantedScale))
    {
        if (wanted == getLocalBounds())     // lleva una lectura quieto
        {
            rendered = wanted;
            renderedScale = wantedScale;
            renderBackground (juce::roundToInt ((float) getWidth() * renderedScale), juce::roundToInt ((float) getHeight() * renderedScale), renderedScale);
            changed = true;
            repaint();
        }

        wanted = getLocalBounds();
    }

    animated = moving;
    previous.resize ((size_t) effect.getNumParams(), -1.0f);

    for (int i = 0; i < effect.getNumParams(); ++i)
        if (const auto now = n (i); now != previous[(size_t) i])
        {
            previous[(size_t) i] = now;
            changed = true;
        }

    for (auto* d : dials) d->sync();
    for (auto* p : pickers) p->sync();

    const float alpha = effect.isEnabled() ? 1.0f : 0.45f;
    if (getAlpha() != alpha) setAlpha (alpha);

    const bool wasLive = signal.live;
    const bool fresh = signal.read (effect);
    changed = changed || wasLive != signal.live;
    animate (fresh && moving, changed);
}

std::unique_ptr<Face> create (AudioEngine& a, te::Plugin& p)
{
    if (auto* e = dynamic_cast<fx::Effect*> (&p))
    {
        const auto name = p.getName();
        if (dynamic_cast<granite::Granite*> (e) != nullptr) return createGranite (a, *e);
        if (name == "Topobajo")  return createTopobajo (a, *e);
        if (name == "Saturator") return createSaturator (a, *e);
        if (name == "Horizon")   return createHorizon (a, *e);
        if (name == "Compressor") return createCompressor (a, *e);
        if (name == "Glue Compressor") return createGlue (a, *e);
        if (name == "Gate")      return createGate (a, *e);
        if (name == "Limiter")   return createLimiter (a, *e);
        if (name == "Transient") return createTransient (a, *e);
        if (name == "Auto Filter") return createAutoFilter (a, *e);
        if (name == "Auto Pan")  return createAutoPan (a, *e);
        if (name == "Chorus-Ensemble") return createChorus (a, *e);
        if (name == "Phaser-Flanger") return createPhaser (a, *e);
        if (name == "Flux")      return createFlux (a, *e);
        if (name == "Overdrive") return createOverdrive (a, *e);
        if (name == "Redux")     return createRedux (a, *e);
        if (name == "Mutation")  return createMutation (a, *e);
        if (name == "Strata")    return createStrata (a, *e);
        if (name == "Delay")     return createDelay (a, *e);
        if (name == "Rift")      return createRift (a, *e);
        if (name == "Abyss")     return createAbyss (a, *e);
        if (name == "Vortex")    return createVortex (a, *e);
        if (name == "Spectra")   return createSpectra (a, *e);
        if (name == "Morph")     return createMorph (a, *e);
        if (name == "EQ Eight")  return createEq (a, *e);
        if (name == "Tuner")     return createTuner (a, *e);
        if (name == "Utility")   return createUtility (a, *e);
    }

    return {};
}
}
