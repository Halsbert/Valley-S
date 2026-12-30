#include "OriginInsertPanel.h"
#include "Engine/ParameterCatalogue.h"
#include "UI/DeviceRack.h"

namespace valley::origin2::ui
{
using namespace faces;

namespace
{
    /** El mando que hay detrás de un control de una cara (o de la vista de Estuario). */
    te::AutomatableParameter* paramOf (juce::Component& c)
    {
        if (auto* d = dynamic_cast<Dial*> (&c)) return d->link.param.get();
        return genericParameterOf (c);
    }

    /** Un cambio de un mando de fuera, para deshacerlo entero. */
    struct GuestChange final  : public juce::UndoableAction
    {
        GuestChange (te::Plugin::Ptr p, te::AutomatableParameter::Ptr a, float from, float to)  : keep (std::move (p)), param (std::move (a)), before (from), after (to) {}
        bool perform() override     { param->setParameter (after, juce::sendNotificationSync); return true; }
        bool undo() override        { param->setParameter (before, juce::sendNotificationSync); return true; }
        te::Plugin::Ptr keep;
        te::AutomatableParameter::Ptr param;
        float before, after;
    };
    void giveValue (AudioEngine& audio, te::Plugin& plugin, te::AutomatableParameter& p, float value)
    {
        const float before = p.getCurrentValue();
        audio.beginParameterGesture (p);
        p.setParameter (value, juce::sendNotificationSync);
        audio.endParameterGesture (p);
        auto& um = p.getEdit().getUndoManager();
        um.beginNewTransaction (p.getParameterName());
        um.perform (new GuestChange (&plugin, &p, before, p.getCurrentValue()));
    }

    void highlight (juce::Graphics& g, juce::Rectangle<float> r, bool over)
    {
        g.setColour (tone::amber.withAlpha (over ? 0.55f : 0.20f));
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (tone::ember.withAlpha (over ? 1.0f : 0.6f));
        g.drawRoundedRectangle (r.reduced (0.5f), 5.0f, over ? 1.8f : 1.0f);
    }
}

void showGuestMenu (Shared& shared, int insert, te::AutomatableParameter& p, juce::Component& where)
{
    juce::PopupMenu m;
    m.addSectionHeader (p.getParameterName());
    const auto safe = juce::Component::SafePointer<juce::Component> (&where);
    auto* s = &shared;
    const te::Plugin::Ptr keep (p.getPlugin());
    const te::AutomatableParameter::Ptr param (&p);
    if (const auto def = p.getDefaultValue()) m.addItem ("Default Value", [safe, s, keep, param, def] { if (safe != nullptr) giveValue (s->audio, *keep, *param, *def); });
    m.addItem ("Show Automation", [safe, param, keep] { if (safe != nullptr) ParameterCatalogue::gesture (*param, ParameterCatalogue::Gesture::show); });
    if (Origin2::canModulate (p))
    {
        m.addSeparator();
        const int target = shared.targetOf (insert, p);
        for (int r : shared.routesTo (target))
        {
            const auto w = shared.wires[(size_t) r];
            const auto act = [safe, s] (std::function<void (Shared&)> f) { return [safe, s, f] { if (safe != nullptr) { f (*s); s->refresh(); } }; };
            juce::PopupMenu one;
            one.addItem (w.on ? "Mute" : "Unmute", act ([r, w] (Shared& x) { Link (x.audio, x.synth, route (r, routeOn)).set (w.on ? 0.0f : 1.0f); }));
            one.addItem ("Invert", act ([r, w] (Shared& x) { Link (x.audio, x.synth, route (r, routeAmount)).set (w.amount * -100.0f); }));
            one.addItem ("Remove", act ([r] (Shared& x) { x.disconnect (r); }));
            m.addSubMenu (sourceName (shared.synth, w.source) + "   " + fx::Effect::format (shared.synth.getSpecs()[(size_t) route (r, routeAmount)], w.amount * 100.0f) + (w.on ? "" : "  (muted)"), one);
        }
        m.addSubMenu ("Modulate with", sourceMenu (shared, noSource, [safe, s, target] (int source) { if (safe != nullptr) s->connect (source, target); }));
    }
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (where).withDeletionCheck (where));
}

//==============================================================================
ControlList::ControlList (Shared& s, int i, te::Plugin& p)  : shared (s), insert (i), plugin (&p)
{
    setTitle (p.getName() + " Controls");
    setWantsKeyboardFocus (true);
    for (auto* a : p.getAutomatableParameters())
        if (Origin2::canModulate (*a)) items.push_back ({ a, a->getParameterName(), {}, -1 });
    field.setTitle ("Search Controls");
    field.setFont (font (13.5f));
    field.setTextToShowWhenEmpty ("Search " + juce::String ((int) items.size()) + " controls", tone::faint);
    for (auto [id, c] : { std::pair<int, juce::Colour> { juce::TextEditor::backgroundColourId, tone::groove }, { juce::TextEditor::textColourId, tone::light }, { juce::TextEditor::outlineColourId, juce::Colours::transparentBlack }, { juce::TextEditor::focusedOutlineColourId, tone::amber },
                          { juce::TextEditor::highlightColourId, tone::amber.withAlpha (0.35f) }, { juce::TextEditor::highlightedTextColourId, tone::light }, { juce::CaretComponent::caretColourId, tone::amber } }) field.setColour (id, c);
    field.setIndents (8, 4);
    field.onTextChange = [this] { filter(); };
    field.onEscapeKey = [this] { field.clear(); filter(); if (auto* c = shared.canvas) c->grabKeyboardFocus(); };
    addAndMakeVisible (field);
    bar.setColour (juce::ScrollBar::thumbColourId, tone::faint.withAlpha (0.55f));
    bar.setAutoHide (true);
    bar.addListener (this);
    addAndMakeVisible (bar);
    filter();
}

void ControlList::filter()
{
    finish();
    cursor = -1;
    shown.clear();
    const auto wanted = juce::StringArray::fromTokens (field.getText().toLowerCase(), " ", {});
    for (int i = 0; i < (int) items.size(); ++i)
    {
        const auto name = items[(size_t) i].name.toLowerCase();
        if (std::all_of (wanted.begin(), wanted.end(), [&name] (auto& w) { return name.contains (w); })) shown.push_back (i);
    }
    resized();
    repaint();
}

void ControlList::resized()
{
    field.setBounds (8, 7, 260, 26);
    const int rows = juce::jmax (1, (getHeight() - top - 4) / rowHeight);
    bar.setBounds (getWidth() - 11, top, 8, getHeight() - top - 4);
    bar.setRangeLimits (0, juce::jmax (rows, lines()));
    bar.setCurrentRange (bar.getCurrentRangeStart(), rows);
}

juce::Rectangle<int> ControlList::rowArea (int row) const
{
    const int width = (getWidth() - 26) / 2, line = row / 2 - (int) bar.getCurrentRangeStart();
    return { 6 + (row % 2) * (width + 4), top + line * rowHeight, width, rowHeight - 2 };
}

int ControlList::rowAt (juce::Point<int> p) const
{
    if (p.y < top || p.y > getHeight() - 4) return -1;
    for (int r = 0; r < (int) shown.size(); ++r) if (rowArea (r).contains (p)) return r;
    return -1;
}

te::AutomatableParameter* ControlList::paramAt (juce::Point<int> p) const
{
    const int r = rowAt (p);
    return r >= 0 ? items[(size_t) shown[(size_t) r]].param.get() : nullptr;
}

juce::Rectangle<int> ControlList::areaOf (const te::AutomatableParameter& p) const
{
    for (int r = 0; r < (int) shown.size(); ++r)
        if (items[(size_t) shown[(size_t) r]].param == &p)
            if (const auto a = rowArea (r); a.getY() >= top && a.getBottom() <= getHeight()) return a;
    return {};
}

void ControlList::reveal (const te::AutomatableParameter& p)
{
    for (int r = 0; r < (int) shown.size(); ++r)
        if (items[(size_t) shown[(size_t) r]].param == &p)
        {
            const double line = r / 2, first = bar.getCurrentRangeStart(), size = bar.getCurrentRangeSize();
            if (line < first || line > first + size - 1) bar.setCurrentRangeStart (juce::jmax (0.0, line - size / 2));
            repaint();
            return;
        }
}

void ControlList::tick()
{
    if (keyAt != 0 && juce::Time::getMillisecondCounter() - keyAt > 600) finish();
    // Lo último que se ha tocado, aquí o en la ventana del plugin
    if (auto* last = shared.audio.getLastTouchedParameter(); last != nullptr && last->getPlugin() == plugin.get() && held < 0)
    {
        if (last != touched) { touched = last; touchedAt = juce::Time::getMillisecondCounter(); reveal (*last); }
    }
    bool changed = shared.version != seenVersion || (touchedAt != 0 && juce::Time::getMillisecondCounter() - touchedAt < 1500);
    seenVersion = shared.version;
    for (int r = 0; r < (int) shown.size(); ++r)
    {
        const auto a = rowArea (r);
        if (a.getY() < top || a.getBottom() > getHeight()) continue;
        auto& i = items[(size_t) shown[(size_t) r]];
        if (const float v = i.param->getCurrentValue(); v != i.value) { i.value = v; i.text = i.param->getCurrentValueAsStringWithLabel(); changed = true; }
        if (const int d = shared.targetOf (insert, *i.param); d < numDests && ! shared.routesTo (d).empty()) changed = true;           // se está moviendo
    }
    if (changed) repaint();
}

void ControlList::paint (juce::Graphics& g)
{
    if (shown.empty())
    {
        g.setColour (tone::faint);
        g.setFont (font (g, 13.0f));
        g.drawText (items.empty() ? "This plug-in has no controls to show here. Open its window." : "No control has that name.", getLocalBounds().withTrimmedTop (top), juce::Justification::centred, false);
    }
    const auto now = juce::Time::getMillisecondCounter();
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (0, top, getWidth(), getHeight() - top - 3);
    for (int r = 0; r < (int) shown.size(); ++r)
    {
        const auto area = rowArea (r);
        if (area.getBottom() <= top || area.getY() >= getHeight()) continue;
        const auto& i = items[(size_t) shown[(size_t) r]];
        const auto a = area.toFloat();
        const int target = shared.targetOf (insert, *i.param);
        const auto routes = shared.routesTo (target);
        const bool over = r == hover || r == held, recent = i.param.get() == touched && now - touchedAt < 1500;
        if (shared.carried != noSource) highlight (g, a, shared.carriedOver == target);
        else if (over || recent) { g.setColour (recent ? tone::amber.withAlpha (0.35f * (1.0f - (float) (now - touchedAt) / 1500.0f) + (over ? 0.12f : 0.0f)) : tone::grid); g.fillRoundedRectangle (a, 3.0f); }
        const auto line = juce::Rectangle<float> (a.getX() + 8.0f, a.getBottom() - 6.0f, a.getWidth() - 16.0f, 2.4f);
        g.setColour (tone::grid.brighter (0.18f));
        g.fillRect (line);
        const float v = i.param->valueRange.convertTo0to1 (i.param->getCurrentValue());
        g.setColour (r == held ? tone::amber : tone::trace.withAlpha (0.85f));
        g.fillRect (line.withWidth (line.getWidth() * v));
        for (int w : routes)
        {
            const auto wire = shared.wires[(size_t) w];
            const float from = juce::jlimit (0.0f, 1.0f, shared.swings (wire.source) ? v - wire.amount : v), to = juce::jlimit (0.0f, 1.0f, v + wire.amount);
            g.setColour (tone::amber.withAlpha (wire.on ? 0.9f : 0.35f));
            g.fillRect (line.getX() + line.getWidth() * juce::jmin (from, to), line.getY() - 2.2f, juce::jmax (1.5f, line.getWidth() * std::abs (to - from)), 1.8f);
        }
        if (r == cursor && hasKeyboardFocus (false)) focusRing (g, a);
        if (! routes.empty()) dot (g, { line.getX() + line.getWidth() * juce::jlimit (0.0f, 1.0f, v + shared.offset[(size_t) target]), line.getCentreY() }, 3.0f, tone::amber);
        auto words = a.withTrimmedBottom (6.0f).reduced (8.0f, 0);
        g.setFont (font (g, 12.5f));
        g.setColour (r == held ? tone::amber : tone::trace);
        const auto text = i.text.isEmpty() ? i.param->getCurrentValueAsStringWithLabel() : i.text;
        const float wide = juce::jmin (words.getWidth() * 0.5f, widthOf (font (g, 12.5f), text) + 4.0f);
        g.drawText (text, words.removeFromRight (wide), juce::Justification::centredRight, true);
        g.setColour (routes.empty() ? tone::faint : tone::amber);
        g.drawText (i.name, words.withTrimmedRight (6.0f), juce::Justification::centredLeft, true);
    }
}

void ControlList::mouseMove (const juce::MouseEvent& e)         { if (const int r = rowAt (e.getPosition()); r != hover) { hover = r; repaint(); } setMouseCursor (hover >= 0 ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor); }

void ControlList::mouseDown (const juce::MouseEvent& e)
{
    finish();
    const int r = rowAt (e.getPosition());
    if (r < 0) return;
    cursor = r;
    if (e.mods.isPopupMenu()) return showGuestMenu (shared, insert, *rowParam (r), *this);
    grab (r);
    repaint();
}

void ControlList::grab (int row)
{
    auto& p = *rowParam (row);
    held = row;
    before = p.getCurrentValue();
    start = p.valueRange.convertTo0to1 (before);
    shared.audio.beginParameterGesture (p);
}

bool ControlList::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (shown.empty() || mods.isCommandDown() || mods.isAltDown()) return false;
    const int code = k.getKeyCode(), page = 2 * juce::jmax (1, (int) bar.getCurrentRangeSize());
    const int move = code == juce::KeyPress::downKey ? 1 : code == juce::KeyPress::upKey ? -1 : code == juce::KeyPress::pageDownKey ? page : code == juce::KeyPress::pageUpKey ? -page : 0;
    if (move != 0)
    {
        finish();
        cursor = juce::jlimit (0, (int) shown.size() - 1, cursor + move);
        reveal (*rowParam (cursor));
        if (auto* h = getAccessibilityHandler()) h->notifyAccessibilityEvent (juce::AccessibilityEvent::valueChanged);
        return true;
    }
    auto* p = rowParam (cursor);
    if (p == nullptr) return false;
    if (const int side = code == juce::KeyPress::rightKey ? 1 : code == juce::KeyPress::leftKey ? -1 : 0; side != 0)
    {
        if (held != cursor) { finish(); grab (cursor); }
        const float step = p->isDiscrete() && p->getNumberOfStates() > 1 ? 1.0f / (float) (p->getNumberOfStates() - 1) : mods.isShiftDown() ? 0.001f : 0.01f;
        p->setNormalisedParameter (juce::jlimit (0.0f, 1.0f, p->getCurrentNormalisedValue() + step * (float) side), juce::sendNotificationSync);
        keyAt = juce::Time::getMillisecondCounter();
        tick();
        return true;
    }
    if (code == juce::KeyPress::deleteKey || code == juce::KeyPress::backspaceKey)
    {
        finish();
        if (const auto def = p->getDefaultValue()) giveValue (shared.audio, *plugin, *p, *def);
        return true;
    }
    if (code == juce::KeyPress::F10Key && mods.isShiftDown()) { finish(); showGuestMenu (shared, insert, *p, *this); return true; }
    return false;
}

/** Para un lector de pantalla: el mando elegido con las flechas y su valor. */
std::unique_ptr<juce::AccessibilityHandler> ControlList::createAccessibilityHandler()
{
    struct Value final  : public juce::AccessibilityValueInterface
    {
        explicit Value (ControlList& o) : c (o) {}
        te::AutomatableParameter* now() const                           { return c.rowParam (c.cursor); }
        bool isReadOnly() const override                                { return now() == nullptr; }
        double getCurrentValue() const override                         { return now() != nullptr ? now()->getCurrentNormalisedValue() : 0.0; }
        void setValue (double v) override                               { if (auto* p = now()) giveValue (c.shared.audio, *c.plugin, *p, p->valueRange.convertFrom0to1 ((float) juce::jlimit (0.0, 1.0, v))); }
        juce::String getCurrentValueAsString() const override           { return now() != nullptr ? now()->getParameterName() + ", " + now()->getCurrentValueAsStringWithLabel() : juce::String(); }
        void setValueAsString (const juce::String&) override            {}
        AccessibleValueRange getRange() const override                  { return { { 0.0, 1.0 }, 0.01 }; }
        ControlList& c;
    };
    return std::make_unique<juce::AccessibilityHandler> (*this, juce::AccessibilityRole::slider, juce::AccessibilityActions(), juce::AccessibilityHandler::Interfaces { std::make_unique<Value> (*this) });
}

void ControlList::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0 || held >= (int) shown.size()) return;
    auto& p = *items[(size_t) shown[(size_t) held]].param;
    p.setNormalisedParameter (juce::jlimit (0.0f, 1.0f, start + (float) (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 260.0f * (e.mods.isShiftDown() ? 0.1f : 1.0f)), juce::sendNotificationSync);
    tick();
}

void ControlList::finish()
{
    keyAt = 0;
    if (held < 0 || held >= (int) shown.size()) { held = -1; return; }
    const auto p = items[(size_t) shown[(size_t) std::exchange (held, -1)]].param;
    shared.audio.endParameterGesture (*p);
    if (const float now = p->getCurrentValue(); now != before)
    {
        auto& um = p->getEdit().getUndoManager();
        um.beginNewTransaction (p->getParameterName());
        um.perform (new GuestChange (plugin, p, before, now));
    }
    repaint();
}

void ControlList::mouseUp (const juce::MouseEvent&)             { finish(); }

void ControlList::mouseDoubleClick (const juce::MouseEvent& e)
{
    finish();
    if (auto* p = paramAt (e.getPosition()); p != nullptr && ! e.mods.isPopupMenu())
        if (const auto def = p->getDefaultValue()) giveValue (shared.audio, *plugin, *p, *def);
}

void ControlList::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)     { bar.mouseWheelMove (e.getEventRelativeTo (&bar), w); }

//==============================================================================
InsertPanel::InsertPanel (Shared& s)
    : mix (s, fxp (insMix), "Mix", toInsertMix, 46.0f, true), replace ("Replace...", "Put another effect in this place"), remove ("Remove", "Take this effect out of the chain, with its modulation"), open ("Open Window", "The plug-in's own window"), shared (s)
{
    setInterceptsMouseClicks (false, true);
    frame.setInterceptsMouseClicks (false, true);
    mix.setTitle ("Insert Mix");
    mix.setTooltip ("Clean and processed sound are time-aligned, so nothing cancels");
    replace.onClick = [this] { if (onReplace) onReplace (replace); };
    remove.onClick = [this] { if (onRemove) onRemove(); };
    open.onClick = [this] { if (mounted != nullptr) mounted->showWindowExplicitly(); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &frame, &mix, &replace, &remove, &open }) addAndMakeVisible (c);
}

InsertPanel::~InsertPanel() = default;

void InsertPanel::show (int i)
{
    insert = i;
    build();
}

void InsertPanel::build()
{
    te::Plugin::Ptr p = insert >= 0 ? shared.synth.getInsert (insert) : nullptr;
    const bool gone = p != nullptr && Origin2::isMissing (*p);
    if (p == mounted && gone == missing && (p == nullptr || mix.getIndex() == fxp (insMix + insert))) return;
    face = nullptr;
    list = nullptr;
    body.reset();
    mounted = p;
    missing = gone;
    routes.clear();
    seenVersion = 0;
    if (p == nullptr) return;
    mix.setIndex (fxp (insMix + insert), toInsertMix + insert);

    const int height = getHeight() - 50;
    bodyWidth = 700;
    int up = 0;
    if (auto made = faces::create (shared.audio, *p))
    {
        // Su cara de siempre. La cabecera sobra: queda por encima del marco
        face = made.get();
        bodyWidth = juce::jlimit (480, 740, made->idealWidth (false));
        up = Face::headerHeight;
        for (auto* c : made->getChildren())
            if (auto* d = dynamic_cast<Dial*> (c))
                d->onRightClick = [this, d] (const juce::MouseEvent&) { showGuestMenu (shared, insert, *d->link.param, *d); };
        body = std::move (made);
    }
    else if (auto* e = dynamic_cast<fx::Effect*> (p.get()); e != nullptr && ! missing)
    {
        if (auto view = createEstuarioView (shared.audio, *e)) { body = std::move (view); bodyWidth = 760; }
    }
    if (body == nullptr && ! missing)
    {
        auto made = std::make_unique<ControlList> (shared, insert, *p);
        list = made.get();
        body = std::move (made);
    }
    frame.setBounds (8, 42, bodyWidth, height);
    if (body != nullptr)
    {
        frame.addAndMakeVisible (*body);
        body->setBounds (0, -up, bodyWidth, height + up);
    }
    const auto r = side();
    mix.setBounds (r.getX(), 44, 84, 112);
    const bool external = dynamic_cast<te::ExternalPlugin*> (p.get()) != nullptr;
    int y = 52;
    for (auto* b : { &open, &replace, &remove })
    {
        b->setVisible (b != &open || (external && ! missing));
        if (! b->isVisible()) continue;
        b->setBounds (r.getX() + 98, y, 112, 28);
        y += 34;
    }
    repaint();
    tick();
}

void InsertPanel::layOutRoutes()
{
    // Una fila por cada ruta que lo mueve: su Mix y sus mandos
    std::vector<int> wires;
    for (int r = 0; r < numRoutes; ++r)
    {
        const auto& w = shared.wires[(size_t) r];
        if (w.source == noSource || w.dest == noDest) continue;
        if (w.dest == toInsertMix + insert || (w.dest >= toGuest && shared.synth.getGuestKnob (w.dest - toGuest).insert == insert)) wires.push_back (r);
    }
    const auto r = side();
    constexpr int first = 190, step = 28;
    const int most = (getHeight() - first - 18) / step;       // debajo va el retardo
    hidden = juce::jmax (0, (int) wires.size() - most);
    if (hidden > 0) wires.resize ((size_t) most);
    routes.resize (wires.size());
    for (size_t i = 0; i < wires.size(); ++i)
    {
        auto& row = routes[i];
        const int w = wires[i];
        const auto& wire = shared.wires[(size_t) w];
        const auto name = sourceName (shared.synth, wire.source) + txt ("  →  ") + (wire.dest == toInsertMix + insert ? juce::String ("Mix") : shared.nameOf (wire.dest).fromFirstOccurrenceOf (shared.synth.getFxName (fxInsert + insert) + " ", false, false));
        const int wide = juce::jmin (r.getWidth(), 360);
        if (row.amount == nullptr)
        {
            row.amount = std::make_unique<Box> (shared, route (w, routeAmount), name, wide - 118);
            row.cut = std::make_unique<Push> ("Remove Modulation", "Remove this modulation", Icon::close);
            row.cut->flat = true;
            addAndMakeVisible (*row.amount);
            addAndMakeVisible (*row.cut);
        }
        row.wire = w;
        row.amount->setIndex (route (w, routeAmount));
        row.amount->setName (name);
        row.amount->setTitle (name + " Amount");
        row.amount->setAlpha (wire.on ? 1.0f : 0.45f);
        row.cut->onClick = [this, w] { shared.disconnect (w); };
        const int y = first + step * (int) i;
        row.amount->setBounds (r.getX(), y, wide - 30, 24);
        row.cut->setBounds (r.getX() + wide - 26, y, 24, 24);
        row.amount->repaint();
    }
    repaint();
}

void InsertPanel::tick()
{
    build();
    if (insert < 0 || mounted == nullptr) return;
    if (seenVersion != shared.version) { seenVersion = shared.version; layOutRoutes(); }
    const bool on = shared.value (fxp (insOn + insert)) > 0.5f;
    for (juce::Component* c : { static_cast<juce::Component*> (&frame), static_cast<juce::Component*> (&mix) }) if (const float a = on ? 1.0f : 0.42f; c->getAlpha() != a) c->setAlpha (a);
    if (face != nullptr) face->tick (true);
    if (list != nullptr) list->tick();
    const int late = shared.synth.getInsertLatency (insert);
    const auto text = late > 0 ? "Adds " + juce::String (late) + " samples of delay (" + juce::String (1000.0 * late / juce::jmax (1.0, shared.synth.getRate()), 1) + " ms)" : juce::String();
    if (text != delay) { delay = text; repaint(); }
}

te::AutomatableParameter* InsertPanel::paramAt (juce::Point<int> p)
{
    if (mounted == nullptr || ! frame.getBounds().contains (p)) return nullptr;
    if (list != nullptr) return list->paramAt (list->getLocalPoint (this, p));
    for (auto* c = getComponentAt (p); c != nullptr && c != this; c = c->getParentComponent())
        if (auto* a = paramOf (*c); a != nullptr && Origin2::canModulate (*a)) return a;
    return nullptr;
}

juce::Rectangle<int> InsertPanel::areaOf (const te::AutomatableParameter& p) const
{
    if (body == nullptr) return {};
    if (list != nullptr) { const auto a = list->areaOf (p); return a.isEmpty() ? a : getLocalArea (list, a); }
    for (auto* c : body->getChildren())
        if (c->isVisible() && paramOf (*c) == &p) return getLocalArea (c, c->getLocalBounds());
    return {};
}

void InsertPanel::paint (juce::Graphics& g)
{
    if (mounted == nullptr) return;
    const auto r = side().toFloat();
    const auto put = [&g] (const juce::String& t, juce::Rectangle<float> a, juce::Colour c, float size, bool bold = false, juce::Justification j = juce::Justification::centredLeft) { g.setColour (c); g.setFont (font (g, size, bold)); g.drawText (t, a, j, false); };
    if (list != nullptr || missing)
    {
        g.setColour (tone::screen);
        g.fillRoundedRectangle (frame.getBounds().toFloat(), 5.0f);
    }
    if (missing)
    {
        auto a = frame.getBounds().toFloat().withSizeKeepingCentre ((float) frame.getWidth() - 80.0f, 60.0f);
        put (mounted->getName() + " is not available on this computer.", a.removeFromTop (30.0f), tone::trace, 15.0f, true, juce::Justification::centred);
        put ("The sound goes through it unchanged. Its settings are kept, and come back when it is installed.", a, tone::faint, 12.5f, false, juce::Justification::centred);
    }
    put ("Modulation", { r.getX(), 162.0f, 160.0f, 22.0f }, tone::text, 13.0f, true);
    if (hidden > 0) put ("+" + juce::String (hidden) + " more in Mod Matrix", { r.getX() + 90.0f, 162.0f, 200.0f, 22.0f }, tone::soft, 12.0f);
    if (routes.empty() && ! missing)
    {
        g.setColour (tone::soft);
        g.setFont (font (g, 12.5f));
        g.drawFittedText ("Drag an LFO, an envelope or a macro onto any control of this effect. Right-click a control for more.", juce::Rectangle<float> (r.getX(), 186.0f, juce::jmin (r.getWidth(), 330.0f), 40.0f).toNearestInt(), juce::Justification::topLeft, 2, 1.0f);
    }
    if (delay.isNotEmpty()) put (delay, { r.getX(), (float) getHeight() - 23.0f, r.getWidth(), 18.0f }, tone::soft, 12.0f);
}

void InsertPanel::paintOverChildren (juce::Graphics& g)
{
    if (mounted == nullptr || list != nullptr || body == nullptr) return;
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (frame.getBounds());
    for (auto* c : body->getChildren())
    {
        auto* p = c->isVisible() ? paramOf (*c) : nullptr;
        if (p == nullptr || ! Origin2::canModulate (*p)) continue;
        const auto r = getLocalArea (c, c->getLocalBounds()).toFloat();
        const int target = shared.targetOf (insert, *p);
        if (shared.carried != noSource) highlight (g, r.reduced (1.0f), shared.carriedOver == target);
        const auto wires = shared.routesTo (target);
        if (wires.empty()) continue;
        // Quién lo mueve, encima del mando; y por dónde va ahora mismo, en una raya
        const auto words = sourceName (shared.synth, shared.wires[(size_t) wires.front()].source) + (wires.size() > 1 ? " +" + juce::String ((int) wires.size() - 1) : juce::String());
        const auto f = font (g, 10.0f, true);
        const auto pill = juce::Rectangle<float> (juce::jmin (r.getWidth(), widthOf (f, words) + 10.0f), 14.0f).withCentre ({ r.getCentreX(), r.getY() + 7.0f });
        g.setColour (tone::groove.withAlpha (0.92f));
        g.fillRoundedRectangle (pill, 4.0f);
        g.setColour (tone::amber);
        g.setFont (f);
        g.drawText (words, pill, juce::Justification::centred, false);
        const float v = p->valueRange.convertTo0to1 (p->getCurrentValue()), now = juce::jlimit (0.0f, 1.0f, v + shared.offset[(size_t) target]);
        const auto line = juce::Rectangle<float> (juce::jmin (r.getWidth() - 8.0f, 60.0f), 2.4f).withCentre ({ r.getCentreX(), pill.getBottom() + 3.0f });
        g.setColour (tone::groove.withAlpha (0.7f));
        g.fillRect (line);
        g.setColour (tone::amber);
        g.fillRect (line.getX() + line.getWidth() * juce::jmin (v, now), line.getY(), juce::jmax (1.5f, line.getWidth() * std::abs (now - v)), line.getHeight());
    }
}
}
