#include "OriginLfoEditor.h"

namespace valley::origin2::ui
{
using namespace faces;

namespace
{
    const juce::String minus = juce::String::charToString ((juce::juce_wchar) 0x2212);
    constexpr int firstHandle = 1000;

    /** Lo último que se copió: un trozo de forma y lo que ocupa. Vale de un LFO a otro y de una ventana a otra. */
    struct Clip { std::vector<LfoCurve::Point> points; float wide = 1; };
    Clip& clipboard()       { static Clip c; return c; }

    juce::String percent (float v, bool sign)
    {
        const int n = juce::roundToInt (v * 100.0f);
        return (n < 0 ? minus : sign && n > 0 ? juce::String ("+") : juce::String()) + juce::String (std::abs (n)) + " %";
    }

    /** Quita los puntos que caen en la recta de sus vecinos: lo que deja el trazo a mano. */
    LfoCurve lighter (const LfoCurve& c)
    {
        std::vector<LfoCurve::Point> out { c.points[0] };
        int from = 0;
        for (int i = 1; i < c.size - 1; ++i)
        {
            const auto &a = c.points[(size_t) from], &b = c.points[(size_t) i + 1];
            bool straight = b.x - a.x > 1.0e-5f && a.bend == 0;
            for (int k = from + 1; k <= i && straight; ++k)
            {
                const auto& p = c.points[(size_t) k];
                straight = p.bend == 0 && std::abs (a.y + (b.y - a.y) * (p.x - a.x) / (b.x - a.x) - p.y) < 0.018f && p.x - a.x > 1.0e-5f && b.x - p.x > 1.0e-5f;
            }
            if (! straight) { out.push_back (c.points[(size_t) i]); from = i; }
        }
        out.push_back (c.points[(size_t) c.size - 1]);
        LfoCurve d;
        return d.fill (out) ? d : c;
    }
}

//==============================================================================
LfoScreen::LfoScreen (Shared& s, LfoTools& t, bool big)  : shared (s), tools (t), large (big)
{
    seen.fill (-1);
    setWantsKeyboardFocus (true);
    setTooltip ("Double-click to add or remove a point. Drag the small circles to bend a line. Drag across to select several points. Turn Snap on to stick to the grid, or hold Alt. Right-click for more");
}

void LfoScreen::show (int l)
{
    endGesture();
    which = l;
    setTitle ("LFO " + juce::String (l + 1) + (large ? " Editor" : " Shape"));
    seen.fill (-1);
    phase = -1;
    over = -1;
    selected.clear();
    history.clear();
    seenCurve = current();
    repaint();
}

bool LfoScreen::isEditable() const
{
    const int s = shared.choice (lfo (which, lfoShape));
    return s != sampleHold && s != smoothRandom;
}

LfoCurve LfoScreen::current() const
{
    const int s = shared.choice (lfo (which, lfoShape));
    return s == drawn ? shared.synth.getShape (which) : Origin2::shapeOf (s);
}

bool LfoScreen::bends (int i) const
{
    if (i < 0 || i + 1 >= seenCurve.size) return false;
    const auto &a = seenCurve.points[(size_t) i], &b = seenCurve.points[(size_t) i + 1];
    return std::abs (a.y - b.y) > 0.01f && place (b.x, 0).x - place (a.x, 0).x > (large ? 18.0f : 22.0f);
}

juce::Point<float> LfoScreen::handleAt (int i) const
{
    const auto &a = seenCurve.points[(size_t) i], &b = seenCurve.points[(size_t) i + 1];
    const float x = 0.5f * (a.x + b.x);
    return place (x, seenCurve.valueIn (i, x));
}

juce::Point<float> LfoScreen::valueAt (juce::Point<float> p) const
{
    const auto r = inner();
    return { juce::jlimit (0.0f, 1.0f, (p.x - r.getX()) / r.getWidth()), juce::jlimit (-1.0f, 1.0f, (r.getCentreY() - p.y) / (0.5f * r.getHeight())) };
}

juce::Point<float> LfoScreen::snapped (juce::Point<float> v, bool snap) const
{
    if (! snap) return v;
    return { std::round (v.x * (float) tools.across) / (float) tools.across, juce::jlimit (-1.0f, 1.0f, std::round ((v.y + 1.0f) * 0.5f * (float) tools.levels) / (float) tools.levels * 2.0f - 1.0f) };
}

int LfoScreen::find (juce::Point<float> p) const
{
    if (! isEditable() || tools.tool != LfoTools::points) return -1;
    int best = -1;
    float nearest = large ? 11.0f : 9.0f;
    for (int i = 0; i < seenCurve.size; ++i) if (const float d = pointAt (i).getDistanceFrom (p); d < nearest) { nearest = d; best = i; }
    if (best >= 0) return best;
    for (int i = 0; i < seenCurve.size - 1; ++i) if (bends (i)) if (const float d = handleAt (i).getDistanceFrom (p); d < nearest) { nearest = d; best = firstHandle + i; }
    return best;
}

void LfoScreen::setOver (int o)     { if (over != o) { over = o; repaint(); } }

void LfoScreen::mouseMove (const juce::MouseEvent& e)
{
    const int o = find (e.position);
    setMouseCursor (! isEditable() ? juce::MouseCursor::NormalCursor : tools.tool != LfoTools::points ? juce::MouseCursor::CrosshairCursor : o >= firstHandle ? juce::MouseCursor::UpDownResizeCursor : o >= 0 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::NormalCursor);
    setOver (o);
}

/** Lo editado, al instrumento. El primer cambio de un gesto abre el paso de deshacer; los demás van en él. */
void LfoScreen::commit (const LfoCurve& c, const juce::String& name)
{
    const bool same = c == current();
    if (same && ! begun) return;
    if (! std::exchange (begun, true))
    {
        shared.synth.getUndoManager()->beginNewTransaction (name);
        together = std::make_unique<te::Edit::UndoTransactionInhibitor> (shared.audio.getEdit());
    }
    if (! same)
    {
        if (shared.choice (lfo (which, lfoShape)) != drawn) shared.synth.setMany ({ { lfo (which, lfoShape), (float) drawn } }, name, false);
        shared.synth.setShape (which, c, false);
    }
    seenCurve = c;
    selected.resize ((size_t) c.size, false);
    repaint();
}

void LfoScreen::endGesture()
{
    held = -1;
    sweeping = begun = stamping = false;
    together.reset();
}

void LfoScreen::select (int only)
{
    selected.assign ((size_t) seenCurve.size, false);
    if (only >= 0 && only < seenCurve.size) selected[(size_t) only] = true;
    repaint();
}

void LfoScreen::mouseDown (const juce::MouseEvent& e)
{
    endGesture();
    if (large || isShowing()) grabKeyboardFocus();
    if (! isEditable()) { shared.say ("This shape is random. Choose another one to edit it"); return; }
    seenCurve = current();
    selected.resize ((size_t) seenCurve.size, false);
    const int hit = find (e.position);
    if (e.mods.isPopupMenu()) { if (hit >= 0 && hit < firstHandle) pointMenu (hit); else showMenu(); return; }
    start = seenCurve;
    from = sweepTo = e.position;
    const bool snap = tools.snap != e.mods.isAltDown();
    if (tools.tool != LfoTools::points)
    {
        stamping = true;
        lastValue = valueAt (e.position);
        stampAt (e.position, snap);
        return;
    }
    if (e.getNumberOfClicks() == 2)
    {
        LfoCurve c = seenCurve;
        if (hit >= firstHandle) { c.points[(size_t) (hit - firstHandle)].bend = 0; commit (c, "Straighten LFO Line"); endGesture(); return; }
        if (hit >= 0)
        {
            std::vector<bool> marked ((size_t) c.size, false);
            marked[(size_t) hit] = true;
            c.remove (marked);
            select (-1);
            commit (c, "Remove LFO Point");
            endGesture();
            return;
        }
        // Uno nuevo, donde se pulsa: y sin soltar ya se puede llevar
        const auto v = snapped (valueAt (e.position), snap);
        const int i = c.split (v.x);
        if (i < 0) { if (c.size >= LfoCurve::most) shared.say ("A shape can have up to " + juce::String (LfoCurve::most) + " points"); return; }
        c.points[(size_t) i].y = v.y;
        commit (c, "Add LFO Point");
        select (i);
        start = c;
        held = i;
        return;
    }
    if (hit < 0) { if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) select (-1); sweeping = true; return; }
    if (hit < firstHandle)
    {
        if (e.mods.isShiftDown() || e.mods.isCommandDown()) { selected[(size_t) hit] = ! selected[(size_t) hit]; repaint(); if (! selected[(size_t) hit]) return; }
        else if (! selected[(size_t) hit]) select (hit);
    }
    held = hit;
}

void LfoScreen::mouseDrag (const juce::MouseEvent& e)
{
    const bool snap = tools.snap != e.mods.isAltDown();
    if (stamping) { stampAt (e.position, snap); return; }
    if (sweeping) { sweepTo = e.position; repaint(); return; }
    if (held < 0 || (! begun && e.getDistanceFromDragStart() < 3)) return;
    LfoCurve c = start;
    if (held >= firstHandle)
    {
        // Hacia arriba, el tramo se abomba hacia arriba, suba o baje. Con Alt, todos a la vez
        const int i = held - firstHandle;
        const auto way = [&c] (int k) { return c.points[(size_t) k + 1].y > c.points[(size_t) k].y ? 1.0f : -1.0f; };
        const float lifted = juce::jlimit (-1.0f, 1.0f, start.points[(size_t) i].bend * way (i) + (from.y - e.position.y) / (e.mods.isShiftDown() ? 900.0f : 110.0f));
        for (int k = 0; k < c.size - 1; ++k) if (k == i || e.mods.isAltDown()) c.points[(size_t) k].bend = lifted * way (k);
        commit (c, "Bend LFO Line");
        return;
    }
    const auto& p = start.points[(size_t) held];
    const auto r = inner();
    const float k = e.mods.isShiftDown() ? 0.1f : 1.0f;
    const auto to = snapped ({ juce::jlimit (0.0f, 1.0f, p.x + (e.position.x - from.x) * k / r.getWidth()), juce::jlimit (-1.0f, 1.0f, p.y + (from.y - e.position.y) * k / (0.5f * r.getHeight())) }, snap && ! e.mods.isShiftDown());
    c.move (selected, to.x - p.x, to.y - p.y);
    commit (c, "Move LFO Points");
}

void LfoScreen::mouseUp (const juce::MouseEvent& e)
{
    if (sweeping)
    {
        if (! e.mods.isShiftDown() && ! e.mods.isCommandDown()) selected.assign ((size_t) seenCurve.size, false);
        if (sweep().getWidth() > 2 || sweep().getHeight() > 2)
            for (int i = 0; i < seenCurve.size; ++i) if (sweep().expanded (3.0f).contains (pointAt (i))) selected[(size_t) i] = true;
        repaint();
    }
    if (stamping && begun && tools.tool == LfoTools::freehand) commit (lighter (seenCurve), "Draw LFO");
    if (stamping) select (-1);
    endGesture();
}

/** Los pinceles: a mano, o una figura por cada división de la rejilla. */
void LfoScreen::stampAt (juce::Point<float> at, bool snap)
{
    const auto v = valueAt (at);
    LfoCurve c = seenCurve;
    using P = LfoCurve::Point;
    if (tools.tool == LfoTools::freehand)
    {
        constexpr float fine = 96.0f;
        const float a = std::round (lastValue.x * fine) / fine, b = std::round (v.x * fine) / fine;
        if (a == b) return;
        if (! (a < b ? c.stamp (a, b, { P { 0, lastValue.y }, P { 1, v.y } }) : c.stamp (b, a, { P { 0, v.y }, P { 1, lastValue.y } })))
        {
            c = lighter (seenCurve);
            if (! (a < b ? c.stamp (a, b, { P { 0, lastValue.y }, P { 1, v.y } }) : c.stamp (b, a, { P { 0, v.y }, P { 1, lastValue.y } }))) return;
        }
        lastValue = v;
        commit (c, "Draw LFO");
        return;
    }
    const int cell = juce::jlimit (0, tools.across - 1, (int) (v.x * (float) tools.across)), last = juce::jlimit (0, tools.across - 1, (int) (lastValue.x * (float) tools.across));
    lastValue = v;
    const float y = snapped (v, snap).y;
    std::vector<P> shape;
    switch (tools.tool)
    {
        case LfoTools::rampUp:   shape = { P { 0, -1 }, P { 1, y } }; break;
        case LfoTools::rampDown: shape = { P { 0, y }, P { 1, -1 } }; break;
        case LfoTools::bump:     shape = { P { 0, -1 }, P { 0.5f, y }, P { 1, -1 } }; break;
        case LfoTools::gate:     shape = { P { 0, y }, P { 0.5f, y }, P { 0.5f, -1 }, P { 1, -1 } }; break;
        default:                 shape = { P { 0, y }, P { 1, y } }; break;
    }
    const float wide = 1.0f / (float) tools.across;
    for (int k = juce::jmin (cell, last); k <= juce::jmax (cell, last); ++k)
        if (! c.stamp (wide * (float) k, wide * (float) (k + 1), shape)) { shared.say ("A shape can have up to " + juce::String (LfoCurve::most) + " points"); break; }
    commit (c, "Paint LFO");
}

//==============================================================================
void LfoScreen::flipAcross()        { if (! isEditable()) return; endGesture(); auto c = current(); c.flipAcross(); select (-1); commit (c, "Flip LFO Horizontally"); endGesture(); }
void LfoScreen::flipUp()            { if (! isEditable()) return; endGesture(); auto c = current(); c.flipUp(); commit (c, "Flip LFO Vertically"); endGesture(); }

/** Con puntos elegidos, su trozo otra vez a continuación. Sin elegir nada, la forma entera dos veces. */
void LfoScreen::duplicate()
{
    if (! isEditable()) return;
    endGesture();
    auto c = seenCurve = current();
    selected.resize ((size_t) c.size, false);
    int a = -1, b = -1;
    for (int i = 0; i < c.size; ++i) if (selected[(size_t) i]) { if (a < 0) a = i; b = i; }
    bool fits;
    if (a >= 0 && c.points[(size_t) b].x - c.points[(size_t) a].x > 0.001f)
    {
        const float x0 = c.points[(size_t) a].x, x1 = c.points[(size_t) b].x, wide = juce::jmin (x1 - x0, 1.0f - x1);
        if (wide < 0.001f) { shared.say ("There is no room to the right of the selection"); return; }
        auto cut = c;
        if (x0 + wide < x1 - 1.0e-5f) cut.split (x0 + wide);
        std::vector<LfoCurve::Point> part;
        for (int i = 0; i < cut.size; ++i) if (const auto p = cut.points[(size_t) i]; p.x >= x0 - 1.0e-6f && p.x <= x0 + wide + 1.0e-6f) part.push_back ({ (p.x - x0) / wide, p.y, p.bend });
        fits = c.stamp (x1, x1 + wide, part);
    }
    else fits = c.twice();
    if (! fits) { shared.say ("A shape can have up to " + juce::String (LfoCurve::most) + " points"); return; }
    select (-1);
    commit (c, "Duplicate LFO Shape");
    endGesture();
}

void LfoScreen::copy() const
{
    if (! isEditable()) return;
    const auto c = current();
    float a = 2, b = -1;
    for (int i = 0; i < c.size && i < (int) selected.size(); ++i) if (selected[(size_t) i]) { a = juce::jmin (a, c.points[(size_t) i].x); b = juce::jmax (b, c.points[(size_t) i].x); }
    if (b - a < 0.001f) { a = 0; b = 1; }
    Clip clip;
    clip.wide = b - a;
    for (int i = 0; i < c.size; ++i) if (const auto p = c.points[(size_t) i]; p.x >= a - 1.0e-6f && p.x <= b + 1.0e-6f) clip.points.push_back ({ (p.x - a) / clip.wide, p.y, p.bend });
    clipboard() = clip;
    shared.say (clip.wide > 0.999f ? "LFO shape copied" : "Points copied");
}

/** Lo copiado: la forma entera la cambia; un trozo cae donde empieza lo elegido o, si no hay nada elegido, al principio. */
void LfoScreen::paste()
{
    if (! isEditable()) return;
    const auto& clip = clipboard();
    if (clip.points.empty()) { shared.say ("Nothing to paste. Copy an LFO shape first"); return; }
    endGesture();
    auto c = seenCurve = current();
    float at = 0;
    for (int i = c.size; --i >= 0;) if (i < (int) selected.size() && selected[(size_t) i]) at = c.points[(size_t) i].x;
    if (clip.wide > 0.999f) at = 0;
    if (! c.stamp (juce::jmin (at, 1.0f - clip.wide), juce::jmin (at, 1.0f - clip.wide) + clip.wide, clip.points)) { shared.say ("A shape can have up to " + juce::String (LfoCurve::most) + " points"); return; }
    select (-1);
    commit (c, "Paste LFO Shape");
    endGesture();
}

bool LfoScreen::keyPressed (const juce::KeyPress& k)
{
    if (! isEditable()) return false;
    const auto mods = k.getModifiers();
    if (mods.isCommandDown() && ! mods.isAltDown())
        switch (juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode()))
        {
            case 'A': selected.assign ((size_t) seenCurve.size, true); repaint(); return true;
            case 'C': copy(); return true;
            case 'V': paste(); return true;
            case 'D': duplicate(); return true;
            default:  return false;
        }
    if (! anySelected()) return false;
    if (k.isKeyCode (juce::KeyPress::escapeKey)) { select (-1); return true; }
    auto c = current();
    if (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey))
    {
        endGesture();
        c.remove (selected);
        select (-1);
        commit (c, "Remove LFO Points");
        endGesture();
        return true;
    }
    const int x = k.isKeyCode (juce::KeyPress::rightKey) ? 1 : k.isKeyCode (juce::KeyPress::leftKey) ? -1 : 0, y = k.isKeyCode (juce::KeyPress::upKey) ? 1 : k.isKeyCode (juce::KeyPress::downKey) ? -1 : 0;
    if (x == 0 && y == 0) return false;
    // Una división de la rejilla; con Shift, fino
    endGesture();
    c.move (selected, (float) x * (mods.isShiftDown() ? 0.002f : 1.0f / (float) tools.across), (float) y * (mods.isShiftDown() ? 0.01f : 2.0f / (float) tools.levels));
    commit (c, "Move LFO Points");
    endGesture();
    return true;
}

void LfoScreen::pointMenu (int i)
{
    if (! selected[(size_t) i]) select (i);
    const auto safe = juce::Component::SafePointer<LfoScreen> (this);
    const bool inside = i > 0 && i < seenCurve.size - 1, loops = seenCurve.loop == i;
    juce::PopupMenu m;
    m.addItem (loops ? "Clear Loop Point" : "Set Loop Point", inside, loops, [safe, i, loops]
    {
        if (safe == nullptr) return;
        auto c = safe->current();
        c.loop = loops ? -1 : i;
        safe->commit (c, "LFO Loop Point");
        safe->endGesture();
        if (! loops && safe->shared.choice (lfo (safe->which, lfoTrigger)) != perNote) safe->shared.say ("The loop point works when the LFO starts with each note. Set it to Note");
    });
    m.addItem ("Delete", inside || std::count (selected.begin(), selected.end(), true) > 1, false, [safe] { if (safe != nullptr) safe->keyPressed (juce::KeyPress (juce::KeyPress::deleteKey)); });
    m.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this).withMousePosition());
}

static void addShapes (juce::PopupMenu& m, juce::Component::SafePointer<LfoScreen> safe, std::function<void (const LfoCurve&, const juce::String&)> pick)
{
    juce::String group;
    juce::PopupMenu sub;
    const auto close = [&] { if (sub.getNumItems() > 0) m.addSubMenu (group, sub); sub.clear(); };
    const auto put = [&] (const std::vector<LfoShapes::Item>& items)
    {
        for (auto& item : items)
        {
            if (item.group != group) { close(); group = item.group; }
            sub.addItem (item.name, [safe, pick, shape = item.shape, name = item.name] { if (safe != nullptr) pick (shape, name); });
        }
    };
    put (LfoShapes::factory());
    put (LfoShapes::user());
    close();
}

void LfoScreen::shapesMenu (juce::Component& button)
{
    juce::PopupMenu m;
    const auto safe = juce::Component::SafePointer<LfoScreen> (this);
    addShapes (m, safe, [this] (const LfoCurve& c, const juce::String& name)
    {
        endGesture();
        select (-1);
        commit (c, "LFO Shape: " + name);
        endGesture();
    });
    m.addSeparator();
    m.addItem ("Open Shapes Folder", [] { LfoShapes::folder().createDirectory(); LfoShapes::folder().revealToUser(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button).withDeletionCheck (*this));
}

void LfoScreen::showMenu()
{
    const auto safe = juce::Component::SafePointer<LfoScreen> (this);
    const auto item = [safe] (juce::PopupMenu& m, const char* name, const char* keys, void (LfoScreen::*what)())
    {
        juce::PopupMenu::Item i (name);
        i.shortcutKeyDescription = keys;
        i.action = [safe, what] { if (safe != nullptr) (*safe.*what)(); };
        m.addItem (i);
    };
    juce::PopupMenu m, shapes;
    juce::PopupMenu::Item c ("Copy");
    c.shortcutKeyDescription = "Ctrl+C";
    c.action = [safe] { if (safe != nullptr) safe->copy(); };
    m.addItem (c);
    item (m, "Paste", "Ctrl+V", &LfoScreen::paste);
    item (m, "Duplicate", "Ctrl+D", &LfoScreen::duplicate);
    m.addSeparator();
    item (m, "Flip Horizontally", "", &LfoScreen::flipAcross);
    item (m, "Flip Vertically", "", &LfoScreen::flipUp);
    m.addSeparator();
    addShapes (shapes, safe, [this] (const LfoCurve& s, const juce::String& name) { endGesture(); select (-1); commit (s, "LFO Shape: " + name); endGesture(); });
    m.addSubMenu ("Shapes", shapes);
    m.showMenuAsync (juce::PopupMenu::Options().withDeletionCheck (*this).withMousePosition());
}

void LfoScreen::save (juce::Component& over_)
{
    if (! isEditable()) return;
    typeOver (shared, over_, over_.getLocalBounds(), "My Shape", [safe = juce::Component::SafePointer<LfoScreen> (this)] (const juce::String& typed)
    {
        const auto legal = juce::File::createLegalFileName (typed.trim()).trim();
        if (safe == nullptr || legal.isEmpty()) return;
        const auto file = LfoShapes::folder().getChildFile (legal + LfoShapes::extension);
        const auto write = [safe, file, legal]
        {
            if (safe == nullptr) return;
            juce::String error;
            safe->shared.say (LfoShapes::write (file, safe->current(), error) ? "Saved \"" + legal + "\". It is in Shapes, under User" : error);
        };
        if (! file.existsAsFile()) { write(); return; }
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle ("Replace Shape").withMessage ("\"" + legal + "\" already exists. Replace it?")
                                                              .withButton ("Replace", 1).withButton ("Cancel", 0).withAssociatedComponent (safe.getComponent()), [write] (int r) { if (r == 1) write(); });
    });
}

//==============================================================================
void LfoScreen::paint (juce::Graphics& g)
{
    const auto r = plot(), in = inner();
    const bool up = shared.value (lfo (which, lfoPolarity)) > 0.5f;
    for (int i = 0; i <= 4; ++i)
    {
        const float v = (float) i * 0.5f - 1.0f, shown = up ? 0.5f + 0.5f * v : v;
        axisText (g, (shown > 0 && ! up ? "+" : shown < 0 ? minus : juce::String()) + juce::String (juce::roundToInt (std::abs (shown) * 100.0f)), { 0.0f, place (0, v).y - 6.0f, 26.0f, 12.0f }, juce::Justification::centredRight);
    }
    if (large)
        for (int i = 0; i <= 4; ++i)
            axisText (g, juce::String (i * 25) + " %", juce::Rectangle<float> (44.0f, 14.0f).withCentre ({ juce::jlimit (in.getX() + 14.0f, in.getRight() - 18.0f, place ((float) i * 0.25f, 0).x), r.getBottom() + 9.0f }), juce::Justification::centred);

    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    g.setColour (tone::grid);
    for (int i = 0; i <= tools.levels; ++i) g.fillRect (r.getX(), place (0, -1.0f + 2.0f * (float) i / (float) tools.levels).y, r.getWidth(), 0.8f);
    for (int i = 1; i < tools.across; ++i) g.fillRect (place ((float) i / (float) tools.across, 0).x, r.getY(), i * 2 == tools.across ? 1.6f : 0.8f, r.getHeight());
    g.setColour (tone::faint.withAlpha (0.5f));
    g.fillRect (r.getX(), place (0, up ? -1.0f : 0.0f).y, r.getWidth(), 1.2f);

    const int shape = shared.choice (lfo (which, lfoShape));
    if (! isEditable())
    {
        g.setFont (font (g, 11.0f));
        g.setColour (tone::faint);
        g.drawText (history.empty() ? "Play a note to see the values it draws" : "Last values", r.reduced (8.0f, 5.0f), history.empty() ? juce::Justification::centred : juce::Justification::topLeft, false);
        if (history.size() > 1)
            line (g, faces::curve ((int) history.size() - 1, [&] (float t) { const float v = history[(size_t) juce::roundToInt (t * (float) (history.size() - 1))]; return place (t, up ? 2.0f * v - 1.0f : v); }), tone::trace, 1.6f);
        return;
    }

    // La forma, tramo a tramo: los saltos, a plomo
    juce::Path path;
    if (shape == drawn || held >= 0 || begun)
    {
        path.startNewSubPath (pointAt (0));
        for (int i = 0; i < seenCurve.size - 1; ++i)
        {
            const auto &a = seenCurve.points[(size_t) i], &b = seenCurve.points[(size_t) i + 1];
            const int parts = std::abs (a.bend) < 0.002f || b.x - a.x < 1.0e-5f ? 1 : juce::jlimit (8, 48, (int) ((b.x - a.x) * in.getWidth() / 5.0f));
            for (int k = 1; k <= parts; ++k) { const float x = a.x + (b.x - a.x) * (float) k / (float) parts; path.lineTo (place (x, k == parts ? b.y : seenCurve.valueIn (i, x))); }
        }
    }
    else path = faces::curve (240, [&] (float t) { return place (t, Engine::lfoWave (shape, juce::jmin (0.9999f, t))); });
    const float zero = place (0, up ? -1.0f : 0.0f).y;
    fillUnder (g, path, zero, r.getY(), tone::amber.withAlpha (0.20f), tone::amber.withAlpha (0.12f));

    // Desde el punto de bucle hasta el final es lo que se repite
    if (shape == drawn && seenCurve.loop > 0)
    {
        const bool counts = shared.choice (lfo (which, lfoTrigger)) == perNote;
        const float x = pointAt (seenCurve.loop).x;
        g.setColour (tone::trace.withAlpha (counts ? 0.07f : 0.03f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (x, r.getY(), r.getRight(), r.getBottom()));
        g.setColour (tone::trace.withAlpha (counts ? 0.9f : 0.4f));
        g.fillRect (x - 0.6f, r.getY(), 1.2f, r.getHeight());
        g.setFont (font (g, 10.5f, true));
        g.drawText ("Loop", juce::Rectangle<float> (x + 4.0f, r.getY() + 1.0f, 40.0f, 13.0f), juce::Justification::centredLeft, false);
    }
    glow (g, path, tone::amber, 2.0f, 4.0f);

    // Los puntos y los tiradores: en las formas de siempre, solo con el ratón encima
    if (shape == drawn || isMouseOver() || held >= 0 || anySelected())
    {
        for (int i = 0; i < seenCurve.size - 1; ++i)
            if (tools.tool == LfoTools::points && bends (i))
            {
                const bool hot = over == firstHandle + i || held == firstHandle + i;
                dot (g, handleAt (i), hot ? 4.6f : large ? 3.4f : 2.8f, tone::screen, hot ? tone::light : tone::amber, 1.2f);
            }
        for (int i = 0; i < seenCurve.size; ++i)
        {
            const bool hot = over == i || held == i, picked = i < (int) selected.size() && selected[(size_t) i];
            dot (g, pointAt (i), (large ? 5.0f : 3.8f) + (hot ? 1.6f : 0.0f), picked ? tone::light : tone::amber, picked ? tone::ember : juce::Colour (0xff4a2410), picked ? 1.8f : 1.2f);
        }
    }
    if (sweeping)
    {
        g.setColour (tone::trace.withAlpha (0.12f));
        g.fillRect (sweep());
        g.setColour (tone::trace.withAlpha (0.7f));
        g.drawRect (sweep(), 1.0f);
    }
    if (phase >= 0)
    {
        // Phase corre el punto de salida, no la forma
        float x = phase;
        float y;
        if (shape == drawn) y = seenCurve.at (x);
        else { x += shared.value (lfo (which, lfoPhase)) / 360.0f; x -= std::floor (x); y = Engine::lfoWave (shape, x); }
        g.setColour (tone::light.withAlpha (0.35f));
        g.fillRect (place (x, 0).x - 0.5f, r.getY(), 1.0f, r.getHeight());
        dot (g, place (x, y), 4.4f, tone::light, tone::groove, 1.4f);
    }
    if (held >= 0 || (over >= 0 && large))
    {
        const int i = held >= 0 ? held : over;
        juce::String text;
        if (i >= firstHandle && i - firstHandle < seenCurve.size) text = "Curve " + percent (seenCurve.points[(size_t) (i - firstHandle)].bend, true);
        else if (i < seenCurve.size) { const auto& p = seenCurve.points[(size_t) i]; text = juce::String (p.x * 100.0f, 1) + " %   " + (up ? percent (0.5f + 0.5f * p.y, false) : percent (p.y, true)); }
        const auto f = font (g, 11.5f);
        const auto box = juce::Rectangle<float> (widthOf (f, text) + 14.0f, 18.0f).withRightX (r.getRight() - 6.0f).withY (r.getY() + 5.0f);
        g.setColour (tone::groove.withAlpha (0.9f));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour (tone::amber);
        g.setFont (f);
        g.drawText (text, box, juce::Justification::centred, false);
    }
    if (hasKeyboardFocus (false) && large) focusRing (g, r.reduced (1.0f));
}

void LfoScreen::tick()
{
    std::array<float, lfoParams> now;
    for (int i = 0; i < lfoParams; ++i) now[(size_t) i] = shared.value (lfo (which, i));
    if (now[lfoShape] != seen[lfoShape]) history.clear();
    bool changed = now != seen;
    seen = now;
    const std::array<int, 4> t { tools.tool, tools.across, tools.levels, tools.snap ? 1 : 0 };
    if (t != seenTools) { seenTools = t; over = -1; changed = true; }
    if (! begun)
        if (const auto c = current(); c != seenCurve)
        {
            seenCurve = c;
            selected.assign ((size_t) c.size, false);       // ha cambiado desde fuera: lo elegido ya no es lo mismo
            changed = true;
        }

    const auto& view = shared.synth.getView();
    const float p = shared.sounding ? view.lfoPhase[which].load (std::memory_order_relaxed) : -1.0f;
    if (! isEditable())
    {
        if (shared.sounding)
        {
            history.push_back (view.lfoValue[which].load (std::memory_order_relaxed));
            if (history.size() > 180) history.erase (history.begin());
            changed = true;
        }
    }
    else if (std::abs (p - phase) > 0.0005f) { phase = p; changed = true; }
    if (changed) repaint();
}

//==============================================================================
void LfoTools::read (const juce::String& saved)
{
    const auto parts = juce::StringArray::fromTokens (saved, " ", {});
    if (parts.size() != 3) return;
    across = juce::jlimit (1, 32, parts[0].getIntValue());
    levels = juce::jlimit (1, 24, parts[1].getIntValue());
    snap = parts[2].getIntValue() != 0;
}

void gridMenu (juce::Component& parent, Push& button, LfoTools& tools, bool columns)
{
    juce::PopupMenu m;
    int& value = columns ? tools.across : tools.levels;
    for (int n : { 1, 2, 3, 4, 5, 6, 7, 8, 10, 12, 16, 24, 32 })
        if (columns || n <= 24)
            m.addItem (juce::String (n) + (columns ? (n == 1 ? " column" : " columns") : (n == 1 ? " row" : " rows")), true, value == n, [safe = juce::Component::SafePointer<juce::Component> (&parent), &value, n] { if (safe != nullptr) value = n; });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button).withDeletionCheck (parent));
}

LfoEditor::LfoEditor (Shared& s, LfoTools& t)
    : shared (s), tools (t), screen_ (s, t, true), across ("Grid", "How many columns the grid has"), levels ("Levels", "How many rows the grid has"), snap ("Snap", "Points and brushes stick to the grid. Off, they go anywhere. Hold Alt to do the opposite"),
      mirror ("Flip H", "Flip the shape horizontally"), invert ("Flip V", "Flip the shape vertically"), twice ("Double", "Fit the shape twice in the same cycle. With points selected, repeats them to the right"),
      shapes ("Shapes", "Factory shapes and the ones you save"), saveShape ("Save", "Save this shape to use it in any sound"), close ("Close Editor", "Back to the page", Icon::shrink),
      delay (s, lfo (0, lfoDelay), "Delay", 40), rise (s, lfo (0, lfoRise), "Rise", 32)
{
    setInterceptsMouseClicks (true, true);
    static const char* const names[] = { "Points", "Draw", "Step", "Ramp Up", "Ramp Down", "Bump", "Gate" };
    static const char* const tips[] = { "Add, move and bend points", "Draw freehand", "Paint flat steps, one per column", "Paint rising ramps, one per column", "Paint falling ramps, one per column", "Paint peaks, one per column", "Paint gates, one per column" };
    static const int widths[] = { 58, 52, 48, 70, 84, 54, 48 };
    int x = 84;
    for (int i = 0; i < LfoTools::numTools; ++i)
    {
        auto* b = toolButtons.add (new Push (names[i], tips[i]));
        b->textSize = 12.0f;
        b->onClick = [this, i] { tools.tool = i; tick(); };
        b->setBounds (x, 9, widths[i], 24);
        x += widths[i] + 2;
        addAndMakeVisible (b);
    }
    across.setBounds (532, 9, 74, 24);
    levels.setBounds (610, 9, 82, 24);
    snap.setBounds (696, 9, 48, 24);
    mirror.setBounds (762, 9, 50, 24);
    invert.setBounds (816, 9, 50, 24);
    twice.setBounds (870, 9, 56, 24);
    shapes.setBounds (944, 9, 58, 24);
    saveShape.setBounds (1006, 9, 46, 24);
    close.setBounds (1060, 9, 24, 24);
    close.flat = true;
    for (auto* b : { &across, &levels, &snap, &mirror, &invert, &twice, &shapes, &saveShape, &close }) { b->textSize = 12.0f; addAndMakeVisible (b); }
    delay.setBounds (832, 458, 118, 25);
    rise.setBounds (964, 458, 118, 25);
    delay.setTooltip ("Time after the note starts before the LFO moves");
    rise.setTooltip ("Time the LFO takes to reach its full depth");
    addAndMakeVisible (delay);
    addAndMakeVisible (rise);
    screen_.setBounds (8, 44, 1074, 408);
    addAndMakeVisible (screen_);

    across.onClick = [this] { gridMenu (*this, across, tools, true); };
    levels.onClick = [this] { gridMenu (*this, levels, tools, false); };
    snap.onClick = [this] { tools.snap = ! tools.snap; tick(); };
    mirror.onClick = [this] { screen_.flipAcross(); };
    invert.onClick = [this] { screen_.flipUp(); };
    twice.onClick = [this] { screen_.duplicate(); };
    shapes.onClick = [this] { screen_.shapesMenu (shapes); };
    saveShape.onClick = [this] { screen_.save (saveShape); };
    close.onClick = [this] { if (onClose) onClose(); };
    setSize (1092, 492);
    show (0);
}

void LfoEditor::show (int l)
{
    which = l;
    screen_.show (l);
    delay.setIndex (lfo (l, lfoDelay));
    rise.setIndex (lfo (l, lfoRise));
    delay.setTitle ("LFO " + juce::String (l + 1) + " Delay");
    rise.setTitle ("LFO " + juce::String (l + 1) + " Rise");
    repaint();
    tick();
}

void LfoEditor::paint (juce::Graphics& g)
{
    still.paint (g, *this, [this] (juce::Image& image, float scale)
    {
        panel (image, scale, getLocalBounds().toFloat());
        screen (image, scale, screen_.getBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (16.0f));
        juce::Graphics t (image);
        t.addTransform (juce::AffineTransform::scale (scale));
        t.setColour (tone::soft);
        t.setFont (font (t, 12.5f));
        t.drawText ("Double-click: add or remove a point.  Small circles: bend.  Alt: the opposite of Snap.  Shift: fine.  Right-click a point: loop from there.", juce::Rectangle<float> (38.0f, 458.0f, 780.0f, 25.0f), juce::Justification::centredLeft, false);
    });
    g.setColour (tone::text);
    g.setFont (font (g, 15.0f, true));
    g.drawText ("LFO " + juce::String (which + 1), juce::Rectangle<float> (14.0f, 10.0f, 66.0f, 22.0f), juce::Justification::centredLeft, false);
}

void LfoEditor::tick()
{
    for (int i = 0; i < toolButtons.size(); ++i) if (const bool on = tools.tool == i; toolButtons[i]->lit != on) { toolButtons[i]->lit = on; toolButtons[i]->repaint(); }
    if (snap.lit != tools.snap) { snap.lit = tools.snap; snap.repaint(); }
    if (const auto a = "Grid " + juce::String (tools.across); across.getButtonText() != a) across.setButtonText (a);
    if (const auto a = "Rows " + juce::String (tools.levels); levels.getButtonText() != a) levels.setButtonText (a);
    const bool can = screen_.isEditable();
    for (juce::Component* b : std::initializer_list<juce::Component*> { &mirror, &invert, &twice, &saveShape }) b->setEnabled (can);
    screen_.tick();
}
}
