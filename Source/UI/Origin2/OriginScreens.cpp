#include "OriginScreens.h"

namespace valley::origin2::ui
{
using namespace faces;

namespace
{
    const juce::String minus = juce::String::charToString ((juce::juce_wchar) 0x2212);
}

//==============================================================================
bool Listener::read()
{
    peakLeft = peakRight = 0;
    const auto* t = synth.getTraces();
    if (t == nullptr) return false;
    const auto now = t->write.load (std::memory_order_acquire);
    if (now == last) return false;
    constexpr unsigned size = fx::Effect::Traces::size;
    for (unsigned i = juce::jmin (now - last, size); i > 0; --i)
    {
        peakLeft = juce::jmax (peakLeft, std::abs (t->left[(now - i) & (size - 1)].load (std::memory_order_relaxed)));
        peakRight = juce::jmax (peakRight, std::abs (t->right[(now - i) & (size - 1)].load (std::memory_order_relaxed)));
    }
    last = now;
    const auto n = (unsigned) wave.size();
    for (unsigned i = 0; i < n; ++i)
        wave[i] = 0.5f * (t->left[(now - n + i) & (size - 1)].load (std::memory_order_relaxed) + t->right[(now - n + i) & (size - 1)].load (std::memory_order_relaxed));
    spectrum.feed (wave.data(), synth.getRate());
    return true;
}

//==============================================================================
TableScreen::TableScreen (Shared& s, int o, bool big)
    : shared (s), oscillator (o), large (big), name ("Wavetable", "Choose a wavetable", {}),
      position (s, osc (o, oscPosition), "Pos", toPosition + o), phase (s, osc (o, oscPhase), "Phase"), random (s, osc (o, oscRandom), "Random")
{
    const auto letter = juce::String::charToString ((juce::juce_wchar) ('A' + o));
    name.flat = name.onScreen = true;
    name.textSize = 12.5f;
    name.setTitle ("OSC " + letter + " Wavetable");
    name.onClick = [this] { openMenu(); };
    addAndMakeVisible (name);
    position.setTitle ("OSC " + letter + " Position");
    phase.setTitle ("OSC " + letter + " Start Phase");
    phase.setTooltip ("Phase where each note starts");
    random.setTitle ("OSC " + letter + " Phase Random");
    random.setTooltip ("How much the start phase changes from note to note. At 0 % every hit is identical");
    for (auto* f : { &position, &phase, &random }) addChildComponent (f);
    for (auto* f : { &position, &phase, &random }) f->setVisible (! large);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void TableScreen::resized()
{
    auto r = getLocalBounds().reduced (6, 5).removeFromRight (118);
    name.setBounds (r.removeFromTop (20));
    r.removeFromTop (2);
    const int h = r.getHeight() / 3;
    for (auto* f : { &position, &phase, &random }) f->setBounds (r.removeFromTop (h));
}

juce::Rectangle<float> TableScreen::scene() const
{
    const auto r = getLocalBounds().toFloat();
    return large ? r.withTrimmedTop (18.0f).reduced (r.getWidth() * 0.08f, 12.0f) : r.withTrimmedRight (128.0f).reduced (10.0f, 8.0f);
}

/** Un ciclo en su sitio: los de atrás, más arriba, a la derecha y más pequeños. */
juce::Path TableScreen::line (const Table& t, float frame, bool shaped) const
{
    const auto r = scene();
    const float depth = t.frames > 1 ? frame / (float) (t.frames - 1) : 0.0f, shrink = 1.0f - 0.26f * depth;
    const float width = r.getWidth() * 0.74f * shrink, x0 = r.getX() + r.getWidth() * 0.34f * depth, y0 = r.getBottom() - r.getHeight() * (0.21f + 0.52f * depth), tall = r.getHeight() * 0.155f * shrink;
    const int f = juce::jlimit (0, juce::jmax (0, t.frames - 2), (int) frame);
    const float mix = frame - (float) f;
    constexpr int level = 3, points = 128, stride = (1 << Table::bits (level)) / points;
    const float *a = t.frame (level, f), *b = t.frame (level, juce::jmin (t.frames - 1, f + 1));
    juce::Path p;
    if (shaped)
    {
        // El mismo camino que hace el motor: Sync, Warp y Fold
        const float turns = shape[4] > 0 ? std::exp2 (4.0f * shape[4]) : 1.0f;
        constexpr int fine = 512, size = 1 << Table::bits (level);
        for (int i = 0; i <= fine; ++i)
        {
            float gain = 1, phase_ = (float) i / (float) fine * turns;
            phase_ = Oscillator::warped ((int) shape[0], shape[1], phase_ - std::floor (phase_), gain) * (float) size;
            const int at = (int) phase_, next = (at + 1) & (size - 1);
            const float part = phase_ - (float) at;
            const auto read = [&] (const float* c) { return c[at & (size - 1)] + part * (c[next] - c[at & (size - 1)]); };
            const float y = Oscillator::folded (shape[2], gain * (read (a) + mix * (read (b) - read (a))));
            const juce::Point<float> q (x0 + width * (float) i / (float) fine, y0 - tall * juce::jlimit (-1.45f, 1.45f, y));
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        return p;
    }
    for (int i = 0; i <= points; ++i)
    {
        const int at = (i * stride) & ((1 << Table::bits (level)) - 1);
        const juce::Point<float> q (x0 + width * (float) i / (float) points, y0 - tall * juce::jlimit (-1.45f, 1.45f, a[at] + mix * (b[at] - a[at])));
        if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
    }
    return p;
}

void TableScreen::paint (juce::Graphics& g)
{
    const auto table = shared.synth.getTable (oscillator);
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    clipTo (g, getLocalBounds().toFloat().reduced (1.0f));

    if (table != nullptr)
    {
        if (mesh.isNull() || meshScale != scale || drawn != table.get())
        {
            // La malla no cambia al mover la posición: se dibuja una vez, de atrás adelante, tapando lo que queda detrás
            meshScale = scale;
            drawn = table.get();
            mesh = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)), juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
            juce::Graphics m (mesh);
            m.addTransform (juce::AffineTransform::scale (scale));
            constexpr int rows = 25;
            for (int k = rows; --k >= 0;)
            {
                const float depth = (float) k / (float) (rows - 1);
                const auto path = line (*table, depth * (float) (table->frames - 1));
                auto fill = path;
                const auto b = path.getBounds();
                fill.lineTo (fill.getCurrentPosition().x, b.getBottom() + 14.0f);
                fill.lineTo (path.getPointAlongPath (0.0f).x, b.getBottom() + 14.0f);
                fill.closeSubPath();
                m.setColour (juce::Colour (0xff201e1d).withAlpha (0.88f));
                m.fillPath (fill);
                m.setColour (tone::trace.withAlpha (0.92f - 0.62f * depth));
                m.strokePath (path, juce::PathStrokeType (0.85f));
            }
        }
        g.drawImage (mesh, getLocalBounds().toFloat());

        const float last = (float) (table->frames - 1);
        const auto at = line (*table, shared.value (osc (oscillator, oscPosition)) * 0.01f * last, shape[3] > 0);
        glow (g, at, tone::amber, 2.0f, 4.0f);
        if (live >= 0)
        {
            // Donde está ahora la nota, si algo mueve la posición
            const auto now = line (*table, live * last, shape[3] > 0);
            g.setColour (tone::light);
            g.strokePath (now, juce::PathStrokeType (2.0f));
        }
    }
    if (loading)
    {
        g.setColour (tone::faint);
        g.setFont (font (g, 12.0f));
        g.drawText ("Building wavetable...", scene(), juce::Justification::centredBottom, false);
    }
}

void TableScreen::tick()
{
    const auto table = shared.synth.getTable (oscillator);
    const bool waiting = shared.synth.isLoadingTable (oscillator);
    if (table.get() != drawn || waiting != loading)
    {
        loading = waiting;
        repaint();
    }
    const int i = juce::jmax (0, Factory::indexOf (shared.synth.getTableId (oscillator).toStdString()));
    if (const juce::String text (Factory::name (i)); name.getButtonText() != text) name.setButtonText (text);

    const float warp = (float) shared.choice (osc (oscillator, oscWarp)), fold = shared.value (osc (oscillator, oscFold)) * 0.01f, sync = shared.choice (osc (oscillator, oscModType)) == syncMod ? shared.value (osc (oscillator, oscModAmount)) * 0.01f : 0.0f;
    if (const std::array<float, 5> now { warp, shared.value (osc (oscillator, oscWarpAmount)) * 0.01f, fold, warp > 0 || fold > 0 || sync > 0 ? 1.0f : 0.0f, sync }; now != shape) { shape = now; repaint(); }

    const bool moves = shared.sounding && ! shared.routesTo (toPosition + oscillator).empty();
    if (const float now = moves ? shared.synth.getView().position[oscillator].load (std::memory_order_relaxed) : -1.0f; std::abs (now - live) > 0.0015f)
    {
        live = now;
        repaint (scene().toNearestInt().expanded (8));
    }
}

void TableScreen::step (int by)
{
    const int n = Factory::count(), i = juce::jmax (0, Factory::indexOf (shared.synth.getTableId (oscillator).toStdString()));
    shared.synth.getUndoManager()->beginNewTransaction ("Wavetable");
    shared.synth.setTableId (oscillator, Factory::id ((i + by + n) % n));
}

void TableScreen::openMenu()
{
    juce::PopupMenu m;
    const auto now = shared.synth.getTableId (oscillator);
    for (int i = 0; i < Factory::count(); ++i)
        m.addItem (Factory::name (i), true, now == Factory::id (i), [safe = juce::Component::SafePointer<TableScreen> (this), i]
        {
            if (safe == nullptr) return;
            safe->shared.synth.getUndoManager()->beginNewTransaction ("Wavetable");
            safe->shared.synth.setTableId (safe->oscillator, Factory::id (i));
        });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (name).withMaximumNumColumns (2).withDeletionCheck (*this));
}

//==============================================================================
FilterScreen::FilterScreen (Shared& s, bool b)  : shared (s), both (b)
{
    setTitle ("Filter Curve");
    setTooltip ("Drag the handle: across for Cutoff, up and down for Resonance. Shift for fine" + juce::String (b ? ". In white, the other filter: click its number to edit it" : ""));
    seen.fill (-1);
}

void FilterScreen::show (int f)
{
    which = f;
    drawing = shared.synth.getFilterDrawing (f);
    node = overNode = -1;
    liveCutoff = 0;
    seen.fill (-1);
    repaint();
}

static constexpr float spectrumFloor = -90.0f;

juce::Path FilterScreen::curve (int f, float cutoffHz) const
{
    const auto r = plot();
    const int model = shared.choice (flt (f, fltModel));
    const float res = shared.value (flt (f, fltRes)) * 0.01f, mix = shared.value (flt (f, fltMix)) * 0.01f, morph = shared.value (flt (f, fltMorph)) * 0.01f;
    // Los dientes de un comb se juntan al subir: donde ya no caben, lo que se dibuja es por dónde van sus picos
    const bool dense = isDense (model);
    const int points = dense ? (int) r.getWidth() : 150, inside = usesLine (model) || modelInfo (model).kernel == Kernel::modal ? 7 : 1;
    const auto theirs = f == which ? drawing : shared.synth.getFilterDrawing (f);
    const Chain::Curve what (model, cutoffHz, res, mix, morph, &theirs);
    return faces::curve (points, [&] (float t)
    {
        float db = -200.0f;
        for (int i = 0; i < inside; ++i) db = juce::jmax (db, what.at (xToHz (t + (float) i / (float) (inside * points))));
        return juce::Point<float> (r.getX() + t * r.getWidth(), juce::jlimit (r.getY() - 20.0f, r.getBottom() + 20.0f, yOf (db)));
    });
}

juce::Point<float> FilterScreen::handle (int f) const
{
    const auto r = plot();
    const float hz = pitchToHz (shared.value (flt (f, fltCutoff)));
    const int model = shared.choice (flt (f, fltModel));
    // En lo dibujado, abajo: arriba están sus puntos
    if (model == drawnFilter) return { juce::jlimit (r.getX() + 6.0f, r.getRight() - 6.0f, hzToX (hz, r.getX(), r.getWidth())), r.getBottom() - 9.0f };
    // El centro de una vocal cae entre dos de sus picos, en un valle, y lo que no es una curva no tiene altura: su tirador va en la línea de 0 dB
    const float db = isFormant (model) || ! hasCurve (model) ? 0.0f : Chain::gain (model, hz, hz, shared.value (flt (f, fltRes)) * 0.01f, shared.value (flt (f, fltMix)) * 0.01f, shared.value (flt (f, fltMorph)) * 0.01f);
    return { juce::jlimit (r.getX() + 6.0f, r.getRight() - 6.0f, hzToX (hz, r.getX(), r.getWidth())), juce::jlimit (r.getY() + 8.0f, r.getBottom() - 8.0f, yOf (db)) };
}

juce::Point<float> FilterScreen::nodeAt (int n) const
{
    const auto r = plot();
    const auto at = drawing.place (n, shared.value (flt (which, fltMorph)) * 0.01f);
    return { juce::jlimit (r.getX() + 4.0f, r.getRight() - 4.0f, hzToX (pitchToHz (shared.value (flt (which, fltCutoff))) * std::exp2 (at.octaves), r.getX(), r.getWidth())), juce::jlimit (r.getY() + 4.0f, r.getBottom() - 4.0f, yOf (at.dB)) };
}

int FilterScreen::findNode (juce::Point<float> p) const
{
    int best = -1;
    float nearest = 11.0f;
    for (int n = 0; isDrawing() && n < FilterDrawing::most; ++n)
        if (drawing.nodes[n].kind != FilterDrawing::none)
            if (const float d = nodeAt (n).getDistanceFrom (p); d < nearest) { nearest = d; best = n; }
    return best;
}

void FilterScreen::showNodeMenu (int n)
{
    juce::PopupMenu m;
    m.addSectionHeader ("Point " + juce::String (n + 1));
    const auto safe = juce::Component::SafePointer<FilterScreen> (this);
    const auto change = [safe, n] (std::function<void (FilterDrawing::Node&)> f) { return [safe, n, f] { if (safe != nullptr) { auto d = safe->shared.synth.getFilterDrawing (safe->which); f (d.nodes[n]); safe->shared.synth.setFilterDrawing (safe->which, d); } }; };
    for (int k = FilterDrawing::bell; k < FilterDrawing::numKinds; ++k) m.addItem (FilterDrawing::kindName (k), true, drawing.nodes[n].kind == k, change ([k] (FilterDrawing::Node& x) { x.kind = k; }));
    m.addSeparator();
    m.addItem ("Copy A to B", change ([] (FilterDrawing::Node& x) { x.at[1] = x.at[0]; }));
    m.addItem ("Copy B to A", change ([] (FilterDrawing::Node& x) { x.at[0] = x.at[1]; }));
    m.addItem ("Swap A and B", change ([] (FilterDrawing::Node& x) { std::swap (x.at[0], x.at[1]); }));
    m.addSeparator();
    m.addItem ("Remove Point", change ([] (FilterDrawing::Node& x) { x.kind = FilterDrawing::none; }));
    m.showMenuAsync (juce::PopupMenu::Options().withMousePosition().withDeletionCheck (*this));
}

void FilterScreen::paint (juce::Graphics& g)
{
    const auto r = plot();
    for (int db = (int) top(); db >= (int) top() - 60; db -= 12)
        axisText (g, (db < 0 ? minus : juce::String()) + juce::String (std::abs (db)), { 0.0f, juce::jlimit (r.getY(), r.getBottom() - 12.0f, yOf ((float) db) - 6.0f), 25.0f, 12.0f }, juce::Justification::centredRight);
    const bool narrow = r.getWidth() < 300.0f;
    for (int hz : { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000, 20000 })
    {
        if (narrow && hz != 20 && hz != 100 && hz != 1000 && hz != 10000) continue;
        const float x = hzToX ((float) hz, r.getX(), r.getWidth());
        axisText (g, hz >= 1000 ? juce::String (hz / 1000) + "k" : juce::String (hz), juce::Rectangle<float> (36.0f, 14.0f).withCentre ({ juce::jlimit (r.getX() + 8.0f, r.getRight() - 9.0f, x), r.getBottom() + 10.0f }), juce::Justification::centred);
    }

    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    g.setColour (tone::grid);
    for (int hz : { 50, 100, 200, 500, 1000, 2000, 5000, 10000 }) g.fillRect (hzToX ((float) hz, r.getX(), r.getWidth()), r.getY(), 0.8f, r.getHeight());
    for (int db = (int) top() - 12; db >= (int) top() - 48; db -= 12) g.fillRect (r.getX(), yOf ((float) db), r.getWidth(), db == 0 ? 1.4f : 0.8f);

    // Lo medido: la salida, en su propia escala
    if (! bars.empty())
    {
        juce::Path p;
        p.startNewSubPath (r.getBottomLeft());
        for (size_t i = 0; i < bars.size(); ++i)
            p.lineTo (r.getX() + r.getWidth() * (float) i / (float) (bars.size() - 1), r.getBottom() - r.getHeight() * juce::jlimit (0.0f, 1.0f, 1.0f - bars[i] / spectrumFloor));
        p.lineTo (r.getBottomRight());
        p.closeSubPath();
        g.setColour (tone::trace.withAlpha (0.24f));
        g.fillPath (p);
        g.setColour (tone::trace.withAlpha (0.40f));
        g.strokePath (p, juce::PathStrokeType (0.8f));
    }

    if (showsOther())
    {
        const int other = 1 - which;
        g.setColour (tone::trace.withAlpha (0.70f));
        g.strokePath (curve (other, pitchToHz (shared.value (flt (other, fltCutoff)))), juce::PathStrokeType (1.2f));
        const auto at = handle (other);
        dot (g, at, 6.5f, tone::screen, tone::trace, 1.2f);
        g.setFont (font (g, 10.5f, true));
        g.setColour (tone::trace);
        g.drawText (juce::String (other + 1), juce::Rectangle<float> (14.0f, 14.0f).withCentre (at), juce::Justification::centred, false);
    }

    const bool on = shared.value (flt (which, fltOn)) > 0.5f;
    const float hz = pitchToHz (shared.value (flt (which, fltCutoff)));
    const int model = shared.choice (flt (which, fltModel));
    const Tuning tuning { hz, shared.value (flt (which, fltRes)) * 0.01f, shared.value (flt (which, fltMorph)) * 0.01f };
    const auto line = curve (which, hz);
    const auto colour = on ? tone::amber : tone::faint;
    if (hasCurve (model))
    {
        fillUnder (g, line, r.getBottom(), r.getY(), colour.withAlpha (0.20f), colour.withAlpha (0.02f));
        if (on) glow (g, line, colour, 2.0f, 4.0f); else dashed (g, line, colour, 1.4f);
    }
    else
    {
        // Un ring, un desplazador o una sala no tienen curva: una raya donde está el mando (o donde está cada portadora), y lo que hace, escrito
        const float apart = model == ringWide ? std::exp2 (0.5f * tuning.morph * tuning.morph) : 1.0f;
        for (float at : { hz / apart, hz * apart })
        {
            const float x = hzToX (at, r.getX(), r.getWidth());
            juce::Path p;
            p.startNewSubPath (x, r.getY());
            p.lineTo (x, r.getBottom());
            if (on) glow (g, p, colour, 1.6f, 3.0f); else dashed (g, p, colour, 1.4f);
            if (apart == 1.0f) break;
        }
    }
    if (on && liveCutoff > 0)
    {
        g.setColour (tone::light.withAlpha (0.85f));
        g.strokePath (curve (which, liveCutoff), juce::PathStrokeType (1.2f));
    }
    dot (g, handle (which), across != nullptr || near ? 7.5f : 6.0f, tone::amber, across != nullptr || near ? tone::light : juce::Colour (0xff4a2410), 1.8f);
    if (both && showsOther())
    {
        g.setFont (font (g, 10.0f, true));
        g.setColour (tone::groove);
        g.drawText (juce::String (which + 1), juce::Rectangle<float> (14.0f, 14.0f).withCentre (handle (which)), juce::Justification::centred, false);
    }

    if (model == drawnFilter)
    {
        // Los puntos, con su número, y cuál de los dos dibujos se está tocando
        g.setFont (font (g, 9.5f, true));
        for (int n = 0; n < FilterDrawing::most; ++n)
            if (drawing.nodes[n].kind != FilterDrawing::none)
            {
                const auto at = nodeAt (n);
                const bool hot = n == node || (node < 0 && n == overNode);
                dot (g, at, hot ? 8.0f : 7.0f, tone::screen, hot ? tone::light : tone::amber, hot ? 1.8f : 1.4f);
                g.setColour (hot ? tone::light : tone::amber);
                g.drawText (juce::String (n + 1), juce::Rectangle<float> (14.0f, 14.0f).withCentre (at), juce::Justification::centred, false);
            }
        for (int side = 0; side < 2; ++side)
        {
            const auto b = sideButton (side);
            const bool chosen = side == edited();
            g.setColour (chosen ? tone::amber : tone::grid);
            g.fillRoundedRectangle (b, 3.0f);
            g.setColour (chosen ? tone::groove : tone::trace);
            g.setFont (font (g, 10.5f, true));
            g.drawText (side == 0 ? "A" : "B", b, juce::Justification::centred, false);
        }
        if (const int n = node >= 0 ? node : overNode; n >= 0)
        {
            const auto at = drawing.place (n, tuning.morph);
            const float f = juce::jlimit (4.0f, 80000.0f, hz * std::exp2 (at.octaves));
            g.setFont (font (g, 11.0f));
            g.setColour (tone::light);
            g.drawText (juce::String (FilterDrawing::kindName (drawing.nodes[n].kind)) + "   " + (f < 1000 ? juce::String (juce::roundToInt (f)) + " Hz" : juce::String (f * 0.001f, 2) + " kHz") + "   "
                          + (at.dB < 0 ? minus : juce::String ("+")) + juce::String (std::abs (at.dB), 1) + " dB",
                        r.reduced (8.0f, 5.0f).withTrimmedLeft (46.0f), juce::Justification::topLeft, false);
        }
    }

    // Qué es cada cosa
    g.setFont (font (g, 11.0f));
    if (const juce::String caption (modelCaption (model, tuning)); caption.isNotEmpty())
    {
        g.setColour (on ? tone::amber : tone::faint);
        g.drawText (caption, r.reduced (8.0f, 5.0f).withTrimmedRight (narrow ? 50.0f : 130.0f), juce::Justification::topLeft, true);
    }
    g.setColour (tone::faint);
    g.drawText (narrow ? juce::String ("Output") : "Output  0 to " + minus + "90 dBFS", r.reduced (8.0f, 5.0f), juce::Justification::topRight, false);
}

void FilterScreen::tick (Listener& listener, bool heard)
{
    std::array<float, 14> now { (float) getWidth(), (float) which };
    for (int f = 0; f < numFilters; ++f)
        for (int i = 0; int p : { fltCutoff, fltRes, fltMix, fltModel, fltOn, fltMorph }) now[(size_t) (2 + f * 6 + i++)] = shared.value (flt (f, p));
    bool changed = now != seen;
    if (now[2 + which * 6 + 3] != seen[2 + which * 6 + 3])
        setTooltip (isDrawing() ? juce::String ("Drag the points. Double-click to add or remove one, right-click to choose what it is. Shift for fine")
                                : "Drag the handle: across for Cutoff, up and down for Resonance. Shift for fine" + juce::String (both ? ". In white, the other filter: click its number to edit it" : ""));
    seen = now;
    if (isDrawing()) if (const auto d = shared.synth.getFilterDrawing (which); ! (d == drawing)) { drawing = d; changed = true; }

    // La curva que suena, si algo mueve el corte
    const float cut = shared.sounding && ! isDense (shared.choice (flt (which, fltModel))) && hasCurve (shared.choice (flt (which, fltModel))) ? shared.synth.getView().cutoff[which].load (std::memory_order_relaxed) : 0.0f;
    const float live = cut > 0 && std::abs (std::log2 (cut / pitchToHz (shared.value (flt (which, fltCutoff))))) > 0.01f ? cut : 0.0f;
    if (std::abs (live - liveCutoff) > 0.5f) { liveCutoff = live; changed = true; }

    if (! heard) listener.spectrum.fall (4.0f);
    if (listener.spectrum.silent()) { if (! bars.empty()) { bars.clear(); changed = true; } }
    else
    {
        bars.resize (juce::jmax ((size_t) 40, (size_t) (plot().getWidth() / 2.0f)));
        for (size_t i = 0; i < bars.size(); ++i) bars[i] = juce::jmax (spectrumFloor, listener.spectrum.at (xToHz ((float) i / (float) (bars.size() - 1))));
        changed = true;
    }
    if (changed) repaint();
}

void FilterScreen::mouseMove (const juce::MouseEvent& e)
{
    const bool now = e.position.getDistanceFrom (handle (which)) < 14.0f;
    const int over = findNode (e.position);
    if (now != near || over != overNode) { near = now && over < 0; overNode = over; repaint(); }
}

void FilterScreen::mouseDown (const juce::MouseEvent& e)
{
    if (isDrawing())
    {
        drawing = shared.synth.getFilterDrawing (which);
        node = findNode (e.position);
        if (node >= 0)
        {
            if (e.mods.isPopupMenu()) { showNodeMenu (std::exchange (node, -1)); return; }
            startPlace = drawing.nodes[node].at[edited()];
            from = e.position;
            fine = e.mods.isShiftDown();
            if (auto* um = shared.synth.getUndoManager()) um->beginNewTransaction ("Edit Filter Drawing");
            repaint();
            return;
        }
        for (int side = 0; side < 2 && ! e.mods.isPopupMenu(); ++side)
            if (sideButton (side).expanded (2.0f).contains (e.position)) { Link (shared.audio, shared.synth, flt (which, fltMorph)).set (side == 0 ? 0.0f : 100.0f); repaint(); return; }
        if (e.position.getDistanceFrom (handle (which)) > 14.0f) return;        // un clic en el fondo no se lleva el corte: puede ser el primero de dos
    }
    if (e.mods.isPopupMenu()) return;
    if (showsOther() && e.position.getDistanceFrom (handle (1 - which)) < 11.0f && e.position.getDistanceFrom (handle (which)) > 11.0f)
    {
        if (onPick) onPick (1 - which);         // y sigue el gesto con el que se acaba de elegir
        if (e.eventComponent != this || ! isShowing()) return;
    }
    across = std::make_unique<Link> (shared.audio, shared.synth, flt (which, fltCutoff));
    upward = std::make_unique<Link> (shared.audio, shared.synth, flt (which, fltRes));
    across->begin();
    upward->begin (false);
    const auto r = plot();
    // Fuera del tirador, el corte salta a donde se pulsa
    if (e.position.getDistanceFrom (handle (which)) > 14.0f && r.contains (e.position)) across->move (hzToPitch (xToHz (juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth()))));
    startCut = across->normalised();
    startRes = upward->normalised();
    from = e.position;
    fine = e.mods.isShiftDown();
    repaint();
}

void FilterScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (node >= 0)
    {
        if (e.mods.isShiftDown() != fine) { fine = ! fine; from = e.position; startPlace = drawing.nodes[node].at[edited()]; }
        const auto r = plot();
        const float k = fine ? 0.1f : 1.0f;
        auto& at = drawing.nodes[node].at[edited()];
        at.octaves = juce::jlimit (-FilterDrawing::reach, FilterDrawing::reach, startPlace.octaves + (e.position.x - from.x) / r.getWidth() * std::log2 (1000.0f) * k);
        at.dB = juce::jlimit (FilterDrawing::lowest, FilterDrawing::highest, startPlace.dB - (e.position.y - from.y) / r.getHeight() * 60.0f * k);
        shared.synth.setFilterDrawing (which, drawing, false);
        repaint();
        return;
    }
    if (across == nullptr) return;
    if (e.mods.isShiftDown() != fine) { fine = ! fine; from = e.position; startCut = across->normalised(); startRes = upward->normalised(); }
    const auto r = plot();
    const float k = fine ? 0.1f : 1.0f;
    across->moveNormalised (juce::jlimit (0.0f, 1.0f, startCut + (e.position.x - from.x) / r.getWidth() * k));
    upward->moveNormalised (juce::jlimit (0.0f, 1.0f, startRes - (e.position.y - from.y) / r.getHeight() * k));
}

void FilterScreen::mouseUp (const juce::MouseEvent&)
{
    if (node >= 0) { node = -1; repaint(); return; }
    if (across != nullptr) across->end();
    if (upward != nullptr) upward->end();
    across.reset();
    upward.reset();
    repaint();
}

void FilterScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (isDrawing() && ! (e.position.getDistanceFrom (handle (which)) < 14.0f && findNode (e.position) < 0))
    {
        // Encima de un punto, lo quita; en el fondo, pone uno, en el mismo sitio en los dos dibujos
        auto d = shared.synth.getFilterDrawing (which);
        const auto r = plot();
        if (const int n = findNode (e.position); n >= 0) d.nodes[n].kind = FilterDrawing::none;
        else
        {
            int free = 0;
            while (free < FilterDrawing::most && d.nodes[free].kind != FilterDrawing::none) ++free;
            if (free == FilterDrawing::most || ! r.contains (e.position)) return;
            const float hz = xToHz (juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth()));
            const FilterDrawing::Place at { juce::jlimit (-FilterDrawing::reach, FilterDrawing::reach, std::log2 (hz / pitchToHz (shared.value (flt (which, fltCutoff))))), juce::jlimit (FilterDrawing::lowest, FilterDrawing::highest, top() - (e.position.y - r.getY()) / r.getHeight() * 60.0f) };
            d.nodes[free] = { FilterDrawing::bell, { at, at } };
        }
        node = -1;
        shared.synth.setFilterDrawing (which, d);
        drawing = d;
        repaint();
        return;
    }
    const int cut = flt (which, fltCutoff), res = flt (which, fltRes);
    shared.synth.setMany ({ { cut, shared.synth.getSpecs()[(size_t) cut].def }, { res, shared.synth.getSpecs()[(size_t) res].def } }, "Reset Filter");
}

//==============================================================================
EnvScreen::EnvScreen (Shared& s)  : shared (s)
{
    setTooltip ("Drag the points. The small ones bend each segment. Double-click to reset");
    seen.fill (-1);
}

void EnvScreen::show (int e)
{
    which = e;
    setTitle ("ENV " + juce::String (e + 1) + " Curve");
    seen.fill (-1);
    dotX = -1;
    repaint();
}

/** Cada parte ocupa según el recorrido de su mando, no según los milisegundos: así un ataque de 5 ms también se puede coger. */
EnvScreen::Shape EnvScreen::shape() const
{
    const auto part = [this] (int p) { return shared.synth.getParam (env (which, p)).getCurrentNormalisedValue(); };
    Shape s;
    s.x[0] = 0;
    s.x[1] = 0.27f * part (envAttack);
    s.x[2] = s.x[1] + 0.05f + 0.24f * part (envDecay);
    s.x[3] = s.x[2] + 0.12f;
    s.x[4] = s.x[3] + 0.04f + 0.26f * part (envRelease);
    s.sustain = shared.value (env (which, envSustain)) * 0.01f;
    return s;
}

juce::Point<float> EnvScreen::at (int grab) const
{
    const auto r = plot().reduced (9.0f, 9.0f);
    const auto s = shape();
    const auto point = [&r] (float x, float y) { return juce::Point<float> (r.getX() + x * r.getWidth(), r.getBottom() - y * r.getHeight()); };
    switch (grab)
    {
        case peak:          return point (s.x[1], 1.0f);
        case corner:        return point (s.x[2], s.sustain);
        case tail:          return point (s.x[4], 0.0f);
        case attackBend:    return point (0.5f * s.x[1], Envelope::bend (0.5f, shared.value (env (which, envAttackCurve))));
        case decayBend:     return point (0.5f * (s.x[1] + s.x[2]), 1.0f + (s.sustain - 1.0f) * Envelope::bend (0.5f, shared.value (env (which, envDecayCurve))));
        default:            return point (0.5f * (s.x[3] + s.x[4]), s.sustain * (1.0f - Envelope::bend (0.5f, shared.value (env (which, envReleaseCurve)))));
    }
}

int EnvScreen::find (juce::Point<float> p) const
{
    int best = -1;
    float nearest = 15.0f;
    for (int i = 0; i < numGrabs; ++i)
        if (const float d = p.getDistanceFrom (at (i)) + (i >= attackBend ? 4.0f : 0.0f); d < nearest) { nearest = d; best = i; }
    return best;
}

void EnvScreen::paint (juce::Graphics& g)
{
    const auto r = plot(), in = r.reduced (9.0f, 9.0f);
    for (int i = 0; i <= 100; i += 25)
        axisText (g, juce::String (i), { 0.0f, in.getBottom() - in.getHeight() * (float) i * 0.01f - 6.0f, 25.0f, 12.0f }, juce::Justification::centredRight);

    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    g.setColour (tone::grid);
    for (int i = 0; i <= 4; ++i) g.fillRect (r.getX(), in.getBottom() - in.getHeight() * (float) i * 0.25f, r.getWidth(), 0.8f);

    const auto s = shape();
    const auto point = [&in] (float x, float y) { return juce::Point<float> (in.getX() + x * in.getWidth(), in.getBottom() - y * in.getHeight()); };
    for (float x : { s.x[1], s.x[2], s.x[3] }) g.fillRect (point (x, 0).x, r.getY(), 0.8f, r.getHeight());

    juce::Path p;
    p.startNewSubPath (point (0, 0));
    const auto part = [&] (float x0, float x1, float y0, float y1, int curveIndex)
    {
        const float bend = shared.value (env (which, curveIndex));
        for (int i = 1; i <= 24; ++i) { const float t = (float) i / 24.0f; p.lineTo (point (x0 + (x1 - x0) * t, y0 + (y1 - y0) * Envelope::bend (t, bend))); }
    };
    part (0, s.x[1], 0, 1, envAttackCurve);
    part (s.x[1], s.x[2], 1, s.sustain, envDecayCurve);
    p.lineTo (point (s.x[3], s.sustain));
    part (s.x[3], s.x[4], s.sustain, 0, envReleaseCurve);
    fillUnder (g, p, in.getBottom(), in.getY(), tone::amber.withAlpha (0.34f), tone::amber.withAlpha (0.10f));
    glow (g, p, tone::amber, 2.0f, 4.0f);

    // Lo que dura cada parte, debajo de ella
    g.setFont (font (g, 11.0f));
    g.setColour (tone::faint);
    const auto name = [&] (float x0, float x1, const char* letter, int index)
    {
        const auto text = juce::String (letter) + " " + shared.synth.getParam (env (which, index)).getCurrentValueAsStringWithLabel();
        const auto box = juce::Rectangle<float> (juce::jmax (62.0f, (x1 - x0) * in.getWidth()), 13.0f).withCentre ({ point (0.5f * (x0 + x1), 0).x, r.getY() + 11.0f });
        g.drawText (text, box.withX (juce::jmax (r.getX() + 5.0f, box.getX())), juce::Justification::centred, false);
    };
    if (held == peak || over == peak) name (0, s.x[1], "A", envAttack);
    if (held == corner || over == corner) name (s.x[1], s.x[2], "D", envDecay);
    if (held == tail || over == tail) name (s.x[3], s.x[4], "R", envRelease);

    for (int i = numGrabs; --i >= 0;)
    {
        const bool big = i <= tail, active = i == held || (held < 0 && i == over);
        const auto c = at (i);
        if (big)
        {
            const auto box = juce::Rectangle<float> (active ? 11.0f : 9.0f, active ? 11.0f : 9.0f).withCentre (c);
            g.setColour (active ? tone::light : juce::Colour (0xffffe3c8));
            g.fillRoundedRectangle (box, 1.6f);
            g.setColour (juce::Colour (0xff4a2410));
            g.drawRoundedRectangle (box, 1.6f, 1.2f);
        }
        else dot (g, c, active ? 4.6f : 3.2f, tone::groove, active ? tone::light : tone::amber, 1.5f);
    }
    if (dotX >= 0) dot (g, point (dotX, dotLevel), 4.0f, tone::light, tone::groove, 1.4f);
}

void EnvScreen::tick()
{
    std::array<float, envParams> now;
    for (int i = 0; i < envParams; ++i) now[(size_t) i] = shared.value (env (which, i));
    bool changed = now != seen;
    seen = now;

    const auto& view = shared.synth.getView();
    float x = -1, level = 0;
    if (const int stage = shared.sounding ? view.envStage[which].load (std::memory_order_relaxed) : -1; stage >= 0)
    {
        const auto s = shape();
        const float t = view.envTime[which].load (std::memory_order_relaxed);
        level = view.envLevel[which].load (std::memory_order_relaxed);
        x = stage == Envelope::attack ? s.x[1] * t : stage == Envelope::decay ? s.x[1] + (s.x[2] - s.x[1]) * t : stage == Envelope::sustain ? 0.5f * (s.x[2] + s.x[3]) : s.x[3] + (s.x[4] - s.x[3]) * t;
    }
    if (std::abs (x - dotX) > 0.001f || std::abs (level - dotLevel) > 0.004f) { dotX = x; dotLevel = level; changed = true; }
    if (changed) repaint();
}

void EnvScreen::mouseMove (const juce::MouseEvent& e)
{
    if (const int now = find (e.position); now != over) { over = now; repaint(); }
}

void EnvScreen::mouseDown (const juce::MouseEvent& e)
{
    held = e.mods.isPopupMenu() ? -1 : find (e.position);
    if (held < 0) return;
    const auto link = [this] (int p) { return std::make_unique<Link> (shared.audio, shared.synth, env (which, p)); };
    across = held == peak ? link (envAttack) : held == corner ? link (envDecay) : held == tail ? link (envRelease) : nullptr;
    upward = held == corner ? link (envSustain) : held == attackBend ? link (envAttackCurve) : held == decayBend ? link (envDecayCurve) : held == releaseBend ? link (envReleaseCurve) : nullptr;
    bool first = true;
    for (auto* l : { across.get(), upward.get() }) if (l != nullptr) { l->begin (first); first = false; }
    startAcross = across != nullptr ? across->normalised() : 0;
    startUp = upward != nullptr ? upward->normalised() : 0;
    from = e.position;
    repaint();
}

void EnvScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (held < 0) return;
    const auto in = plot().reduced (9.0f, 9.0f);
    const float k = e.mods.isShiftDown() ? 0.1f : 1.0f;
    const auto d = (e.position - from) * k;
    if (across != nullptr) across->moveNormalised (juce::jlimit (0.0f, 1.0f, startAcross + d.x / (in.getWidth() * (held == peak ? 0.27f : held == corner ? 0.24f : 0.26f))));
    if (upward != nullptr)
    {
        // Las curvas se tuercen hacia donde se tira: al bajar, una caída más rápida
        const float way = held == corner ? 1.0f : held == attackBend ? 0.9f : -0.9f;
        upward->moveNormalised (juce::jlimit (0.0f, 1.0f, startUp - way * d.y / in.getHeight()));
    }
    tick();
}

void EnvScreen::mouseUp (const juce::MouseEvent&)
{
    for (auto* l : { across.get(), upward.get() }) if (l != nullptr) l->end();
    across.reset();
    upward.reset();
    held = -1;
    repaint();
}

void EnvScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int g = find (e.position);
    if (g < 0) return;
    const auto def = [this] (int p) { return std::pair<int, float> { env (which, p), shared.synth.getSpecs()[(size_t) env (which, p)].def }; };
    if (g == corner) shared.synth.setMany ({ def (envDecay), def (envSustain) }, "Reset Envelope Point");
    else shared.synth.setMany ({ def (g == peak ? envAttack : g == tail ? envRelease : g == attackBend ? envAttackCurve : g == decayBend ? envDecayCurve : envReleaseCurve) }, "Reset Envelope Point");
}

//==============================================================================
OutputMeter::OutputMeter()      { setTooltip ("Output level in dBFS. Click to reset the peak"); setTitle ("Output Level"); }

float OutputMeter::heightOf (float db)
{
    // De 6 en 6 dB hasta −24 y de 12 en 12 hasta −60: la parte de arriba es la que hay que ver bien
    constexpr float marks[][2] = { { 0, 1.0f }, { -24, 0.49f }, { -60, 0.0f } };
    if (db >= 0) return 1;
    for (int i = 0; i < 2; ++i)
        if (db >= marks[i + 1][0]) return marks[i + 1][1] + (db - marks[i + 1][0]) / (marks[i][0] - marks[i + 1][0]) * (marks[i][1] - marks[i + 1][1]);
    return 0;
}

void OutputMeter::tick (Listener& listener, bool heard)
{
    bool changed = false;
    for (int c = 0; c < 2; ++c)
    {
        const float now = heard ? juce::Decibels::gainToDecibels (c == 0 ? listener.peakLeft : listener.peakRight, -100.0f) : -100.0f, before = level[c];
        level[c] = juce::jmax (now, level[c] - 1.1f);           // cae unos 33 dB por segundo
        if (now >= hold[c]) { hold[c] = now; wait[c] = 45; }
        else if (wait[c] > 0) --wait[c];
        else hold[c] = juce::jmax (-100.0f, hold[c] - 1.1f);
        if (now > top + 0.05f) { top = now; changed = true; }
        changed = changed || (heightOf (before) != heightOf (level[c]) && (before > -61.0f || level[c] > -61.0f));
    }
    if (changed) repaint();
}

void OutputMeter::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const auto text = top <= -60.0f ? minus + juce::String::charToString ((juce::juce_wchar) 0x221e) : juce::String (std::abs (top) < 0.05f ? 0.0f : top, 1).replaceCharacter ('-', (juce::juce_wchar) 0x2212);
    g.setColour (tone::text);
    g.setFont (font (g, 12.5f));
    g.drawText (text, r.removeFromTop (16.0f), juce::Justification::centred, false);
    g.setFont (font (g, 11.5f));
    auto feet = r.removeFromBottom (15.0f);
    r.removeFromTop (6.0f);
    const float w = 13.0f, x0 = r.getX() + 4.0f;
    for (int c = 0; c < 2; ++c)
    {
        const juce::Rectangle<float> bar (x0 + (float) c * (w + 3.0f), r.getY(), w, r.getHeight());
        g.setColour (tone::screen);
        g.fillRoundedRectangle (bar, 2.0f);
        const auto in = bar.reduced (2.0f);
        constexpr int cells = 56;
        const float cell = in.getHeight() / (float) cells;
        const int lit = juce::roundToInt (heightOf (level[c]) * (float) cells), held = juce::roundToInt (heightOf (hold[c]) * (float) cells);
        for (int i = 0; i < cells; ++i)
        {
            const bool on = i < lit || (i == held - 1 && hold[c] > -60.0f);
            const auto box = juce::Rectangle<float> (in.getX(), in.getBottom() - cell * (float) (i + 1) + 0.6f, in.getWidth(), cell - 1.2f);
            g.setColour (! on ? juce::Colour (0xff39332f) : i >= cells - 1 ? juce::Colour (0xffff6b4a) : tone::trace.interpolatedWith (tone::amber, 0.25f + 0.75f * (float) i / (float) cells));
            g.fillRect (box);
        }
        g.setColour (tone::text);
        g.drawText (c == 0 ? "L" : "R", juce::Rectangle<float> (bar.getX(), feet.getY() + 2.0f, w, 13.0f), juce::Justification::centred, false);
    }
    const float x = x0 + 2.0f * w + 6.0f;
    for (int db : { 0, -6, -12, -18, -24, -36, -48, -60 })
    {
        const float y = r.getBottom() - 2.0f - heightOf ((float) db) * (r.getHeight() - 4.0f);
        g.setColour (tone::text.withAlpha (0.55f));
        g.fillRect (x - 1.0f, y - 0.5f, 3.0f, 1.0f);
        g.setColour (tone::text);
        g.drawText ((db < 0 ? minus : juce::String()) + juce::String (std::abs (db)), juce::Rectangle<float> (x + 3.0f, y - 7.0f, 21.0f, 14.0f), juce::Justification::centredRight, false);
    }
}

//==============================================================================
SeqScreen::SeqScreen (Shared& s)  : shared (s)
{
    seen.fill (-1000);
    setTitle ("Sequencer Steps");
    setTooltip ("Drag across to draw the steps. Shift snaps to quarters. Double-click sets a step to 0");
    setWantsKeyboardFocus (true);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void SeqScreen::paint (juce::Graphics& g)
{
    const auto r = plot(), in = r.reduced (0.0f, 10.0f);
    const auto yOf = [in] (float v) { return in.getCentreY() - v * 0.005f * in.getHeight(); };
    for (int v = -100; v <= 100; v += 50) axisText (g, (v > 0 ? "+" : v < 0 ? minus : juce::String()) + juce::String (std::abs (v)), { 0.0f, yOf ((float) v) - 6.0f, 26.0f, 12.0f }, juce::Justification::centredRight);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    g.setColour (tone::grid);
    for (int v = -100; v <= 100; v += 50) g.fillRect (r.getX(), yOf ((float) v), r.getWidth(), 0.8f);
    const float w = r.getWidth() / (float) numSteps;
    for (int i = 4; i < numSteps; i += 4) g.fillRect (r.getX() + w * (float) i - 0.5f, r.getY(), 1.4f, r.getHeight());
    const int length = shared.choice (seqLength);
    for (int i = 0; i < numSteps; ++i)
    {
        const float v = shared.value (seqStep0 + i), y = yOf (v), zero = yOf (0);
        const auto cell = juce::Rectangle<float> (r.getX() + w * (float) i, r.getY(), w, r.getHeight()).reduced (1.5f, 0.0f);
        const bool used = i < length;
        if (i == step) { g.setColour (tone::light.withAlpha (0.12f)); g.fillRect (cell); }
        const auto colour = used ? tone::amber : tone::faint.withAlpha (0.35f);
        g.setColour (colour.withMultipliedAlpha (0.30f));
        g.fillRect (cell.withY (juce::jmin (y, zero)).withHeight (std::abs (y - zero)));
        g.setColour (i == step ? tone::light : colour);
        g.fillRect (cell.withY (y - 1.3f).withHeight (2.6f));
        if (hasKeyboardFocus (false) && i == cursor) { g.setColour (tone::amber); g.drawRect (cell.reduced (0.0f, 2.0f), 1.0f); }
    }
    g.setColour (tone::faint.withAlpha (0.5f));
    g.fillRect (r.getX(), yOf (0), r.getWidth(), 1.0f);
}

void SeqScreen::put (juce::Point<float> at, bool snap)
{
    const auto r = plot(), in = r.reduced (0.0f, 10.0f);
    float v = juce::jlimit (-100.0f, 100.0f, (in.getCentreY() - at.y) / (0.005f * in.getHeight()));
    v = snap ? std::round (v * 0.04f) * 25.0f : std::round (v);
    const int i = juce::jlimit (0, numSteps - 1, (int) ((at.x - r.getX()) / r.getWidth() * (float) numSteps)), from = last < 0 ? i : last, way = i >= from ? 1 : -1;
    std::vector<std::pair<int, float>> values;
    for (int k = from;; k += way)
    {
        values.push_back ({ seqStep0 + k, last < 0 || i == from ? v : std::round (lastValue + (v - lastValue) * (float) (k - from) / (float) (i - from)) });
        if (k == i) break;
    }
    shared.synth.setMany (values, "Draw Steps", last < 0);
    last = cursor = i;
    lastValue = v;
    repaint();
}

void SeqScreen::mouseDown (const juce::MouseEvent& e)
{
    last = -1;
    if (! e.mods.isPopupMenu()) put (e.position, e.mods.isShiftDown());
}

void SeqScreen::mouseDrag (const juce::MouseEvent& e)       { if (last >= 0) put (e.position, e.mods.isShiftDown()); }

void SeqScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto r = plot();
    last = -1;
    shared.synth.setMany ({ { seqStep0 + juce::jlimit (0, numSteps - 1, (int) ((e.position.x - r.getX()) / r.getWidth() * (float) numSteps)), 0.0f } }, "Reset Step");
}

bool SeqScreen::keyPressed (const juce::KeyPress& k)
{
    const int x = k == juce::KeyPress::rightKey ? 1 : k == juce::KeyPress::leftKey ? -1 : 0, y = k.isKeyCode (juce::KeyPress::upKey) ? 1 : k.isKeyCode (juce::KeyPress::downKey) ? -1 : 0;
    if (x == 0 && y == 0) return false;
    cursor = juce::jlimit (0, numSteps - 1, cursor + x);
    if (y != 0) shared.synth.setMany ({ { seqStep0 + cursor, juce::jlimit (-100.0f, 100.0f, shared.value (seqStep0 + cursor) + (float) y * (k.getModifiers().isShiftDown() ? 1.0f : 5.0f)) } }, "Edit Step");
    repaint();
    return true;
}

void SeqScreen::tick()
{
    std::array<float, numSteps + 1> now;
    for (int i = 0; i < numSteps; ++i) now[(size_t) i] = shared.value (seqStep0 + i);
    now[numSteps] = shared.value (seqLength);
    const auto& view = shared.synth.getView();
    int at = -1;
    if (shared.sounding)
    {
        // La misma cuenta que el motor: el Swing alarga el primero de cada dos
        const double place = view.seqPlace.load (std::memory_order_relaxed), pair = std::floor (place * 0.5);
        const auto walked = (juce::int64) (2.0 * pair) + (place - 2.0 * pair >= 1.0 + 0.0066667 * shared.value (seqSwing) ? 1 : 0);
        const int length = juce::jmax (1, shared.choice (seqLength));
        at = (int) (((walked % length) + length) % length);
    }
    if (now != seen || at != step) { seen = now; step = at; repaint(); }
}

//==============================================================================
FollowScreen::FollowScreen (Shared& s)  : shared (s)    { setTitle ("Follower Level"); }

void FollowScreen::paint (juce::Graphics& g)
{
    const auto r = plot(), in = r.reduced (0.0f, 10.0f);
    const auto yOf = [in] (float v) { return in.getBottom() - v * in.getHeight(); };
    for (int v = 0; v <= 100; v += 25) axisText (g, juce::String (v), { 0.0f, yOf ((float) v * 0.01f) - 6.0f, 26.0f, 12.0f }, juce::Justification::centredRight);
    juce::Graphics::ScopedSaveState state (g);
    clipTo (g, r.reduced (0.8f));
    g.setColour (tone::grid);
    for (int v = 0; v <= 100; v += 25) g.fillRect (r.getX(), yOf ((float) v * 0.01f), r.getWidth(), 0.8f);
    for (int i = 1; i < 6; ++i) g.fillRect (r.getX() + r.getWidth() * (float) i / 6.0f, r.getY(), 0.8f, r.getHeight());
    const auto path = curve ((int) history.size() - 1, [&] (float t) { return juce::Point<float> (r.getX() + t * r.getWidth(), yOf (history[(at + (size_t) juce::roundToInt (t * (float) (history.size() - 1))) % history.size()])); });
    fillUnder (g, path, r.getBottom(), r.getY(), tone::trace.withAlpha (0.24f), tone::trace.withAlpha (0.04f));
    line (g, path, tone::trace, 1.6f);
    g.setFont (font (g, 11.0f));
    g.setColour (tone::faint);
    g.drawText ("Level before the effects, last 6 seconds", r.reduced (8.0f, 5.0f), juce::Justification::topLeft, false);
}

void FollowScreen::tick()
{
    const float v = shared.synth.getView().follower.load (std::memory_order_relaxed);
    history[at] = v;
    at = (at + 1) % history.size();
    quiet = v > 0.001f ? 0 : quiet + 1;
    if (quiet <= (int) history.size()) repaint();
}
}
