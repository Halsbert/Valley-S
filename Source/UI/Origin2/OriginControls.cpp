#include "OriginControls.h"
#include "Engine/ParameterCatalogue.h"

namespace valley::origin2::ui
{
//==============================================================================
bool Shared::refresh()
{
    bool changed = false;
    for (int r = 0; r < numRoutes; ++r)
    {
        const Wire w { choice (route (r, routeSource)), choice (route (r, routeDest)), value (route (r, routeAmount)) * 0.01f, value (route (r, routeOn)) > 0.5f, value (route (r, routeCurve)) * 0.01f, choice (route (r, routeVia)) };
        if (! (w == wires[(size_t) r])) { wires[(size_t) r] = w; changed = true; }
    }
    if (changed) ++version;

    const auto& view = synth.getView();
    sounding = view.voices.load (std::memory_order_relaxed) > 0;
    for (size_t d = 0; d < offset.size(); ++d) offset[d] = sounding || isFxDest ((int) d) ? view.offset[d].load (std::memory_order_relaxed) : 0.0f;      // los efectos siguen con su cola
    return changed;
}

std::vector<int> Shared::routesTo (int dest) const
{
    std::vector<int> list;
    for (int r = 0; r < numRoutes; ++r) if (dest != noDest && wires[(size_t) r].dest == dest && wires[(size_t) r].source != noSource) list.push_back (r);
    return list;
}

std::vector<int> Shared::routesFrom (int from) const
{
    std::vector<int> list;
    for (int r = 0; r < numRoutes; ++r) if (from != noSource && wires[(size_t) r].source == from && wires[(size_t) r].dest != noDest) list.push_back (r);
    return list;
}

bool Shared::swings (int s) const
{
    if (s >= fromLfo && s < fromEnv) return value (lfo (s - fromLfo, lfoPolarity)) < 0.5f;
    return goesBothWays (s);
}

int Shared::targetOf (int insert, const te::AutomatableParameter& p) const
{
    if (const int d = synth.destFor (insert, p, false); d != noDest) return d;
    const auto* plugin = synth.getInsert (insert);
    const int index = plugin != nullptr ? plugin->getAutomatableParameters().indexOf (const_cast<te::AutomatableParameter*> (&p)) : -1;
    return index >= 0 ? numDests + insert * 65536 + index : (int) noDest;
}

juce::String Shared::nameOf (int target) const
{
    if (target < numDests) return synth.getDestName (target);
    const int insert = (target - numDests) / 65536;
    if (auto* plugin = synth.getInsert (insert)) if (auto p = plugin->getAutomatableParameters()[(target - numDests) % 65536]) return plugin->getName() + " " + p->getParameterName();
    return {};
}

int Shared::destOf (int target)
{
    if (target < numDests) return target;
    const int insert = (target - numDests) / 65536;
    auto* plugin = synth.getInsert (insert);
    auto p = plugin != nullptr ? plugin->getAutomatableParameters()[(target - numDests) % 65536] : nullptr;
    return p != nullptr ? synth.destFor (insert, *p, true) : (int) noDest;
}

int Shared::connect (int from, int target, float amount)
{
    for (int r : routesTo (target)) if (wires[(size_t) r].source == from) return r;
    const auto name = "Modulate " + nameOf (target);
    for (int r = 0; r < numRoutes; ++r)
        if (! wires[(size_t) r].used())
        {
            const bool outside = target >= numDests;
            if (outside) synth.getUndoManager()->beginNewTransaction (name);
            const int dest = destOf (target);
            if (dest == noDest)
            {
                say (juce::String (numGuestKnobs) + " controls of added effects are modulated already. Remove one first.");
                return -1;
            }
            synth.setMany ({ { route (r, routeOn), 1.0f }, { route (r, routeSource), (float) from }, { route (r, routeDest), (float) dest }, { route (r, routeAmount), amount * 100.0f } }, name, ! outside);
            refresh();
            choose (from);
            return r;
        }
    say (juce::String (numRoutes) + " modulation slots are in use. Remove one in Mod Matrix first.");
    return -1;
}

void Shared::disconnect (int r)
{
    synth.setMany ({ { route (r, routeSource), 0.0f }, { route (r, routeDest), 0.0f }, { route (r, routeAmount), 0.0f }, { route (r, routeOn), 1.0f } }, "Remove Modulation");
    refresh();
}

void Shared::choose (int s)
{
    if (s == source) return;
    source = s;
    ++version;
}

//==============================================================================
namespace
{
    struct TypeField final  : public juce::TextEditor
    {
        TypeField (std::function<void (const juce::String&)> f)  : done (std::move (f))
        {
            setFont (font (13.0f));
            setJustification (juce::Justification::centred);
            setColour (backgroundColourId, tone::groove);
            setColour (textColourId, tone::amber);
            setColour (outlineColourId, tone::amber);
            setColour (focusedOutlineColourId, tone::amber);
            setColour (highlightColourId, tone::amber.withAlpha (0.35f));
            setColour (highlightedTextColourId, tone::light);
            setColour (juce::CaretComponent::caretColourId, tone::amber);
            setIndents (2, 0);
            onReturnKey = [this] { close (true); };
            onEscapeKey = [this] { close (false); };
            onFocusLost = [this] { close (true); };
        }

        void close (bool keep)
        {
            if (std::exchange (closed, true)) return;
            const auto text = getText();
            const auto after = done;
            auto* parent = getParentComponent();
            // Al terminar, el teclado vuelve a la ventana: se puede seguir tocando
            juce::MessageManager::callAsync ([field = juce::Component::SafePointer<TypeField> (this), parent = juce::Component::SafePointer<juce::Component> (parent)]
            {
                if (field != nullptr) delete field.getComponent();
                if (parent != nullptr && parent->isShowing() && juce::Component::getCurrentlyFocusedComponent() == nullptr) parent->grabKeyboardFocus();
            });
            setVisible (false);
            if (keep && after) after (text);
        }

        std::function<void (const juce::String&)> done;
        bool closed = false;
    };
}

void typeOver (Shared& shared, juce::Component& over, juce::Rectangle<int> area, const juce::String& text, std::function<void (const juce::String&)> done)
{
    if (shared.canvas == nullptr) return;
    auto r = shared.canvas->getLocalArea (&over, area);
    r = r.withSizeKeepingCentre (juce::jmax (r.getWidth(), 78), 22).constrainedWithin (shared.canvas->getLocalBounds());
    auto* field = new TypeField (std::move (done));
    field->setTitle (over.getTitle());
    shared.canvas->addAndMakeVisible (field);
    field->setBounds (r);
    field->setText (text, false);
    field->selectAll();
    field->grabKeyboardFocus();
}

//==============================================================================
Control::Control (Shared& s, int index, const juce::String& name, int d)  : shared (s)
{
    setName (name);
    setTitle (name);
    setWantsKeyboardFocus (true);
    setIndex (index, d);
}

Control::~Control()         { finish(); }

void Control::setIndex (int index, int d)
{
    finish();
    if (link == nullptr || link->index != index) link = std::make_unique<faces::Link> (shared.audio, shared.synth, index);
    dest = d;
    seen = -1;
    repaint();
}

void Control::sync()
{
    const float now = link->normalised(), moving = dest != noDest ? shared.offset[(size_t) dest] : 0.0f;
    if (now == seen && shared.version == seenVersion && std::abs (moving - seenOffset) < 0.002f) return;
    const bool changed = now != seen;
    seen = now;
    seenOffset = moving;
    seenVersion = shared.version;
    repaint();
    if (changed && onChange) onChange();
}

juce::String Control::label() const
{
    if (held == nullptr || heldRoute < 0) return text();
    return held->text();
}

void Control::typeValue()
{
    if (! isEnabled()) return;
    typeOver (shared, *this, valueArea(), text(), [safe = juce::Component::SafePointer<Control> (this)] (const juce::String& typed)
    {
        if (safe == nullptr) return;
        float value = safe->real();
        safe->setReal (! safe->reads ? fx::Effect::parse (safe->spec(), typed, value) : safe->reads (typed, value) ? value : safe->real());
    });
}

void Control::nudge (float steps, bool fine)
{
    // Un paso: un 1 % del recorrido, o una opción
    const auto& range = link->param->valueRange;
    const float size = range.interval > 0 ? range.interval / (range.end - range.start) : (fine ? 0.001f : 0.01f);
    if (held == nullptr)
    {
        held = std::make_unique<faces::Link> (shared.audio, shared.synth, link->index);
        heldRoute = -1;
        held->begin();
        base = held->normalised();
    }
    base = juce::jlimit (0.0f, 1.0f, base + steps * size);
    held->moveNormalised (base);
    startTimer (450);
    sync();
}

void Control::timerCallback()           { if (! isMouseButtonDown()) finish(); }

void Control::finish()
{
    stopTimer();
    if (held != nullptr) held->end();
    held.reset();
    heldRoute = -1;
    repaint();
}

void Control::mouseDown (const juce::MouseEvent& e)
{
    byKeyboard = false;
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    finish();
    heldRoute = routeAt (e.position);
    held = std::make_unique<faces::Link> (shared.audio, shared.synth, heldRoute >= 0 ? route (heldRoute, routeAmount) : link->index);
    if (heldRoute >= 0) shared.choose (shared.wires[(size_t) heldRoute].source);
    held->begin();
    from = e.position;
    base = held->normalised();
    wasFine = e.mods.isShiftDown();
    moved = false;
    repaint();
}

void Control::mouseDrag (const juce::MouseEvent& e)
{
    if (held == nullptr || e.mods.isPopupMenu()) return;
    // Al pulsar o soltar Shift se sigue desde donde está, sin saltos
    if (e.mods.isShiftDown() != wasFine)
    {
        base = held->normalised();
        from = e.position;
        wasFine = e.mods.isShiftDown();
    }
    const float distance = (e.position.x - from.x) - (e.position.y - from.y);
    if (! moved && std::abs (distance) < 1.0f) return;
    moved = true;
    held->moveNormalised (juce::jlimit (0.0f, 1.0f, base + distance / travel * (wasFine ? 0.1f : 1.0f)));
    shared.refresh();
    sync();
    repaint();
}

void Control::mouseUp (const juce::MouseEvent&)             { finish(); sync(); }

void Control::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    finish();
    if (valueArea().contains (e.getPosition())) typeValue();
    else if (const int r = routeAt (e.position); r >= 0) shared.disconnect (r);
    else { link->reset(); sync(); }
}

void Control::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (isMouseButtonDown() || w.isInertial) return;
    const float turn = std::abs (w.deltaY) > std::abs (w.deltaX) ? w.deltaY : -w.deltaX;
    if (turn != 0.0f) nudge ((w.isReversed ? -1.0f : 1.0f) * (link->param->valueRange.interval > 0 ? (turn > 0 ? 1.0f : -1.0f) : turn * 8.0f), e.mods.isShiftDown());
}

bool Control::keyPressed (const juce::KeyPress& k)
{
    const bool fine = k.getModifiers().isShiftDown();
    if (k.getModifiers().isCommandDown() || k.getModifiers().isAltDown()) return false;
    byKeyboard = true;
    const int code = k.getKeyCode();
    if (code == juce::KeyPress::upKey || code == juce::KeyPress::rightKey)          { nudge (1.0f, fine); return true; }
    if (code == juce::KeyPress::downKey || code == juce::KeyPress::leftKey)         { nudge (-1.0f, fine); return true; }
    if (code == juce::KeyPress::pageUpKey)                                          { nudge (10.0f, false); return true; }
    if (code == juce::KeyPress::pageDownKey)                                        { nudge (-10.0f, false); return true; }
    if (code == juce::KeyPress::returnKey)                                          { finish(); typeValue(); return true; }
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)  { finish(); link->reset(); sync(); return true; }
    if (code == juce::KeyPress::F10Key && fine)                                     { showMenu(); return true; }
    byKeyboard = false;
    return false;
}

void Control::showMenu()
{
    finish();
    juce::PopupMenu m;
    m.addSectionHeader (getTitle());
    const auto safe = juce::Component::SafePointer<Control> (this);
    if (spec().choices.isEmpty() && spec().unit != fx::Unit::toggle) m.addItem ("Enter Value...", [safe] { if (safe != nullptr) safe->typeValue(); });
    m.addItem ("Default Value", [safe] { if (safe != nullptr) { safe->link->reset(); safe->sync(); } });
    m.addItem ("Show Automation", [safe] { if (safe != nullptr) ParameterCatalogue::gesture (*safe->link->param, ParameterCatalogue::Gesture::show); });

    if (dest != noDest)
    {
        m.addSeparator();
        for (int r : shared.routesTo (dest))
        {
            const auto w = shared.wires[(size_t) r];
            const auto act = [safe, r] (std::function<void (Shared&)> f) { return [safe, r, f] { if (safe != nullptr) { f (safe->shared); safe->shared.refresh(); safe->sync(); } }; };
            juce::PopupMenu one;
            one.addItem ("Set Amount...", [safe, r]
            {
                if (safe == nullptr) return;
                const int index = route (r, routeAmount);
                const auto& s = safe->shared.synth.getSpecs()[(size_t) index];
                typeOver (safe->shared, *safe, safe->valueArea(), fx::Effect::format (s, safe->shared.value (index)), [safe, index] (const juce::String& typed)
                {
                    if (safe == nullptr) return;
                    faces::Link l (safe->shared.audio, safe->shared.synth, index);
                    l.set (fx::Effect::parse (l.spec(), typed, l.value()));
                });
            });
            one.addItem (w.on ? "Mute" : "Unmute", act ([r, w] (Shared& s) { faces::Link (s.audio, s.synth, route (r, routeOn)).set (w.on ? 0.0f : 1.0f); }));
            one.addItem ("Invert", act ([r, w] (Shared& s) { faces::Link (s.audio, s.synth, route (r, routeAmount)).set (w.amount * -100.0f); }));
            one.addItem ("Remove", act ([r] (Shared& s) { s.disconnect (r); }));
            m.addSubMenu (sourceName (shared.synth, w.source) + "   " + fx::Effect::format (shared.synth.getSpecs()[(size_t) route (r, routeAmount)], w.amount * 100.0f) + (w.on ? "" : "  (muted)"), one);
        }
        m.addSubMenu ("Modulate with", sourceMenu (shared, noSource, [safe] (int s) { if (safe != nullptr) { safe->shared.connect (s, safe->dest); safe->sync(); } }));
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this).withDeletionCheck (*this));
}

void Control::paintValue (juce::Graphics& g, juce::Rectangle<float> r, float size, juce::Justification side, bool onScreen)
{
    const auto f = font (g, size);
    const auto words_ = label();
    if (isActive())
    {
        const float w = juce::jmin (r.getWidth(), widthOf (f, words_) + 12.0f);
        auto pill = r.withSizeKeepingCentre (w, juce::jmin (r.getHeight(), size + 5.0f));
        if (side.testFlags (juce::Justification::right)) pill = pill.withRightX (r.getRight() + 4.0f);
        if (! onScreen) { g.setColour (tone::groove); g.fillRoundedRectangle (pill, 3.0f); }
        g.setColour (tone::amber);
    }
    else g.setColour (onScreen ? tone::trace : tone::text);
    g.setFont (f);
    g.drawText (words_, r, side, false);
}

std::unique_ptr<juce::AccessibilityHandler> Control::createAccessibilityHandler()
{
    struct Value final  : public juce::AccessibilityValueInterface
    {
        explicit Value (Control& o) : c (o) {}
        bool isReadOnly() const override                                { return false; }
        double getCurrentValue() const override                         { return c.real(); }
        void setValue (double v) override                               { c.setReal ((float) v); }
        juce::String getCurrentValueAsString() const override           { return c.text(); }
        void setValueAsString (const juce::String& t) override          { c.setReal (fx::Effect::parse (c.spec(), t, c.real())); }
        AccessibleValueRange getRange() const override                  { return { { c.spec().min, c.spec().max }, juce::jmax (0.001, (double) c.link->param->valueRange.interval) }; }
        Control& c;
    };
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::showMenu, [this] { showMenu(); }),
                                                         juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

//==============================================================================
Knob::Knob (Shared& s, int index, const juce::String& name, int d, float size, bool r)  : Control (s, index, name, d), diameter (size), ring (r) {}

juce::Point<float> Knob::centre() const             { return { (float) getWidth() * 0.5f, 15.0f + ((float) getHeight() - 31.0f) * 0.5f }; }
juce::Rectangle<float> Knob::nameArea() const       { return getLocalBounds().toFloat().withHeight (15.0f); }
juce::Rectangle<int> Knob::valueArea() const        { return getLocalBounds().removeFromBottom (16); }

int Knob::routeAt (juce::Point<float> p) const
{
    // El aro de fuera: la ruta del origen elegido o, si no llega aquí, la primera
    const float d = p.getDistanceFrom (centre()), inner = diameter * 0.5f + 4.0f;
    if (dest == noDest || d < inner || d > inner + 13.0f || p.y < 15.0f || p.y > (float) getHeight() - 16.0f) return -1;
    int first = -1;
    for (int r : shared.routesTo (dest))
    {
        if (shared.wires[(size_t) r].source == shared.source) return r;
        if (first < 0) first = r;
    }
    return first;
}

void Knob::mouseMove (const juce::MouseEvent& e)
{
    const bool grab = routeAt (e.position) >= 0;
    setMouseCursor (grab ? juce::MouseCursor::PointingHandCursor : carries != noSource && nameArea().contains (e.position) ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    carrying = false;
    if (carries != noSource && nameArea().contains (e.position) && ! e.mods.isPopupMenu()) { shared.choose (carries); carrying = true; return; }
    Control::mouseDown (e);
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! carrying) { Control::mouseDrag (e); return; }
    if (e.getDistanceFromDragStart() > 5 && shared.onCarry) shared.onCarry (carries, shared.canvas->getLocalPoint (this, e.getPosition()), false);
}

void Knob::mouseUp (const juce::MouseEvent& e)
{
    if (! carrying) { Control::mouseUp (e); return; }
    carrying = false;
    if (shared.carried != noSource && shared.onCarry) shared.onCarry (carries, shared.canvas->getLocalPoint (this, e.getPosition()), true);
}

void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    carrying = false;
    if (onRename && nameArea().contains (e.position))
    {
        typeOver (shared, *this, nameArea().toNearestInt(), title(), [safe = juce::Component::SafePointer<Knob> (this)] (const juce::String& t) { if (safe != nullptr) { safe->onRename (t); safe->repaint(); } });
        return;
    }
    Control::mouseDoubleClick (e);
}

void Knob::paint (juce::Graphics& g)
{
    const auto c = centre();
    const float radius = diameter * 0.5f, v = shown(), outer = radius + (ring ? 9.5f : 8.5f);
    const auto routes = shared.routesTo (dest);
    const bool target = shared.carried != noSource && dest != noDest, over = target && shared.carriedOver == dest;

    if (target)
    {
        // Se está arrastrando un origen: aquí se puede soltar
        g.setColour (tone::amber.withAlpha (over ? 0.60f : 0.26f));
        g.fillEllipse (juce::Rectangle<float> (outer * 2.0f + 5.0f, outer * 2.0f + 5.0f).withCentre (c));
        g.setColour (tone::ember.withAlpha (over ? 1.0f : 0.6f));
        g.drawEllipse (juce::Rectangle<float> (outer * 2.0f + 3.0f, outer * 2.0f + 3.0f).withCentre (c), over ? 2.4f : 1.1f);
    }

    // Las marcas: diez partes del recorrido. Con rutas, su sitio es para el aro
    if (routes.empty())
        for (int i = 0; i <= 10; i += isSmall (g) ? 5 : 1)
        {
            const float a = angleOf ((float) i / 10.0f), near = radius + (ring ? 8.0f : 4.5f), length = i % 5 == 0 ? 4.0f : 2.6f;
            g.setColour (tone::text.withAlpha (i % 5 == 0 ? 0.80f : 0.48f));
            g.drawLine ({ c.getPointOnCircumference (near, a), c.getPointOnCircumference (near + length, a) }, 1.0f);
        }

    if (ring)
    {
        g.setColour (tone::groove);
        g.strokePath (arc (c, radius + 4.0f, 0.0f, 1.0f), juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (tone::amber);
        g.strokePath (arc (c, radius + 4.0f, from, v), juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    for (int pass = 0; pass < 2; ++pass)
        for (int r : routes)
        {
            const auto w = shared.wires[(size_t) r];
            const bool chosen = w.source == shared.source;
            if (chosen != (pass == 1)) continue;
            const float lo = shared.swings (w.source) ? v - w.amount : v, hi = v + w.amount;
            const auto path = arc (c, outer, juce::jlimit (0.0f, 1.0f, lo), juce::jlimit (0.0f, 1.0f, hi));
            g.setColour (tone::groove.withAlpha (w.on ? 1.0f : 0.45f));
            g.strokePath (path, juce::PathStrokeType (chosen ? 5.4f : 3.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            if (w.on)
            {
                g.setColour (chosen ? tone::amber : tone::faint);
                g.strokePath (path, juce::PathStrokeType (chosen ? 3.0f : 1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
            if (chosen || routes.size() == 1)
            {
                // El tirador, en la punta a la que va la cantidad
                const auto tip = c.getPointOnCircumference (outer, angleOf (hi));
                faces::dot (g, tip, 4.2f, w.on ? tone::amber : tone::faint, tone::groove, 1.6f);
            }
        }

    knobBody (g, c, diameter);
    {
        const float a = angleOf (v);
        juce::Path hand;
        hand.startNewSubPath (c.getPointOnCircumference (radius * 0.28f, a));
        hand.lineTo (c.getPointOnCircumference (radius * 0.80f, a));
        g.setColour (juce::Colour (0xff181513));
        g.strokePath (hand, juce::PathStrokeType (juce::jmax (1.8f, diameter * 0.052f), juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Dónde está ahora mismo, con todo lo que lo mueve
    if (shared.sounding && ! routes.empty())
        faces::dot (g, c.getPointOnCircumference (outer, angleOf (v + shared.offset[(size_t) dest])), 2.6f, tone::light, tone::text, 1.2f);

    g.setColour (tone::text);
    g.setFont (font (g, 12.5f));
    g.drawText (title ? title() : getName(), nameArea(), juce::Justification::centred, false);
    paintValue (g, valueArea().toFloat(), 12.0f);
    if (showsFocus()) focusRing (g, getLocalBounds().toFloat());
}

//==============================================================================
Fader::Fader (Shared& s, int index, const juce::String& name, int d)  : Control (s, index, name, d) {}

void Fader::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const bool target = shared.carried != noSource && dest != noDest, over = target && shared.carriedOver == dest;
    if (target)
    {
        g.setColour (tone::amber.withAlpha (over ? 0.55f : 0.22f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (tone::amber);
        g.drawRoundedRectangle (r.reduced (0.6f), 4.0f, over ? 2.0f : 1.0f);
    }
    auto top = r.removeFromTop (17.0f).reduced (3.0f, 0.0f);
    g.setFont (font (g, 12.0f));
    g.setColour (tone::trace);
    g.drawText (getName(), top, juce::Justification::left, false);
    paintValue (g, top, 12.0f, juce::Justification::right, true);

    const float x0 = 7.0f, x1 = (float) getWidth() - 7.0f, y = 17.0f + ((float) getHeight() - 17.0f) * 0.45f, v = shown();
    const auto at = [=] (float t) { return x0 + (x1 - x0) * juce::jlimit (0.0f, 1.0f, t); };
    g.setColour (tone::faint.withAlpha (0.55f));
    g.fillRect (x0, y - 0.7f, x1 - x0, 1.4f);
    const auto routes = shared.routesTo (dest);
    for (int pass = 0; pass < 2; ++pass)
        for (int i : routes)
        {
            const auto w = shared.wires[(size_t) i];
            const bool chosen = w.source == shared.source;
            if (chosen != (pass == 1) || ! w.on) continue;
            const float a = at (shared.swings (w.source) ? v - w.amount : v), b = at (v + w.amount);
            g.setColour (chosen ? tone::amber : tone::faint);
            g.fillRoundedRectangle (juce::jmin (a, b), y - (chosen ? 2.0f : 1.4f), std::abs (b - a), chosen ? 4.0f : 2.8f, 1.4f);
        }
    if (shared.sounding && ! routes.empty()) faces::dot (g, { at (v + shared.offset[(size_t) dest]), y }, 2.6f, tone::amber);
    faces::dot (g, { at (v), y }, 5.0f, isActive() || isHot() ? tone::light : juce::Colour (0xffd9d1ca), tone::groove, 1.4f);
    if (showsFocus()) focusRing (g, getLocalBounds().toFloat());
}

//==============================================================================
Readout::Readout (Shared& s, int index, const juce::String& name, int d)  : Control (s, index, name, d)
{
    if (isSwitch()) setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::Rectangle<int> Readout::valueArea() const
{
    return getLocalBounds().withTrimmedLeft (juce::jmin (getWidth() / 2, juce::roundToInt (widthOf (font (11.5f), getName())) + 5));
}

void Readout::mouseDown (const juce::MouseEvent& e)
{
    if (! isSwitch() || e.mods.isPopupMenu()) { Control::mouseDown (e); return; }
    byKeyboard = false;
    setReal (real() > 0.5f ? 0.0f : 1.0f);
}

void Readout::mouseDoubleClick (const juce::MouseEvent& e)      { if (! isSwitch()) Control::mouseDoubleClick (e); }

void Readout::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const auto f = font (g, 11.5f);
    const bool target = shared.carried != noSource && dest != noDest, over = target && shared.carriedOver == dest;
    if (target)
    {
        g.setColour (tone::amber.withAlpha (over ? 0.55f : 0.22f));
        g.fillRoundedRectangle (r, 3.0f);
        g.setColour (tone::amber);
        g.drawRoundedRectangle (r.reduced (0.6f), 3.0f, over ? 2.0f : 1.0f);
    }
    else if (isHot() || isActive()) { g.setColour (tone::grid); g.fillRoundedRectangle (r, 3.0f); }

    const float x = r.getX() + 3.0f, w = widthOf (f, getName());
    g.setFont (f);
    if (isSwitch())
    {
        const bool on = real() > 0.5f;
        g.setColour (on ? tone::amber : tone::faint);
        const juce::Rectangle<float> led (x, r.getCentreY() - 3.0f, 6.0f, 6.0f);
        if (on) g.fillEllipse (led); else g.drawEllipse (led.reduced (0.5f), 1.0f);
        g.setColour (tone::trace);
        g.drawText (getName(), r.withTrimmedLeft (12.0f), juce::Justification::centredLeft, false);
    }
    else
    {
        g.setColour (tone::faint);
        g.drawText (getName(), r.withX (x), juce::Justification::centredLeft, false);
        g.setColour (isActive() ? tone::amber : tone::trace);
        g.drawText (label(), juce::Rectangle<float> (x + w + 5.0f, r.getY(), juce::jmax (0.0f, r.getRight() - x - w - 5.0f), r.getHeight()), juce::Justification::centredLeft, false);

        if (const auto routes = shared.routesTo (dest); ! routes.empty())
        {
            // Una raya con lo que lo mueven, y un punto por donde va
            const float v = shown(), left = x, width = r.getWidth() - 6.0f, y = r.getBottom() - 1.6f;
            for (int i : routes)
            {
                const auto wire = shared.wires[(size_t) i];
                const float a = juce::jlimit (0.0f, 1.0f, shared.swings (wire.source) ? v - wire.amount : v), b = juce::jlimit (0.0f, 1.0f, v + wire.amount);
                g.setColour (wire.source == shared.source ? tone::amber : tone::faint);
                g.fillRect (left + width * juce::jmin (a, b), y - 1.0f, juce::jmax (2.0f, width * std::abs (b - a)), 1.8f);
            }
            if (shared.sounding) faces::dot (g, { left + width * juce::jlimit (0.0f, 1.0f, v + shared.offset[(size_t) dest]), y }, 2.2f, tone::light);
        }
    }
    if (showsFocus()) focusRing (g, r);
}

//==============================================================================
Box::Box (Shared& s, int index, const juce::String& name, int width, int d)  : Control (s, index, name, d), labelWidth (width) { travel = 220.0f; }

void Box::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const auto routes = shared.routesTo (dest);
    const bool target = shared.carried != noSource && dest != noDest, over = target && shared.carriedOver == dest;
    if (labelWidth > 0)
    {
        g.setColour (tone::text);
        g.setFont (font (g, 12.5f));
        g.drawText (getName(), r.removeFromLeft ((float) labelWidth).withTrimmedRight (6.0f), juce::Justification::left, false);
    }
    well (g, r, isActive(), isHot());
    if (target)
    {
        g.setColour (tone::amber.withAlpha (over ? 0.75f : 0.35f));
        g.fillRoundedRectangle (r.reduced (1.0f), 3.0f);
    }
    if (! routes.empty())
    {
        // Con rutas: una raya con lo que mueven
        const float v = shown(), x = r.getX() + 3.0f, w = r.getWidth() - 6.0f;
        for (int i : routes)
        {
            const auto wire = shared.wires[(size_t) i];
            const float a = juce::jlimit (0.0f, 1.0f, shared.swings (wire.source) ? v - wire.amount : v), b = juce::jlimit (0.0f, 1.0f, v + wire.amount);
            g.setColour (wire.source == shared.source ? tone::ember : tone::soft);
            g.fillRect (x + w * juce::jmin (a, b), r.getBottom() - 3.4f, juce::jmax (2.0f, w * std::abs (b - a)), 2.0f);
        }
    }
    g.setColour (isActive() ? tone::amber : tone::text);
    g.setFont (font (g, 12.5f));
    g.drawText (label(), r.reduced (3.0f, 0.0f), juce::Justification::centred, false);
    if (showsFocus()) focusRing (g, r);
}

//==============================================================================
Choice::Choice (Shared& s, int index, const juce::String& name, bool dark)  : Control (s, index, name), onScreen (dark)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Choice::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const auto f = font (g, textSize);
    if (flat)
    {
        if (isHot()) { g.setColour (juce::Colour (0x26000000)); g.fillRoundedRectangle (r, 3.5f); }
        r.reduce (6.0f, 0.0f);
        g.setColour (tone::text);
        g.setFont (f);
        g.drawText (text(), r, juce::Justification::left, true);
        icon (g, Icon::down, juce::Rectangle<float> (8.0f, 8.0f).withCentre ({ juce::jmin (r.getRight() - 4.0f, r.getX() + widthOf (f, text()) + 11.0f), r.getCentreY() }), tone::text);
        if (showsFocus()) focusRing (g, getLocalBounds().toFloat());
        return;
    }
    if (! onScreen) plate (g, r, false, isHot());
    else if (isHot()) { g.setColour (tone::grid); g.fillRoundedRectangle (r, 3.0f); }
    r.reduce (juce::jmin (8.0f, r.getWidth() * 0.09f), 0.0f);
    icon (g, Icon::down, r.removeFromRight (8.0f).withSizeKeepingCentre (8.0f, 8.0f), onScreen ? tone::trace : tone::text);
    r.removeFromRight (4.0f);
    g.setColour (onScreen ? tone::trace : tone::text);
    g.setFont (f);
    g.drawText (text(), r, onScreen ? juce::Justification::right : juce::Justification::left, true);
    if (showsFocus()) focusRing (g, getLocalBounds().toFloat());
}

void Choice::mouseDown (const juce::MouseEvent& e)
{
    byKeyboard = false;
    if (e.mods.isPopupMenu()) showMenu(); else open();
}

void Choice::pick (int option)
{
    if (onPick) { onPick (option); sync(); } else setReal ((float) option);
}

void Choice::step (int by)
{
    const int n = spec().choices.size(), now = link->choice();
    int at = order.empty() ? now : (int) (std::find (order.begin(), order.end(), now) - order.begin());
    for (at += by; at >= 0 && at < n; at += by)
        if (const int i = order.empty() ? at : order[(size_t) at]; ! allowed || allowed (i)) { pick (i); return; }
}

void Choice::open()
{
    juce::PopupMenu m, inner;
    const auto& names = spec().choices;
    const auto safe = juce::Component::SafePointer<Choice> (this);
    juce::String last;
    bool holds = false;                         // si lo elegido está en el grupo que se está haciendo
    const auto close = [&] { if (brief && inner.getNumItems() > 0) m.addSubMenu (last, inner, true, nullptr, holds); inner = {}; holds = false; };
    for (int n = 0; n < names.size(); ++n)
    {
        const int i = order.empty() ? n : order[(size_t) n];
        if (group)
            if (const auto now = group (i); now != last)
            {
                close();
                if (! brief) m.addSectionHeader (now);
                else if (about) inner.addSectionHeader (about (i));
                last = now;
            }
        const bool chosen = i == link->choice();
        holds = holds || chosen;
        (brief ? inner : m).addItem (brief ? brief (i) : names[i], ! allowed || allowed (i), chosen, [safe, i] { if (safe != nullptr) safe->pick (i); });
    }
    close();
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this).withMinimumWidth (getWidth()).withDeletionCheck (*this));
}

void routeChoice (Shared& s, Choice& c)
{
    c.order = { throughFilter, throughSecond, throughBoth, direct };
    c.words = [] (float v) { static constexpr const char* names[numPaths] = { "Filter 1", "Direct", "Filter 2", "1 + 2" }; return juce::String (names[juce::jlimit (0, numPaths - 1, juce::roundToInt (v))]); };
    c.allowed = [&s] (int i) { return i != throughBoth || s.choice (filterLink) == parallel; };
}

//==============================================================================
Segments::Segments (Shared& s, int index, const juce::String& name, juce::StringArray names, std::vector<Icon> i)
    : Control (s, index, name), labels (std::move (names)), icons (std::move (i))
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Segments::paint (juce::Graphics& g)
{
    const auto n = labels.size();
    const float w = (float) getWidth() / (float) n;
    for (int i = 0; i < n; ++i)
    {
        const juce::Rectangle<float> r (w * (float) i, 0.0f, w, (float) getHeight());
        const bool chosen = i == link->choice();
        plate (g, r.withTrimmedLeft (i > 0 ? -0.5f : 0.0f), chosen, isMouseOver() && r.contains (getMouseXYRelative().toFloat()));
        g.setColour (tone::text);
        if ((size_t) i < icons.size()) icon (g, icons[(size_t) i], r.withSizeKeepingCentre (juce::jmin (18.0f, w - 6.0f), 13.0f), tone::text, 1.5f);
        else { g.setFont (font (g, 12.0f, chosen)); g.drawText (labels[i], r, juce::Justification::centred, false); }
    }
    if (showsFocus()) focusRing (g, getLocalBounds().toFloat());
}

void Segments::mouseDown (const juce::MouseEvent& e)
{
    byKeyboard = false;
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    const int i = juce::jlimit (0, labels.size() - 1, (int) (e.position.x / (float) getWidth() * (float) labels.size()));
    if (i != link->choice()) setReal ((float) i);
}

//==============================================================================
Switch::Switch (Shared& s, int index, const juce::String& name, const juce::String& l)  : Control (s, index, name), label (l)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Switch::paint (juce::Graphics& g)
{
    const bool on = real() > 0.5f;
    auto r = getLocalBounds().toFloat();
    if (label.isNotEmpty())
    {
        plate (g, r, on, isHot());
        g.setColour (tone::text);
        g.setFont (font (g, 12.0f, on));
        g.drawText (label, r, juce::Justification::centred, false);
    }
    else
    {
        // Encendido: el piloto en ámbar sobre un hueco oscuro, para que se vea sobre el marfil
        const auto spot = r.withSizeKeepingCentre (19.0f, 19.0f);
        g.setColour (on ? tone::groove : juce::Colour (isHot() ? 0xffe6ded7 : 0xffc6bdb5));
        g.fillEllipse (spot);
        g.setColour (on ? juce::Colour (0xff161311) : tone::line);
        g.drawEllipse (spot.reduced (0.5f), 1.0f);
        icon (g, Icon::power, spot.reduced (4.4f), on ? tone::amber : tone::soft, 1.7f);
    }
    if (showsFocus()) focusRing (g, r);
}

void Switch::mouseDown (const juce::MouseEvent& e)
{
    byKeyboard = false;
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    setReal (real() > 0.5f ? 0.0f : 1.0f);
}

//==============================================================================
Push::Push (const juce::String& name, const juce::String& tip, std::optional<Icon> i)  : juce::Button (name), icon (i)
{
    setTooltip (tip);
    setTitle (name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Push::paintButton (juce::Graphics& g, bool over, bool down)
{
    const auto r = getLocalBounds().toFloat();
    const bool on = lit || getToggleState();
    if (! flat) plate (g, r, on || down, over);
    else if (over && isEnabled()) { g.setColour (onScreen ? tone::grid : juce::Colour (0x26000000)); g.fillRoundedRectangle (r, 3.5f); }
    const auto colour = (onScreen ? tone::trace : tone::text).withMultipliedAlpha (isEnabled() ? 1.0f : 0.35f);
    if (icon) ui::icon (g, *icon, r.withSizeKeepingCentre (14.0f, 14.0f), colour, 1.6f);
    else
    {
        g.setColour (colour);
        g.setFont (font (g, textSize, on));
        g.drawText (getButtonText(), toLeft ? r.withTrimmedLeft (10.0f) : r, toLeft ? juce::Justification::centredLeft : juce::Justification::centred, false);
    }
    if (hasKeyboardFocus (false)) focusRing (g, r);
}

//==============================================================================
Tab::Tab (Shared& s, int from, const juce::String& l, std::function<void()> pick)  : shared (s), source (from), label (l), onPick (std::move (pick))
{
    setTitle (sourceName (s.synth, from));
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void Tab::sync()
{
    bool now = false;
    for (int r : shared.routesTo (shared.hovered)) now = now || shared.wires[(size_t) r].source == source;
    if (seenVersion == shared.version && now == feeds) return;
    seenVersion = shared.version;
    feeds = now;
    repaint();
}

void Tab::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const bool on = chosen && chosen(), used = ! shared.routesFrom (source).empty();
    if (on || isMouseOver() || feeds) plate (g, r, on, isMouseOver() || feeds);
    if (feeds)
    {
        g.setColour (tone::ember);
        g.drawRoundedRectangle (r.reduced (1.0f), 3.5f, 2.0f);
    }
    auto area = r.reduced (3.0f, 0.0f);
    // El agarre dice que se puede arrastrar
    icon (g, Icon::grip, area.removeFromLeft (10.0f).withSizeKeepingCentre (12.0f, 12.0f), tone::text.withAlpha (on || isMouseOver() ? 0.9f : 0.5f));
    g.setColour (on || isMouseOver() ? tone::text : tone::soft);
    g.setFont (font (g, 12.5f, on));
    g.drawText (label, area, juce::Justification::centred, false);
    if (used)
    {
        // Mueve algo
        g.setColour (on ? tone::text : tone::ember);
        g.fillRoundedRectangle (r.getCentreX() - 7.0f, r.getBottom() - 3.6f, 14.0f, 2.0f, 1.0f);
    }
    if (hasKeyboardFocus (false)) focusRing (g, r);
}

void Tab::mouseDown (const juce::MouseEvent& e)
{
    carrying = false;
    if (e.mods.isPopupMenu()) { showMenu(); return; }
    if (onPick) onPick();
    shared.choose (source);
}

void Tab::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || (! carrying && e.getDistanceFromDragStart() < 6)) return;
    carrying = true;
    if (shared.onCarry) shared.onCarry (source, shared.canvas->getLocalPoint (this, e.getPosition()), false);
}

void Tab::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (carrying, false) && shared.onCarry) shared.onCarry (source, shared.canvas->getLocalPoint (this, e.getPosition()), true);
}

bool Tab::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::returnKey)                                             { if (onPick) onPick(); shared.choose (source); return true; }
    if (k.getKeyCode() == juce::KeyPress::F10Key && k.getModifiers().isShiftDown()) { showMenu(); return true; }
    return false;
}

void Tab::showMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader (getTitle());
    const auto safe = juce::Component::SafePointer<Tab> (this);
    m.addSubMenu ("Assign to", destinationMenu (shared, noDest, [safe] (int d) { if (safe != nullptr) safe->shared.connect (safe->source, d); }));
    if (const auto routes = shared.routesFrom (source); ! routes.empty())
    {
        m.addSeparator();
        for (int r : routes)
            m.addItem ("Remove from " + shared.nameOf (shared.wires[(size_t) r].dest), [safe, r] { if (safe != nullptr) safe->shared.disconnect (r); });
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this).withDeletionCheck (*this));
}

std::unique_ptr<juce::AccessibilityHandler> Tab::createAccessibilityHandler()
{
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::radioButton,
                                                         juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [this] { if (onPick) onPick(); shared.choose (source); })
                                                                                     .addAction (juce::AccessibilityActionType::showMenu, [this] { showMenu(); }));
}

//==============================================================================
juce::String sourceName (const Origin2& synth, int s)
{
    if (s >= fromMacro && s < fromVelocity)
        if (const auto name = synth.getMacroName (s - fromMacro); ! name.startsWith ("Macro ")) return name;
    return juce::String (sourceNames()[(size_t) s]);
}

juce::PopupMenu sourceMenu (const Shared& shared, int ticked, std::function<void (int)> done, bool none)
{
    juce::PopupMenu m, macros, midi, voice;
    const auto add = [&] (juce::PopupMenu& to, int s) { to.addItem (sourceName (shared.synth, s), true, s == ticked, [done, s] { done (s); }); };
    if (none) { m.addItem ("None", true, ticked == noSource, [done] { done (noSource); }); }
    const auto free = [&shared] (int s) { return shared.choice (lfo (s - fromLfo, lfoTrigger)) == freeRunning; };
    const bool song = shared.choice (seqTrigger) == 1;
    m.addSectionHeader ("Per Voice");
    for (int s = fromLfo; s < fromEnv; ++s) if (! free (s)) add (m, s);
    for (int s = fromEnv; s < fromMacro; ++s) add (m, s);
    if (! song) add (m, fromSeq);
    for (int s : { (int) fromVelocity, (int) fromNote, (int) fromRandom }) add (voice, s);
    m.addSubMenu ("Note & Random", voice, true, nullptr, ticked == fromVelocity || ticked == fromNote || ticked == fromRandom);
    m.addSectionHeader ("Global");
    for (int s = fromLfo; s < fromEnv; ++s) if (free (s)) add (m, s);
    if (song) add (m, fromSeq);
    add (m, fromFollower);
    for (int s = fromMacro; s < fromVelocity; ++s) add (macros, s);
    m.addSubMenu ("Macros", macros, true, nullptr, ticked >= fromMacro && ticked < fromVelocity);
    for (int s : { (int) fromWheel, (int) fromPressure, (int) fromSlide, (int) fromBend }) add (midi, s);
    m.addSubMenu ("MIDI", midi, true, nullptr, ticked == fromWheel || ticked == fromPressure || ticked == fromSlide || ticked == fromBend);
    return m;
}

juce::PopupMenu destinationMenu (const Shared& shared, int ticked, std::function<void (int)> done)
{
    juce::PopupMenu m;
    const auto add = [&] (juce::PopupMenu& to, int d, const juce::String& name) { to.addItem (name, true, d == ticked, [done, d] { done (d); }); };
    const auto name = [] (int d) { return juce::String (destNames()[(size_t) d]); };
    const auto sub = [&] (const juce::String& title, std::initializer_list<int> list, int skip)
    {
        juce::PopupMenu s;
        bool in = false;
        for (int d : list) { add (s, d, name (d).substring (skip)); in = in || d == ticked; }
        m.addSubMenu (title, s, true, nullptr, in);
    };
    add (m, toPitch, "Pitch (all)");
    for (int o = 0; o < numOscs; ++o)
    {
        // Lo de siempre y, aparte, lo que es de cada motor
        juce::PopupMenu s;
        const auto part = [&] (const char* title, std::initializer_list<int> list) { s.addSectionHeader (title); for (int d : list) add (s, d + o, name (d + o).substring (2)); };
        for (int d : { toPosition, toSemi, toFine, toLevel, toPan }) add (s, d + o, name (d + o).substring (2));
        part ("Unison", { toDetune, toWidth });
        part ("Shape", { toModAmount, toWarp, toFold });
        s.addColumnBreak();
        part ("Granular", { toGrainSize, toDensity, toSpray, toGrainPitch });
        part ("Harmonic", { toTilt, toOddEven, toFocus, toStretch });
        const int p = ticked < toModAmount || ticked >= toDrift ? -1 : (ticked - toModAmount) % numOscs;
        const bool in = p == o || (ticked >= toPosition && ticked < toSub && (ticked - toPosition) % numOscs == o);
        m.addSubMenu ("OSC " + letterOf (o), s, true, nullptr, in);
    }
    sub ("Sub", { toSub }, 0);
    sub ("Filter 1", { toCutoff, toRes, toDrive, toFilterEnv, toFilterMix, toFirstMorph }, 9);
    sub ("Filter 2", { toSecondCutoff, toSecondRes, toSecondDrive, toSecondEnv, toSecondMix, toSecondMorph }, 9);
    sub ("Saturation", { toSatDrive, toSatBias, toSatTone, toSatDynamics, toSatMix, toSatOutput }, 4);
    for (int e = 0; e < numEnvs; ++e) sub ("ENV " + juce::String (e + 1), { toEnv + 4 * e, toEnv + 4 * e + 1, toEnv + 4 * e + 2, toEnv + 4 * e + 3 }, 6);
    juce::PopupMenu rates;
    for (int l = 0; l < numLfos; ++l) add (rates, toLfoRate + l, name (toLfoRate + l));
    m.addSubMenu ("LFO Rate", rates, true, nullptr, ticked >= toLfoRate && ticked < toVolume);
    juce::PopupMenu effects;
    for (int d = toFx; d < toInsertMix; ++d)
    {
        // Un título por efecto; dentro, sin repetir su nombre
        static constexpr int firsts[] = { toDriveAmount, toEqOneHz, toMultibandMix, toChorusRate, toPhaserCentre, toDelayTime, toReverbSize };
        static constexpr int skips[] = { 9, 3, 10, 7, 7, 6, 7 };
        const int kind = d == toParallel ? -1 : (int) (std::upper_bound (std::begin (firsts), std::end (firsts), d) - std::begin (firsts)) - 1;
        if (d == toChorusRate) effects.addColumnBreak();
        if (kind >= 0 && firsts[kind] == d) effects.addSectionHeader (fxName (kind));
        if (kind < 0) effects.addSectionHeader ("Lane B");
        add (effects, d, kind < 0 ? juce::String ("B Level") : name (d).substring (skips[kind]));
    }
    m.addSubMenu ("Effects", effects, true, nullptr, isFxDest (ticked) && ticked < toInsertMix);
    // Los metidos en la cadena, cada uno con sus mandos. Si son muchos, de cuarenta en cuarenta
    for (int i = 0; i < numInserts; ++i)
        if (auto* plugin = shared.synth.getInsert (i))
        {
            juce::PopupMenu s;
            add (s, toInsertMix + i, "Mix");
            s.addSeparator();
            std::vector<std::pair<int, juce::String>> all;
            for (auto* p : plugin->getAutomatableParameters()) if (Origin2::canModulate (*p)) all.push_back ({ shared.targetOf (i, *p), p->getParameterName() });
            const bool in = ticked == toInsertMix + i || std::any_of (all.begin(), all.end(), [ticked] (auto& a) { return a.first == ticked; });
            constexpr size_t most = 40;
            if (all.size() <= most) for (auto& [d, name_] : all) add (s, d, name_);
            else for (size_t from = 0; from < all.size(); from += most)
            {
                juce::PopupMenu part;
                bool here = false;
                const auto to = juce::jmin (all.size(), from + most);
                for (size_t k = from; k < to; ++k) { add (part, all[k].first, all[k].second); here = here || all[k].first == ticked; }
                s.addSubMenu (all[from].second + txt ("  …  ") + all[to - 1].second, part, true, nullptr, here);
            }
            m.addSubMenu (plugin->getName(), s, true, nullptr, in);
        }
    add (m, toDrift, "Drift");
    add (m, toVolume, "Volume");
    return m;
}
}
