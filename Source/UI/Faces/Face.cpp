#include "Face.h"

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
    audio.beginParameterGesture (*param);
}

void Link::end()
{
    audio.endParameterGesture (*param);

    if (const float now = value(); now != before)
        param->getEdit().getUndoManager().perform (new ValueChange (keep, param, before, now));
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
        m.addItem (1, txt ("Valor por defecto"));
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
void drawKnob (juce::Graphics& g, px::Sprite& sprite, juce::Point<float> c, float size, float value, juce::Colour mark, juce::Colour track, juce::Colour amount)
{
    constexpr float begin = -2.356194f, end = 2.356194f;
    const float angle = begin + (end - begin) * value, radius = size * 0.5f;
    const auto arc = [&] (float to, juce::Colour colour)
    {
        juce::Path p;
        p.addCentredArc (c.x, c.y, radius + 4.5f, radius + 4.5f, 0.0f, begin, to, true);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (1.6f));
    };
    arc (end, track);
    arc (angle, amount);

    const float whole = size / 0.70f;       // la pieza lleva alrededor sitio para su sombra
    sprite.draw (g, juce::Rectangle<float> (whole, whole).withCentre (c));
    const auto top = c.translated (0.0f, -size * 0.03f);
    juce::Path line;
    line.startNewSubPath (top.getPointOnCircumference (radius * 0.48f, angle));
    line.lineTo (top.getPointOnCircumference (radius * 0.80f, angle));
    g.setColour (mark);
    g.strokePath (line, juce::PathStrokeType (juce::jmax (1.6f, size * 0.028f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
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
        if (name == "Topobajo")  return createTopobajo (a, *e);
        if (name == "Saturator") return createSaturator (a, *e);
        if (name == "Horizon")   return createHorizon (a, *e);
    }

    return {};
}
}
