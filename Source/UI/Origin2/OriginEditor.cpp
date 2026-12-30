#include "BinaryData.h"
#include "OriginEditor.h"
#include "Engine/Kick/KickSamples.h"
#include "UI/ComputerKeyboard.h"

namespace valley::origin2::ui
{
using namespace faces;

//==============================================================================
/** El metal de un sitio pequeño, para la fila de dispositivos. */
class RackView final  : public juce::Component, public AudioDropTarget, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    RackView (AudioEngine& a, Origin2& s)
        : shared (a, s), listener (s), presets (shared), curve (shared), cutoff (shared, filterCutoff, "Cutoff", toCutoff, 40.0f, true), resonance (shared, filterRes, "Res", toRes, 34.0f, true)
    {
        shared.canvas = this;
        shared.onMessage = [this] (const juce::String& t) { message = t; until = juce::Time::getMillisecondCounter() + 4500; repaint(); };
        shared.refresh();
        for (juce::Component* c : std::initializer_list<juce::Component*> { &presets, &curve, &cutoff, &resonance }) addAndMakeVisible (c);
        for (int m = 0; m < numMacros; ++m)
        {
            auto* k = macros.add (new Knob (shared, macro0 + m, "Macro " + juce::String (m + 1), noDest, 32.0f, true));
            k->title = [&s, m] { return s.getMacroName (m); };
            addAndMakeVisible (k);
        }
        presets.tick();
        startTimerHz (25);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        auto left = r.removeFromLeft (262);
        presets.setBounds (left.removeFromTop (26));
        left.removeFromTop (6);
        curve.setBounds (left);
        r.removeFromLeft (6);
        auto main = r.removeFromLeft (76);
        cutoff.setBounds (main.removeFromTop (main.getHeight() * 54 / 100));
        resonance.setBounds (main);
        const int w = r.getWidth() / 4, h = r.getHeight() / 2;
        for (int m = 0; m < numMacros; ++m) macros[m]->setBounds (r.getX() + w * (m % 4), r.getY() + h * (m / 4), w, h);
    }

    void paint (juce::Graphics& g) override
    {
        still.paint (g, *this, [this] (juce::Image& image, float scale)
        {
            metal (image, scale, getLocalBounds().toFloat());
            screen (image, scale, presets.getBounds().toFloat().expanded (1.0f));
            screen (image, scale, curve.getBounds().toFloat().withTrimmedLeft (30.0f).withTrimmedBottom (17.0f));
        });
        if (dropping)
        {
            g.setColour (tone::amber.withAlpha (0.30f));
            g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 6.0f);
            g.setColour (tone::ember);
            g.drawRoundedRectangle (getLocalBounds().toFloat().reduced (3.0f), 6.0f, 2.0f);
        }
        if (message.isEmpty()) return;
        g.setColour (tone::text);
        g.setFont (font (g, 12.0f));
        g.drawText (message, getLocalBounds().removeFromBottom (18).reduced (8, 0), juce::Justification::centredRight, true);
    }

    void tick();

    // Soltar audio: al primer oscilador de granos o al primero libre
    double getMaxSeconds() const override                   { return Origin2::maxSampleSeconds; }
    void audioOver (juce::Point<int>, bool over) override   { if (std::exchange (dropping, over) != over) repaint(); }
    bool audioDropped (const AudioPiece& piece, juce::Point<int>, juce::String& error) override
    {
        const int o = shared.synth.getDropOscillator();
        audioOver ({}, false);
        if (! shared.synth.setSample (o, piece, error)) return false;
        shared.say ("Grains of OSC " + letterOf (o) + ": " + piece.name);
        return true;
    }
    bool isInterestedInFileDrag (const juce::StringArray& files) override   { return audiodrop::hasAudioFiles (files); }
    void fileDragEnter (const juce::StringArray&, int, int) override        { audioOver ({}, true); }
    void fileDragExit (const juce::StringArray&) override                   { audioOver ({}, false); }
    void filesDropped (const juce::StringArray& files, int, int) override
    {
        audioOver ({}, false);
        audiodrop::dropFiles (*this, files, [] (int) { return juce::Point<int>(); });
    }

private:
    void timerCallback() override;
    bool dropping = false;
    Shared shared;
    Listener listener;
    PresetBar presets;
    FilterScreen curve;
    Knob cutoff, resonance;
    juce::OwnedArray<Knob> macros;
    Still still;
    juce::String message;
    juce::uint32 until = 0;
    int slowly = 0;
};

std::unique_ptr<juce::Component> createRackView (AudioEngine& a, Origin2& s)
{
    auto view = std::make_unique<RackView> (a, s);
    view->tick();
    return view;
}

//==============================================================================
void Still::paint (juce::Graphics& g, juce::Component& c, const std::function<void (juce::Image&, float)>& make)
{
    const float now = juce::jmax (0.5f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (now != wanted) { wanted = now; since = juce::Time::getMillisecondCounter(); }
    const bool settled = juce::Time::getMillisecondCounter() - since >= 140;
    if (image.isNull() || (now != scale && settled))
    {
        scale = now;
        image = px::blank ((int) std::ceil ((float) c.getWidth() * scale), (int) std::ceil ((float) c.getHeight() * scale));
        make (image, scale);
    }
    else if (now != scale)
        juce::Timer::callAfterDelay (160, [safe = juce::Component::SafePointer<juce::Component> (&c)] { if (safe != nullptr) safe->repaint(); });
    g.setOpacity (1.0f);
    g.drawImage (image, { 0.0f, 0.0f, (float) image.getWidth() / scale, (float) image.getHeight() / scale });
}

namespace
{
    void heading (juce::Graphics& g, const juce::String& text, float x, float y, float size = 15.0f)
    {
        g.setColour (tone::text);
        g.setFont (font (g, size, true));
        g.drawText (text, juce::Rectangle<float> (x, y, 300.0f, 22.0f), juce::Justification::centredLeft, false);
    }
    void words (juce::Graphics& g, const juce::String& text, juce::Rectangle<float> r, juce::Justification j = juce::Justification::centredLeft, float size = 12.5f, juce::Colour colour = tone::text)
    {
        g.setColour (colour);
        g.setFont (font (g, size));
        g.drawText (text, r, j, false);
    }
    void syncAll (juce::Component& c)
    {
        for (auto* child : c.getChildren())
        {
            if (! child->isVisible()) continue;
            if (auto* control = dynamic_cast<Control*> (child))     control->sync();
            else if (auto* tab = dynamic_cast<Tab*> (child))        tab->sync();
            else                                                    syncAll (*child);
        }
    }
}

void RackView::timerCallback()
{
    if (isShowing()) tick();
}

void RackView::tick()
{
    shared.refresh();
    curve.tick (listener, listener.read());
    syncAll (*this);
    if (slowly++ % 6 == 0) presets.tick();
    if (message.isNotEmpty() && juce::Time::getMillisecondCounter() > until) { message = {}; repaint(); }
}

//==============================================================================
SynthPage::SynthPage (Shared& s, Listener& l)
    : shared (s), listener (l),
      subPower (s, subOn, "Sub On"), subAlone (s, subSolo, "Sub Solo", "S"), subOctaves (s, subOctave, "Sub Octave", { txt ("−2"), txt ("−1"), "0" }), subRouting (s, subRoute, "Sub Route"),
      subStart (s, subPhase, "Phase", 44), subKnob (s, subLevel, "Level", toSub, 46.0f), filters (s)
{
    setInterceptsMouseClicks (false, true);
    for (int o = 0; o < numOscs; ++o)
    {
        auto* p = oscs.add (new OscPanel (s, o, false));
        p->onCopy = [this, o, p] { copyMenu (o, p->copy); };
        // El botón que lo abre está dentro de lo que se va a esconder: se espera a que acabe el clic
        p->onExpand = [safe = juce::Component::SafePointer<SynthPage> (this), o] { juce::MessageManager::callAsync ([safe, o] { if (safe != nullptr) safe->expand (o); }); };
        p->setBounds (juce::Rectangle<float> ((float) o * 365.5f, 0.0f, OscPanel::smallWidth, OscPanel::smallHeight).toNearestInt());
        p->addMouseListener (this, true);
        addAndMakeVisible (p);
    }

    for (juce::Component* c : std::initializer_list<juce::Component*> { &subPower, &subAlone, &subOctaves, &subRouting, &subStart, &subKnob, &filters }) addAndMakeVisible (c);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &subPower, &subAlone, &subOctaves, &subRouting, &subStart, &subKnob }) c->addMouseListener (this, false);
    subKnob.setTitle ("Sub Level");
    subStart.setTitle ("Sub Phase");
    subStart.setTooltip ("Phase where the sub starts with each note");
    subAlone.setTooltip ("Hear only the soloed sources. It is not saved in the preset");
    subRouting.setTooltip ("Direct keeps the low end steady whatever the filters and the saturation do");
    routeChoice (s, subRouting);
    subPower.setBounds (196, 302, 24, 24);
    subAlone.setBounds (168, 303, 22, 22);
    subOctaves.setBounds (14, 366, 108, 23);
    subRouting.setBounds (14, 415, 108, 23);
    subStart.setBounds (14, 454, 108, 23);
    subKnob.setBounds (138, 352, 78, 104);

    filters.setBounds (232, 296, (int) FilterPanel::width, (int) FilterPanel::height);
}

void SynthPage::expand (int o)
{
    if (o == expanded) return;
    expanded = o;
    editor.reset();
    if (o >= 0)
    {
        editor = std::make_unique<OscPanel> (shared, o, true);
        editor->onCopy = [this, o] { if (editor != nullptr) copyMenu (o, editor->copy); };
        editor->onExpand = [safe = juce::Component::SafePointer<SynthPage> (this)] { juce::MessageManager::callAsync ([safe] { if (safe != nullptr) safe->expand (-1); }); };
        editor->setBounds (0, 0, (int) OscPanel::largeWidth, (int) OscPanel::largeHeight);
        editor->addMouseListener (this, true);
        largeStill = {};
    }
    for (auto* c : getChildren()) c->setVisible (o < 0);
    if (editor != nullptr) addAndMakeVisible (*editor);
    repaint();
}

int SynthPage::oscillatorAt (juce::Point<int> p) const
{
    if (expanded >= 0) return editor->getBounds().contains (p) ? expanded : -1;
    for (int o = 0; o < numOscs; ++o) if (oscs[o]->getBounds().contains (p)) return o;
    return -1;
}

int SynthPage::sourceAt (juce::Point<int> p) const
{
    if (const int o = oscillatorAt (p); o >= 0) return o;
    return expanded < 0 && juce::Rectangle<int> (0, 296, 228, 196).contains (p) ? subSource : -1;
}

void SynthPage::mouseDown (const juce::MouseEvent& e)
{
    if (const int s = sourceAt (e.getEventRelativeTo (this).getPosition()); s >= 0) shared.focus = s;
}

void SynthPage::showDrop (int o)
{
    for (int i = 0; i < numOscs; ++i)
        for (auto* p : { oscs[i], expanded == i ? editor.get() : nullptr })
            if (p != nullptr && p->audioOver != (i == o)) { p->audioOver = i == o; p->repaint(); }
}

void SynthPage::paint (juce::Graphics& g)
{
    if (editor != nullptr)
    {
        largeStill.paint (g, *this, [this] (juce::Image& image, float scale)
        {
            juce::Graphics t (image);
            t.addTransform (juce::AffineTransform::scale (scale));
            editor->drawStill (image, t, scale, {});
        });
        return;
    }
    still.paint (g, *this, [this] (juce::Image& image, float scale)
    {
        panel (image, scale, { 0.0f, 296.0f, 228.0f, 196.0f });

        juce::Graphics t (image);
        t.addTransform (juce::AffineTransform::scale (scale));
        for (int o = 0; o < numOscs; ++o) oscs[o]->drawStill (image, t, scale, { (float) o * 365.5f, 0.0f });
        filters.drawStill (image, t, scale, filters.getPosition().toFloat());
        heading (t, "Sub", 12.0f, 303.0f);
        icon (t, Icon::sine, { 16.0f, 330.0f, 22.0f, 14.0f }, tone::text, 1.6f);
        words (t, "Sine", { 46.0f, 327.0f, 70.0f, 20.0f });
        words (t, "Octave", { 14.0f, 349.0f, 108.0f, 16.0f });
        words (t, "Route", { 14.0f, 398.0f, 108.0f, 16.0f });
    });
    if (subFocused)
    {
        g.setColour (tone::ember);
        g.fillRoundedRectangle (12.0f, 323.0f, widthOf (font (g, 15.0f, true), "Sub"), 2.0f, 1.0f);
    }
}

void SynthPage::tick (bool heard)
{
    // Lo apagado se ve apagado, y lo que un Solo deja callado, también
    bool anySolo = shared.value (subSolo) > 0.5f && shared.value (subOn) > 0.5f;
    for (int o = 0; o < numOscs; ++o) anySolo = anySolo || (shared.value (osc (o, oscSolo)) > 0.5f && shared.value (osc (o, oscOn)) > 0.5f);
    const auto sounds = [&] (int o) { return ! anySolo || shared.value (osc (o, oscSolo)) > 0.5f; };
    if (editor != nullptr) { editor->tick (sounds (expanded)); return; }

    const auto dim = [] (float alpha, std::initializer_list<juce::Component*> parts) { for (auto* c : parts) if (c->getAlpha() != alpha) c->setAlpha (alpha); };
    for (int o = 0; o < numOscs; ++o) oscs[o]->tick (sounds (o));
    dim (shared.value (subOn) > 0.5f ? (! anySolo || shared.value (subSolo) > 0.5f ? 1.0f : 0.62f) : 0.42f, { &subOctaves, &subRouting, &subStart, &subKnob });
    filters.tick (listener, heard);
    if (const bool now = shared.focus == subSource; now != subFocused) { subFocused = now; repaint (0, 318, 80, 12); }
}

void copyOscillator (Shared& shared, int from, int to, bool swap)
{
    auto& synth = shared.synth;
    shared.refresh();
    std::vector<std::pair<int, float>> values;
    for (int p = 0; p < oscParams; ++p)
    {
        if (p == oscSolo) continue;
        float here = shared.value (osc (from, p)), there = shared.value (osc (to, p));
        if (p == oscModSource)
        {
            // Quién modula a quién se copia tal como era: el que se modulaba a sí mismo sigue haciéndolo
            const auto other = [&] (float who) { const int w = juce::roundToInt (who); return (float) (w == from ? to : w == to ? from : w); };
            here = other (here);
            there = other (there);
        }
        values.push_back ({ osc (to, p), here });
        if (swap) values.push_back ({ osc (from, p), there });
    }
    if (swap)
    {
        // Lo que los modulaba, y lo que ellos modulaban, va con ellos: suena igual
        for (int o = 0; o < numOscs; ++o)
            if (const int who = shared.choice (osc (o, oscModSource)); o != from && o != to && (who == from || who == to)) values.push_back ({ osc (o, oscModSource), (float) (who == from ? to : from) });
        for (int r = 0; r < numRoutes; ++r)
        {
            const int d = shared.wires[(size_t) r].dest, first = d >= toPosition && d < toSub ? toPosition : d >= toModAmount && d < toDrift ? toModAmount : -1;
            if (first < 0) continue;
            const int o = (d - first) % numOscs;
            if (o == from || o == to) values.push_back ({ route (r, routeDest), (float) (d - o + (o == from ? to : from)) });
        }
    }
    const auto table = synth.getTableId (from), otherTable = synth.getTableId (to), texture = synth.getTextureId (from), otherTexture = synth.getTextureId (to);
    synth.setMany (values, swap ? "Swap Oscillators" : "Copy Oscillator");
    synth.setTableId (to, table);
    synth.setTextureId (to, texture);
    if (swap) { synth.setTableId (from, otherTable); synth.setTextureId (from, otherTexture); }
    shared.refresh();
}

void SynthPage::copyMenu (int from, juce::Component& button)
{
    juce::PopupMenu m;
    const auto put = [safe = juce::Component::SafePointer<SynthPage> (this), from] (int to, bool swap) { if (safe != nullptr) copyOscillator (safe->shared, from, to, swap); };
    for (int o = 0; o < numOscs; ++o) if (o != from) m.addItem ("Copy to OSC " + letterOf (o), [put, o] { put (o, false); });
    m.addSeparator();
    for (int o = 0; o < numOscs; ++o) if (o != from) m.addItem ("Swap with OSC " + letterOf (o), [put, o] { put (o, true); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (button).withDeletionCheck (*this));
}

//==============================================================================
/** La cantidad de una ruta: una barra desde el centro, y el número. */
class MatrixPage::Amount  : public Control
{
public:
    Amount (Shared& s, int r)  : Control (s, route (r, routeAmount), "Slot " + juce::String (r + 1) + " Amount")     { travel = 360.0f; }
    juce::Rectangle<int> valueArea() const override     { return getLocalBounds().removeFromRight (64); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat();
        const auto number = r.removeFromRight (64.0f);
        const auto bar = r.reduced (4.0f, 6.0f);
        well (g, bar, isActive(), isHot());
        const float x = bar.getX() + 2.0f + shown() * (bar.getWidth() - 4.0f), middle = bar.getCentreX();
        g.setColour (isActive() ? tone::amber : tone::ember);
        g.fillRect (juce::jmin (x, middle), bar.getY() + 2.5f, std::abs (x - middle), bar.getHeight() - 5.0f);
        g.setColour (isActive() ? tone::faint : tone::text);
        g.fillRect (middle - 0.5f, bar.getY(), 1.0f, bar.getHeight());
        paintValue (g, number, 12.5f);
        if (showsFocus()) focusRing (g, getLocalBounds().toFloat());
    }
};

/** La curva de una ruta: el dibujo de cómo pasa el origen y su valor. */
class MatrixPage::Bend  : public Control
{
public:
    Bend (Shared& s, int r)  : Control (s, route (r, routeCurve), "Slot " + juce::String (r + 1) + " Curve"), slot (r)
    {
        setTooltip ("How the source moves the destination: at 0 % in a straight line, above it reacts sooner, below it reacts later");
    }
    juce::Rectangle<int> valueArea() const override     { return getLocalBounds().withTrimmedLeft (36); }
    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.0f, 1.0f);
        well (g, r, isActive(), isHot());
        const auto box = r.removeFromLeft (34.0f).reduced (5.0f, 4.0f);
        const float c = real();
        const auto path = curve (24, [&] (float t) { return juce::Point<float> (box.getX() + t * box.getWidth(), box.getBottom() - Envelope::bend (t, c) * box.getHeight()); });
        line (g, path, isActive() ? tone::amber : tone::ember, 1.6f);
        paintValue (g, r, 12.0f);
        if (showsFocus()) focusRing (g, getLocalBounds().toFloat());
    }
private:
    int slot;
};

MatrixPage::Row::Row (Shared& s, int r)
    : on (s, route (r, routeOn), "Slot " + juce::String (r + 1) + " On"), from ("Source", "Choose what modulates"), via ("Via", "A second source that scales this row: the mod wheel, a macro, velocity…"), to ("Destination", "Choose what is modulated"),
      remove ("Remove", "Remove this modulation", Icon::close), amount (std::make_unique<Amount> (s, r)), bend (std::make_unique<Bend> (s, r))
{
    via.setTitle ("Slot " + juce::String (r + 1) + " Via");
    via.setTooltip (txt ("A second source that scales this row: the mod wheel, a macro, velocity…"));
    via.textSize = 12.5f;
    from.setTitle ("Slot " + juce::String (r + 1) + " Source");
    to.setTitle ("Slot " + juce::String (r + 1) + " Destination");
    remove.setTitle ("Remove Slot " + juce::String (r + 1));
    remove.flat = true;
    from.textSize = to.textSize = 12.5f;
}

MatrixPage::MatrixPage (Shared& s)  : shared (s)
{
    setInterceptsMouseClicks (false, true);
    for (int r = 0; r < numRoutes; ++r)
    {
        auto* row = rows.add (new Row (s, r));
        const int y = 62 + 26 * r;
        row->on.setBounds (44, y, 26, 24);
        row->from.setBounds (82, y + 1, 164, 22);
        row->amount->setBounds (254, y, 312, 24);
        row->bend->setBounds (578, y, 98, 24);
        row->via.setBounds (688, y + 1, 148, 22);
        row->to.setBounds (848, y + 1, 194, 22);
        row->remove.setBounds (1052, y, 24, 24);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &row->on, &row->from, row->amount.get(), row->bend.get(), &row->via, &row->to, &row->remove }) addAndMakeVisible (c);

        const auto safe = juce::Component::SafePointer<MatrixPage> (this);
        // La fila se queda a medias hasta que tiene origen y destino: entonces empieza a mover
        const auto set = [safe, r] (int param, int value)
        {
            if (safe == nullptr) return;
            auto& w = safe->shared.wires[(size_t) r];
            std::vector<std::pair<int, float>> values { { route (r, param), (float) value } };
            const bool completes = param == routeSource ? w.dest != noDest : w.source != noSource;
            if (completes && w.amount == 0.0f) values.push_back ({ route (r, routeAmount), 25.0f });
            const bool outside = param == routeDest && value >= numDests;       // un mando de un efecto de fuera: hay que darle un destino, en el mismo paso
            if (outside)
            {
                safe->shared.synth.getUndoManager()->beginNewTransaction ("Modulation Destination");
                values.front().second = (float) safe->shared.destOf (value);
                if (values.front().second == (float) noDest) return safe->shared.say (juce::String (numGuestKnobs) + " controls of added effects are modulated already. Remove one first.");
            }
            safe->shared.synth.setMany (values, param == routeSource ? "Modulation Source" : "Modulation Destination", ! outside);
            safe->shared.refresh();
            if (param == routeSource) safe->shared.choose (value);
        };
        row->from.onClick = [this, r, row, set]
        {
            sourceMenu (shared, shared.wires[(size_t) r].source, [set] (int v) { set (routeSource, v); })
                .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (row->from).withDeletionCheck (*this));
        };
        row->via.onClick = [this, r, row, safe]
        {
            sourceMenu (shared, shared.wires[(size_t) r].via, [safe, r] (int v) { if (safe != nullptr) safe->shared.synth.setMany ({ { route (r, routeVia), (float) v } }, "Modulation Via"); }, true)
                .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (row->via).withDeletionCheck (*this));
        };
        row->to.onClick = [this, r, row, set]
        {
            destinationMenu (shared, shared.wires[(size_t) r].dest, [set] (int v) { set (routeDest, v); })
                .showMenuAsync (juce::PopupMenu::Options().withTargetComponent (row->to).withDeletionCheck (*this));
        };
        row->remove.onClick = [this, r] { shared.disconnect (r); };
    }
}

void MatrixPage::paint (juce::Graphics& g)
{
    still.paint (g, *this, [this] (juce::Image& image, float scale)
    {
        panel (image, scale, getLocalBounds().toFloat());
        juce::Graphics t (image);
        t.addTransform (juce::AffineTransform::scale (scale));
        heading (t, "Mod Matrix", 14.0f, 9.0f);
        words (t, "Drag an ENV, an LFO or a macro name onto any control to add a row here.", { 124.0f, 10.0f, 600.0f, 20.0f }, juce::Justification::centredLeft, 12.5f, tone::soft);
        words (t, "Source", { 82.0f, 38.0f, 164.0f, 18.0f }, juce::Justification::centred, 12.0f, tone::soft);
        words (t, "Amount", { 258.0f, 38.0f, 240.0f, 18.0f }, juce::Justification::centred, 12.0f, tone::soft);
        words (t, "Curve", { 578.0f, 38.0f, 98.0f, 18.0f }, juce::Justification::centred, 12.0f, tone::soft);
        words (t, "Via", { 688.0f, 38.0f, 148.0f, 18.0f }, juce::Justification::centred, 12.0f, tone::soft);
        words (t, "Destination", { 848.0f, 38.0f, 194.0f, 18.0f }, juce::Justification::centred, 12.0f, tone::soft);
        for (int r = 0; r < numRoutes; ++r)
        {
            const float y = 62.0f + 26.0f * (float) r;
            if (r % 2 == 0) { t.setColour (juce::Colours::black.withAlpha (0.045f)); t.fillRoundedRectangle (10.0f, y - 1.0f, (float) getWidth() - 20.0f, 26.0f, 3.0f); }
            words (t, juce::String (r + 1), { 14.0f, y, 22.0f, 24.0f }, juce::Justification::centredRight, 12.0f, tone::soft);
        }
    });

    // Las filas del origen elegido
    for (int r = 0; r < numRoutes; ++r)
        if (shared.wires[(size_t) r].used() && shared.wires[(size_t) r].source == shared.source)
        {
            g.setColour (tone::ember);
            g.fillRoundedRectangle (juce::Rectangle<float> (11.0f, 64.0f + 26.0f * (float) r, 3.0f, 20.0f), 1.5f);
        }
}

void MatrixPage::tick()
{
    if (seenVersion == shared.version) return;
    seenVersion = shared.version;
    for (int r = 0; r < numRoutes; ++r) fill (r);
    repaint();
}

void MatrixPage::fill (int r)
{
    auto& row = *rows[r];
    const auto& w = shared.wires[(size_t) r];
    row.from.setButtonText (w.source == noSource ? txt ("—") : sourceName (shared.synth, w.source));
    row.via.setButtonText (w.via == noSource ? txt ("—") : sourceName (shared.synth, w.via));
    row.to.setButtonText (w.dest == noDest ? txt ("—") : shared.nameOf (w.dest));
    const bool any = w.source != noSource || w.dest != noDest;
    row.on.setEnabled (any);
    row.on.setAlpha (any ? 1.0f : 0.35f);
    row.amount->setEnabled (any);
    row.amount->setAlpha (any ? 1.0f : 0.35f);
    for (juce::Component* c : { (juce::Component*) row.bend.get(), (juce::Component*) &row.via }) { c->setEnabled (any); c->setAlpha (any ? 1.0f : 0.35f); }
    row.remove.setVisible (any);
}

//==============================================================================
SettingsPage::SettingsPage (Shared& s, std::function<void (float)> onSize)
    : shared (s), normal ("2x", "Clean in normal use"), high ("4x", "Cleaner with heavy Drive and high notes. About twice the CPU"), exporting ("2x, 4x on Export", "Plays at 2x and exports at 4x"),
      small ("100 %", "1320 x 880"), medium ("125 %", "1650 x 1100"), large ("150 %", "1980 x 1320"), largest ("200 %", "2640 x 1760"), folder ("Show Preset Folder", "Your presets are files you can copy and share"),
      velocityBox (s, velocity, "Velocity", 110), transposeBox (s, transpose, "Transpose", 110), tuneBox (s, masterTune, "Master Tune", 110), bendBox (s, bendRange, "Bend Range", 110), voicesBox (s, polyphony, "Voices", 110)
{
    setInterceptsMouseClicks (false, true);
    velocityBox.setTooltip ("How much playing softly lowers the level");
    int y = 44;
    for (auto* b : { &velocityBox, &bendBox, &transposeBox, &tuneBox, &voicesBox }) { b->setBounds (16, y, 200, 26); y += 36; addAndMakeVisible (b); }

    normal.setBounds (16, 300, 70, 28);
    high.setBounds (92, 300, 70, 28);
    exporting.setBounds (168, 300, 140, 28);
    int q = 0;
    for (auto* b : { &normal, &high, &exporting })
    {
        b->onClick = [this, q]
        {
            shared.synth.getUndoManager()->beginNewTransaction ("ORIGIN Quality");
            shared.synth.setQuality (q);
            tick();
        };
        ++q;
        addAndMakeVisible (b);
    }
    int x = 374;
    float size = 1.0f;
    for (auto* b : { &small, &medium, &large, &largest })
    {
        b->setBounds (x, 44, 74, 28);
        b->onClick = [onSize, size] { onSize (size); };
        x += 80;
        size += size < 1.4f ? 0.25f : 0.5f;
        addAndMakeVisible (b);
    }
    folder.setBounds (374, 300, 170, 28);
    folder.onClick = [] { Presets::folder().createDirectory(); Presets::folder().revealToUser(); };
    addAndMakeVisible (folder);
}

void SettingsPage::paint (juce::Graphics& g)
{
    still.paint (g, *this, [this] (juce::Image& image, float scale)
    {
        panel (image, scale, { 0.0f, 0.0f, 354.0f, 252.0f });
        panel (image, scale, { 0.0f, 256.0f, 354.0f, 236.0f });
        panel (image, scale, { 358.0f, 0.0f, 354.0f, 252.0f });
        panel (image, scale, { 358.0f, 256.0f, 354.0f, 236.0f });
        panel (image, scale, { 716.0f, 0.0f, 376.0f, 492.0f });
        juce::Graphics t (image);
        t.addTransform (juce::AffineTransform::scale (scale));
        heading (t, "Playing", 14.0f, 9.0f);
        heading (t, "Oversampling", 14.0f, 265.0f);
        heading (t, "Window Size", 372.0f, 9.0f);
        heading (t, "Presets", 372.0f, 265.0f);
        heading (t, "Mouse & Keys", 730.0f, 9.0f);
        const auto text = [&t] (const juce::String& s, float x, float y, float w, float h)
        {
            t.setColour (tone::soft);
            t.setFont (font (t, 12.5f));
            t.drawFittedText (s, juce::Rectangle<float> (x, y, w, h).toNearestInt(), juce::Justification::topLeft, 8, 1.0f);
        };
        text ("Oscillators, filter and Drive run above the sample rate, so nothing folds back into the sound. 4x matters with a lot of Drive on high notes.", 16.0f, 342.0f, 322.0f, 80.0f);
        text ("You can also drag any edge of the window. It remembers its size.", 374.0f, 86.0f, 322.0f, 60.0f);
        text ("Save writes a preset file with the whole sound: wavetables, modulation and macro names.", 374.0f, 342.0f, 322.0f, 60.0f);
        struct Hint { const char* keys; const char* what; };
        float y = 44.0f;
        for (auto h : { Hint { "Drag", "Change a value" }, { "Shift + drag", "Fine adjustment" }, { "Double-click", "Default value" }, { "Double-click value", "Type it: 1.2k, -6 dB, 30 L, A3" },
                        { "Wheel, arrow keys", "One step. With Shift, a tenth" }, { "Enter", "Type a value" }, { "Right-click", "Modulation, automation and more" }, { "Drag ENV, LFO, macro", "Drop it on a control to modulate it" },
                        { "Drag the outer ring", "Modulation amount" }, { "Double-click ring", "Remove that modulation" }, { "A to L, W to P", "Play notes from the computer" }, { "Space", "Play and stop" } })
        {
            words (t, h.keys, { 732.0f, y, 150.0f, 20.0f });
            words (t, h.what, { 884.0f, y, 200.0f, 20.0f }, juce::Justification::centredLeft, 12.5f, tone::soft);
            y += 30.0f;
        }
    });
}

void SettingsPage::tick()
{
    const int q = shared.synth.getQuality();
    int i = 0;
    for (auto* b : { &normal, &high, &exporting }) { if (b->lit != (i == q)) { b->lit = i == q; b->repaint(); } ++i; }
}

//==============================================================================
EnvPanel::EnvPanel (Shared& s)
    : shared (s), screen (s), attack (s, env (0, envAttack), "A", 18), decay (s, env (0, envDecay), "D", 18), sustain (s, env (0, envSustain), "S", 18), release (s, env (0, envRelease), "R", 18),
      level (s), gain (s, followGain, "Gain", 50), rise (s, followAttack, "Attack", 50), fall (s, followRelease, "Release", 50)
{
    setInterceptsMouseClicks (false, true);
    const char* const names[] = { "ENV 1  Amp", "ENV 2  Filter", "ENV 3", "ENV 4" };
    const int widths[] = { 104, 110, 72, 72 };
    int x = 8;
    for (int e = 0; e < numEnvs; ++e)
    {
        auto* t = tabs.add (new Tab (s, fromEnv + e, names[e], [this, e] { pick (e); }));
        t->chosen = [this, e] { return which == e; };
        t->setTooltip ("Click to edit. Drag onto a control to modulate it");
        t->setBounds (x, 6, widths[e], 24);
        x += widths[e] + 4;
        addAndMakeVisible (t);
    }
    auto* follow = tabs.add (new Tab (s, fromFollower, "Follower", [this] { pick (numEnvs); }));
    follow->chosen = [this] { return which == numEnvs; };
    follow->setTooltip ("Follows how loud the sound is before the effects. Drag onto a control to modulate it");
    follow->setBounds (x, 6, 86, 24);
    addAndMakeVisible (follow);
    addAndMakeVisible (screen);
    addChildComponent (level);
    screen.setBounds (8, 36, 504, 142);
    level.setBounds (8, 36, 504, 142);
    gain.setTitle ("Follower Gain");
    rise.setTitle ("Follower Attack");
    fall.setTitle ("Follower Release");
    int yb = 41;
    for (auto* b : { &gain, &rise, &fall }) { b->setBounds (522, yb, 122, 25); yb += 35; addChildComponent (b); }
    int y = 41;
    for (auto* b : { &attack, &decay, &sustain, &release }) { b->setBounds (526, y, 116, 25); y += 35; addAndMakeVisible (b); }
    pick (0);
}

void EnvPanel::pick (int e)
{
    which = e;
    const bool follows = e == numEnvs;
    screen.setVisible (! follows);
    level.setVisible (follows);
    for (auto* b : { &attack, &decay, &sustain, &release }) b->setVisible (! follows);
    for (auto* b : { &gain, &rise, &fall }) b->setVisible (follows);
    for (auto* t : tabs) t->repaint();
    if (follows) return;
    const auto n = "ENV " + juce::String (e + 1) + " ";
    attack.setIndex (env (e, envAttack), toEnv + 4 * e);
    decay.setIndex (env (e, envDecay), toEnv + 4 * e + 1);
    sustain.setIndex (env (e, envSustain), toEnv + 4 * e + 2);
    release.setIndex (env (e, envRelease), toEnv + 4 * e + 3);
    attack.setTitle (n + "Attack"); decay.setTitle (n + "Decay"); sustain.setTitle (n + "Sustain"); release.setTitle (n + "Release");
    screen.show (e);
}

void EnvPanel::tick()
{
    level.tick();                               // también cuando no se ve: al abrirlo, los últimos segundos ya están
    if (which < numEnvs) screen.tick();
}

//==============================================================================
LfoPanel::LfoPanel (Shared& s, LfoTools& t)
    : shared (s), tools (t), screen (s, t, false), shape (s, lfo (0, lfoShape), "Shape"), division (s, lfo (0, lfoBeats), "Rate"), sync (s, lfo (0, lfoSync), "Sync", "Sync"),
      rate (s, lfo (0, lfoHz), "Rate", 0), phase (s, lfo (0, lfoPhase), "Phase", 0), soft (s, lfo (0, lfoSmooth), "Smooth", 0), depth (s, route (0, routeAmount), "Depth", 0),
      trigger (s, lfo (0, lfoTrigger), "Trigger", { "Note", "Free", "Once" }), polarity (s, lfo (0, lfoPolarity), "Polarity", { "Bipolar", "Uni" }), target ("Destination", "Where this LFO goes"), expand ("Open LFO Editor", "Edit this LFO in a large view, with brushes and saved shapes", Icon::expand),
      across ("LFO Grid", "How many columns the grid has"), levels ("LFO Rows", "How many rows the grid has"), snap ("Snap to Grid", "On, points stick to the grid. Off, they go anywhere. Hold Alt to do the opposite"),
      steps (s), stepRate (s, seqBeats, "Sequencer Rate"), length (s, seqLength, "Sequencer Length", 0), glideTime (s, seqGlide, "Sequencer Glide", 0), swing (s, seqSwing, "Sequencer Swing", 0),
      stepTrigger (s, seqTrigger, "Sequencer Trigger", { "Note", "Song" }), patterns ("Patterns", "Start from a pattern")
{
    setInterceptsMouseClicks (false, true);
    for (int l = 0; l < numLfos; ++l)
    {
        auto* t = tabs.add (new Tab (s, fromLfo + l, "LFO " + juce::String (l + 1), [this, l] { pick (l); }));
        t->chosen = [this, l] { return which == l; };
        t->setTooltip ("Click to edit. Drag onto a control to modulate it");
        t->setBounds (8 + 54 * l, 6, 53, 24);
        addAndMakeVisible (t);
    }
    auto* sequence = tabs.add (new Tab (s, fromSeq, "SEQ", [this] { pick (numLfos); }));
    sequence->chosen = [this] { return which == numLfos; };
    sequence->setTooltip ("The step sequencer. Click to edit. Drag onto a control to modulate it");
    sequence->setBounds (8 + 54 * numLfos, 6, 53, 24);
    addAndMakeVisible (sequence);
    trigger.setTooltip ("Note starts the cycle with every note. Once plays a single cycle and stays at its end. Free is one cycle for all of them and, with Sync, follows the song. Only macros and MIDI can move the rate of a Free LFO");
    polarity.setTooltip ("Bipolar goes from -100 to +100 %. Uni goes from 0 to 100 %");
    soft.setTooltip ("Rounds the steps and corners of the shape");
    stepTrigger.setTooltip ("Note starts at step 1 with every note. Song follows the position of the song, so all notes share the step");
    length.setTooltip ("How many steps before it starts over");
    swing.setTooltip ("Delays every second step. At 100 % the first one lasts twice as long");
    glideTime.setTooltip ("Slides into each step instead of jumping");
    shape.onPick = [this] (int v)
    {
        // Al pasar a Drawn, el dibujo empieza por la forma que había; si ya hay uno hecho, se queda
        const int old = shared.choice (lfo (which, lfoShape));
        shared.synth.setMany ({ { lfo (which, lfoShape), (float) v } }, "LFO Shape");
        if (v == drawn && old != drawn && shared.synth.getShape (which) == Origin2::shapeOf (sine)) shared.synth.setShape (which, Origin2::shapeOf (old), false);
    };
    patterns.onClick = [this] { openPatterns(); };
    patterns.textSize = 12.5f;
    target.textSize = 12.5f;
    target.onClick = [this] { openTargets(); };
    depth.words = [this] (float) { return current < 0 ? txt ("—") : fx::Effect::format (depth.spec(), depth.real()); };
    for (juce::Component* c : std::initializer_list<juce::Component*> { &screen, &shape, &division, &sync, &rate, &phase, &soft, &depth, &trigger, &polarity, &target, &expand }) addAndMakeVisible (c);
    for (auto* b : { &across, &levels, &snap }) { b->textSize = 12.0f; addAndMakeVisible (b); }
    snap.setButtonText ("Snap");
    across.onClick = [this] { gridMenu (*this, across, tools, true); };
    levels.onClick = [this] { gridMenu (*this, levels, tools, false); };
    snap.onClick = [this] { tools.snap = ! tools.snap; tick(); };
    across.setBounds (432, 153, 72, 24);
    levels.setBounds (508, 153, 72, 24);
    snap.setBounds (584, 153, 66, 24);
    depth.setTooltip ("How much this LFO moves its destination");
    expand.flat = true;
    expand.onClick = [this] { if (onExpand) onExpand(); };
    expand.setBounds (626, 6, 24, 24);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &steps, &stepRate, &length, &glideTime, &swing, &stepTrigger, &patterns }) addChildComponent (c);
    steps.setBounds (8, 36, 412, 142);
    patterns.setBounds (502, 6, 148, 24);
    stepRate.setBounds (470, 40, 90, 24);
    length.setBounds (610, 40, 40, 24);
    glideTime.setBounds (470, 68, 60, 24);
    swing.setBounds (590, 68, 60, 24);
    stepTrigger.setBounds (470, 96, 116, 24);
    screen.setBounds (8, 36, 412, 142);
    shape.setBounds (502, 6, 120, 24);
    sync.setBounds (432, 40, 52, 24);
    division.setBounds (538, 40, 112, 24);
    rate.setBounds (538, 40, 112, 24);
    phase.setBounds (474, 68, 56, 24);
    soft.setBounds (590, 68, 60, 24);
    trigger.setBounds (432, 96, 120, 24);
    polarity.setBounds (558, 96, 92, 24);
    target.setBounds (466, 125, 116, 24);
    depth.setBounds (586, 125, 64, 24);
    pick (0);
}

void LfoPanel::pick (int l)
{
    which = l;
    current = -1;
    const bool sequence = l == numLfos;
    for (juce::Component* c : std::initializer_list<juce::Component*> { &screen, &shape, &division, &sync, &rate, &phase, &soft, &trigger, &polarity, &expand, &across, &levels, &snap }) c->setVisible (! sequence);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &steps, &stepRate, &length, &glideTime, &swing, &stepTrigger, &patterns }) c->setVisible (sequence);
    for (auto* t : tabs) t->repaint();
    repaint();
    if (onShow) onShow (l);
    if (sequence)
    {
        target.setTitle ("Sequencer Destination");
        depth.setTitle ("Sequencer Depth");
        tick();
        return;
    }
    const auto n = "LFO " + juce::String (l + 1) + " ";
    shape.setIndex (lfo (l, lfoShape));
    division.setIndex (lfo (l, lfoBeats));
    sync.setIndex (lfo (l, lfoSync));
    rate.setIndex (lfo (l, lfoHz), toLfoRate + l);
    phase.setIndex (lfo (l, lfoPhase));
    soft.setIndex (lfo (l, lfoSmooth));
    soft.setTitle (n + "Smooth");
    trigger.setIndex (lfo (l, lfoTrigger));
    polarity.setIndex (lfo (l, lfoPolarity));
    shape.setTitle (n + "Shape"); division.setTitle (n + "Division"); sync.setTitle (n + "Sync"); rate.setTitle (n + "Rate"); phase.setTitle (n + "Phase");
    trigger.setTitle (n + "Trigger"); polarity.setTitle (n + "Polarity"); target.setTitle (n + "Destination"); depth.setTitle (n + "Depth");
    screen.show (l);
    tick();
}

void LfoPanel::paint (juce::Graphics& g)
{
    const auto label = [&g] (const char* t, float x, float y, float w) { words (g, t, { x, y, w, 24.0f }); };
    if (which < numLfos)
    {
        label ("Rate", 494, 40, 42);
        label ("Phase", 432, 68, 42);
        label ("Smooth", 538, 68, 52);
    }
    else
    {
        label ("Rate", 432, 40, 38);
        label ("Steps", 570, 40, 40);
        label ("Glide", 432, 68, 38);
        label ("Swing", 542, 68, 48);
        label ("Start", 432, 96, 38);
    }
    label ("Dest", 432, 125, 34);
}

/** Puntos de partida, en un paso de deshacer. */
void LfoPanel::openPatterns()
{
    const auto safe = juce::Component::SafePointer<LfoPanel> (this);
    juce::PopupMenu m;
    const auto add = [&] (const char* name, std::function<float (int, int)> of)
    {
        m.addItem (name, [safe, of, name]
        {
            if (safe == nullptr) return;
            std::vector<std::pair<int, float>> values;
            const int length = juce::jmax (1, safe->shared.choice (seqLength));
            for (int i = 0; i < numSteps; ++i) values.push_back ({ seqStep0 + i, juce::jlimit (-100.0f, 100.0f, std::round (of (i, length))) });
            safe->shared.synth.setMany (values, juce::String ("Pattern: ") + name);
        });
    };
    add ("Ramp Up", [] (int i, int n) { return n < 2 ? 100.0f : -100.0f + 200.0f * (float) (i % n) / (float) (n - 1); });
    add ("Ramp Down", [] (int i, int n) { return n < 2 ? 100.0f : 100.0f - 200.0f * (float) (i % n) / (float) (n - 1); });
    add ("Up and Down", [] (int i, int n) { const float t = (float) (i % n) / (float) n; return 100.0f - 400.0f * std::abs (t - 0.5f) + 0.0f; });
    add ("Alternate", [] (int i, int) { return i % 2 == 0 ? 100.0f : -100.0f; });
    add ("Every Fourth", [] (int i, int) { return i % 4 == 0 ? 100.0f : 0.0f; });
    add ("Random", [random = std::make_shared<juce::Random>()] (int, int) { return random->nextFloat() * 200.0f - 100.0f; });
    m.addSeparator();
    add ("Clear", [] (int, int) { return 0.0f; });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (patterns).withDeletionCheck (*this));
}

void LfoPanel::openTargets()
{
    const auto safe = juce::Component::SafePointer<LfoPanel> (this);
    const auto routes = shared.routesFrom (source());
    juce::PopupMenu m;
    for (int r : routes)
        m.addItem (shared.nameOf (shared.wires[(size_t) r].dest), true, r == current, [safe, r] { if (safe != nullptr) { safe->current = r; safe->tick(); } });
    if (! routes.empty()) m.addSeparator();
    m.addSubMenu ("Add Destination", destinationMenu (shared, noDest, [safe] (int d)
    {
        if (safe == nullptr) return;
        if (const int r = safe->shared.connect (safe->source(), d); r >= 0) safe->current = r;
        safe->tick();
    }));
    if (current >= 0) m.addItem ("Remove " + shared.nameOf (shared.wires[(size_t) current].dest), [safe] { if (safe != nullptr) { safe->shared.disconnect (safe->current); safe->current = -1; safe->tick(); } });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target).withDeletionCheck (*this));
}

void LfoPanel::tick()
{
    if (which < numLfos)
    {
        screen.tick();
        const bool synced = shared.value (lfo (which, lfoSync)) > 0.5f;
        division.setVisible (synced);
        rate.setVisible (! synced);
        if (const auto a = "Grid " + juce::String (tools.across); across.getButtonText() != a) across.setButtonText (a);
        if (const auto a = "Rows " + juce::String (tools.levels); levels.getButtonText() != a) levels.setButtonText (a);
        if (snap.lit != tools.snap) { snap.lit = tools.snap; snap.repaint(); }
    }
    else steps.tick();

    const auto routes = shared.routesFrom (source());
    if (std::find (routes.begin(), routes.end(), current) == routes.end()) current = routes.empty() ? -1 : routes.front();
    const auto text = current < 0 ? juce::String ("None") : shared.nameOf (shared.wires[(size_t) current].dest) + (routes.size() > 1 ? "  +" + juce::String ((int) routes.size() - 1) : juce::String());
    if (target.getButtonText() != text) target.setButtonText (text);
    if (current >= 0 && depth.getIndex() != route (current, routeAmount)) depth.setIndex (route (current, routeAmount));
    if (const float alpha = current >= 0 ? 1.0f : 0.5f; depth.getAlpha() != alpha)
    {
        depth.setEnabled (current >= 0);
        depth.setAlpha (alpha);
        depth.repaint();
    }
}

//==============================================================================
Keys::Keys (Shared& s, juce::MidiKeyboardState& state)  : juce::MidiKeyboardComponent (state, horizontalKeyboard), shared (s)
{
    setTitle ("Keyboard");
    setAvailableRange (24, 96);
    setScrollButtonsVisible (false);
    setOctaveForMiddleC (4);
    setVelocity (0.95f, true);
    setWantsKeyboardFocus (false);              // las teclas del ordenador llegan por la ventana: así no suenan dos veces
    setMouseClickGrabsKeyboardFocus (false);
    setBlackNoteLengthProportion (0.60f);
    setBlackNoteWidthProportion (0.62f);
    setColour (shadowColourId, juce::Colours::transparentBlack);
    setColour (whiteNoteColourId, tone::screen);        // lo que se ve entre tecla y tecla
    setColour (keySeparatorLineColourId, juce::Colours::transparentBlack);
}

bool Keys::mouseDownOnKey (int, const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return false;
    // Toca siempre este instrumento, aunque la pista elegida sea otra
    if (auto* track = AudioEngine::getTrackOf (shared.synth.getParam (0)); track != nullptr && shared.audio.getSelectedTrack() != track) shared.audio.selectTrack (track);
    return true;
}

void Keys::tick()
{
    const auto& view = shared.synth.getView();
    for (int i = 0; i < 4; ++i)
    {
        const auto now = view.keys[i].load (std::memory_order_relaxed), changed = now ^ lit[(size_t) i];
        if (changed == 0) continue;
        lit[(size_t) i] = now;
        for (int b = 0; b < 32; ++b)
            if ((changed >> b) & 1u)
                if (const int note = i * 32 + b; note >= getRangeStart() && note <= getRangeEnd()) repaint (getRectangleForKey (note).getSmallestIntegerContainer().expanded (1));
    }
}

void Keys::drawWhiteNote (int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour, juce::Colour)
{
    down = down || isLit (note);
    const auto key = r.reduced (0.8f, 0.0f).withTrimmedTop (-4.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (down ? 0xfff5b477 : 0xffe9e2da), key.getY(), juce::Colour (down ? 0xfff9c894 : over ? 0xffffffff : 0xfffaf6f1), key.getBottom()));
    g.fillRoundedRectangle (key, 3.0f);
    g.setColour (juce::Colours::black.withAlpha (0.28f));
    g.drawRoundedRectangle (key, 3.0f, 0.8f);
    g.setColour (juce::Colours::black.withAlpha (0.14f));
    g.fillRect (key.getX() + 2.0f, key.getBottom() - 2.6f, key.getWidth() - 4.0f, 1.8f);
    if (note % 12 == 0)
    {
        g.setColour (tone::text);
        g.setFont (font (g, 11.5f));
        g.drawText ("C" + juce::String (note / 12 - 1), r.withTrimmedBottom (5.0f), juce::Justification::centredBottom, false);
    }
}

void Keys::drawBlackNote (int note, juce::Graphics& g, juce::Rectangle<float> r, bool down, bool over, juce::Colour)
{
    down = down || isLit (note);
    const auto key = r.withTrimmedTop (-4.0f);
    g.setColour (juce::Colours::black.withAlpha (0.30f));
    g.fillRoundedRectangle (key.translated (1.2f, 2.0f), 2.4f);
    g.setColour (juce::Colour (0xff161412));
    g.fillRoundedRectangle (key, 2.4f);
    const auto top = key.reduced (2.0f, 0.0f).withTrimmedBottom (down ? 3.5f : 7.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (down ? 0xffb0642c : 0xff3d3835), top.getY(), juce::Colour (down ? 0xffe08a45 : over ? 0xff5a534e : 0xff2a2624), top.getBottom()));
    g.fillRoundedRectangle (top, 1.8f);
}

//==============================================================================
Wheel::Wheel (Shared& s, bool p)  : shared (s), pitch (p)
{
    setTitle (p ? "Pitch Wheel" : "Mod Wheel");
    setTooltip (p ? "Pitch bend. Drag its name onto a control to modulate it" : "Mod wheel (CC 1). Drag its name onto a control to modulate it");
}

void Wheel::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const auto foot = r.removeFromBottom (17.0f);
    g.setColour (tone::text);
    g.setFont (font (g, 12.0f));
    g.drawText (pitch ? "Pitch" : "Mod", foot, juce::Justification::centred, false);
    const auto well_ = r.withSizeKeepingCentre (26.0f, r.getHeight() - 2.0f);
    g.setColour (juce::Colour (0xff141210));
    g.fillRoundedRectangle (well_, 5.0f);
    const auto w = well_.reduced (3.0f, 3.0f);
    juce::ColourGradient body (juce::Colour (0xff12100f), w.getX(), w.getY(), juce::Colour (0xff12100f), w.getX(), w.getBottom(), false);
    body.addColour (0.5, juce::Colour (0xff5a534e));
    g.setGradientFill (body);
    g.fillRoundedRectangle (w, 3.0f);

    // Los surcos se juntan hacia los bordes, como en una rueda de verdad
    const float turn = (pitch ? value : value * 2.0f - 1.0f) * 0.9f;
    for (int i = -9; i <= 9; ++i)
    {
        const float a = (float) i * 0.24f - turn;
        if (std::abs (a) > 1.45f) continue;
        g.setColour (juce::Colours::black.withAlpha (0.55f * std::cos (a)));
        g.fillRect (w.getX() + 1.0f, w.getCentreY() + std::sin (a) * w.getHeight() * 0.5f, w.getWidth() - 2.0f, 1.0f);
    }
    if (const float y = w.getCentreY() - std::sin (turn) * w.getHeight() * 0.5f; true)
    {
        g.setColour (turning ? tone::amber : tone::light);
        g.fillRoundedRectangle (w.getX() + 1.0f, y - 1.6f, w.getWidth() - 2.0f, 3.2f, 1.4f);
    }
}

void Wheel::send (float v)
{
    value = v;
    repaint();
    if (auto* track = AudioEngine::getTrackOf (shared.synth.getParam (0)); track != nullptr && shared.audio.getSelectedTrack() != track) shared.audio.selectTrack (track);
    sendLiveMidi (shared.audio, pitch ? juce::MidiMessage::pitchWheel (1, juce::jlimit (0, 16383, juce::roundToInt (8192.0f + v * 8191.0f))) : juce::MidiMessage::controllerEvent (1, 1, juce::roundToInt (v * 127.0f)));
}

void Wheel::mouseDown (const juce::MouseEvent& e)
{
    carrying = e.y >= getHeight() - 17;
    if (carrying) { shared.choose (pitch ? fromBend : fromWheel); return; }
    turning = true;
    start = value;
}

void Wheel::mouseDrag (const juce::MouseEvent& e)
{
    if (carrying)
    {
        if (e.getDistanceFromDragStart() > 5 && shared.onCarry) shared.onCarry (pitch ? fromBend : fromWheel, shared.canvas->getLocalPoint (this, e.getPosition()), false);
        return;
    }
    send (juce::jlimit (pitch ? -1.0f : 0.0f, 1.0f, start - (float) e.getDistanceFromDragStartY() / (pitch ? 34.0f : 62.0f)));
}

void Wheel::mouseUp (const juce::MouseEvent& e)
{
    if (std::exchange (carrying, false))
    {
        if (shared.carried != noSource && shared.onCarry) shared.onCarry (pitch ? fromBend : fromWheel, shared.canvas->getLocalPoint (this, e.getPosition()), true);
        return;
    }
    turning = false;
    if (pitch) send (0.0f);
    repaint();
}

void Wheel::tick()
{
    if (turning) return;
    const auto& view = shared.synth.getView();
    if (const float now = (pitch ? view.bend : view.wheel).load (std::memory_order_relaxed); std::abs (now - value) > 0.004f) { value = now; repaint(); }
}

//==============================================================================
PresetBar::PresetBar (Shared& s)
    : shared (s), previous ("Previous Preset", "Previous preset", Icon::left), next ("Next Preset", "Next preset", Icon::right), name ("Preset", "Browse, open and save presets")
{
    for (auto* b : { &previous, &next, &name }) { b->flat = b->onScreen = true; addAndMakeVisible (b); }
    name.textSize = 15.0f;
    previous.onClick = [this] { step (-1); };
    next.onClick = [this] { step (1); };
    name.onClick = [this] { if (onBrowse) onBrowse(); };
}

void PresetBar::resized()
{
    auto r = getLocalBounds();
    previous.setBounds (r.removeFromLeft (28));
    next.setBounds (r.removeFromRight (28));
    name.setBounds (r.reduced (2, 0));
}

bool PresetBar::tick()
{
    auto& synth = shared.synth;
    const auto text = (synth.isComparing() ? "Original: " : "") + synth.getPresetName() + (synth.isEdited() && ! synth.isComparing() ? " *" : "");
    if (name.getButtonText() == text) return false;
    name.setButtonText (text);
    name.setTitle ("Preset, " + text);
    return true;
}

void PresetBar::load (const juce::var& patch)
{
    juce::String note;
    if (! shared.synth.loadPreset (patch, note) || note.isNotEmpty()) shared.say (note);
    shared.refresh();
    tick();
}

void PresetBar::load (const Presets::Item& item)
{
    juce::String error;
    const auto patch = item.file == juce::File() ? item.patch : Presets::read (item.file, error);
    if (patch.isVoid()) shared.say (error); else load (patch);
}

/** El de antes o el de después, de los que enseña el buscador. */
void PresetBar::step (int by)
{
    if (! getList) return;
    const auto& all = getList();
    if (all.empty()) return;
    const int n = (int) all.size();
    int at = by > 0 ? -1 : n;
    for (int i = 0; i < n; ++i) if (all[(size_t) i].name == shared.synth.getPresetName()) at = i;
    load (Presets::Item (all[(size_t) ((at + by + n) % n)]));
}

void PresetBar::open()
{
    chooser = std::make_unique<juce::FileChooser> ("Open ORIGIN Preset", Presets::folder(), juce::String ("*") + Presets::extension);
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<PresetBar> (this)] (const juce::FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == juce::File()) return;
        juce::String error;
        if (const auto patch = Presets::read (c.getResult(), error); ! patch.isVoid()) safe->load (patch); else safe->shared.say (error);
    });
}

void PresetBar::save()
{
    typeOver (shared, name, name.getLocalBounds(), shared.synth.getPresetName(), [safe = juce::Component::SafePointer<PresetBar> (this)] (const juce::String& typed)
    {
        const auto legal = juce::File::createLegalFileName (typed.trim()).trim();
        if (safe == nullptr || legal.isEmpty()) return;
        safe->write (Presets::folder().getChildFile (legal + Presets::extension), legal, false);
    });
}

void PresetBar::write (const juce::File& file, const juce::String& title, bool replace)
{
    if (file.existsAsFile() && ! replace)
    {
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle ("Replace Preset").withMessage ("\"" + title + "\" already exists. Replace it?")
                                                              .withButton ("Replace", 1).withButton ("Cancel", 0).withAssociatedComponent (this),
                                      [safe = juce::Component::SafePointer<PresetBar> (this), file, title] (int r) { if (r == 1 && safe != nullptr) safe->write (file, title, true); });
        return;
    }
    juce::String error;
    auto& edit = shared.audio.getEdit();
    if (! Presets::write (file, shared.synth.makePatch(), title, error, edit.editFileRetriever ? kick::SampleStore::projectSamples (edit.editFileRetriever()) : juce::File())) { shared.say (error); return; }
    shared.synth.getUndoManager()->beginNewTransaction ("Save ORIGIN Preset");
    shared.synth.setPresetName (title);
    shared.say (error.isNotEmpty() ? error : "Saved \"" + title + "\"");
    if (onSaved) onSaved();
    tick();
}

//==============================================================================
static constexpr const char* lfoGridKey = "origin2LfoGrid";

Canvas::Canvas (AudioEngine& a, Origin2& s, std::function<void (float)> onSize)
    : audio (a), synth (s), keep (&s), shared (a, s), listener (s),
      presets (shared), slotA ("A", "Sound A"), slotB ("B", "Sound B"), copySlot ("Copy to the Other Slot", "Copy this sound to the other slot", Icon::copy), compare ("Compare", "Hear the preset as it was loaded. Click again to go back to your sound; changes made in between are dropped (Undo brings them back)"),
      saveButton ("Save", "Save this sound as a preset"), undoButton ("Undo", "Undo", Icon::undo), redoButton ("Redo", "Redo", Icon::redo),
      mode (shared, origin2::mode, "Voice Mode", { "Poly", "Mono", "Legato" }), driftBox (shared, drift, "Drift", 34, toDrift), varianceBox (shared, variance, "Variance", 56), voices (shared, polyphony, "Voices", 48), glideBox (shared, glide, "Glide", 40), bend (shared, bendRange, "Bend", 38),
      output (shared, volume, "Output", toVolume, 38.0f, true), envelopes (shared), lfos (shared, lfoTools), lfoEditor (shared, lfoTools), browser (shared), keys (shared, a.getKeyboardState()), pitchWheel (shared, true), modWheel (shared, false)
{
    setTitle ("ORIGIN");
    setWantsKeyboardFocus (true);
    shared.canvas = this;
    lfoTools.read (savedTools = audio.getSettings().getValue (lfoGridKey));
    shared.onMessage = [this] (const juce::String& t) { say (t); };
    shared.onCarry = [this] (int source, juce::Point<int> at, bool dropped) { carry (source, at, dropped); };
    shared.refresh();

    for (auto* b : { &copySlot, &undoButton, &redoButton }) b->flat = true;
    presets.setBounds (396, 11, 320, 28);
    addAndMakeVisible (presets);
    slotA.setBounds (738, 11, 34, 28);
    slotB.setBounds (771, 11, 34, 28);
    copySlot.setBounds (808, 13, 24, 24);
    compare.setBounds (844, 11, 78, 28);
    saveButton.setBounds (928, 11, 60, 28);
    undoButton.setBounds (1002, 11, 28, 28);
    redoButton.setBounds (1032, 11, 28, 28);
    for (auto* b : { &slotA, &slotB, &copySlot, &compare, &saveButton, &undoButton, &redoButton }) addAndMakeVisible (b);

    slotA.onClick = [this] { synth.chooseSlot (false); };
    slotB.onClick = [this] { synth.chooseSlot (true); };
    copySlot.onClick = [this] { synth.copyToOtherSlot(); say (synth.isOnB() ? "B copied to A" : "A copied to B"); };
    compare.onClick = [this] { synth.compare (! synth.isComparing()); };
    saveButton.onClick = [this] { presets.save(); };
    // Deshacer y rehacer, los de Valley: la ventana puede desaparecer con el instrumento
    undoButton.onClick = [] { pressInValley ({ 'Z', juce::ModifierKeys::commandModifier, 0 }); };
    redoButton.onClick = [] { pressInValley ({ 'Z', juce::ModifierKeys::commandModifier | juce::ModifierKeys::shiftModifier, 0 }); };

    // FX va detrás del sinte, aunque llegara la última
    const char* const names[] = { "Synth", "Mod Matrix", "Settings", "Effects" };
    const int lefts[] = { 12, 184, 296, 98 }, widths[] = { 82, 108, 88, 82 };
    for (int i = 0; i < 4; ++i)
    {
        auto* t = pageTabs.add (new Push (names[i], {}));
        t->flat = true;
        t->textSize = 14.0f;
        t->onClick = [this, i] { showPage (i); };
        t->setBounds (lefts[i], 53, widths[i], 30);
        addAndMakeVisible (t);
    }
    driftBox.setBounds (572, 56, 94, 24);
    varianceBox.setBounds (680, 56, 112, 24);
    driftBox.setTooltip ("Each oscillator of each note wanders slowly around its pitch, up to 10 cents. The average stays in tune");
    varianceBox.setTooltip ("Each note starts a little different: level, attack, brightness and phase. At 0 % every hit is identical");
    mode.setBounds (806, 56, 174, 24);
    voices.setBounds (996, 56, 90, 24);
    glideBox.setBounds (1100, 56, 112, 24);
    bend.setBounds (1226, 56, 90, 24);
    mode.setTooltip ("Poly plays chords. Mono restarts every note. Legato slides between tied notes without restarting");
    glideBox.setTooltip ("Time to slide from one note to the next. In Mono and Legato, only when notes overlap");
    voices.setTitle ("Voices");
    bend.setTitle ("Pitch Bend Range");
    for (auto* c : std::initializer_list<juce::Component*> { &driftBox, &varianceBox, &mode, &voices, &glideBox, &bend }) addAndMakeVisible (c);

    pages[0] = std::make_unique<SynthPage> (shared, listener);
    pages[1] = std::make_unique<MatrixPage> (shared);
    pages[2] = std::make_unique<SettingsPage> (shared, std::move (onSize));
    pages[3] = std::make_unique<FxPage> (shared, listener);
    for (auto& p : pages) { p->setBounds (4, 90, 1092, 492); addChildComponent (*p); }

    for (int m = 0; m < numMacros; ++m)
    {
        auto* k = macros.add (new Knob (shared, macro0 + m, "Macro " + juce::String (m + 1), noDest, 38.0f, true));
        k->carries = fromMacro + m;
        k->title = [this, m] { return synth.getMacroName (m); };
        k->onRename = [this, m] (const juce::String& t)
        {
            synth.getUndoManager()->beginNewTransaction ("Rename Macro");
            synth.setMacroName (m, t);
        };
        k->setTooltip ("Drag the name onto a control to assign it. Double-click the name to change it");
        k->setBounds (1102 + 68 * (m % 2), 122 + 114 * (m / 2), 68, 104);
        addAndMakeVisible (k);
    }
    output.setBounds (1247, 116, 68, 94);
    meter.setBounds (1251, 216, 62, 358);
    envelopes.setBounds (4, 586, 650, 184);
    lfos.setBounds (658, 586, 658, 184);
    lfoEditor.setBounds (4, 90, 1092, 492);
    addChildComponent (lfoEditor);
    browser.setBounds (4, 90, 1092, 492);
    addChildComponent (browser);
    browser.onClose = [this] { openBrowser (false); };
    browser.onPick = [this] (const Presets::Item& i) { presets.load (i); };
    browser.onOpenFile = [this] { presets.open(); };
    browser.onSave = [this] { presets.save(); };
    presets.onBrowse = [this] { openBrowser (! browser.isVisible()); };
    presets.onSaved = [this] { browser.refresh(); };
    presets.getList = [this]() -> const std::vector<Presets::Item>& { return browser.getShown(); };
    lfoEditor.onClose = [this] { openLfoEditor (false); };
    lfos.onExpand = [this] { openLfoEditor (! lfoEditor.isVisible()); };
    lfos.onShow = [this] (int l) { if (l < numLfos) lfoEditor.show (l); else openLfoEditor (false); };
    pitchWheel.setBounds (14, 780, 42, 94);
    modWheel.setBounds (60, 780, 42, 94);
    keys.setKeyWidth (1194.0f / 43.0f);
    keys.setBounds (118, 780, 1194, 92);
    for (auto* c : std::initializer_list<juce::Component*> { &output, &meter, &envelopes, &lfos, &pitchWheel, &modWheel, &keys }) addAndMakeVisible (c);

    setSize (width, height);
    showPage (0);
    startTimerHz (30);
}

Canvas::~Canvas()       { stopTimer(); }

/** El LFO en grande tapa la página: mientras, ella no se dibuja. */
void Canvas::openLfoEditor (bool open)
{
    if (open == lfoEditor.isVisible()) return;
    if (open) { browser.setVisible (false); lfoEditor.show (lfos.getShown()); }
    lfoEditor.setVisible (open);
    pages[page]->setVisible (! open);
    if (open) lfoEditor.getScreen().grabKeyboardFocus();
    repaint();
}

/** Lo mismo con el buscador. El teclado se queda en la lista: con las letras se puede tocar lo que se elige. */
void Canvas::openBrowser (bool open)
{
    if (open == browser.isVisible()) return;
    if (open) { lfoEditor.setVisible (false); browser.refresh(); browser.tick(); }
    browser.setVisible (open);
    pages[page]->setVisible (! open);
    if (open) browser.focusList(); else if (isShowing()) grabKeyboardFocus();
    repaint();
}

void Canvas::showPage (int p)
{
    lfoEditor.setVisible (false);
    browser.setVisible (false);
    page = p;
    for (int i = 0; i < 4; ++i)
    {
        pages[i]->setVisible (i == p);
        pageTabs[i]->setToggleState (i == p, juce::dontSendNotification);
    }
    tick();
}

void Canvas::paint (juce::Graphics& g)
{
    still.paint (g, *this, [this] (juce::Image& image, float scale)
    {
        metal (image, scale, getLocalBounds().toFloat());
        for (auto r : { juce::Rectangle<float> (1100, 90, 142, 492), juce::Rectangle<float> (1246, 90, 70, 492), envelopes.getBounds().toFloat(), lfos.getBounds().toFloat() }) panel (image, scale, r);
        screen (image, scale, { 394, 9, 324, 32 });
        screen (image, scale, { 42, 622, 474, 141 });            // ENV
        screen (image, scale, { 696, 622, 382, 141 });           // LFO
        screen (image, scale, { 115, 777, 1200, 98 }, 4.0f);     // el hueco del teclado

        juce::Graphics t (image);
        t.addTransform (juce::AffineTransform::scale (scale));
        t.setColour (tone::line.withAlpha (0.8f));
        t.fillRect (0.0f, 49.5f, (float) width, 0.8f);
        t.fillRect (0.0f, 86.0f, (float) width, 0.8f);
        t.setColour (juce::Colours::white.withAlpha (0.45f));
        t.fillRect (0.0f, 50.3f, (float) width, 0.8f);
        t.fillRect (0.0f, 86.8f, (float) width, 0.8f);

        // La marca: el valle de Valley, y el nombre
        const auto mark = juce::ImageCache::getFromMemory (BinaryData::Graphite_png, BinaryData::Graphite_pngSize);
        const auto nameImage = juce::ImageCache::getFromMemory (BinaryData::OriginGraphite_png, BinaryData::OriginGraphite_pngSize);
        t.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        t.drawImageWithin (mark, 10, 0, 50, 50, juce::RectanglePlacement::centred);
        t.setColour (tone::text);
        t.setFont (font (t, 16.5f));
        t.drawText ("Valley S", juce::Rectangle<float> (60, 12, 80, 26), juce::Justification::centredLeft, false);
        t.setColour (tone::line);
        t.fillRect (138.0f, 15.0f, 1.0f, 20.0f);
        t.drawImageWithin (nameImage, 138, 2, 138, 46, juce::RectanglePlacement::centred);

        words (t, "Macros", { 1100, 97, 142, 20 }, juce::Justification::centred, 13.5f);
    });

    // Lo que cambia: la pestaña elegida, el piloto de MIDI y las voces
    const auto tab = pageTabs[page]->getBounds().toFloat();
    g.setColour (tone::ember);
    g.fillRoundedRectangle (tab.getX() + 8.0f, tab.getBottom() + 1.0f, tab.getWidth() - 16.0f, 2.6f, 1.3f);
    drawLamp (g, { 1092, 25 }, 5.0f, midiLit, tone::amber, juce::Colour (0xff8b8179));
    words (g, "MIDI", { 1103, 15, 40, 20 });
    // Con mucho unison o muchos granos caben menos notas: se dice cuántas
    const int sounding = juce::jmax (0, seenVoices);
    const bool tight = seenLimit < juce::roundToInt (shared.value (polyphony));
    words (g, juce::String (sounding) + (tight ? " of " + juce::String (seenLimit) + " voices" : sounding == 1 ? juce::String (" voice") : juce::String (" voices")), { 1146, 15, 92, 20 }, juce::Justification::centredLeft, 12.5f, tone::soft);
    if (synth.isEdited()) words (g, "Edited", { 1240, 15, 70, 20 }, juce::Justification::centredRight, 12.5f, tone::soft);
}

void Canvas::paintOverChildren (juce::Graphics& g)
{
    if (shared.carried != noSource)
    {
        const auto f = font (g, 13.0f);
        const float w = widthOf (f, carriedText) + 22.0f;
        const auto r = juce::Rectangle<float> (w, 26.0f).withPosition (carriedAt.toFloat() + juce::Point<float> (14.0f, 14.0f)).constrainedWithin (getLocalBounds().toFloat());
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0, 2), 5.0f);
        g.setColour (tone::groove);
        g.fillRoundedRectangle (r, 5.0f);
        g.setColour (tone::amber);
        g.drawRoundedRectangle (r.reduced (0.7f), 5.0f, 1.4f);
        g.setFont (f);
        g.setColour (shared.carriedOver != noDest ? tone::amber : tone::trace);
        g.drawText (carriedText, r, juce::Justification::centred, false);
    }
    if (message.isNotEmpty())
    {
        const auto f = font (g, 13.5f);
        const auto r = juce::Rectangle<float> (juce::jmin (1000.0f, widthOf (f, message) + 34.0f), 32.0f).withCentre ({ 550.0f, 560.0f });
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRoundedRectangle (r.translated (0, 3), 6.0f);
        g.setColour (tone::groove);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (tone::trace);
        g.setFont (f);
        g.drawText (message, r, juce::Justification::centred, true);
    }
}

void Canvas::say (const juce::String& t)
{
    message = t;
    messageUntil = juce::Time::getMillisecondCounter() + 4500;
    repaint (40, 535, 1040, 60);
}

void Canvas::tick()
{
    shared.refresh();
    const bool heard = listener.read();
    if (lfoEditor.isVisible() || browser.isVisible())
    {
        if (browser.isVisible()) browser.tick(); else lfoEditor.tick();
        if (! heard) listener.spectrum.fall (4.0f);
    }
    else if (page == 0)
    {
        auto& synthPage = getSynthPage();
        if (shared.carried != noSource) synthPage.getFilters().waitOver (synthPage.getFilters().getLocalPoint (this, carriedAt));
        synthPage.tick (heard);
    }
    else if (page == 1) static_cast<MatrixPage&> (*pages[1]).tick();
    else if (page == 2) static_cast<SettingsPage&> (*pages[2]).tick();
    else
    {
        auto& effects = getFxPage();
        if (shared.carried != noSource) effects.waitOver (effects.getLocalPoint (this, carriedAt));
        effects.tick (heard);
    }
    if (page != 0 && page != 3 && ! heard) listener.spectrum.fall (4.0f);
    meter.tick (listener, heard);
    envelopes.tick();
    lfos.tick();
    keys.tick();
    pitchWheel.tick();
    modWheel.tick();
    syncAll (*this);

    const auto now = juce::Time::getMillisecondCounter();
    if (message.isNotEmpty() && now > messageUntil) { message = {}; repaint (40, 535, 1040, 60); }

    const auto& view = synth.getView();
    if (const auto n = view.notes.load (std::memory_order_relaxed); n != seenNotes) { seenNotes = n; midiUntil = now + 90; }
    const bool lit = now < midiUntil;
    const int sounding = view.voices.load (std::memory_order_relaxed);
    const int limit = view.limit.load (std::memory_order_relaxed);
    bool top = lit != midiLit || sounding != seenVoices || limit != seenLimit;
    midiLit = lit;
    seenVoices = sounding;
    if (limit < seenLimit && limit < juce::roundToInt (shared.value (polyphony)) && seenLimit >= juce::roundToInt (shared.value (polyphony)))
        say ("This sound is heavy: " + juce::String (limit) + (limit == 1 ? " note fits" : " notes fit") + " at once. Lower Unison or grain Density for more.");
    seenLimit = limit;

    // Lo que no corre prisa, cinco veces por segundo
    if (slowly++ % 6 == 0)
    {
        top = presets.tick() || top;
        if (const auto t = lfoTools.text(); t != savedTools) audio.getSettings().setValue (lfoGridKey, savedTools = t);
        for (auto [b, on] : { std::pair { &slotA, ! synth.isOnB() }, { &slotB, synth.isOnB() }, { &compare, synth.isComparing() } })
            if (b->lit != on) { b->lit = on; b->repaint(); }
        auto& um = audio.getEdit().getUndoManager();
        undoButton.setEnabled (um.canUndo());
        redoButton.setEnabled (um.canRedo());
    }
    if (top) repaint (1080, 8, 240, 36);
}

bool Canvas::keyPressed (const juce::KeyPress& k)
{
    const auto mods = k.getModifiers();
    if (k == juce::KeyPress::escapeKey && browser.isVisible()) { openBrowser (false); return true; }
    if (k == juce::KeyPress::escapeKey && lfoEditor.isVisible()) { openLfoEditor (false); return true; }
    if (k == juce::KeyPress::spaceKey) { pressInValley (k); return true; }
    if (mods.isCommandDown() && ! mods.isAltDown())
        if (const int c = juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) k.getKeyCode()); c == 'Z' || c == 'Y' || c == 'S')
        {
            pressInValley (k);
            return true;
        }
    return false;           // las notas y lo demás, a la ventana
}

//==============================================================================
int Canvas::dropAt (juce::Point<int> p) const
{
    if (page == 0)
        if (const int o = static_cast<const SynthPage&> (*pages[0]).oscillatorAt (p - pages[0]->getPosition()); o >= 0) return o;
    return synth.getDropOscillator();
}

void Canvas::audioOver (juce::Point<int> p, bool over)
{
    if (over && (page != 0 || lfoEditor.isVisible() || browser.isVisible())) showPage (0);            // para que se vea dónde va a caer
    static_cast<SynthPage&> (*pages[0]).showDrop (over ? dropAt (p) : -1);
}

bool Canvas::audioDropped (const AudioPiece& piece, juce::Point<int> p, juce::String& error)
{
    const int o = dropAt (p);
    audioOver (p, false);
    if (! synth.setSample (o, piece, error)) return false;
    say ("\"" + Origin2::textureName (synth.getTextureId (o)) + "\" is now the grain source of OSC " + letterOf (o));
    // Se oye una vez tal cual, si no hay nada sonando que tape
    if (! audio.getEdit().getTransport().isPlaying()) synth.audition (o);
    return true;
}

void Canvas::filesDropped (const juce::StringArray& files, int x, int y)
{
    audioOver ({}, false);
    // Uno por oscilador: del segundo en adelante no hay sitio claro
    juce::StringArray first;
    for (auto& f : files) if (first.isEmpty() && AudioEngine::isAudioFile (juce::File (f))) first.add (f);
    audiodrop::dropFiles (*this, first, [x, y] (int) { return juce::Point<int> (x, y); });
}

int Canvas::targetAt (juce::Point<int> p)
{
    for (auto* c = getComponentAt (p); c != nullptr && c != this; c = c->getParentComponent())
    {
        if (auto* control = dynamic_cast<Control*> (c); control != nullptr && control->getDest() != noDest) return control->getDest();
        if (auto* f = dynamic_cast<FilterScreen*> (c)) return filterDest (f->getShown(), toCutoff);
        if (dynamic_cast<SaturationScreen*> (c) != nullptr) return toSatDrive;
        if (auto* x = dynamic_cast<FxScreen*> (c)) return x->getDest();
        if (auto* x = dynamic_cast<FxModule*> (c)) return x->getDest();
        // Un mando de un efecto metido en la cadena, en su propia cara
        if (auto* x = dynamic_cast<InsertPanel*> (c)) { auto* a = x->paramAt (x->getLocalPoint (this, p)); return a != nullptr ? shared.targetOf (x->getShown(), *a) : (int) noDest; }
        // En el camino de la señal: a lo principal de cada sitio
        if (auto* n = dynamic_cast<PathNode*> (c)) return n->getDest();
    }
    return noDest;
}

void Canvas::carry (int source, juce::Point<int> at, bool dropped)
{
    if (browser.isVisible() && ! dropped) openBrowser (false);
    if (lfoEditor.isVisible() && ! dropped) openLfoEditor (false);          // para que se vean los mandos en los que soltar
    const int over = targetAt (at);
    const auto old = carriedAt;
    if (shared.carried != source || shared.carriedOver != over)
    {
        shared.carried = source;
        shared.carriedOver = over;
        ++shared.version;
        carriedText = sourceName (synth, source) + (over != noDest ? txt ("  →  ") + shared.nameOf (over) : juce::String());
    }
    carriedAt = at;
    if (dropped)
    {
        shared.carried = shared.carriedOver = noSource;
        ++shared.version;
        if (over != noDest) shared.connect (source, over);
    }
    for (auto p : { old, at }) repaint (juce::Rectangle<int> (360, 60).withCentre (p + juce::Point<int> (80, 24)));
    if (dropped) repaint();
}

//==============================================================================
WindowLimits::WindowLimits (juce::Component& c, float smallest, float largest, int width, int height)  : content (c)
{
    inner.setFixedAspectRatio ((double) width / height);
    inner.setSizeLimits (juce::roundToInt ((float) width * smallest), juce::roundToInt ((float) height * smallest), juce::roundToInt ((float) width * largest), juce::roundToInt ((float) height * largest));
}

juce::BorderSize<int> WindowLimits::getAdditionalBorder() const
{
    if (pretend) return *pretend;
    auto* window = dynamic_cast<juce::ResizableWindow*> (content.getTopLevelComponent());
    if (window == nullptr) return {};
    const auto own = window->getContentComponentBorder();                   // nada, con la barra de título del sistema
    juce::BorderSize<int> frame;
    if (auto* peer = window->getPeer())
        if (const auto f = peer->getFrameSizeIfPresent()) frame = *f;
    return { own.getTop() + frame.getTop(), own.getLeft() + frame.getLeft(), own.getBottom() + frame.getBottom(), own.getRight() + frame.getRight() };
}
}

//==============================================================================
namespace valley::origin2
{
namespace
{
    /** El editor para la ventana de Valley: la ventana entera a la escala que toque, con su forma fija. Recuerda el tamaño en cada pantalla. */
    class Editor final  : public te::Plugin::EditorComponent
    {
    public:
        Editor (AudioEngine& a, Origin2& s)  : audio (a), keep (&s), canvas (a, s, [this] (float size) { resizeTo (size); })
        {
            setOpaque (true);
            addAndMakeVisible (canvas);
            const auto* screen = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay();
            const auto area = screen != nullptr ? screen->userBounds : juce::Rectangle<float> (1600.0f, 1000.0f);
            const float fits = juce::jmin ((float) area.getWidth() / ui::Canvas::width, (float) (area.getHeight() - 40) / ui::Canvas::height);
            const auto saved = (float) audio.getSettings().getDoubleValue (key (area), 1.0);
            const float size = juce::jlimit (smallest, juce::jmax (smallest, fits), saved);
            setSize (juce::roundToInt (ui::Canvas::width * size), juce::roundToInt (ui::Canvas::height * size));
            ready = true;
        }

        bool allowWindowResizing() override                                 { return true; }
        juce::ComponentBoundsConstrainer* getBoundsConstrainer() override   { return &limits; }

        void paint (juce::Graphics& g) override                             { g.fillAll (ui::tone::metal); }

        void resized() override
        {
            // Con su forma no sobra nada. Si el sistema impone otra, entera y centrada: nunca cortada
            const float wide = (float) getWidth() / (float) ui::Canvas::width, tall = (float) getHeight() / (float) ui::Canvas::height;
            const bool fits = std::abs (wide * ui::Canvas::height - (float) getHeight()) <= 2.0f;
            const float size = fits ? wide : juce::jmin (wide, tall);
            canvas.setTransform (juce::AffineTransform::scale (size).translated (fits ? 0.0f : std::floor (((float) getWidth() - ui::Canvas::width * size) * 0.5f),
                                                                                 fits ? 0.0f : std::floor (((float) getHeight() - ui::Canvas::height * size) * 0.5f)));
            if (ready && isShowing())
                if (const auto* screen = juce::Desktop::getInstance().getDisplays().getDisplayForRect (getScreenBounds()))
                    audio.getSettings().setValue (key (screen->userBounds), size);
        }

        /** Al abrirse, entera en la pantalla en la que está; si esa pantalla ya no existe, en la principal. */
        void parentHierarchyChanged() override
        {
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Editor> (this)]
            {
                auto* window = safe != nullptr ? safe->getTopLevelComponent() : nullptr;
                if (window == nullptr || window == safe.getComponent() || ! window->isShowing() || std::exchange (safe->placed, true)) return;
                auto& displays = juce::Desktop::getInstance().getDisplays();
                const auto here = window->getScreenBounds();
                const auto* screen = displays.getDisplayForRect (here);
                if (screen == nullptr) screen = displays.getPrimaryDisplay();
                if (screen == nullptr) return;
                const auto room = screen->userBounds.toNearestInt().withTrimmedTop (32);        // la barra de título va por fuera
                if (! room.contains (here)) window->setTopLeftPosition (room.contains (here.getCentre()) ? here.constrainedWithin (room).getPosition() : here.withCentre (room.getCentre()).constrainedWithin (room).getPosition());
            });
        }

        ui::Canvas& getCanvas()     { return canvas; }

    private:
        static constexpr float smallest = 0.72f;
        static juce::String key (juce::Rectangle<float> area)   { return "origin2Size" + juce::String (juce::roundToInt (area.getWidth())) + "x" + juce::String (juce::roundToInt (area.getHeight())); }
        void resizeTo (float size)      { setSize (juce::roundToInt (ui::Canvas::width * size), juce::roundToInt (ui::Canvas::height * size)); }

        AudioEngine& audio;
        te::Plugin::Ptr keep;
        ui::WindowLimits limits { *this, smallest, 3.0f };
        ui::Canvas canvas;
        bool ready = false, placed = false;
    };
}

std::unique_ptr<te::Plugin::EditorComponent> Origin2::createEditor()
{
    if (owner == nullptr) return {};
    return std::make_unique<Editor> (*owner, *this);
}
}
