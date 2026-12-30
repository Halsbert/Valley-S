#include "OriginEffects.h"
#include "UI/DeviceRack.h"

#include <complex>

namespace valley::origin2::ui
{
using namespace faces;

namespace
{
    const juce::String minus = juce::String::charToString ((juce::juce_wchar) 0x2212);
    constexpr float spectrumFloor = -90.0f, eqReach = 21.0f, tau = juce::MathConstants<float>::twoPi;

    juce::String decibels (float gain)
    {
        const float db = juce::Decibels::gainToDecibels (gain, -90.0f);
        return db <= -89.0f ? minus + "inf dB" : (db < -0.05f ? minus : juce::String()) + juce::String (std::abs (db), 1) + " dB";
    }
    juce::String signedDb (float db)            { return (db > 0.05f ? "+" : db < -0.05f ? minus : juce::String()) + juce::String (std::abs (db), 1) + " dB"; }
    constexpr const char* moduleTip = "Click to edit. Drag to change the order, or to the other lane. Right-click for more";
    float meterY (float gain)                   { return juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (gain, -60.0f) / 48.0f); }
    float topOf (juce::Rectangle<float> r, float v, float low, float high)      { return juce::jmap (juce::jlimit (low, high, v), low, high, r.getBottom(), r.getY()); }
}

int fxDestOf (int i)
{
    for (int d = 0; d < (int) std::size (fxDestParams); ++d) if (fxDestParams[d] == i) return toFx + d;
    return noDest;
}

float fxNow (const Shared& s, int i)
{
    const float v = s.value (fxp (i));
    const int d = fxDestOf (i);
    if (d == noDest || s.offset[(size_t) d] == 0.0f) return v;
    const auto range = Range::of (params()[(size_t) fxp (i)]);
    return range.from (range.to (v) + s.offset[(size_t) d]);
}

//==============================================================================
FxModule::FxModule (Shared& s, int k)  : kind (k), shared (s), power (s, fxp (fxOnParam[k]), juce::String (fxName (k)) + " On")
{
    setName (fxName (k));
    setTitle (fxName (k));
    setTooltip (moduleTip);
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    addAndMakeVisible (power);
}

/** Con muchos efectos en la fila no cabe todo seguido: el nombre arriba, y debajo el piloto y los medidores. */
void FxModule::resized()        { power.setBounds (isTight() ? juce::Rectangle<int> (3, getHeight() - 17, 16, 16) : juce::Rectangle<int> (4, (getHeight() - 20) / 2, 20, 20)); }

void FxModule::tick()
{
    const auto& view = shared.synth.getView().fx;
    if (kind >= fxInsert)
        if (const auto name = shared.synth.getFxName (kind); name != getName()) { setName (name); setTitle (name); setTooltip (name + ". " + moduleTip); power.setTitle (name + " On"); repaint(); }
    const float a = meterY (view.before[kind].load (std::memory_order_relaxed)), b = meterY (view.after[kind].load (std::memory_order_relaxed));
    const int now = (isOn() ? 1 : 0) | (chosen && chosen() ? 2 : 0) | (shared.carried != noSource ? 4 : 0) | (shared.carriedOver == getDest() ? 8 : 0);
    if (std::abs (a - in) > 0.01f || std::abs (b - out) > 0.01f || now != seen || shared.version != seenVersion) { in = a; out = b; seen = now; seenVersion = shared.version; repaint(); }
}

void FxModule::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    const bool picked = chosen && chosen(), on = isOn();
    plate (g, r, picked, isMouseOver (true));
    if (shared.carried != noSource)
    {
        const bool over = shared.carriedOver == getDest();
        g.setColour (tone::amber.withAlpha (over ? 0.75f : 0.35f));
        g.fillRoundedRectangle (r.reduced (1.0f), 3.5f);
        g.setColour (tone::ember.withAlpha (over ? 1.0f : 0.55f));
        g.drawRoundedRectangle (r.reduced (0.6f), 3.5f, over ? 1.8f : 1.0f);
    }
    g.setColour (tone::text.withAlpha (on ? 1.0f : 0.72f));
    const bool tight = isTight();
    auto f = font (g, tight ? 11.5f : 12.5f, picked);
    const auto words = tight ? r.reduced (5.0f, 0).withHeight (18.0f) : r.withTrimmedLeft (28.0f).withTrimmedRight (18.0f);
    if (const float wide = widthOf (f, getName()); wide > words.getWidth()) f = f.withHorizontalScale (juce::jmax (0.8f, words.getWidth() / wide));
    g.setFont (f);
    g.drawText (getName(), words, juce::Justification::centredLeft, true);
    // Lo que entra y lo que sale
    for (int side = 0; side < 2 && tight; ++side)
    {
        const juce::Rectangle<float> bar (r.getX() + 24.0f, r.getBottom() - 13.0f + 5.0f * (float) side, r.getWidth() - 31.0f, 3.0f);
        g.setColour (tone::groove.withAlpha (on ? 1.0f : 0.35f));
        g.fillRect (bar);
        g.setColour (side == 0 ? tone::trace : picked ? tone::ember : tone::amber);
        g.fillRect (bar.withWidth (bar.getWidth() * (side == 0 ? in : out)));
    }
    for (int side = 0; side < 2 && ! tight; ++side)
    {
        const juce::Rectangle<float> bar (r.getRight() - 15.0f + 6.0f * (float) side, r.getY() + 6.0f, 4.0f, r.getHeight() - 12.0f);
        g.setColour (tone::groove.withAlpha (on ? 1.0f : 0.35f));
        g.fillRect (bar);
        const float v = side == 0 ? in : out;
        g.setColour (side == 0 ? tone::trace : picked ? tone::ember : tone::amber);
        g.fillRect (bar.withTop (bar.getBottom() - bar.getHeight() * v));
    }
    if (hasKeyboardFocus (false)) focusRing (g, r);
}

void FxModule::mouseDown (const juce::MouseEvent& e)
{
    carrying = false;
    if (onPick) onPick();
    if (e.mods.isPopupMenu() && onMenu) onMenu();
}

void FxModule::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() || (! carrying && e.getDistanceFromDragStart() < 6)) return;
    carrying = true;
    if (onCarry) onCarry (e.getEventRelativeTo (getParentComponent()).getPosition(), false);
}

void FxModule::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (carrying, false) && onCarry) onCarry (e.getEventRelativeTo (getParentComponent()).getPosition(), true);
}

bool FxModule::keyPressed (const juce::KeyPress& k)
{
    if (k == juce::KeyPress::returnKey) { if (onPick) onPick(); return true; }
    if (k.getKeyCode() == juce::KeyPress::F10Key && k.getModifiers().isShiftDown()) { if (onMenu) onMenu(); return true; }
    if (kind >= fxInsert && (k.isKeyCode (juce::KeyPress::deleteKey) || k.isKeyCode (juce::KeyPress::backspaceKey))) { if (onDelete) onDelete(); return true; }
    const int x = k == juce::KeyPress::rightKey ? 1 : k == juce::KeyPress::leftKey ? -1 : 0, y = k == juce::KeyPress::downKey ? 1 : k == juce::KeyPress::upKey ? -1 : 0;
    if (x == 0 && y == 0) return false;
    if (onMove) onMove (x, y);
    return true;
}

std::unique_ptr<juce::AccessibilityHandler> FxModule::createAccessibilityHandler()
{
    struct Handler final  : public juce::AccessibilityHandler
    {
        explicit Handler (FxModule& m)  : AccessibilityHandler (m, juce::AccessibilityRole::radioButton, juce::AccessibilityActions().addAction (juce::AccessibilityActionType::press, [&m] { if (m.onPick) m.onPick(); })), module (m) {}
        juce::AccessibleState getCurrentState() const override
        {
            const auto state = AccessibilityHandler::getCurrentState().withCheckable();
            return module.chosen && module.chosen() ? state.withChecked() : state;
        }
        juce::String getTitle() const override      { return module.shared.synth.getFxName (module.kind) + (module.isOn() ? ", on" : ", off") + ", lane " + (module.shared.choice (fxp (fxLane + module.kind)) == 1 ? "B" : "A"); }
        FxModule& module;
    };
    return std::make_unique<Handler> (*this);
}

//==============================================================================
FxScreen::FxScreen (Shared& s)  : shared (s)        { seen.fill (-1.0e9f); }

void FxScreen::show (int k)
{
    kind = k;
    over = -1;
    endGesture();
    seen.fill (-1.0e9f);
    bars.clear();
    static const char* const tips[] = { "Drag the lines to set the range that gets driven. Drag the curve up for more drive", "Drag a point: sideways for frequency, up for gain. Mouse wheel for Q", "Drag the lines to move the splits, and each band up or down for its gain", "",
                                        "Drag the point: sideways for the center, up for feedback", "Drag the top of the echo: up for feedback, sideways for time when Sync is off", "Drag the first point up for a longer decay, and the second sideways for damping" };
    setTooltip (tips[k]);
    setTitle (juce::String (fxName (k)) + " Display");
    repaint();
}

std::vector<FxScreen::Handle> FxScreen::handles() const
{
    std::vector<Handle> list;
    const auto band = bandArea();
    const auto xOf = [&] (int p) { return juce::jlimit (band.getX() + 5.0f, band.getRight() - 5.0f, hzToX (pitchToHz (knob (p)), band.getX(), band.getWidth())); };
    const float perDb = 2.0f * eqReach / band.getHeight();
    switch (kind)
    {
        case fxDrive:
            list.push_back ({ { xOf (drvLow), band.getY() + 10.0f }, drvLow, -1, 0, true, {} });
            list.push_back ({ { xOf (drvTone), band.getY() + 10.0f }, drvTone, -1, 0, true, {} });
            break;
        case fxEq:
        {
            const auto y = [&] (float db) { return topOf (band, db, -eqReach, eqReach); };
            list.push_back ({ { xOf (eqCut), y (-15.0f) }, eqCut, -1, 0, false, "C" });
            list.push_back ({ { xOf (eqLowHz), y (knob (eqLowGain)) }, eqLowHz, eqLowGain, perDb, false, "L" });
            list.push_back ({ { xOf (eqOneHz), y (knob (eqOneGain)) }, eqOneHz, eqOneGain, perDb, false, "1", eqOneQ });
            list.push_back ({ { xOf (eqTwoHz), y (knob (eqTwoGain)) }, eqTwoHz, eqTwoGain, perDb, false, "2", eqTwoQ });
            list.push_back ({ { xOf (eqHighHz), y (knob (eqHighGain)) }, eqHighHz, eqHighGain, perDb, false, "H" });
            break;
        }
        case fxMultiband:
        {
            const float a = xOf (mbLowHz), b = xOf (mbHighHz);
            const float middles[] = { 0.5f * (band.getX() + a), 0.5f * (a + b), 0.5f * (b + band.getRight()) };
            for (int i = 0; i < 3; ++i) list.push_back ({ { middles[i], topOf (band, knob (mbLowGain + i), -24.0f, 24.0f) }, -1, mbLowGain + i, 48.0f / band.getHeight(), false, {} });
            list.push_back ({ { a, band.getY() + 10.0f }, mbLowHz, -1, 0, true, {} });
            list.push_back ({ { b, band.getY() + 10.0f }, mbHighHz, -1, 0, true, {} });
            break;
        }
        case fxPhaser:  list.push_back ({ { xOf (phaCentre), topOf (band.reduced (0, 12), knob (phaFeedback), -95.0f, 95.0f) }, phaCentre, phaFeedback, 190.0f / (band.getHeight() - 24.0f), false, {} }); break;
        case fxDelay:
        {
            const bool synced = knob (dlySync) > 0.5f;
            const float step = band.getWidth() / 7.0f;
            // Lo alto del segundo eco (el tercero en Ping-Pong, que es el siguiente por la izquierda): lo que sube es lo que se repite
            const int echo = shared.choice (fxp (dlyMode)) == 1 ? 3 : 2;
            list.push_back ({ { band.getX() + ((float) echo + 0.5f) * step, band.getCentreY() - echoHeight (echo) }, synced ? -1 : (int) dlyTime, dlyFeedback, 108.0f / (0.5f * band.getHeight()), false, {} });
            break;
        }
        case fxReverb:
            list.push_back ({ { hzToX (juce::jmax (320.0f, 1.4f * pitchToHz (knob (revLow))), band.getX(), band.getWidth()), band.getBottom() - 0.72f * band.getHeight() }, -1, revDecay, 0, false, {} });
            list.push_back ({ { xOf (revDamp), band.getBottom() - 0.72f * band.getHeight() * decayAt (pitchToHz (knob (revDamp))) / (0.001f * knob (revDecay)) }, revDamp, -1, 0, false, {} });
            list.push_back ({ { xOf (revLow), band.getY() + 10.0f }, revLow, -1, 0, true, {} });
            break;
        default: break;
    }
    return list;
}

/** Lo alto que se dibuja un eco: de 0 a −48 dB. */
float FxScreen::echoHeight (int echo) const
{
    const float gain = echo == 0 ? juce::jmin (1.0f, 2.0f - 0.02f * now (dlyMix)) : juce::jmin (1.0f, 0.02f * now (dlyMix)) * std::pow (0.0098f * now (dlyFeedback), (float) (echo - 1));
    return (0.5f * plot().getHeight() - 4.0f) * juce::jlimit (0.0f, 1.0f, 1.0f + juce::Decibels::gainToDecibels (gain, -60.0f) / 48.0f);
}

/** Lo que dura la reverb a esa frecuencia, en segundos: lo que pierde en cada vuelta, con la misma cuenta que el motor. */
float FxScreen::decayAt (float hz) const
{
    const float loop = 0.0466f * std::exp2 (0.02f * now (revSize) - 1.0f), d = 1.0f - std::exp (-tau * juce::jmin (pitchToHz (knob (revDamp)), 0.45f * (float) rate()) / (float) rate());
    const std::complex<float> z (std::cos (tau * hz / (float) rate()), -std::sin (tau * hz / (float) rate()));
    const float lost = -20.0f * std::log10 (std::abs (d / (1.0f - (1.0f - d) * z)));
    return 60.0f * loop / (60.0f * loop / (0.001f * now (revDecay)) + lost);
}

int FxScreen::find (juce::Point<float> p) const
{
    const auto list = handles();
    int best = -1;
    float nearest = 15.0f;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& h = list[(size_t) i];
        const float d = h.line ? juce::jmin (h.at.getDistanceFrom (p), bandArea().contains (p) ? std::abs (p.x - h.at.x) * 2.2f : 99.0f) : h.at.getDistanceFrom (p);
        if (d < nearest) { nearest = d; best = i; }
    }
    if (best < 0 && kind == fxDrive && curveArea().contains (p)) return 100;       // la curva entera
    return best;
}

void FxScreen::mouseMove (const juce::MouseEvent& e)
{
    const int now_ = find (e.position);
    const auto list = handles();
    const bool side = now_ >= 0 && now_ < (int) list.size() && list[(size_t) now_].up < 0, tall = now_ == 100 || (now_ >= 0 && now_ < (int) list.size() && list[(size_t) now_].across < 0);
    setMouseCursor (now_ < 0 ? juce::MouseCursor::NormalCursor : side ? juce::MouseCursor::LeftRightResizeCursor : tall ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::DraggingHandCursor);
    if (now_ != over) { over = now_; repaint(); }
}

void FxScreen::mouseDown (const juce::MouseEvent& e)
{
    endGesture();
    if (e.mods.isPopupMenu()) return;
    held = find (e.position);
    if (held < 0) return;
    Handle h;
    if (held == 100) h.up = drvAmount;
    else h = handles()[(size_t) held];
    if (h.across >= 0) { across = std::make_unique<Link> (shared.audio, shared.synth, fxp (h.across)); across->begin(); startAcross = across->spec().unit == fx::Unit::pitch ? across->value() : across->normalised(); }
    if (h.up >= 0) { upward = std::make_unique<Link> (shared.audio, shared.synth, fxp (h.up)); upward->begin (across == nullptr); startUp = h.perPoint > 0 ? upward->value() : upward->normalised(); }
    from = e.position;
    fine = e.mods.isShiftDown();
    repaint();
}

void FxScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (across == nullptr && upward == nullptr) return;
    const auto list = handles();
    const float perPoint = held < (int) list.size() ? list[(size_t) held].perPoint : 0.0f;
    if (e.mods.isShiftDown() != fine)
    {
        fine = ! fine;
        from = e.position;
        if (across != nullptr) startAcross = across->spec().unit == fx::Unit::pitch ? across->value() : across->normalised();
        if (upward != nullptr) startUp = perPoint > 0 ? upward->value() : upward->normalised();
    }
    const float k = fine ? 0.1f : 1.0f, dx = (e.position.x - from.x) * k, dy = (from.y - e.position.y) * k;
    if (across != nullptr)
    {
        // Las frecuencias van con el ratón, por octavas
        if (const auto& s = across->spec(); s.unit == fx::Unit::pitch) across->move (juce::jlimit (s.min, s.max, startAcross + 12.0f * std::log2 (1000.0f) * dx / bandArea().getWidth()));
        else across->moveNormalised (juce::jlimit (0.0f, 1.0f, startAcross + dx / bandArea().getWidth()));
    }
    if (upward != nullptr)
    {
        const auto& s = upward->spec();
        if (perPoint > 0) upward->move (juce::jlimit (s.min, s.max, startUp + dy * perPoint));
        else upward->moveNormalised (juce::jlimit (0.0f, 1.0f, startUp + dy / 190.0f));
    }
}

void FxScreen::mouseUp (const juce::MouseEvent&)    { endGesture(); }

void FxScreen::endGesture()
{
    if (across != nullptr) across->end();
    if (upward != nullptr) upward->end();
    across.reset();
    upward.reset();
    if (std::exchange (held, -1) != -1) repaint();
}

void FxScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int h = find (e.position);
    const auto list = handles();
    if (h < 0) return;
    endGesture();
    std::vector<std::pair<int, float>> values;
    const auto back = [&] (int p) { if (p >= 0) values.push_back ({ fxp (p), params()[(size_t) fxp (p)].def }); };
    if (h == 100) back (drvAmount);
    else for (int p : { list[(size_t) h].across, list[(size_t) h].up, list[(size_t) h].wheel }) back (p);
    shared.synth.setMany (values, "Reset " + juce::String (fxName (kind)));
}

void FxScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const int h = find (e.position);
    const auto list = handles();
    if (h < 0 || h >= (int) list.size() || list[(size_t) h].wheel < 0 || w.deltaY == 0) return;
    const int p = fxp (list[(size_t) h].wheel);
    const auto& s = params()[(size_t) p];
    // Un giro seguido es un paso de deshacer
    const auto t = juce::Time::getMillisecondCounter();
    shared.synth.setMany ({ { p, juce::jlimit (s.min, s.max, shared.value (p) * std::exp2 ((w.isReversed ? -1.0f : 1.0f) * w.deltaY * (e.mods.isShiftDown() ? 0.3f : 1.5f))) } }, "EQ Q", t - std::exchange (wheelAt, t) > 600);
}

void FxScreen::tick (Listener& listener, bool heard)
{
    bool changed = false;
    for (int i = 0; i < numFxParams; ++i)
        if (const float v = now (i); std::abs (v - seen[(size_t) i]) > 1.0e-4f * std::abs (v) + 1.0e-5f) { seen[(size_t) i] = v; changed = true; }
    const auto& view = shared.synth.getView().fx;
    const std::array<float, 8> live { kind == fxChorus ? view.turn[0].load() : 0.0f, kind == fxPhaser ? view.turn[1].load() : 0.0f, kind == fxMultiband ? view.bands[0].load() : 0.0f, kind == fxMultiband ? view.bands[1].load() : 0.0f,
                                      kind == fxMultiband ? view.bands[2].load() : 0.0f, kind == fxDrive ? view.trim.load() : 0.0f, kind == fxDrive ? view.before[fxDrive].load() : 0.0f, kind == fxDelay ? view.delaySeconds.load() : 0.0f };
    for (size_t i = 0; i < live.size(); ++i) if (std::abs (live[i] - seenView[i]) > 0.0015f) { seenView = live; changed = true; break; }

    if (! heard) listener.spectrum.fall (4.0f);
    if (kind == fxDrive || kind == fxEq || kind == fxMultiband || kind == fxPhaser)
    {
        if (listener.spectrum.silent()) { if (! bars.empty()) { bars.clear(); changed = true; } }
        else
        {
            bars.resize (juce::jmax ((size_t) 40, (size_t) (bandArea().getWidth() / 2.0f)));
            for (size_t i = 0; i < bars.size(); ++i) bars[i] = juce::jmax (spectrumFloor, listener.spectrum.at (xToHz ((float) i / (float) (bars.size() - 1))));
            changed = true;
        }
    }
    if (changed) repaint();
}

//==============================================================================
void FxScreen::frequencyAxis (juce::Graphics& g, juce::Rectangle<float> r) const
{
    const bool narrow = r.getWidth() < 430.0f;
    for (int hz : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
    {
        if (narrow && hz != 20 && hz != 100 && hz != 1000 && hz != 10000) continue;
        axisText (g, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), juce::Rectangle<float> (36.0f, 14.0f).withCentre ({ juce::jlimit (r.getX() + 8.0f, r.getRight() - 9.0f, hzToX ((float) hz, r.getX(), r.getWidth())), r.getBottom() + 10.0f }), juce::Justification::centred);
    }
}

void FxScreen::frequencyGrid (juce::Graphics& g, juce::Rectangle<float> r) const
{
    g.setColour (tone::grid);
    for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) g.fillRect (hzToX ((float) hz, r.getX(), r.getWidth()), r.getY(), 0.8f, r.getHeight());
}

/** Lo medido: la salida del instrumento, en su propia escala. */
void FxScreen::paintSpectrum (juce::Graphics& g, juce::Rectangle<float> r) const
{
    if (! bars.empty())
    {
        juce::Path p;
        p.startNewSubPath (r.getBottomLeft());
        for (size_t i = 0; i < bars.size(); ++i)
            p.lineTo (r.getX() + r.getWidth() * (float) i / (float) (bars.size() - 1), r.getBottom() - r.getHeight() * juce::jlimit (0.0f, 1.0f, 1.0f - bars[i] / spectrumFloor));
        p.lineTo (r.getBottomRight());
        p.closeSubPath();
        g.setColour (tone::trace.withAlpha (0.20f));
        g.fillPath (p);
        g.setColour (tone::trace.withAlpha (0.36f));
        g.strokePath (p, juce::PathStrokeType (0.8f));
    }
    g.setFont (font (g, 11.0f));
    g.setColour (tone::faint);
    g.drawText ("Output  0 to " + minus + "90 dBFS", r.reduced (8.0f, 5.0f), kind == fxEq || kind == fxPhaser ? juce::Justification::topRight : juce::Justification::bottomRight, false);
}

void FxScreen::paintHandles (juce::Graphics& g) const
{
    const auto list = handles();
    const auto band = bandArea();
    const bool on = knob (fxOnParam[kind]) > 0.5f;
    for (int i = 0; i < (int) list.size(); ++i)
    {
        const auto& h = list[(size_t) i];
        const bool hot = i == over || i == held;
        const auto colour = on ? tone::amber : tone::faint;
        if (h.line)
        {
            g.setColour (colour.withAlpha (hot ? 1.0f : 0.75f));
            g.fillRect (h.at.x - (hot ? 1.0f : 0.6f), band.getY(), hot ? 2.0f : 1.2f, band.getHeight());
        }
        const bool letter = h.label.isNotEmpty();
        dot (g, h.at, letter ? (hot ? 9.0f : 7.5f) : hot ? 7.0f : 5.6f, colour, hot ? tone::light : juce::Colour (0xff4a2410), 1.6f);
        if (letter)
        {
            g.setFont (font (g, 10.5f, true));
            g.setColour (tone::groove);
            g.drawText (h.label, juce::Rectangle<float> (16.0f, 14.0f).withCentre (h.at), juce::Justification::centred, false);
        }
    }
}

void FxScreen::paint (juce::Graphics& g)
{
    switch (kind)
    {
        case fxDrive:     paintDrive (g); break;
        case fxEq:        paintEq (g); break;
        case fxMultiband: paintMultiband (g); break;
        case fxChorus:    paintChorus (g); break;
        case fxPhaser:    paintPhaser (g); break;
        case fxDelay:     paintDelay (g); break;
        case fxReverb:    paintReverb (g); break;
        default: break;
    }
}

void FxScreen::paintDrive (juce::Graphics& g)
{
    const auto r = curveArea(), band = bandArea();
    const bool on = knob (drvOn) > 0.5f;
    const auto bright = on ? tone::amber : tone::faint;
    constexpr float most = 1.05f;
    const auto place = [r] (float x, float y) { return juce::Point<float> (r.getCentreX() + x / most * r.getWidth() * 0.5f, juce::jlimit (r.getY() - 8.0f, r.getBottom() + 8.0f, r.getCentreY() - y / most * r.getHeight() * 0.5f)); };
    axisText (g, "+1", { 0.0f, place (0, 1).y - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    axisText (g, "0", { 0.0f, r.getCentreY() - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    axisText (g, minus + "1", { 0.0f, place (0, -1).y - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    axisText (g, "In", { r.getX(), r.getBottom() + 3.0f, r.getWidth(), 14.0f }, juce::Justification::centred);
    frequencyAxis (g, band);

    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, plot().reduced (0.8f));
    {
        juce::Graphics::ScopedSaveState inner (g);
        g.reduceClipRegion (r.getSmallestIntegerContainer());
        g.setColour (tone::grid);
        g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.2f);
        g.fillRect (r.getCentreX(), r.getY(), 1.2f, r.getHeight());
        for (float x : { -0.5f, 0.5f }) { g.fillRect (place (x, 0).x, r.getY(), 0.8f, r.getHeight()); g.fillRect (r.getX(), place (0, x).y, r.getWidth(), 0.8f); }
        dashed (g, curve (1, [&] (float t) { const float x = most * (2 * t - 1); return place (x, x); }), tone::faint.withAlpha (0.7f), 1.0f);
        // Sin nada sonando, lo que haría con un sonido a −12 dBFS
        const int type = shared.choice (fxp (drvType));
        const float level = seenView[6], gain = juce::Decibels::decibelsToGain (now (drvAmount)), size = level > 0.001f ? juce::Decibels::decibelsToGain (seenView[5]) * gain : Rack::matched (type, gain, 0.03f), mixed = 0.01f * now (drvMix);
        const auto path = [&] (float a, float b) { return curve (200, [&] (float t) { const float x = a + (b - a) * t; return place (x, x + mixed * (size * Rack::bend (type, x, gain) - x)); }); };
        const float reach = level > 0.001f ? juce::jmin (most, level) : most;
        if (reach < most) { g.setColour (tone::trace.withAlpha (0.45f)); g.strokePath (path (-most, most), juce::PathStrokeType (1.3f)); }
        if (on) glow (g, path (-reach, reach), bright, 2.0f, 4.0f); else dashed (g, path (-most, most), bright, 1.4f);
    }
    g.setColour (tone::grid.brighter (0.25f));
    g.fillRect (0.5f * (r.getRight() + band.getX()) - 0.5f, r.getY(), 1.0f, r.getHeight());

    juce::Graphics::ScopedSaveState inner (g);
    g.reduceClipRegion (band.getSmallestIntegerContainer());
    frequencyGrid (g, band);
    paintSpectrum (g, band);
    const float lowHz = pitchToHz (knob (drvLow)), highHz = pitchToHz (now (drvTone));
    const auto pass = curve (120, [&] (float t)
    {
        const float hz = xToHz (t), x = lowHz / hz, y = hz / highHz;
        return juce::Point<float> (band.getX() + t * band.getWidth(), band.getBottom() - 1.0f - (band.getHeight() - 34.0f) / std::sqrt ((1.0f + x * x * x * x) * (1.0f + y * y * y * y)));
    });
    fillUnder (g, pass, band.getBottom(), band.getY(), bright.withAlpha (0.26f), bright.withAlpha (0.04f));
    if (on) line (g, pass, bright, 1.6f); else dashed (g, pass, bright, 1.2f);
    paintHandles (g);
    const auto list = handles();
    const float a = list[0].at.x, b = list[1].at.x;
    g.setFont (font (g, 11.0f));
    g.setColour (tone::faint);
    if (a - band.getX() > 44.0f) g.drawText ("Clean", juce::Rectangle<float> (band.getX(), band.getY() + 3.0f, a - band.getX() - 10.0f, 14.0f), juce::Justification::centredRight, false);
    if (band.getRight() - b > 44.0f) g.drawText ("Clean", juce::Rectangle<float> (b + 10.0f, band.getY() + 3.0f, band.getRight() - b, 14.0f), juce::Justification::centredLeft, false);
    if (b - a > 74.0f) g.drawText ("Driven", juce::Rectangle<float> (a, band.getY() + 3.0f, b - a, 14.0f), juce::Justification::centred, false);
}

void FxScreen::paintEq (juce::Graphics& g)
{
    const auto r = plot();
    const auto y = [r] (float db) { return juce::jmap (db, -eqReach, eqReach, r.getBottom(), r.getY()); };
    for (int db = 18; db >= -18; db -= 6) axisText (g, (db > 0 ? "+" : db < 0 ? minus : juce::String()) + juce::String (std::abs (db)), { 0.0f, y ((float) db) - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    frequencyAxis (g, r);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    frequencyGrid (g, r);
    for (int db = 18; db >= -18; db -= 6) g.fillRect (r.getX(), y ((float) db), r.getWidth(), db == 0 ? 1.4f : 0.8f);
    paintSpectrum (g, r);
    std::array<float, numFxParams> set, live;
    bool moving = false;
    for (int i = 0; i < numFxParams; ++i) { set[(size_t) i] = knob (i); live[(size_t) i] = now (i); if (i >= eqOn && i <= eqHighGain) moving = moving || set[(size_t) i] != live[(size_t) i]; }
    const auto path = [&] (const std::array<float, numFxParams>& p) { return curve (260, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), juce::jlimit (r.getY() - 6.0f, r.getBottom() + 6.0f, y (Rack::eqGain (p.data(), xToHz (t), rate())))); }); };
    const bool on = knob (eqOn) > 0.5f;
    const auto colour = on ? tone::amber : tone::faint;
    const auto main = path (set);
    fillUnder (g, main, y (0.0f), r.getY(), colour.withAlpha (0.18f), colour.withAlpha (0.10f));
    if (on) glow (g, main, colour, 2.0f, 4.0f); else dashed (g, main, colour, 1.4f);
    if (on && moving) { g.setColour (tone::light.withAlpha (0.85f)); g.strokePath (path (live), juce::PathStrokeType (1.2f)); }
    paintHandles (g);
}

void FxScreen::paintMultiband (juce::Graphics& g)
{
    const auto r = plot();
    const auto y = [r] (float db) { return juce::jmap (db, -24.0f, 24.0f, r.getBottom(), r.getY()); };
    for (int db = 18; db >= -18; db -= 6) axisText (g, (db > 0 ? "+" : db < 0 ? minus : juce::String()) + juce::String (std::abs (db)), { 0.0f, y ((float) db) - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);
    frequencyAxis (g, r);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    frequencyGrid (g, r);
    for (int db = 18; db >= -18; db -= 6) g.fillRect (r.getX(), y ((float) db), r.getWidth(), db == 0 ? 1.4f : 0.8f);
    paintSpectrum (g, r);
    const auto list = handles();
    const bool on = knob (mbOn) > 0.5f;
    const float edges[] = { r.getX(), list[3].at.x, list[4].at.x, r.getRight() };
    static const char* const names[] = { "Low", "Mid", "High" };
    for (int b = 0; b < 3; ++b)
    {
        // Ámbar, la ganancia de la banda; en blanco, lo que el compresor le está subiendo o bajando desde ahí
        const juce::Rectangle<float> area (edges[b], r.getY(), edges[b + 1] - edges[b], r.getHeight());
        const float set = knob (mbLowGain + b), moved = on ? seenView[(size_t) (2 + b)] : 0.0f, a = y (set), c = y (juce::jlimit (-24.0f, 24.0f, set + moved));
        g.setColour ((on ? tone::amber : tone::faint).withAlpha (0.9f));
        g.fillRect (area.getX() + 2.0f, a - 1.0f, area.getWidth() - 4.0f, 2.0f);
        if (std::abs (moved) > 0.05f)
        {
            g.setColour (tone::trace.withAlpha (0.28f));
            g.fillRect (juce::Rectangle<float>::leftTopRightBottom (area.getX() + 2.0f, juce::jmin (a, c), area.getRight() - 2.0f, juce::jmax (a, c)));
            g.setColour (tone::trace);
            g.fillRect (area.getX() + 2.0f, c - 0.8f, area.getWidth() - 4.0f, 1.6f);
        }
        g.setFont (font (g, 11.0f));
        g.setColour (tone::faint);
        if (area.getWidth() > 34.0f) g.drawText (area.getWidth() > 92.0f && on ? juce::String (names[b]) + "  " + signedDb (moved) : juce::String (names[b]), area.withTrimmedTop (3.0f).withHeight (14.0f).reduced (9.0f, 0.0f), juce::Justification::centred, false);
    }
    paintHandles (g);
}

void FxScreen::paintChorus (juce::Graphics& g)
{
    const auto r = plot(), in = r.reduced (0.0f, 8.0f);
    const float base = now (choDelay), depth = 0.01f * now (choDepth) * juce::jmin (0.9f * base, 6.0f), spread = 0.0025f * now (choWidth);
    const float top = juce::jmax (4.0f, std::ceil ((base * 1.34f + depth) * 0.5f) * 2.0f);
    const auto y = [&] (float ms) { return juce::jmap (ms, 0.0f, top, in.getBottom(), in.getY()); };
    for (int i = 0; i <= 4; ++i) axisText (g, juce::String (top * (float) i * 0.25f, top < 8.0f ? 1 : 0), { 0.0f, y (top * (float) i * 0.25f) - 6.0f, 26.0f, 12.0f }, juce::Justification::centredRight);
    axisText (g, "Delay time of the three voices, in ms, over one cycle", { r.getX(), r.getBottom() + 3.0f, r.getWidth(), 14.0f }, juce::Justification::centred);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    g.setColour (tone::grid);
    for (int i = 0; i <= 4; ++i) g.fillRect (r.getX(), y (top * (float) i * 0.25f), r.getWidth(), 0.8f);
    for (int i = 1; i < 8; ++i) g.fillRect (r.getX() + r.getWidth() * (float) i / 8.0f, r.getY(), i == 4 ? 1.4f : 0.8f, r.getHeight());
    const bool on = knob (choOn) > 0.5f, heard = seenView[0] > 0 && on;
    const auto at = [&] (int side, int voice, float t) { return base * (1.0f + 0.17f * (float) voice) + depth * std::sin (tau * (t + (float) voice / 3.0f + (side == 1 ? spread : 0.0f))); };
    for (int side = 1; side >= 0; --side)
        for (int v = 0; v < 3; ++v)
        {
            const auto path = curve (160, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), y (at (side, v, t))); });
            const auto colour = ! on ? tone::faint : side == 0 ? tone::amber : tone::trace;
            if (on) line (g, path, colour.withAlpha (side == 0 ? 1.0f : 0.75f), side == 0 ? 1.8f : 1.2f); else dashed (g, path, colour, 1.1f);
        }
    if (heard)
    {
        const float x = r.getX() + seenView[0] * r.getWidth();
        g.setColour (tone::light.withAlpha (0.35f));
        g.fillRect (x - 0.5f, r.getY(), 1.0f, r.getHeight());
        for (int side = 0; side < 2; ++side) for (int v = 0; v < 3; ++v) dot (g, { x, y (at (side, v, seenView[0])) }, 3.6f, side == 0 ? tone::amber : tone::light, tone::groove, 1.2f);
    }
    g.setFont (font (g, 11.0f));
    g.setColour (on ? tone::amber : tone::faint);
    g.drawText ("Left", r.reduced (10.0f, 6.0f).removeFromTop (14.0f), juce::Justification::left, false);
    g.setColour (on ? tone::trace : tone::faint);
    g.drawText ("Right", r.reduced (10.0f, 6.0f).removeFromTop (14.0f).withTrimmedLeft (32.0f), juce::Justification::left, false);
}

void FxScreen::paintPhaser (juce::Graphics& g)
{
    const auto r = plot();
    const auto y = [r] (float db) { return juce::jmap (db, -36.0f, 15.0f, r.getBottom(), r.getY()); };
    for (int db = 12; db >= -36; db -= 12) axisText (g, (db > 0 ? "+" : db < 0 ? minus : juce::String()) + juce::String (std::abs (db)), { 0.0f, juce::jmin (y ((float) db) - 6.0f, r.getBottom() - 12.0f), 25.0f, 12.0f }, juce::Justification::centredRight);
    frequencyAxis (g, r);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    frequencyGrid (g, r);
    for (int db = 12; db >= -36; db -= 12) g.fillRect (r.getX(), y ((float) db), r.getWidth(), db == 0 ? 1.4f : 0.8f);
    paintSpectrum (g, r);
    static constexpr int counts[] = { 4, 6, 8, 12 };
    const int stages = counts[juce::jlimit (0, 3, shared.choice (fxp (phaStages)))];
    const float mixed = 0.01f * now (phaMix), back = 0.01f * knob (phaFeedback), keep = pitchToHz (knob (fxMono));
    const bool on = knob (phaOn) > 0.5f;
    // La respuesta de ahora mismo, con las mismas etapas que suenan
    const auto path = [&] (int side)
    {
        const float hz0 = juce::jmin (0.45f * (float) rate(), pitchToHz (now (phaCentre) + 0.30f * now (phaDepth) * std::sin (tau * (seenView[1] + (side == 1 ? 0.005f * knob (phaWidth) : 0.0f)))));
        const float t = std::tan (juce::MathConstants<float>::pi * hz0 / (float) rate()), a = (t - 1.0f) / (t + 1.0f);
        return curve (420, [&, a] (float s)
        {
            const float hz = xToHz (s), w = tau * hz / (float) rate();
            const std::complex<float> z (std::cos (w), -std::sin (w)), one = (a + z) / (1.0f + a * z), chain = std::pow (one, (float) stages), wet = chain / (1.0f - back * z * chain);
            const float q = keep / hz, high = 1.0f / std::sqrt (1.0f + std::pow (q, 8.0f));
            const float size = std::abs (1.0f + mixed * high * (wet - 1.0f));
            return juce::Point<float> (r.getX() + s * r.getWidth(), juce::jlimit (r.getY() - 6.0f, r.getBottom() + 6.0f, y (juce::Decibels::gainToDecibels (size, -80.0f))));
        });
    };
    if (on)
    {
        if (knob (phaWidth) > 0.5f) line (g, path (1), tone::trace.withAlpha (0.75f), 1.2f);
        glow (g, path (0), tone::amber, 1.8f, 4.0f);
    }
    else dashed (g, path (0), tone::faint, 1.3f);
    paintHandles (g);
    g.setFont (font (g, 11.0f));
    g.setColour (on ? tone::amber : tone::faint);
    g.drawText ("Left", r.reduced (10.0f, 6.0f).removeFromTop (14.0f), juce::Justification::left, false);
    g.setColour (on ? tone::trace : tone::faint);
    g.drawText ("Right", r.reduced (10.0f, 6.0f).removeFromTop (14.0f).withTrimmedLeft (32.0f), juce::Justification::left, false);
}

void FxScreen::paintDelay (juce::Graphics& g)
{
    const auto r = plot();
    const float step = r.getWidth() / 7.0f;
    const float seconds = seenView[7] > 0 ? seenView[7] : knob (dlySync) > 0.5f ? 0.0f : 0.001f * now (dlyTime);
    axisText (g, "L", { 0.0f, r.getY() + 0.25f * r.getHeight() - 6.0f, 24.0f, 12.0f }, juce::Justification::centredRight);
    axisText (g, "R", { 0.0f, r.getY() + 0.75f * r.getHeight() - 6.0f, 24.0f, 12.0f }, juce::Justification::centredRight);
    for (int i = 0; i < 7; ++i)
        axisText (g, i == 0 ? juce::String ("Note") : seconds <= 0 ? juce::String (i) + txt ("×") : seconds * (float) i < 1.0f ? juce::String (juce::roundToInt (seconds * (float) i * 1000.0f)) + " ms" : juce::String (seconds * (float) i, 2) + " s",
                  juce::Rectangle<float> (step, 14.0f).withCentre ({ r.getX() + ((float) i + 0.5f) * step, r.getBottom() + 10.0f }), juce::Justification::centred);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    g.setColour (tone::grid);
    for (int i = 0; i < 7; ++i) g.fillRect (r.getX() + ((float) i + 0.5f) * step, r.getY(), 0.8f, r.getHeight());
    g.fillRect (r.getX(), r.getCentreY(), r.getWidth(), 1.4f);
    const bool on = knob (dlyOn) > 0.5f, ping = shared.choice (fxp (dlyMode)) == 1;
    // Cada barra, su nivel
    for (int i = 0; i < 7; ++i)
    {
        const float x = r.getX() + ((float) i + 0.5f) * step;
        for (int side = 0; side < 2; ++side)
        {
            if (i > 0 && ping && (i + side) % 2 == 0) continue;
            const float h = echoHeight (i);
            const auto bar = juce::Rectangle<float> (13.0f, h).withCentre ({ x, 0 }).withY (side == 0 ? r.getCentreY() - h : r.getCentreY());
            g.setColour (i == 0 ? tone::trace.withAlpha (0.8f) : (on ? tone::amber : tone::faint).withAlpha (0.9f));
            g.fillRoundedRectangle (bar, 2.0f);
        }
    }
    paintHandles (g);
}

void FxScreen::paintReverb (juce::Graphics& g)
{
    const auto r = plot();
    const float decay = 0.001f * now (revDecay);
    const float top = decay / 0.72f;
    const auto y = [&] (float s) { return juce::jmap (s, 0.0f, top, r.getBottom(), r.getY()); };
    const float grid = [top] { for (float s : { 0.05f, 0.1f, 0.2f, 0.5f, 1.0f, 2.0f, 5.0f, 10.0f }) if (top / s <= 5.0f) return s; return 10.0f; }();
    for (float s = 0; s < top * 0.97f; s += grid) axisText (g, juce::String (s, grid < 0.1f ? 2 : grid < 1.0f ? 1 : 0) + " s", { 0.0f, juce::jmin (y (s) - 6.0f, r.getBottom() - 12.0f), 27.0f, 12.0f }, juce::Justification::centredRight);
    frequencyAxis (g, r);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    frequencyGrid (g, r);
    for (float s = grid; s < top; s += grid) g.fillRect (r.getX(), y (s), r.getWidth(), 0.8f);
    const bool on = knob (revOn) > 0.5f;
    const auto colour = on ? tone::amber : tone::faint;
    const auto path = curve (240, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), y (decayAt (xToHz (t)))); });
    fillUnder (g, path, r.getBottom(), r.getY(), colour.withAlpha (0.22f), colour.withAlpha (0.04f));
    if (on) glow (g, path, colour, 2.0f, 4.0f); else dashed (g, path, colour, 1.4f);
    // Lo que quita Low Cut
    const float cut = hzToX (pitchToHz (knob (revLow)), r.getX(), r.getWidth());
    g.setColour (tone::screen.withAlpha (0.72f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (r.getX(), r.getY(), cut, r.getBottom()));
    paintHandles (g);
    g.setFont (font (g, 11.0f));
    g.setColour (tone::faint);
    g.drawText ("Decay time by frequency", r.reduced (10.0f, 6.0f), juce::Justification::topRight, false);
    if (cut - r.getX() > 58.0f) g.drawText ("Low Cut", juce::Rectangle<float> (r.getX(), r.getY() + 3.0f, cut - r.getX() - 9.0f, 14.0f), juce::Justification::centredRight, false);
}

//==============================================================================
FxPage::FxPage (Shared& s, Listener& l)
    : add ("Add Effect", "Put any Valley effect or VST3 in the chain, up to four"), shared (s), listener (l), screen_ (s), inserts (s), level (s, fxp (fxParallel), "B Level", 52, toParallel), monoBelow (s, fxp (fxMono), "Mono Below", 78), tails (s, fxp (fxTails), "FX Tails", "Tails"), power (s, fxp (fxOnParam[0]), "Effect On")
{
    setInterceptsMouseClicks (false, true);
    seenPlaces.fill (-1);
    for (int k = 0; k < numFx; ++k)
    {
        auto* m = modules.add (new FxModule (s, k));
        m->onPick = [this, k] { show (k); };
        m->chosen = [this, k] { return shown == k; };
        m->onCarry = [this, k] (juce::Point<int> at, bool dropped)
        {
            carried = dropped ? -1 : k;
            carriedAt = at;
            if (dropped && at.y < stripHeight + 20) place (k, placeAt (at), at.y > (cell (0, 0).getBottom() + cell (0, 1).getY()) / 2 ? 1 : 0);
            layOut();
            repaint (0, 0, getWidth(), stripHeight + 40);
        };
        m->onMove = [this, k] (int places, int lanes)
        {
            const auto now = row();
            const int at = (int) (std::find (now.begin(), now.end(), k) - now.begin());
            place (k, juce::jlimit (0, (int) now.size() - 1, at + places), juce::jlimit (0, 1, laneOf (k) + lanes));
            layOut();
        };
        m->onMenu = [this, m, k] { moduleMenu (k).showMenuAsync (juce::PopupMenu::Options().withTargetComponent (m).withDeletionCheck (*m)); };
        m->onDelete = [this, k] { removeEffect (k - fxInsert); };
        addChildComponent (m);
    }
    add.textSize = 12.5f;
    add.setBounds (712, 6, 104, 25);
    add.onClick = [this] { openMenu (add); };
    addAndMakeVisible (add);
    inserts.onReplace = [this] (juce::Component& button) { openMenu (button, inserts.getShown()); };
    inserts.onRemove = [this] { removeEffect (inserts.getShown()); };
    inserts.setBounds (0, stripHeight + 4, 1092, 348);
    addChildComponent (inserts);
    level.setTooltip ("How much of the parallel lane is added to lane A");
    monoBelow.setTooltip ("Chorus and Phaser leave everything below this frequency untouched, and Delay and Reverb keep it in the center");
    tails.setTooltip ("On: echoes and reverb ring out when you switch them off. Off: they stop at once");
    level.setBounds (906, 95, 122, 24);
    monoBelow.setBounds (858, 7, 146, 23);
    tails.setBounds (1022, 7, 56, 23);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &level, &monoBelow, &tails, &power, &screen_ }) addAndMakeVisible (c);
    power.setBounds (10, stripHeight + 13, 24, 24);
    screen_.setBounds (8, stripHeight + 4 + 42, 640, 298);

    // Los mandos de cada uno
    const int top = stripHeight + 4;
    const auto add = [this] (int k, Control* c, juce::Rectangle<int> r) { owned.add (c); controls[(size_t) k].push_back (c); c->setBounds (r); addChildComponent (c); return c; };
    const auto title = [] (int k, const char* name) { return juce::String (fxName (k)) + " " + name; };
    const auto knob = [&] (int k, int param, const char* name, int column, float row, const char* tip = "")
    {
        auto* c = new Knob (s, fxp (param), name, fxDestOf (param), 46.0f, true);
        c->setTitle (title (k, name));
        c->setTooltip (tip);
        const auto unit = c->spec().unit;
        if (unit == fx::Unit::bipolar || (unit == fx::Unit::dB && c->spec().min < 0)) c->from = juce::jlimit (0.0f, 1.0f, -c->spec().min / (c->spec().max - c->spec().min));
        return add (k, c, { 662 + 84 * column, top + 62 + juce::roundToInt (134.0f * row), 84, 112 });
    };
    const auto segments = [&] (int k, int param, const char* name, juce::StringArray labels, int x, int w) { return add (k, new Segments (s, fxp (param), title (k, name), labels), { x, top + 9, w, 24 }); };

    segments (fxDrive, drvType, "Type", { "Tube", "Soft", "Hard", "Fold" }, 664, 236)->setTooltip ("Tube: asymmetric and warm. Soft: rounds the peaks. Hard: cuts them flat. Fold: the wave folds back on itself");
    knob (fxDrive, drvAmount, "Drive", 0, 0.4f, "The volume stays the same while you turn it up");
    knob (fxDrive, drvLow, "Protect", 1, 0.4f, "Below this frequency the sound stays clean");
    knob (fxDrive, drvTone, "Tone", 2, 0.4f, "Highest frequency the drive adds");
    knob (fxDrive, drvMix, "Mix", 3, 0.4f, "Driven and clean are time-aligned, so nothing cancels");
    knob (fxDrive, drvOutput, "Output", 4, 0.4f);

    static constexpr int rows[][3] = { { eqCut, -1, -1 }, { eqLowHz, eqLowGain, -1 }, { eqOneHz, eqOneGain, eqOneQ }, { eqTwoHz, eqTwoGain, eqTwoQ }, { eqHighHz, eqHighGain, -1 } };
    static const char* const bandNames[] = { "Low Cut", "Low Shelf", "Mid 1", "Mid 2", "High Shelf" };
    for (int i = 0; i < 5; ++i)
        for (int j = 0; j < 3; ++j)
            if (const int p = rows[i][j]; p >= 0)
            {
                auto* b = new Box (s, fxp (p), {}, 0, fxDestOf (p));
                static const char* const what[] = { "Freq", "Gain", "Q" };
                b->setTitle ("EQ " + juce::String (bandNames[i]) + " " + what[j]);
                b->setBounds (0, 0, 10, 10);
                add (fxEq, b, { 746 + 114 * j, top + 78 + 46 * i, 104, 26 });
            }

    knob (fxMultiband, mbDown, "Down", 0, 0, "Turns down what is above the threshold, in each band");
    knob (fxMultiband, mbUp, "Up", 1, 0, "Brings up what is quiet, in each band");
    knob (fxMultiband, mbTime, "Time", 2, 0, "Speed of the compressors. Lower is faster");
    knob (fxMultiband, mbMix, "Mix", 3, 0);
    knob (fxMultiband, mbLowGain, "Low Gain", 0, 1);
    knob (fxMultiband, mbMidGain, "Mid Gain", 1, 1);
    knob (fxMultiband, mbHighGain, "High Gain", 2, 1);
    knob (fxMultiband, mbLowHz, "Low Split", 3, 1);
    knob (fxMultiband, mbHighHz, "High Split", 4, 1);

    knob (fxChorus, choRate, "Rate", 0, 0);
    knob (fxChorus, choDepth, "Depth", 1, 0);
    knob (fxChorus, choMix, "Mix", 2, 0);
    knob (fxChorus, choDelay, "Delay", 0, 1, "Average delay of the three voices. Short for a flanger, long for an ensemble");
    knob (fxChorus, choFeedback, "Feedback", 1, 1);
    knob (fxChorus, choWidth, "Width", 2, 1);

    segments (fxPhaser, phaStages, "Stages", { "4", "6", "8", "12" }, 724, 168)->setTooltip ("Every two stages add a notch");
    knob (fxPhaser, phaRate, "Rate", 0, 0);
    knob (fxPhaser, phaDepth, "Depth", 1, 0);
    knob (fxPhaser, phaMix, "Mix", 2, 0);
    knob (fxPhaser, phaCentre, "Center", 0, 1);
    knob (fxPhaser, phaFeedback, "Feedback", 1, 1);
    knob (fxPhaser, phaWidth, "Width", 2, 1);

    segments (fxDelay, dlyMode, "Mode", { "Stereo", "Ping-Pong" }, 664, 158);
    add (fxDelay, new Switch (s, fxp (dlySync), "Delay Sync", "Sync"), { 836, top + 9, 54, 24 });
    delayBeats = add (fxDelay, new Choice (s, fxp (dlyBeats), "Delay Division"), { 900, top + 9, 112, 24 });
    delayTime = knob (fxDelay, dlyTime, "Time", 0, 0, "Turn off Sync to set it in milliseconds");
    knob (fxDelay, dlyFeedback, "Feedback", 1, 0);
    knob (fxDelay, dlyMix, "Mix", 2, 0);
    knob (fxDelay, dlyLow, "Low Cut", 0, 1, "Each repeat loses a little more of the lows");
    knob (fxDelay, dlyHigh, "High Cut", 1, 1, "Each repeat gets a little darker");

    knob (fxReverb, revDecay, "Decay", 0, 0, "Time to fall by 60 dB");
    knob (fxReverb, revSize, "Size", 1, 0);
    knob (fxReverb, revPre, "Pre-Delay", 2, 0);
    knob (fxReverb, revMix, "Mix", 3, 0);
    knob (fxReverb, revLow, "Low Cut", 0, 1);
    knob (fxReverb, revDamp, "Damping", 1, 1, "Above this frequency the tail dies away faster");
    knob (fxReverb, revWidth, "Width", 2, 1);
    setSize (1092, 492);
    layOut();
    show (fxDrive);
}

/** Los siete de siempre van holgados; con los que se metan, más juntos, para que quepan todos. */
juce::Rectangle<int> FxPage::cell (int position, int lane) const
{
    const int pitch = juce::jmin (118, 829 / juce::jmax (1, (int) row().size()));
    return { 74 + pitch * position, lane == 0 ? 40 : 90, pitch - (pitch < 100 ? 7 : 10), 34 };
}

int FxPage::placeAt (juce::Point<int> p) const
{
    return juce::jlimit (0, (int) row().size() - 1, (p.x - cell (0, 0).getX()) / (cell (1, 0).getX() - cell (0, 0).getX()));
}

std::vector<int> FxPage::row() const
{
    std::vector<int> list;
    for (int k : order()) if (modules[k] != nullptr ? modules[k]->isPresent() : k < fxInsert) list.push_back (k);
    return list;
}

std::array<int, numFx> FxPage::order() const
{
    std::array<float, numFxParams> p {};
    for (int i = 0; i < numFx; ++i) p[(size_t) (fxSlot + i)] = shared.value (fxp (fxSlot + i));
    return Rack::orderOf (p.data());
}

void FxPage::layOut()
{
    const auto now = row();
    for (int i = 0; i < (int) now.size(); ++i) modules[now[(size_t) i]]->setBounds (cell (i, laneOf (now[(size_t) i])));
    for (auto* m : modules) m->setVisible (m->isPresent());
}

void FxPage::place (int kind, int position, int lane)
{
    const auto was = row();
    std::vector<int> list;
    for (int k : was) if (k != kind) list.push_back (k);
    list.insert (list.begin() + juce::jlimit (0, (int) list.size(), position), kind);
    const bool moved = laneOf (kind) != lane || list != was;
    // Los sitios vacíos, detrás de todo
    for (int k : order()) if (std::find (list.begin(), list.end(), k) == list.end()) list.push_back (k);
    std::vector<std::pair<int, float>> values;
    for (int i = 0; i < numFx; ++i) values.push_back ({ fxp (fxSlot + i), (float) list[(size_t) i] });
    values.push_back ({ fxp (fxLane + kind), (float) lane });
    if (moved) shared.synth.setMany (values, "Move " + shared.synth.getFxName (kind));
}

juce::PopupMenu FxPage::moduleMenu (int kind)
{
    const auto safe = juce::Component::SafePointer<FxPage> (this);
    const auto act = [safe] (std::function<void (FxPage&)> f) { return [safe, f] { if (safe != nullptr) f (*safe); }; };
    juce::PopupMenu m;
    m.addSectionHeader (shared.synth.getFxName (kind));
    const bool on = modules[kind]->isOn();
    const int lane = laneOf (kind);
    m.addItem (on ? "Turn Off" : "Turn On", act ([kind, on] (FxPage& p) { faces::Link (p.shared.audio, p.shared.synth, fxp (fxOnParam[kind])).set (on ? 0.0f : 1.0f); }));
    m.addItem (lane == 0 ? "Move to Lane B" : "Move to Lane A", act ([kind, lane] (FxPage& p)
    {
        const auto now = p.row();
        p.place (kind, (int) (std::find (now.begin(), now.end(), kind) - now.begin()), 1 - lane);
        p.layOut();
    }));
    if (kind < fxInsert) return m;
    m.addSeparator();
    const int i = kind - fxInsert;
    if (auto* p = shared.synth.getInsert (i); dynamic_cast<te::ExternalPlugin*> (p) != nullptr && ! Origin2::isMissing (*p)) m.addItem ("Open Window", act ([i] (FxPage& x) { if (auto* q = x.shared.synth.getInsert (i)) q->showWindowExplicitly(); }));
    m.addItem ("Replace...", act ([kind, i] (FxPage& p) { p.openMenu (p.getModule (kind), i); }));
    m.addItem ("Remove", act ([i] (FxPage& p) { p.removeEffect (i); }));
    return m;
}

void FxPage::openMenu (juce::Component& target, int instead)
{
    const auto safe = juce::Component::SafePointer<FxPage> (this);
    showEffectMenu (shared.audio, target, [safe, instead] (const juce::String& type) { if (safe != nullptr) safe->addEffect (type, instead); },
                    [safe, instead] (const juce::PluginDescription& d) { if (safe != nullptr) safe->addEffect (d, instead); });
}

void FxPage::addEffect (const juce::String& type, int instead)
{
    juce::String error;
    const int i = shared.synth.addInsert (type, error, instead);
    added (i, error, false);
}

void FxPage::addEffect (const juce::PluginDescription& d, int instead)
{
    juce::String error;
    const int i = shared.synth.addInsert (d, error, instead);
    added (i, error, true);
}

void FxPage::added (int insert, const juce::String& error, bool openWindow)
{
    if (insert < 0) return shared.say (error);
    shared.refresh();
    layOut();
    show (fxInsert + insert);
    inserts.tick();
    if (openWindow) if (auto* p = shared.synth.getInsert (insert)) p->showWindowExplicitly();
    repaint();
}

void FxPage::removeEffect (int insert)
{
    if (insert < 0) return;
    shared.synth.removeInsert (insert);
    shared.refresh();
    layOut();
    show (fxDrive);
    repaint();
}

void FxPage::show (int kind)
{
    if (kind == shown || (kind >= fxInsert && ! modules[kind]->isPresent())) return;
    shown = kind;
    for (int k = 0; k < numFx; ++k) for (auto* c : controls[(size_t) k]) c->setVisible (k == kind);
    const bool inside = kind >= fxInsert;
    screen_.setVisible (! inside);
    if (! inside) screen_.show (kind);
    inserts.setVisible (inside);
    inserts.show (inside ? kind - fxInsert : -1);
    power.setIndex (fxp (fxOnParam[kind]));
    power.setTitle (shared.synth.getFxName (kind) + " On");
    for (auto* m : modules) m->tick();
    repaint();
}

void FxPage::waitOver (juce::Point<int> p)
{
    const FxModule* over = nullptr;
    for (auto* m : modules) if (m->isVisible() && m->kind != shown && m->getBounds().contains (p)) over = m;
    const auto now = juce::Time::getMillisecondCounter();
    if (over != waiting) { waiting = over; waitingSince = now; }
    else if (over != nullptr && now - waitingSince > 350) { show (over->kind); waiting = nullptr; }
}

void FxPage::paint (juce::Graphics& g)
{
    const float top = (float) stripHeight + 4.0f;
    const bool inside = shown >= fxInsert;
    (inside ? bare : still).paint (g, *this, [this, top, inside] (juce::Image& image, float scale)
    {
        panel (image, scale, { 0.0f, 0.0f, (float) getWidth(), (float) stripHeight });
        panel (image, scale, { 0.0f, top, (float) getWidth(), (float) getHeight() - top });
        if (! inside) screen (image, scale, screen_.getBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (17.0f));
        juce::Graphics t (image);
        t.addTransform (juce::AffineTransform::scale (scale));
        t.setColour (tone::text);
        t.setFont (font (t, 15.0f, true));
        t.drawText ("Effects", juce::Rectangle<float> (14.0f, 8.0f, 80.0f, 20.0f), juce::Justification::centredLeft, false);
        t.setFont (font (t, 12.5f));
        t.setColour (tone::soft);
        t.drawText ("Drag to change the order. The lower lane runs in parallel and is added at B Level.", juce::Rectangle<float> (84.0f, 8.0f, 616.0f, 20.0f), juce::Justification::centredLeft, false);
        t.setColour (tone::text);
        t.drawText ("In", juce::Rectangle<float> (12.0f, 47.0f, 20.0f, 20.0f), juce::Justification::centredLeft, false);
        t.drawText ("Out", juce::Rectangle<float> (1058.0f, 47.0f, 28.0f, 20.0f), juce::Justification::centredLeft, false);
    });

    // El camino: el A, de lado a lado; el B sale de la entrada y se suma al final
    bool parallel_ = false;
    for (int k = 0; k < numFx; ++k) parallel_ = parallel_ || (laneOf (k) == 1 && modules[k]->isOn() && modules[k]->isPresent());
    const float a = (float) cell (0, 0).getCentreY(), b = (float) cell (0, 1).getCentreY(), fork = 44.0f, join = 1040.0f;
    const auto wire = [&g] (std::initializer_list<juce::Point<float>> points, bool on)
    {
        juce::Path p;
        p.startNewSubPath (*points.begin());
        for (auto q : points) p.lineTo (q);
        g.setColour (on ? tone::ember : tone::line);
        g.strokePath (p, juce::PathStrokeType (on ? 2.0f : 1.2f, juce::PathStrokeType::curved));
    };
    wire ({ { fork, a }, { fork, b }, { (float) level.getX() - 4.0f, b } }, parallel_);
    wire ({ { (float) level.getRight() + 2.0f, b }, { join, b }, { join, a + 7.0f } }, parallel_);
    wire ({ { 30.0f, a }, { join - 7.0f, a } }, true);
    wire ({ { join + 7.0f, a }, { 1055.0f, a } }, true);
    g.setColour (tone::light);
    g.fillEllipse (juce::Rectangle<float> (15.0f, 15.0f).withCentre ({ join, a }));
    g.setColour (tone::ember);
    g.drawEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre ({ join, a }), 1.6f);
    g.fillRect (join - 4.0f, a - 0.8f, 8.0f, 1.6f);
    g.fillRect (join - 0.8f, a - 4.0f, 1.6f, 8.0f);
    for (int lane = 0; lane < 2; ++lane)
    {
        const auto tag = juce::Rectangle<float> (18.0f, 18.0f).withCentre ({ 58.0f, lane == 0 ? a : b });
        g.setColour (tone::light);
        g.fillRoundedRectangle (tag, 3.0f);
        g.setColour (tone::soft);
        g.drawRoundedRectangle (tag.reduced (0.5f), 3.0f, 1.0f);
        g.setFont (font (g, 11.0f, true));
        g.setColour (tone::text);
        g.drawText (lane == 0 ? "A" : "B", tag, juce::Justification::centred, false);
    }

    // El elegido
    const auto put = [&g] (const juce::String& t, juce::Rectangle<float> r, juce::Justification j, juce::Colour c = tone::text, float size = 12.5f, bool bold = false) { g.setFont (font (g, size, bold)); g.setColour (c); g.drawText (t, r, j, false); };
    put (shared.synth.getFxName (shown), { 40.0f, top + 10.0f, 260.0f, 22.0f }, juce::Justification::centredLeft, tone::text, 15.0f, true);
    put (levels, { 240.0f, top + 10.0f, 404.0f, 22.0f }, juce::Justification::centredRight, tone::soft);
    if (shown == fxPhaser) put ("Stages", { 664.0f, top + 9.0f, 56.0f, 24.0f }, juce::Justification::centredLeft);
    if (shown == fxEq)
    {
        static const char* const names[] = { "Low Cut", "Low Shelf", "Mid 1", "Mid 2", "High Shelf" };
        static const char* const heads[] = { "Freq", "Gain", "Q" };
        for (int i = 0; i < 5; ++i) put (names[i], { 664.0f, top + 78.0f + 46.0f * (float) i, 78.0f, 26.0f }, juce::Justification::centredLeft);
        for (int j = 0; j < 3; ++j) put (heads[j], { 746.0f + 114.0f * (float) j, top + 54.0f, 104.0f, 20.0f }, juce::Justification::centred, tone::soft, 12.0f);
    }
}

/** La caja que se lleva y el sitio en el que caería. */
void FxPage::paintOverChildren (juce::Graphics& g)
{
    if (carried < 0) return;
    if (carriedAt.y < stripHeight + 20)
    {
        const int position = placeAt (carriedAt), lane = carriedAt.y > (cell (0, 0).getBottom() + cell (0, 1).getY()) / 2 ? 1 : 0;
        const auto r = cell (position, lane).toFloat();
        g.setColour (tone::amber.withAlpha (0.35f));
        g.fillRoundedRectangle (r, 4.0f);
        g.setColour (tone::ember);
        g.drawRoundedRectangle (r.reduced (1.0f), 4.0f, 2.0f);
    }
    const auto box = juce::Rectangle<float> (96.0f, 28.0f).withCentre (carriedAt.toFloat());
    g.setColour (tone::groove);
    g.fillRoundedRectangle (box, 4.0f);
    g.setColour (tone::amber);
    g.drawRoundedRectangle (box, 4.0f, 1.4f);
    g.setColour (tone::light);
    g.setFont (font (g, 12.5f, true));
    g.drawText (shared.synth.getFxName (carried), box, juce::Justification::centred, false);
}

void FxPage::tick (bool heard)
{
    std::array<int, numFx * 2> places {};
    const auto now = order();
    for (int i = 0; i < numFx; ++i) { places[(size_t) i] = now[(size_t) i]; places[(size_t) (numFx + i)] = laneOf (i) + (modules[i]->isOn() ? 2 : 0) + (modules[i]->isPresent() ? 4 : 0); }
    if (places != seenPlaces) { seenPlaces = places; layOut(); repaint (0, 0, getWidth(), stripHeight); }
    if (! modules[shown]->isPresent()) show (fxDrive);          // lo han quitado (al deshacer, con otro preset…)
    if (const bool room = (int) row().size() < numFx; add.isEnabled() != room) add.setEnabled (room);
    for (auto* m : modules) m->tick();
    const float alpha = modules[shown]->isOn() ? 1.0f : 0.42f;
    const bool synced = shared.value (fxp (dlySync)) > 0.5f;
    for (auto* c : controls[(size_t) shown])
        if (const float x = c == delayTime && synced ? 0.42f : c == delayBeats && ! synced ? 0.42f : alpha; c->getAlpha() != x) c->setAlpha (x);
    if (shown >= fxInsert) inserts.tick(); else screen_.tick (listener, heard);
    if (slowly++ % 4 == 0)
    {
        const auto& view = shared.synth.getView().fx;
        const float in = view.before[shown].load (std::memory_order_relaxed), out = view.after[shown].load (std::memory_order_relaxed);
        const auto text = in < 1.0e-4f && out < 1.0e-4f ? juce::String() : "In " + decibels (in) + "     Out " + decibels (out) + (shown == fxDrive ? "     Auto trim " + signedDb (view.trim.load (std::memory_order_relaxed)) : juce::String());
        if (text != levels) { levels = text; repaint (240, stripHeight + 10, 410, 30); }
    }
}
}
