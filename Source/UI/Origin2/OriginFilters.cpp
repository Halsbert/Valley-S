#include "OriginFilters.h"

namespace valley::origin2::ui
{
using namespace faces;

namespace
{
    juce::String sourceLetter (int source)              { return source == subSource ? juce::String ("S") : letterOf (source); }
    juce::String sourceTitle (int source)               { return source == subSource ? juce::String ("Sub") : "OSC " + letterOf (source); }
    int onParamOf (int source)                          { return source == subSource ? (int) subOn : osc (source, oscOn); }
    const juce::String minus = juce::String::charToString ((juce::juce_wchar) 0x2212);

    /** Por dónde pasa una fuente: un bit por sitio. En serie, lo que entra en el primero pasa también por el segundo. */
    unsigned pathOf (int route, bool parallel_)
    {
        const bool first = route == throughFilter || route == throughBoth, second = route == throughSecond || route == throughBoth || (first && ! parallel_);
        return (first ? 1u : 0u) | (second ? 2u : 0u) | (route != direct ? 4u : 8u);
    }
}

//==============================================================================
PathNode::PathNode (Shared& s, Place p, std::function<void()> pick)  : place (p), shared (s), onPick (std::move (pick))
{
    static constexpr const char* names[] = { "Filter 1", "Filter 2", "Saturation", "Direct" };
    setName (names[place]);
    setTitle (names[place]);
    setWantsKeyboardFocus (place != straight);
    if (place != straight)
    {
        power = std::make_unique<Switch> (s, place == saturation ? (int) satOn : flt (place, fltOn), juce::String (names[place]) + " On");
        addAndMakeVisible (*power);
    }
    setTooltip (place == saturation ? "Adds harmonics between two frequencies; the lows and the highs pass untouched. Click to edit it"
              : place == straight   ? "Sources that skip the filters and the saturation. Drag a letter here to send it straight out"
                                    : "The letters are the sources that enter this filter. Drag one to another box to reroute it. Click to edit the filter");
}

void PathNode::resized()        { if (power != nullptr) power->setBounds (2, (getHeight() - 20) / 2, 20, 20); }

bool PathNode::isOn() const     { return power == nullptr || shared.value (power->getIndex()) > 0.5f; }

unsigned PathNode::enters() const
{
    unsigned in = 0;
    const bool apart = shared.choice (filterLink) == parallel;
    for (int s = 0; s < numSources_; ++s)
    {
        const int way = shared.choice (routeParamOf (s));
        const bool here = place == firstFilter ? way == throughFilter || way == throughBoth : place == secondFilter ? way == throughSecond || (way == throughBoth && apart) : place == straight && way == direct;
        if (here) in |= 1u << s;
    }
    return in;
}

juce::Rectangle<float> PathNode::chip (int source) const
{
    const unsigned in = enters();
    if (((in >> source) & 1u) == 0) return {};
    int after = 0;
    for (int s = source + 1; s < numSources_; ++s) after += (int) ((in >> s) & 1u);
    return { (float) getWidth() - 20.0f - 16.5f * (float) after, ((float) getHeight() - 15.0f) * 0.5f, 15.0f, 15.0f };
}

int PathNode::chipAt (juce::Point<float> p) const
{
    for (int s = 0; s < numSources_; ++s) if (chip (s).expanded (0.8f, 4.0f).contains (p)) return s;
    return -1;
}

void PathNode::tick()
{
    int sounding = 0;
    for (int s = 0; s < numSources_; ++s) sounding |= shared.value (onParamOf (s)) > 0.5f ? 1 << s : 0;
    const std::array<int, 5> now { (int) enters() | (sounding << 8), shared.focus, chosen && chosen() ? 1 : 0, (isOn() ? 1 : 0) + (offered ? 2 : 0), shared.carried == noSource || getDest() == noDest ? 0 : shared.carriedOver == getDest() ? 2 : 1 };
    if (now != seen) { seen = now; repaint(); }
}

void PathNode::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const bool picked = chosen && chosen(), hot = isMouseOver (true);
    if (place != straight) plate (g, r, picked, hot);
    else if (hot || offered) { g.setColour (juce::Colour (0x1c000000)); g.fillRoundedRectangle (r, 3.5f); }
    if (shared.carried != noSource && getDest() != noDest)
    {
        const bool over = shared.carriedOver == getDest();
        g.setColour (tone::amber.withAlpha (over ? 0.75f : 0.35f));
        g.fillRoundedRectangle (r.reduced (1.0f), 3.5f);
        g.setColour (tone::ember.withAlpha (over ? 1.0f : 0.55f));
        g.drawRoundedRectangle (r.reduced (0.6f), 3.5f, over ? 1.8f : 1.0f);
    }
    if (offered)
    {
        g.setColour (tone::amber.withAlpha (0.45f));
        g.fillRoundedRectangle (r.reduced (1.0f), 3.5f);
        g.setColour (tone::ember);
        g.drawRoundedRectangle (r.reduced (1.0f), 3.5f, 2.0f);
    }
    g.setColour (tone::text.withAlpha (isOn() ? 1.0f : 0.72f));
    g.setFont (font (g, 12.5f, picked));
    g.drawText (getName(), r.withTrimmedLeft (power != nullptr ? 25.0f : 5.0f), juce::Justification::centredLeft, false);
    for (int s = 0; s < numSources_; ++s)
    {
        const auto box = chip (s);
        if (box.isEmpty()) continue;
        const bool focused = shared.focus == s, on = shared.value (onParamOf (s)) > 0.5f;
        const float alpha = on ? 1.0f : 0.45f;
        g.setColour (focused ? tone::groove.withAlpha (on ? 1.0f : 0.6f) : tone::light.withAlpha (0.55f * alpha));
        g.fillRoundedRectangle (box, 3.0f);
        g.setColour ((focused ? tone::groove : tone::soft).withAlpha (alpha));
        g.drawRoundedRectangle (box.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (focused ? tone::light : tone::text.withAlpha (alpha));
        g.setFont (font (g, 11.0f, true));
        g.drawText (sourceLetter (s), box, juce::Justification::centred, false);
    }
    if (hasKeyboardFocus (false)) focusRing (g, r);
}

void PathNode::mouseMove (const juce::MouseEvent& e)
{
    setMouseCursor (chipAt (e.position) >= 0 ? juce::MouseCursor::DraggingHandCursor : place == straight ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
}

void PathNode::mouseDown (const juce::MouseEvent& e)
{
    carrying = false;
    carried = chipAt (e.position);
    if (carried >= 0) shared.focus = carried;
    if (e.mods.isPopupMenu()) { if (carried >= 0) showMenu (carried); carried = -1; return; }
    if (place != straight && onPick) onPick();
    repaint();
}

void PathNode::mouseDrag (const juce::MouseEvent& e)
{
    if (carried < 0 || (! carrying && e.getDistanceFromDragStart() < 6)) return;
    carrying = true;
    if (onCarry) onCarry (carried, e.getEventRelativeTo (getParentComponent()).getPosition(), false);
}

void PathNode::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (carrying, false) && onCarry) onCarry (carried, e.getEventRelativeTo (getParentComponent()).getPosition(), true);
    carried = -1;
}

bool PathNode::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::returnKey && place != straight) { if (onPick) onPick(); return true; }
    return false;
}

void PathNode::showMenu (int source)
{
    juce::PopupMenu m;
    m.addSectionHeader (sourceTitle (source) + " goes to");
    const auto& names = shared.synth.getSpecs()[(size_t) routeParamOf (source)].choices;
    const int now = shared.choice (routeParamOf (source));
    const auto safe = juce::Component::SafePointer<PathNode> (this);
    for (int way : { (int) throughFilter, (int) throughSecond, (int) throughBoth, (int) direct })
        m.addItem (names[way], way != throughBoth || shared.choice (filterLink) == parallel, way == now, [safe, source, way]
        {
            if (safe != nullptr) safe->shared.synth.setMany ({ { routeParamOf (source), (float) way } }, sourceTitle (source) + " Route");
        });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this).withDeletionCheck (*this));
}

std::unique_ptr<juce::AccessibilityHandler> PathNode::createAccessibilityHandler()
{
    if (place == straight) return createIgnoredAccessibilityHandler (*this);
    struct Handler final  : public juce::AccessibilityHandler
    {
        explicit Handler (PathNode& n)  : AccessibilityHandler (n, juce::AccessibilityRole::radioButton, juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [&n] { if (n.onPick) n.onPick(); })), node (n) {}
        juce::AccessibleState getCurrentState() const override
        {
            const auto state = AccessibilityHandler::getCurrentState().withCheckable();
            return node.chosen && node.chosen() ? state.withChecked() : state;
        }
        PathNode& node;
    };
    return std::make_unique<Handler> (*this);
}

//==============================================================================
SaturationScreen::SaturationScreen (Shared& s)  : shared (s)
{
    setTitle ("Saturation Curve");
    setTooltip ("On the curve, drag up and down for Drive and across for Bias. On the right, drag the two lines: only what lies between them is saturated. Shift for fine");
    seen.fill (-1000);
}

static constexpr float bandFloor = -90.0f;

juce::Point<float> SaturationScreen::lineAt (bool upper) const
{
    const auto r = bandArea();
    return { hzToX (pitchToHz (shared.value (upper ? satTone : satProtect)), r.getX(), r.getWidth()), r.getCentreY() };
}

int SaturationScreen::find (juce::Point<float> p) const
{
    if (p.x < curveArea().getRight()) return shape;
    const float a = lineAt (false).x, b = lineAt (true).x, near = juce::jmin (std::abs (p.x - a), std::abs (p.x - b));
    if (near > 22.0f) return nothing;
    return std::abs (p.x - a) < std::abs (p.x - b) ? low : high;
}

void SaturationScreen::paint (juce::Graphics& g)
{
    const auto whole = getLocalBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (17.0f), r = curveArea(), band = bandArea();
    const auto label = [&g] (const juce::String& t, juce::Rectangle<float> area, juce::Justification j) { g.setFont (font (g, 11.5f)); g.setColour (tone::text); g.drawText (t, area, j, false); };
    const bool on = shared.value (satOn) > 0.5f;
    const auto bright = on ? tone::amber : tone::faint;

    // ── La curva: lo que entra, de lado, y lo que sale, hacia arriba
    constexpr float most = 1.05f;
    const auto place = [r] (float x, float y) { return juce::Point<float> (r.getCentreX() + x / most * r.getWidth() * 0.5f, juce::jlimit (r.getY() - 8.0f, r.getBottom() + 8.0f, r.getCentreY() - y / most * r.getHeight() * 0.5f)); };
    label ("+1", { 0.0f, place (0, 1).y - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    label ("0", { 0.0f, r.getCentreY() - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    label (minus + "1", { 0.0f, place (0, -1).y - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    label ("In", { r.getX(), r.getBottom() + 3.0f, r.getWidth(), 14.0f }, juce::Justification::centred);
    for (int hz : { 20, 100, 1000, 10000 })
        label (hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), juce::Rectangle<float> (36.0f, 14.0f).withCentre ({ juce::jlimit (band.getX() + 9.0f, band.getRight() - 9.0f, hzToX ((float) hz, band.getX(), band.getWidth())), band.getBottom() + 10.0f }), juce::Justification::centred);

    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, whole.reduced (0.8f));
    {
        juce::Graphics::ScopedSaveState inner (g);
        g.reduceClipRegion (r.getSmallestIntegerContainer());
        g.setColour (tone::grid);
        g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.2f);
        g.fillRect (r.getCentreX(), r.getY(), 1.2f, r.getHeight());
        for (float x : { -0.5f, 0.5f }) { g.fillRect (place (x, 0).x, r.getY(), 0.8f, r.getHeight()); g.fillRect (r.getX(), place (0, x).y, r.getWidth(), 0.8f); }
        dashed (g, curve (1, [&] (float t) { const float x = most * (2 * t - 1); return place (x, x); }), tone::faint.withAlpha (0.7f), 1.0f);

        const int type = shared.choice (satType);
        const float drive = juce::Decibels::decibelsToGain (now.drive), gain = Chain::satScale * drive, size = drive * juce::Decibels::decibelsToGain (trim), mixed = now.mix * 0.01f;
        // El Bias va con el nivel, como en el motor: si no, en una nota floja sería casi todo Bias
        const float bias = -((type == warmSat ? Chain::warmBias : 0.0f) + 0.01f * Chain::biasReach * now.bias) * (shared.sounding && on ? level / std::sqrt (Chain::usualPower) : 1.0f);
        const auto line = [&] (float from_, float to_)
        {
            return curve (120, [&] (float t) { const float x = from_ + (to_ - from_) * t; return place (x, x + mixed * (size * Chain::bend (type, x, gain, bias) - x)); });
        };
        // Lo que no se usa, apagado; en ámbar, por donde pasa la señal
        const float reach = shared.sounding ? juce::jmin (most, level * 1.41421356f) : most;
        if (shared.sounding) g.setColour (tone::trace.withAlpha (0.45f)), g.strokePath (line (-most, most), juce::PathStrokeType (1.3f));
        if (reach > 0.01f) { if (on) glow (g, line (-reach, reach), bright, 2.0f, 4.0f); else dashed (g, line (-most, most), bright, 1.4f); }
    }
    g.setColour (tone::grid.brighter (0.25f));
    g.fillRect (0.5f * (r.getRight() + band.getX()) - 0.5f, whole.getY(), 1.0f, whole.getHeight());

    // ── La banda en la que actúa, sobre lo que se oye
    juce::Graphics::ScopedSaveState inner (g);
    g.reduceClipRegion (band.getSmallestIntegerContainer());
    g.setColour (tone::grid);
    for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) g.fillRect (hzToX ((float) hz, band.getX(), band.getWidth()), band.getY(), 0.8f, band.getHeight());
    if (! bars.empty())
    {
        juce::Path p;
        p.startNewSubPath (band.getBottomLeft());
        for (size_t i = 0; i < bars.size(); ++i)
            p.lineTo (band.getX() + band.getWidth() * (float) i / (float) (bars.size() - 1), band.getBottom() - band.getHeight() * juce::jlimit (0.0f, 1.0f, 1.0f - bars[i] / bandFloor));
        p.lineTo (band.getBottomRight());
        p.closeSubPath();
        g.setColour (tone::trace.withAlpha (0.24f));
        g.fillPath (p);
        g.setColour (tone::trace.withAlpha (0.40f));
        g.strokePath (p, juce::PathStrokeType (0.8f));
    }
    const float a = lineAt (false).x, b = lineAt (true).x;
    // Cuánto deja pasar de lo saturado en cada sitio: dos polos por cada lado
    const float lowHz = pitchToHz (shared.value (satProtect)), highHz = pitchToHz (now.tone);
    const auto pass = curve (90, [&] (float t)
    {
        const float hz = xToHz (t), x = lowHz / hz, y = hz / highHz, size = 1.0f / std::sqrt ((1.0f + x * x * x * x) * (1.0f + y * y * y * y));
        return juce::Point<float> (band.getX() + t * band.getWidth(), band.getBottom() - 1.0f - size * (band.getHeight() - 26.0f));
    });
    fillUnder (g, pass, band.getBottom(), band.getY(), bright.withAlpha (0.30f), bright.withAlpha (0.05f));
    if (on) line (g, pass, bright, 1.6f); else dashed (g, pass, bright, 1.2f);
    for (int side : { (int) low, (int) high })
    {
        const float x = side == low ? a : b;
        const bool hot = over == side || held == side;
        g.setColour (bright.withAlpha (hot ? 1.0f : 0.75f));
        g.fillRect (x - (hot ? 1.0f : 0.6f), band.getY(), hot ? 2.0f : 1.2f, band.getHeight());
        dot (g, { x, band.getY() + 9.0f }, hot ? 6.0f : 4.8f, tone::amber, hot ? tone::light : juce::Colour (0xff4a2410), 1.6f);
    }
    g.setFont (font (g, 11.0f));
    g.setColour (tone::faint);
    const float roomLow = a - band.getX(), roomHigh = band.getRight() - b;
    if (roomLow > 40.0f) g.drawText ("Clean", juce::Rectangle<float> (band.getX(), band.getY() + 2.0f, roomLow - 8.0f, 14.0f), juce::Justification::centredRight, false);
    if (roomHigh > 40.0f) g.drawText ("Clean", juce::Rectangle<float> (b + 9.0f, band.getY() + 2.0f, roomHigh, 14.0f), juce::Justification::centredLeft, false);
    if (b - a > 74.0f) g.drawText ("Saturated", juce::Rectangle<float> (a, band.getY() + 2.0f, b - a, 14.0f), juce::Justification::centred, false);
}

void SaturationScreen::tick (Listener& listener, bool heard)
{
    const std::array<float, 8> knobs { shared.value (satType), shared.value (satDrive), shared.value (satBias), shared.value (satMix), shared.value (satAuto), shared.value (satProtect), shared.value (satTone), shared.value (satOn) };
    bool changed = knobs != seen;
    const bool jumped = knobs[4] != seen[4] || knobs[0] != seen[0];
    seen = knobs;

    // Lo que se dibuja es lo que suena: cada mando, con lo que lo mueve ahora la matriz
    const auto& view = shared.synth.getView();
    const bool live = shared.sounding && knobs[7] > 0.5f;
    const auto moved = [&] (float& to, int param, int dest, float least)
    {
        float v = shared.value (param);
        if (const float by = live ? view.offset[dest].load (std::memory_order_relaxed) : 0.0f; by != 0.0f)
        {
            const auto range = Range::of (params()[(size_t) param]);
            v = range.from (range.to (v) + by);
        }
        if (std::abs (v - to) > least) { to = v; changed = true; }
    };
    moved (now.drive, satDrive, toSatDrive, 0.02f);
    moved (now.bias, satBias, toSatBias, 0.2f);
    moved (now.tone, satTone, toSatTone, 0.03f);
    moved (now.mix, satMix, toSatMix, 0.1f);

    // Sin nada sonando, el ajuste que tendría un oscilador a 0 dB
    const float drive = juce::Decibels::decibelsToGain (now.drive);
    const float usual = knobs[4] > 0.5f ? juce::Decibels::gainToDecibels (Chain::matched (knobs[0] > 1.5f ? 1.0f : 0.0f, Chain::satScale * drive, Chain::usualPower) / drive) : 0.0f;
    const float wanted = live ? view.satTrim.load (std::memory_order_relaxed) : usual, reach = live ? view.satLevel.load (std::memory_order_relaxed) : 0.0f;
    if (std::abs (wanted - trim) > 0.02f) { trim = jumped || ! live ? wanted : trim + 0.35f * (wanted - trim); changed = true; }
    if (std::abs (reach - level) > 0.004f) { level += 0.5f * (reach - level); changed = true; }

    if (! heard) listener.spectrum.fall (4.0f);
    if (listener.spectrum.silent()) { if (! bars.empty()) { bars.clear(); changed = true; } }
    else
    {
        bars.resize (juce::jmax ((size_t) 40, (size_t) (bandArea().getWidth() / 2.0f)));
        for (size_t i = 0; i < bars.size(); ++i) bars[i] = juce::jmax (bandFloor, listener.spectrum.at (xToHz ((float) i / (float) (bars.size() - 1))));
        changed = true;
    }
    if (changed) repaint();
}

void SaturationScreen::mouseMove (const juce::MouseEvent& e)
{
    const int now = find (e.position);
    setMouseCursor (now == low || now == high ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::NormalCursor);
    if (now != over) { over = now; repaint(); }
}

void SaturationScreen::mouseDown (const juce::MouseEvent& e)
{
    held = e.mods.isPopupMenu() ? (int) nothing : find (e.position);
    if (held == nothing) return;
    across = std::make_unique<Link> (shared.audio, shared.synth, held == shape ? (int) satBias : held == low ? (int) satProtect : (int) satTone);
    across->begin();
    startAcross = across->normalised();
    startNote = across->value();
    if (held == shape)
    {
        upward = std::make_unique<Link> (shared.audio, shared.synth, satDrive);
        upward->begin (false);
        startUp = upward->normalised();
    }
    from = e.position;
    fine = e.mods.isShiftDown();
    repaint();
}

void SaturationScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (across == nullptr) return;
    if (e.mods.isShiftDown() != fine) { fine = ! fine; from = e.position; startAcross = across->normalised(); startNote = across->value(); if (upward != nullptr) startUp = upward->normalised(); }
    const float k = fine ? 0.1f : 1.0f;
    if (held != shape)
    {
        // La línea va con el ratón: lo que anda por la pantalla son octavas, no el recorrido del mando
        const float octaves = (e.position.x - from.x) / bandArea().getWidth() * std::log2 (1000.0f) * k;
        const auto& spec = shared.synth.getSpecs()[(size_t) (held == low ? satProtect : satTone)];
        across->move (juce::jlimit (spec.min, spec.max, startNote + 12.0f * octaves));
        return;
    }
    across->moveNormalised (juce::jlimit (0.0f, 1.0f, startAcross + (e.position.x - from.x) / 260.0f * k));
    upward->moveNormalised (juce::jlimit (0.0f, 1.0f, startUp - (e.position.y - from.y) / 150.0f * k));
}

void SaturationScreen::mouseUp (const juce::MouseEvent&)
{
    if (across != nullptr) across->end();
    if (upward != nullptr) upward->end();
    across.reset();
    upward.reset();
    held = nothing;
    repaint();
}

//==============================================================================
FilterPanel::FilterPanel (Shared& s)
    : shared (s), link (s, filterLink, "Filter Routing", { "Serial", "Parallel" }),
      model (s, filterModel, "Filter Model"), previousModel ("Previous Filter Model", "Previous model", Icon::left), nextModel ("Next Filter Model", "Next model", Icon::right),
      curve (s, true), morph (s, filterMorph, "Morph", 56, toFirstMorph),
      cutoff (s, filterCutoff, "Cutoff", toCutoff, 58.0f, true), resonance (s, filterRes, "Res", toRes, 38.0f, true), drive (s, filterDrive, "Drive", toDrive, 38.0f, true),
      envAmount (s, filterEnv, "Env 2", toFilterEnv, 38.0f), keyTrack (s, filterKey, "Key Track", noDest, 38.0f), mix (s, filterMix, "Mix", toFilterMix, 38.0f),
      type (s, satType, "Saturation Type", { "Warm", "Soft Clip", "Fold" }), bend (s), protect (s, satProtect, "Protect", 46), automatic (s, satAuto, "Saturation Auto Trim", "Auto"),
      satDriveKnob (s, satDrive, "Drive", toSatDrive, 58.0f, true), bias (s, satBias, "Bias", toSatBias, 38.0f), tone_ (s, satTone, "Tone", toSatTone, 38.0f), dynamics (s, satDynamics, "Dynamics", toSatDynamics, 38.0f),
      satMixKnob (s, satMix, "Mix", toSatMix, 38.0f), output (s, satOutput, "Output", toSatOutput, 38.0f)
{
    setInterceptsMouseClicks (false, true);
    const juce::Rectangle<int> places[] = { { 10, 6, 142, 24 }, { 178, 6, 142, 24 }, { 346, 6, 112, 24 }, { 530, 6, 114, 24 } };
    for (int i = 0; i < 4; ++i)
    {
        auto* n = nodes.add (new PathNode (s, (PathNode::Place) i, [this, i] { show (i); }));
        n->chosen = [this, i] { return shown == i; };
        n->onCarry = [this] (int source, juce::Point<int> at, bool dropped) { carry (source, at, dropped); };
        n->setBounds (places[i]);
        addAndMakeVisible (n);
    }
    link.setBounds (732, 7, 118, 22);
    link.setTooltip ("Serial: Filter 1 feeds Filter 2. Parallel: each filter works on its own and both are mixed");
    addAndMakeVisible (link);

    for (juce::Component* c : std::initializer_list<juce::Component*> { &model, &previousModel, &nextModel, &curve, &cutoff, &resonance, &drive, &envAmount, &keyTrack, &morph, &mix, &type, &bend, &protect, &automatic, &satDriveKnob, &bias, &tone_, &dynamics, &satMixKnob, &output }) addChildComponent (c);
    curve.setBounds (8, 38, 434, 152);
    bend.setBounds (8, 38, 434, 152);
    curve.onPick = [this] (int f) { show (f); };
    previousModel.setBounds (452, 38, 20, 24);
    model.setBounds (474, 38, 176, 24);
    nextModel.setBounds (652, 38, 20, 24);
    previousModel.onClick = [this] { stepModel (-1); };
    nextModel.onClick = [this] { stepModel (1); };
    // Por familias, y dentro de cada una en el orden de su tabla, que es el que tiene sentido: de menos a más pendiente, el + antes que el −
    for (int family = 0; family < (int) Family::numFamilies; ++family)
        for (int m : byFamily ((Family) family)) model.order.push_back (m);
    model.group = [] (int i) { return juce::String (familyName (modelInfo (i).family)); };
    model.about = [] (int i) { return juce::String (familyHelp (modelInfo (i).family)); };
    model.brief = [] (int i) { return juce::String (modelInfo (i).brief); };
    model.onPick = [this] (int i) { pickModel (i); };
    envAmount.setTooltip ("How far ENV 2 moves the cutoff, in semitones");
    keyTrack.setTooltip ("At 100 % the cutoff follows the keyboard");
    mix.setTooltip ("Blends filtered and unfiltered");
    morph.setBounds (682, 38, 170, 24);
    morph.words = [this] (float v) { return juce::String (morphText (shared.choice (model.getIndex()), v)); };
    morph.reads = [this] (const juce::String& typed, float& v) { return morphValue (shared.choice (model.getIndex()), typed.toStdString(), v); };

    type.setBounds (452, 38, 176, 23);
    type.setTooltip ("Warm: asymmetric, adds even and odd harmonics. Soft Clip: symmetric, odd harmonics only. Fold: the wave folds back on itself");
    protect.setBounds (638, 38, 112, 23);
    protect.setTooltip ("Below this frequency the sound stays clean. Turn it all the way down to saturate the lows too");
    automatic.setBounds (758, 38, 42, 23);
    automatic.setTooltip ("Keeps the volume the same while you turn up Drive. The number is the gain it is applying");
    satDriveKnob.setTitle ("Saturation Drive");
    bias.setTitle ("Saturation Bias");
    bias.setTooltip ("Pushes the wave to one side of the curve: more even harmonics");
    tone_.setTitle ("Saturation Tone");
    tone_.setTooltip ("Highest frequency the saturation adds. What the source already had above it passes untouched");
    dynamics.setTitle ("Saturation Dynamics");
    dynamics.setTooltip ("0 %: always the same saturation. 100 %: it follows the note, so soft notes and tails clean up");
    satMixKnob.setTitle ("Saturation Mix");
    satMixKnob.setTooltip ("Blends saturated and clean. They are time-aligned, so nothing cancels");
    output.setTitle ("Saturation Output");
    int i = 0;
    cutoff.setBounds (448, 66, 92, 124);
    for (auto* k : { &resonance, &drive, &envAmount, &keyTrack, &mix }) k->setBounds (540 + 63 * i++, 78, 63, 103);
    satDriveKnob.setBounds (448, 66, 92, 124);
    i = 0;
    for (auto* k : { &bias, &tone_, &dynamics, &satMixKnob, &output }) k->setBounds (540 + 63 * i++, 78, 63, 103);
    show (0);
}

void FilterPanel::show (int place)
{
    if (place == shown) return;
    shown = place;
    const bool filters = place < numFilters;
    if (filters)
    {
        // Los mismos mandos, apuntando al otro filtro
        const auto aim = [place] (Control& c, int param, int dest, const char* name) { c.setIndex (flt (place, param), dest == noDest ? noDest : filterDest (place, dest)); c.setTitle ("Filter " + juce::String (place + 1) + " " + name); };
        model.setIndex (flt (place, fltModel));
        model.setTitle ("Filter " + juce::String (place + 1) + " Model");
        aim (cutoff, fltCutoff, toCutoff, "Cutoff");
        aim (resonance, fltRes, toRes, "Resonance");
        aim (drive, fltDrive, toDrive, "Drive");
        aim (envAmount, fltEnv, toFilterEnv, "Env Amount");
        aim (keyTrack, fltKey, noDest, "Key Track");
        aim (morph, fltMorph, toFirstMorph, "Morph");
        aim (mix, fltMix, toFilterMix, "Mix");
        curve.show (place);
        seenModel = -1;
    }
    for (juce::Component* c : std::initializer_list<juce::Component*> { &model, &previousModel, &nextModel, &curve, &cutoff, &resonance, &drive, &envAmount, &keyTrack, &morph, &mix }) c->setVisible (filters);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &type, &bend, &protect, &automatic, &satDriveKnob, &bias, &tone_, &dynamics, &satMixKnob, &output }) c->setVisible (! filters);
    for (auto* n : nodes) n->tick();
    repaint();
}

/** Un modelo nuevo. Donde está el corte puede que no se oiga (un paso alto a 20 kHz, una vocal o un comb con todo abierto): va a un sitio desde el que empezar, y todo se deshace
    de una vez. Al ir probando uno detrás de otro, lo que ha movido el anterior no cuenta: cada uno parte de donde los dejó quien toca. */
void FilterPanel::pickModel (int m)
{
    if (shown >= numFilters) return;
    const int f = shown;
    const std::array<int, 4> ids { flt (f, fltCutoff), flt (f, fltRes), flt (f, fltMorph), flt (f, fltKey) };
    std::array<float, 4> now {};
    for (size_t i = 0; i < ids.size(); ++i) now[i] = shared.value (ids[i]);
    const bool untouched = trip.filter == f && now == trip.to;
    if (! untouched) trip.from = now;
    auto want = trip.from;

    const int before = shared.choice (flt (f, fltModel));
    const auto& info = modelInfo (m);
    const auto range = rangeOf (info.place);
    const float hz = pitchToHz (want[0]);
    const bool strange = hz < range.low * 0.99f || hz > range.high * 1.01f;
    if (strange) want[0] = hzToPitch (range.start);
    if (strange && info.place == Place::note) want[3] = 100.0f;         // si Cutoff es una nota, que siga al teclado
    if (want[1] < 5.0f && info.res > 0) want[1] = info.res;
    // Morph solo se queda si en los dos dice lo mismo
    const auto& old = modelInfo (before);
    if (untouched || old.morphs != info.morphs || juce::String (old.morph) != info.morph) want[2] = info.start;

    std::vector<std::pair<int, float>> values { { flt (f, fltModel), (float) m } };
    for (size_t i = 0; i < ids.size(); ++i) if (want[i] != now[i]) values.push_back ({ ids[i], want[i] });
    shared.synth.setMany (values, "Filter Model");
    trip.filter = f;
    for (size_t i = 0; i < ids.size(); ++i) trip.to[i] = shared.value (ids[i]);
}

PathNode* FilterPanel::nodeAt (juce::Point<int> p)
{
    for (auto* n : nodes) if (n->place != PathNode::saturation && n->getBounds().expanded (6, 8).contains (p)) return n;
    return nullptr;
}

/** Una letra que se lleva a otro sitio. Con Shift, en paralelo, va a los dos filtros. */
void FilterPanel::carry (int source, juce::Point<int> at, bool dropped)
{
    auto* target = nodeAt (at);
    for (auto* n : nodes) n->offered = ! dropped && n == target;
    carried = dropped ? -1 : source;
    carriedAt = at;
    if (dropped && target != nullptr)
    {
        const bool both = juce::ModifierKeys::currentModifiers.isShiftDown() && shared.choice (filterLink) == parallel && target->place != PathNode::straight;
        const int way = both ? throughBoth : target->place == PathNode::firstFilter ? throughFilter : target->place == PathNode::secondFilter ? throughSecond : direct;
        if (way != shared.choice (routeParamOf (source)))
        {
            // Si se lleva a un filtro apagado, es para usarlo: se enciende con ella
            std::vector<std::pair<int, float>> values { { routeParamOf (source), (float) way } };
            if (target->place != PathNode::straight && ! target->isOn()) values.push_back ({ flt (target->place, fltOn), 1.0f });
            shared.synth.setMany (values, sourceTitle (source) + " Route");
        }
    }
    for (auto* n : nodes) n->tick();
    repaint();
}

/** Mientras se arrastra un LFO o una envolvente: parado un momento encima de un sitio que no se ve, se abre, para poder soltarlo en uno de sus mandos. */
void FilterPanel::waitOver (juce::Point<int> p)
{
    const PathNode* over = nullptr;
    for (auto* n : nodes) if (n->place != PathNode::straight && n->place != shown && n->getBounds().contains (p)) over = n;
    const auto now = juce::Time::getMillisecondCounter();
    if (over != waiting) { waiting = over; waitingSince = now; }
    else if (over != nullptr && now - waitingSince > 350) { show (over->place); waiting = nullptr; }
}

void FilterPanel::drawStill (juce::Image& image, juce::Graphics&, float scale, juce::Point<float> at) const
{
    panel (image, scale, juce::Rectangle<float> (width, height) + at);
    screen (image, scale, curve.getBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (17.0f) + at);
}

void FilterPanel::paint (juce::Graphics& g)
{
    // El camino: qué va detrás de qué. El de la fuente elegida, más grueso
    const bool apart = shared.choice (filterLink) == parallel;
    const unsigned lit = shared.focus >= 0 ? pathOf (shared.choice (routeParamOf (shared.focus)), apart) : 0u;
    const auto edge = [this] (int i, bool right) { const auto b = nodes[i]->getBounds().toFloat(); return juce::Point<float> (right ? b.getRight() : b.getX(), b.getCentreY()); };
    const auto wire = [&g] (const juce::Path& p, bool strong) { g.setColour (strong ? tone::ember : tone::line); g.strokePath (p, juce::PathStrokeType (strong ? 2.4f : 1.3f, juce::PathStrokeType::curved)); };
    const auto arrow = [&g] (juce::Point<float> tip, bool strong, float way = 1.0f)
    {
        const float size = strong ? 5.5f : 4.5f;
        juce::Path p;
        p.addTriangle (tip.x, tip.y, tip.x - way * size * 1.5f, tip.y - size, tip.x - way * size * 1.5f, tip.y + size);
        g.setColour (strong ? tone::ember : tone::line);
        g.fillPath (p);
    };
    const auto a = edge (0, true), b = edge (1, false), c = edge (1, true), d = edge (2, false), e = edge (2, true), straight = edge (3, false);
    const juce::Point<float> out (494.0f, e.y);
    const auto straightLine = [] (juce::Point<float> x, juce::Point<float> y) { juce::Path p; p.startNewSubPath (x); p.lineTo (y); return p; };
    for (int pass = 0; pass < 2; ++pass)
    {
        const bool strong = pass == 1;
        const auto draw = [&] (const juce::Path& p, bool on) { if (on == strong) wire (p, strong); };
        if (apart)
        {
            // En paralelo, lo del primero pasa por debajo del segundo
            juce::Path under;
            under.startNewSubPath (a);
            under.lineTo (a.x + 7.0f, a.y);
            under.lineTo (a.x + 12.0f, 34.0f);
            under.lineTo (d.x - 18.0f, 34.0f);
            under.lineTo (d.x - 13.0f, d.y);
            draw (under, (lit & 1u) != 0);
            draw (straightLine (c, d), (lit & 2u) != 0);
        }
        else
        {
            draw (straightLine (a, b), (lit & 1u) != 0);
            draw (straightLine (c, d), (lit & 2u) != 0);
        }
        draw (straightLine (e, out.translated (-14.0f, 0.0f)), (lit & 4u) != 0);
        draw (straightLine (straight, out.translated (14.0f, 0.0f)), (lit & 8u) != 0);
    }
    if (! apart) arrow (b, (lit & 1u) != 0);
    arrow (d, (lit & 4u) != 0);
    arrow (out.translated (-13.0f, 0.0f), (lit & 4u) != 0);
    arrow (out.translated (13.0f, 0.0f), (lit & 8u) != 0, -1.0f);
    g.setFont (font (g, 12.0f));
    g.setColour (tone::text);
    g.drawText ("Out", juce::Rectangle<float> (26.0f, 20.0f).withCentre (out), juce::Justification::centred, false);

    if (shown == PathNode::saturation)
    {
        const bool on = shared.value (satAuto) > 0.5f;
        g.setColour (tone::text.withAlpha (shared.value (satOn) > 0.5f ? 1.0f : 0.45f));
        g.setFont (font (g, 12.0f));
        const float t = bend.getTrim();
        g.drawText (on ? (t < -0.05f ? minus : juce::String()) + juce::String (std::abs (t), 1) + " dB" : juce::String ("Off"), juce::Rectangle<float> (804.0f, 38.0f, 50.0f, 23.0f), juce::Justification::centredLeft, false);
    }
}

/** La letra que se lleva, encima de todo. */
void FilterPanel::paintOverChildren (juce::Graphics& g)
{
    if (carried < 0) return;
    const auto box = juce::Rectangle<float> (18.0f, 18.0f).withCentre (carriedAt.toFloat());
    g.setColour (tone::groove);
    g.fillRoundedRectangle (box, 3.5f);
    g.setColour (tone::amber);
    g.drawRoundedRectangle (box, 3.5f, 1.4f);
    g.setColour (tone::light);
    g.setFont (font (g, 12.0f, true));
    g.drawText (sourceLetter (carried), box, juce::Justification::centred, false);
}

void FilterPanel::tick (Listener& listener, bool heard)
{
    for (auto* n : nodes) n->tick();
    unsigned ways = 0;
    for (int s = 0; s < numSources_; ++s) ways = ways * 4 + (unsigned) shared.choice (routeParamOf (s));
    const int link_ = shared.choice (filterLink);
    if (std::exchange (seenFocus, shared.focus) != shared.focus || std::exchange (seenRoutes, ways) != ways || std::exchange (seenLink, link_) != link_) repaint (0, 0, getWidth(), 38);

    const auto dim = [] (float alpha, std::initializer_list<juce::Component*> parts) { for (auto* c : parts) if (c->getAlpha() != alpha) c->setAlpha (alpha); };
    if (shown < numFilters)
    {
        // Morph hace una cosa en cada modelo: se llama por ella
        if (const int m = shared.choice (flt (shown, fltModel)); m != seenModel)
        {
            seenModel = m;
            const auto& info = modelInfo (m);
            morph.setName (info.morph);
            morph.setTitle ("Filter " + juce::String (shown + 1) + " " + info.morph);
            morph.setTooltip (info.help);
            model.setTooltip (juce::String (familyName (info.family)) + ". " + familyHelp (info.family));
            cutoff.setTooltip (info.place == Place::room ? "The lower, the bigger the room" : info.place == Place::note ? "A note: with Key Track at 100 % it follows the keyboard" : "");
            morph.repaint();
        }
        dim (shared.value (flt (shown, fltOn)) > 0.5f ? 1.0f : 0.42f, { &cutoff, &resonance, &drive, &envAmount, &keyTrack, &morph, &mix, &model, &previousModel, &nextModel });
        curve.tick (listener, heard);
        return;
    }
    dim (shared.value (satOn) > 0.5f ? 1.0f : 0.42f, { &type, &protect, &automatic, &satDriveKnob, &bias, &tone_, &dynamics, &satMixKnob, &output });
    bend.tick (listener, heard);
    if (const int now = shared.value (satAuto) > 0.5f ? juce::roundToInt (bend.getTrim() * 10.0f) + (shared.value (satOn) > 0.5f ? 2000 : 0) : 5000; now != seenTrim) { seenTrim = now; repaint (800, 36, 60, 28); }
}
}
