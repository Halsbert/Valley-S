#include "ChameleonControls.h"
#include "UI/ComputerKeyboard.h"

namespace valley::chameleon::ui
{
juce::Font font (float size, bool bold)     { return juce::Font (Fonts::ui (size, bold)); }

juce::Colour colourOf (int note)
{
    const float h = std::fmod ((float) juce::jmax (0, note) / 30.0f + 0.22f, 1.0f);
    return juce::Colour::fromHSV (h, 0.58f, 0.95f, 1.0f);
}

void panel (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    g.setColour (tone::panel);
    g.fillRoundedRectangle (r, corner);
    g.setColour (tone::line.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), corner, 1.0f);
}

void well (juce::Graphics& g, juce::Rectangle<float> r, float corner)
{
    g.setColour (tone::deep);
    g.fillRoundedRectangle (r, corner);
}

//==============================================================================
void Shared::edit (const std::function<void (Program&)>& f, const juce::String& name, bool commit)
{
    auto p = synth.getProgram();
    f (p);
    if (commit) synth.setProgram (p, name);
    else synth.preview (p);
}

std::vector<int> Shared::chosen() const
{
    const int n = (int) program().zones.size();
    if (program().quick) return n > 0 ? std::vector<int> { 0 } : std::vector<int>();
    std::vector<int> list;
    for (int i : selected) if (i >= 0 && i < n) list.push_back (i);
    return list;
}

int Shared::front() const
{
    const int n = (int) program().zones.size();
    if (n == 0) return -1;
    if (program().quick) return 0;
    for (int i : selected) if (i >= 0 && i < n) return i;
    const int last = synth.getView().lastZone.load();
    return juce::isPositiveAndBelow (last, n) ? last : 0;
}

std::vector<int> Shared::edited() const
{
    const int first = front();
    if (first < 0) return {};
    std::vector<int> list { first };
    if (program().quick) return list;
    std::vector<bool> in (program().zones.size(), everyZone);
    for (int i : chosen()) in[(size_t) i] = true;
    for (int i = 0; i < (int) in.size(); ++i) if (in[(size_t) i] && i != first) list.push_back (i);
    return list;
}

namespace
{
    /** A otra zona, lo mismo que le ha pasado a la que se ve: lo que se cuenta, sumado; lo que va por la muestra, el mismo rato; lo que se elige, igual. */
    void copyChange (const Zone& was, const Zone& now, const Sample* seen, Zone& z, const Sample* own)
    {
        const auto add = [] (auto& to, auto a, auto b, auto low, auto high) { if (a != b) to = juce::jlimit (low, high, to + (b - a)); };
        add (z.root, was.root, now.root, 0, 127);
        add (z.lowKey, was.lowKey, now.lowKey, 0, 127);
        add (z.highKey, was.highKey, now.highKey, 0, 127);
        if (was.lowKey != now.lowKey) z.highKey = juce::jmax (z.highKey, z.lowKey); else z.lowKey = juce::jmin (z.lowKey, z.highKey);
        add (z.lowVel, was.lowVel, now.lowVel, 1, 127);
        add (z.highVel, was.highVel, now.highVel, 1, 127);
        if (was.lowVel != now.lowVel) z.highVel = juce::jmax (z.highVel, z.lowVel); else z.lowVel = juce::jmin (z.lowVel, z.highVel);
        add (z.tune, was.tune, now.tune, -4800.0f, 4800.0f);
        add (z.gain, was.gain, now.gain, -96.0f, 48.0f);
        add (z.pan, was.pan, now.pan, -100.0f, 100.0f);
        const auto same = [] (auto& to, const auto& a, const auto& b) { if (a != b) to = b; };
        same (z.loop, was.loop, now.loop);
        same (z.reverse, was.reverse, now.reverse);
        same (z.oneShot, was.oneShot, now.oneShot);
        same (z.keyTrack, was.keyTrack, now.keyTrack);
        same (z.group, was.group, now.group);
        same (z.offBy, was.offBy, now.offBy);
        if (seen == nullptr || own == nullptr) return;

        const double ratio = own->rate / seen->rate;
        const auto later = [ratio] (int a, int b) { return juce::roundToInt ((b - a) * ratio); };
        const auto last = [&] { return z.end > 0 ? juce::jmin (z.end, own->length) : own->length; };
        if (was.start != now.start) z.start = juce::jlimit (0, juce::jmax (0, last() - 64), z.start + later (was.start, now.start));
        // Un final a tanto del principio deja a todas durando eso
        if (was.end != now.end)
        {
            const int at = z.start + later (now.start, now.end);
            z.end = now.end == 0 || at >= own->length ? 0 : juce::jmax (z.start + 64, at);
        }
        if (z.loop == Loop::off) return;
        const auto turn = [&] { return z.loopEnd > 0 ? juce::jmin (z.loopEnd, last()) : last(); };
        if (was.loopStart != now.loopStart) z.loopStart = juce::jlimit (0, juce::jmax (0, turn() - 16), z.loopStart + later (was.loopStart, now.loopStart));
        if (was.loopEnd != now.loopEnd) z.loopEnd = juce::jlimit (juce::jmin (z.loopStart + 16, last()), last(), turn() + later (was.loopEnd > 0 ? was.loopEnd : seen->length, now.loopEnd > 0 ? now.loopEnd : seen->length));
        if (was.crossfade != now.crossfade) z.crossfade = juce::jlimit (0, juce::jmax (0, juce::jmin (z.loopStart, turn() - z.loopStart)), z.crossfade + later (was.crossfade, now.crossfade));
    }
}

void Shared::editZones (const std::function<void (Zone&)>& f, const juce::String& name, bool commit)
{
    const auto list = edited();
    if (list.empty()) return;
    if (before.size() != program().zones.size()) before = program().zones;
    const auto first = (size_t) list.front();
    const auto seen = synth.getSample (before[first].sample);
    edit ([&] (Program& p)
    {
        f (p.zones[first]);
        for (size_t k = 1; k < list.size(); ++k)
        {
            auto z = before[(size_t) list[k]];
            const auto own = synth.getSample (z.sample);
            copyChange (before[first], p.zones[first], seen.get(), z, own.get());
            p.zones[(size_t) list[k]] = z;
        }
    }, name, commit);
    if (commit) before.clear();
}

void Shared::eachZone (const std::function<void (Zone&, const Sample*)>& f, const juce::String& name)
{
    const auto list = edited();
    if (list.empty()) return;
    edit ([&] (Program& p) { for (int i : list) { auto& z = p.zones[(size_t) i]; const auto own = synth.getSample (z.sample); f (z, own.get()); } }, name);
}

const Zone* Shared::zone() const
{
    const int i = front();
    return i < 0 ? nullptr : &program().zones[(size_t) i];
}

void Shared::reach()
{
    if (auto* track = AudioEngine::getTrackOf (synth.getParam (0)); track != nullptr && audio.getSelectedTrack() != track) audio.selectTrack (track);
}

void Shared::listen (int zone, float velocity)
{
    const auto now = juce::Time::getMillisecondCounter();
    if (zone >= 0)
    {
        listening = zone;
        since = now;
        synth.tryZone (zone, velocity);
        return;
    }
    if (std::exchange (listening, -1) < 0) return;
    // Un clic corto también se tiene que oír
    constexpr int least = 180;
    const int left = least - (int) (now - since);
    if (left <= 0) { synth.tryZone (-1); return; }
    juce::Timer::callAfterDelay (left, [alive = keep, s = &synth, was = synth.getTrials()] { if (s->getTrials() == was) s->tryZone (-1); });
}

void Shared::followNotes()
{
    const auto& view = synth.getView();
    const auto now = view.strikes.load();
    if (std::exchange (strikes, now) == now || ! follow || busy || listening >= 0 || program().quick || selected.size() > 1) return;
    const int z = view.lastZone.load();
    if (juce::isPositiveAndBelow (z, (int) program().zones.size()) && (selected.empty() || selected.front() != z)) choose (z);
}

void Shared::wakeFilter()
{
    if (value (filterOn) > 0.5f) return;
    faces::Link on (audio, synth, filterOn);
    on.begin (false);
    on.move (1.0f);
    on.end();
    say ("Filter on");
}

std::shared_ptr<const Sample> Shared::sample() const
{
    const auto* z = zone();
    return z != nullptr ? synth.getSample (z->sample) : nullptr;
}

void Shared::choose (int i, bool more)
{
    ++selection;
    if (! more) { selected = { i }; return; }
    if (const auto it = std::find (selected.begin(), selected.end(), i); it != selected.end()) selected.erase (it);
    else selected.insert (selected.begin(), i);
}

namespace
{
    /** El hueco para escribir un valor: Intro o irse lo dan por bueno, Escape lo deja. */
    class Typing final  : public juce::TextEditor
    {
    public:
        std::function<void (const juce::String&)> done;
        void finish (bool good)
        {
            if (std::exchange (finished, true)) return;
            const auto text = getText();
            const auto f = done;
            juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<Typing> (this)] { delete safe.getComponent(); });
            setVisible (false);
            if (good && f) f (text);
        }
        bool finished = false;
    };
}

void typeOver (juce::Component& over, juce::Rectangle<int> area, const juce::String& text, std::function<void (const juce::String&)> done)
{
    auto* parent = over.getParentComponent();
    if (parent == nullptr) return;
    auto* t = new Typing();
    t->done = std::move (done);
    t->setFont (font (13.0f));
    t->setJustification (juce::Justification::centred);
    t->setColour (juce::TextEditor::backgroundColourId, tone::deep);
    t->setColour (juce::TextEditor::textColourId, tone::gold);
    t->setColour (juce::TextEditor::outlineColourId, tone::gold);
    t->setColour (juce::TextEditor::focusedOutlineColourId, tone::gold);
    t->setText (text, false);
    t->setBounds ((area + over.getPosition()).withSizeKeepingCentre (juce::jmax (60, area.getWidth()), 22).constrainedWithin (parent->getLocalBounds()));
    t->onReturnKey = [t] { t->finish (true); };
    t->onEscapeKey = [t] { t->finish (false); };
    t->onFocusLost = [t] { t->finish (true); };
    parent->addAndMakeVisible (t);
    t->grabKeyboardFocus();
    t->selectAll();
}

//==============================================================================
Knob::Knob (Shared& s, int index, const juce::String& name, float d, bool c)  : faces::Dial (s.audio, s.synth, index, name), owner (s), size (d), centred (c)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    onDragStart = [this, start = onDragStart]
    {
        start();
        if (touched) touched();
        if (const auto why = idle ? idle() : juce::String(); why.isNotEmpty()) owner.say (why);
    };
    onRightClick = [this] (const juce::MouseEvent&)
    {
        juce::PopupMenu m;
        m.addItem (1, "Type Value...");
        m.addItem (2, "Default Value");
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this), [safe = juce::Component::SafePointer<Knob> (this)] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1) safe->typeValue();
            if (r == 2) { safe->link.reset(); safe->sync(); }
        });
    };
}

void Knob::typeValue()
{
    typeOver (*this, getLocalBounds().removeFromBottom (32).removeFromTop (16), link.text(), [safe = juce::Component::SafePointer<Knob> (this)] (const juce::String& t)
    {
        if (safe == nullptr) return;
        safe->link.set (fx::Effect::parse (safe->link.spec(), t, safe->link.value()));
        safe->sync();
    });
}

void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (e.y > getHeight() - 32) typeValue();
    else faces::Dial::mouseDoubleClick (e);
}

void Knob::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const auto name = r.removeFromBottom (15.0f), words_ = r.removeFromBottom (15.0f);
    const float d = juce::jmin (size, r.getHeight() - 5.0f, r.getWidth() - 6.0f);
    const auto c = juce::Point<float> (r.getCentreX(), r.getBottom() - d * 0.5f - 0.5f);
    const float v = (float) getValue();
    constexpr float a = -2.356f, b = 2.356f;
    const auto arc = [&] (float p, float q, juce::Colour colour)
    {
        juce::Path path;
        path.addCentredArc (c.x, c.y, d * 0.5f, d * 0.5f, 0, a + (b - a) * juce::jmin (p, q), a + (b - a) * juce::jmax (p, q), true);
        g.setColour (colour);
        g.strokePath (path, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    };
    arc (0, 1, tone::line);
    const float from = centred ? 0.5f : 0.0f;
    const auto colour = isHot() ? tone::leaf.brighter (0.3f) : tone::leaf;
    if (std::abs (v - from) > 0.003f) arc (from, v, colour);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xff40554c), c.y - d * 0.34f, juce::Colour (0xff25342e), c.y + d * 0.34f));
    g.fillEllipse (juce::Rectangle<float> (d * 0.68f, d * 0.68f).withCentre (c));
    const float angle = a + (b - a) * v;
    g.setColour (tone::ink);
    g.drawLine ({ c.getPointOnCircumference (d * 0.12f, angle), c.getPointOnCircumference (d * 0.30f, angle) }, 2.0f);
    g.setFont (font (12.0f, true));
    g.drawFittedText (link.text(), words_.toNearestInt(), juce::Justification::centred, 1, 0.7f);
    g.setColour (tone::soft);
    g.setFont (font (11.5f));
    g.drawFittedText (getName(), name.toNearestInt(), juce::Justification::centred, 1, 0.75f);
}

Bar::Bar (Shared& s, int index, const juce::String& name)  : faces::Dial (s.audio, s.synth, index, name)     { setSliderStyle (juce::Slider::LinearHorizontal); setSliderSnapsToMousePosition (false); setMouseCursor (juce::MouseCursor::LeftRightResizeCursor); }

void Bar::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0, 1);
    well (g, r, 3.0f);
    const float v = (float) getValue(), mid = r.getCentreX(), x = r.getX() + r.getWidth() * v;
    g.setColour ((v >= 0.5f ? tone::leaf : tone::coral).withAlpha (isHot() ? 0.75f : 0.5f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (juce::jmin (mid, x), r.getY() + 2, juce::jmax (mid, x), r.getBottom() - 2));
    g.setColour (tone::ink);
    g.setFont (font (11.5f));
    g.drawText (link.text(), r, juce::Justification::centred, false);
}

//==============================================================================
Choice::Choice (const juce::String& name, std::function<juce::StringArray()> i, std::function<int()> g, std::function<void (int)> s)  : items (std::move (i)), get (std::move (g)), set (std::move (s))
{
    setName (name);
    setTitle (name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

Choice::Choice (Shared& s, int param, const juce::String& name)
    : Choice (name, [&s, param] { return s.synth.getSpecs()[(size_t) param].choices; }, [&s, param] { return juce::roundToInt (s.value (param)); },
              [&s, param] (int v) { faces::Link (s.audio, s.synth, param).set ((float) v); }) {}

void Choice::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    if (named)
    {
        g.setColour (tone::soft);
        g.setFont (font (11.5f));
        g.drawFittedText (getName(), r.removeFromTop (15.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.8f);
    }
    g.setColour (isMouseOver() ? juce::Colour (0xff2f423a) : juce::Colour (0xff26352f));
    g.fillRoundedRectangle (r, 4.0f);
    const auto arrow = r.removeFromRight (16.0f).withSizeKeepingCentre (7.0f, 4.0f);
    juce::Path p;
    p.addTriangle (arrow.getTopLeft(), arrow.getTopRight(), { arrow.getCentreX(), arrow.getBottom() });
    g.setColour (tone::soft);
    g.fillPath (p);
    const auto list = items();
    const int i = get();
    g.setColour (i > 0 || named ? tone::ink : tone::soft);
    g.setFont (font (12.0f));
    g.drawFittedText (juce::isPositiveAndBelow (i, list.size()) ? list[i] : juce::String ("-"), r.reduced (6, 0).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
}

void Choice::open()
{
    juce::PopupMenu m;
    const auto list = items();
    for (int i = 0; i < list.size(); ++i) m.addItem (i + 1, list[i], true, i == get());
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this).withMaximumNumColumns (1), [safe = juce::Component::SafePointer<Choice> (this)] (int r)
    {
        if (r > 0 && safe != nullptr) { safe->set (r - 1); if (safe != nullptr) safe->repaint(); }
    });
}

void Choice::mouseDown (const juce::MouseEvent&)    { open(); }

void Choice::sync()
{
    const int now = get();
    const auto list = items();
    const auto text = juce::isPositiveAndBelow (now, list.size()) ? list[now] : juce::String();
    if (now != last || text != lastText) { last = now; lastText = text; repaint(); }
}

Segments::Segments (Shared& s, int p, const juce::String& name)  : shared (s), param (p)
{
    setName (name);
    setTitle (name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::Rectangle<float> Segments::cell (int i) const
{
    const auto r = getLocalBounds().toFloat().withTrimmedTop (15.0f);
    const float w = r.getWidth() / (float) juce::jmax (1, items().size());
    return { r.getX() + w * (float) i, r.getY(), w, r.getHeight() };
}

int Segments::at (juce::Point<float> p) const
{
    for (int i = 0; i < items().size(); ++i) if (cell (i).contains (p)) return i;
    return -1;
}

void Segments::mouseDown (const juce::MouseEvent& e)
{
    if (const int i = at (e.position); i >= 0 && ! e.mods.isPopupMenu()) { faces::Link (shared.audio, shared.synth, param).set ((float) i); repaint(); }
}

void Segments::paint (juce::Graphics& g)
{
    g.setColour (tone::soft);
    g.setFont (font (11.5f));
    g.drawFittedText (getName(), getLocalBounds().removeFromTop (15), juce::Justification::centredLeft, 1, 0.8f);
    const int now = juce::roundToInt (shared.value (param));
    const auto list = items();
    well (g, getLocalBounds().toFloat().withTrimmedTop (15.0f), 5.0f);
    for (int i = 0; i < list.size(); ++i)
    {
        const auto r = cell (i).reduced (2.0f);
        if (i == now || i == hover) { g.setColour (i == now ? tone::leaf : tone::line.withAlpha (0.7f)); g.fillRoundedRectangle (r, 4.0f); }
        g.setColour (i == now ? tone::deep : tone::ink);
        g.setFont (font (12.5f, i == now));
        g.drawFittedText (list[i], r.toNearestInt(), juce::Justification::centred, 1, 0.75f);
    }
}

Toggle::Toggle (const juce::String& name, std::function<bool()> g, std::function<void (bool)> s)  : get (std::move (g)), set (std::move (s))
{
    setName (name);
    setTitle (name);
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

Toggle::Toggle (Shared& s, int param, const juce::String& name)
    : Toggle (name, [&s, param] { return s.value (param) > 0.5f; }, [&s, param] (bool b) { faces::Link (s.audio, s.synth, param).set (b ? 1.0f : 0.0f); }) {}

void Toggle::paint (juce::Graphics& g)
{
    const bool on = get();
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (on ? lit.withMultipliedBrightness (isMouseOver() ? 1.1f : 0.95f) : isMouseOver() ? juce::Colour (0xff2f423a) : juce::Colour (0xff26352f));
    g.fillRoundedRectangle (r, 4.0f);
    g.setColour (on ? tone::deep : tone::ink);
    g.setFont (font (12.0f, on));
    g.drawFittedText (getName(), r.reduced (4, 0).toNearestInt(), juce::Justification::centred, 1, 0.75f);
}

void Push::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = lit && lit();
    g.setColour (on ? tone::leaf : isMouseButtonDown() ? juce::Colour (0xff1d2823) : isMouseOver() ? juce::Colour (0xff3a5147) : juce::Colour (0xff2c3e36));
    g.fillRoundedRectangle (r, 5.0f);
    g.setColour (on ? tone::deep : tone::ink);
    g.setFont (font (12.5f, on));
    g.drawFittedText (getName(), r.reduced (5, 0).toNearestInt(), juce::Justification::centred, 1, 0.75f);
}

PlayButton::PlayButton (Shared& s)  : Push ("Play", {}), shared (s)
{
    setTitle ("Play this sample");
    setTooltip ("Hold to hear what you see, on its own and at its original pitch");
}

void PlayButton::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat().reduced (0.5f);
    const bool on = shared.isListening();
    g.setColour (on ? tone::gold : isMouseOver() ? juce::Colour (0xff3a5147) : juce::Colour (0xff2c3e36));
    g.fillRoundedRectangle (r, 5.0f);
    const auto c = r.getCentre();
    juce::Path p;
    p.addTriangle (c.x - 4.5f, c.y - 6.5f, c.x - 4.5f, c.y + 6.5f, c.x + 7.0f, c.y);
    g.setColour (on ? tone::deep : tone::leaf);
    g.fillPath (p);
}

void PlayButton::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (const int i = shared.front(); i >= 0) shared.listen (i);
    repaint();
}

//==============================================================================
Field::Field (const juce::String& name, double l, double h, double p, std::function<double()> g, std::function<void (double, bool)> s)
    : get (std::move (g)), low (l), high (h), perPoint (p), set (std::move (s))
{
    setName (name);
    setTitle (name);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void Field::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (tone::soft);
    g.setFont (font (11.5f));
    g.drawFittedText (getName(), r.removeFromTop (15.0f).toNearestInt(), juce::Justification::centredLeft, 1, 0.75f);
    well (g, r, 4.0f);
    if (held || isMouseOver()) { g.setColour (held ? tone::gold : tone::line); g.drawRoundedRectangle (r.reduced (0.5f), 4.0f, 1.0f); }
    g.setColour (held ? tone::gold : isEnabled() ? tone::ink : tone::soft.withAlpha (0.5f));
    g.setFont (font (12.5f));
    g.drawFittedText (text(), r.reduced (4, 0).toNearestInt(), juce::Justification::centred, 1, 0.75f);
}

void Field::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (const auto why = idle ? idle() : juce::String(); why.isNotEmpty()) { if (say) say (why); return; }
    if (e.mods.isCommandDown()) { set (plain, true); return; }
    held = true;
    if (holding) holding (true);
    moved = false;
    from = now = get();
    repaint();
}

void Field::mouseDrag (const juce::MouseEvent& e)
{
    if (! held) return;
    const double v = juce::jlimit (low, high, from + (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) * perPoint * (e.mods.isShiftDown() ? 0.1 : 1.0));
    if (v == now) return;
    now = v;
    moved = true;
    set (v, false);
    repaint();
}

void Field::mouseUp (const juce::MouseEvent&)
{
    if (! std::exchange (held, false)) return;
    if (moved) set (now, true);
    if (holding) holding (false);
    repaint();
}

void Field::mouseDoubleClick (const juce::MouseEvent&)
{
    if (idle && idle().isNotEmpty()) return;
    if (std::exchange (held, false) && holding) holding (false);
    typeOver (*this, getLocalBounds().withTrimmedTop (15), text(), [safe = juce::Component::SafePointer<Field> (this)] (const juce::String& t)
    {
        if (safe == nullptr) return;
        const double v = safe->parse ? safe->parse (t, safe->get()) : t.containsAnyOf ("0123456789") ? t.replaceCharacter (',', '.').getDoubleValue() : safe->get();
        safe->set (juce::jlimit (safe->low, safe->high, v), true);
    });
}

void Field::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (held || w.deltaY == 0 || (idle && idle().isNotEmpty())) return;
    const double step = perPoint >= 0.15 ? 1.0 : perPoint;
    set (juce::jlimit (low, high, std::round (get() / step) * step + (w.deltaY > 0 ? step : -step) * (e.mods.isShiftDown() ? 0.1 : 1.0)), true);
}

//==============================================================================
WaveView::WaveView (Shared& s)  : shared (s)
{
    setTitle ("Waveform");
    setTooltip ("Hold the wave to hear it. Drag the handles to set the start, the end and the loop. Wheel to zoom, Shift+wheel to scroll. In Slice mode, double-click to add a slice and right-click one to delete it.");
}

double WaveView::sampleAt (float x) const
{
    const auto s = shared.sample();
    const auto r = area();
    return s != nullptr ? (from + (to - from) * (x - r.getX()) / r.getWidth()) * s->length : 0.0;
}

float WaveView::xOf (double at) const
{
    const auto s = shared.sample();
    const auto r = area();
    return s != nullptr ? r.getX() + (float) ((at / s->length - from) / (to - from)) * r.getWidth() : 0.0f;
}

/** El corte que hay en ese sitio, con el número que tiene en el mapa. */
int WaveView::sliceAt (float x) const
{
    const auto s = shared.sample();
    if (s == nullptr) return -1;
    const int at = (int) sampleAt (x);
    const auto zones = shared.program().expanded (s->length);
    for (int i = 0; i < (int) zones.size(); ++i) if (at >= zones[(size_t) i].start && at < zones[(size_t) i].end) return i;
    return -1;
}

juce::String WaveView::timeOf (int at) const
{
    const auto s = shared.sample();
    const double t = s != nullptr ? at / s->rate : 0.0;
    return t < 1.0 ? juce::String (t * 1000.0, 1) + " ms" : juce::String (t, 3) + " s";
}

/** El mayor y el menor de cada 256 muestras: una vez por muestra. */
void WaveView::measure()
{
    const auto s = shared.sample();
    if (s == measured.lock() && (s == nullptr || ! blocks[0].empty())) return;
    measured = s;
    for (auto& b : blocks) b.clear();
    if (s == nullptr) return;
    for (int c = 0; c < (s->stereo ? 2 : 1); ++c)
        for (int i = 0; i < s->length; i += 256)
        {
            float low = 1, high = -1;
            for (int j = i; j < juce::jmin (s->length, i + 256); ++j) { const float v = s->at (c, j); low = juce::jmin (low, v); high = juce::jmax (high, v); }
            blocks[c].push_back ({ low, high });
        }
}

void WaveView::paint (juce::Graphics& g)
{
    well (g, getLocalBounds().toFloat(), 6.0f);
    const auto s = shared.sample();
    const auto* z = shared.zone();
    const auto r = area();
    if (s == nullptr || z == nullptr)
    {
        g.setColour (tone::soft);
        g.setFont (font (15.0f));
        const bool waiting = shared.synth.getNumLoading() > 0;
        g.drawFittedText (waiting ? "Loading samples..." : z != nullptr ? "Sample missing" : shared.program().isEmpty() ? "Drop a sample or a folder of samples here" : "Select a zone", getLocalBounds().reduced (12), juce::Justification::centred, 2);
        return;
    }
    measure();
    const bool slicing = shared.program().quick && shared.program().play == Program::Play::slice;
    const int last = z->end > 0 ? juce::jmin (z->end, s->length) : s->length;
    const float x0 = xOf (z->start), x1 = xOf (last);

    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (getLocalBounds().reduced (1));

    // El bucle, detrás
    const bool looped = z->loop != Loop::off && ! slicing && ! (shared.program().quick && shared.program().play == Program::Play::oneShot);
    const int loopTo = z->loopEnd > 0 ? juce::jmin (z->loopEnd, last) : last;
    if (looped)
    {
        g.setColour (tone::gold.withAlpha (0.13f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xOf (z->loopStart), r.getY(), xOf (loopTo), r.getBottom()));
    }

    // La onda
    const int channels = s->stereo ? 2 : 1;
    const double perPoint = (to - from) * s->length / r.getWidth();
    const float scale = 1.0f / juce::jmax (0.05f, s->peak);
    for (int c = 0; c < channels; ++c)
    {
        const auto lane = r.withHeight (r.getHeight() / (float) channels).translated (0, r.getHeight() / (float) channels * (float) c).reduced (0, 2);
        const float mid = lane.getCentreY(), tall = lane.getHeight() * 0.5f * scale;
        g.setColour (tone::line.withAlpha (0.6f));
        g.fillRect (r.getX(), mid - 0.5f, r.getWidth(), 1.0f);
        juce::Path wave;
        if (perPoint < 3)
        {
            const int a = juce::jmax (0, (int) (from * s->length) - 1), b = juce::jmin (s->length - 1, (int) (to * s->length) + 2);
            for (int i = a; i <= b; ++i) { const juce::Point<float> p (xOf (i), mid - tall * s->at (c, i)); i == a ? wave.startNewSubPath (p) : wave.lineTo (p); }
            g.setColour (tone::leaf);
            g.strokePath (wave, juce::PathStrokeType (1.2f));
            continue;
        }
        juce::RectangleList<float> inside, outside;
        for (float x = r.getX(); x < r.getRight(); x += 1.0f)
        {
            const int a = juce::jlimit (0, s->length - 1, (int) sampleAt (x)), b = juce::jlimit (a + 1, s->length, (int) sampleAt (x + 1.0f));
            float low = 1, high = -1;
            if (b - a >= 512) for (int k = a / 256; k <= (b - 1) / 256 && k < (int) blocks[c].size(); ++k) { low = juce::jmin (low, blocks[c][(size_t) k].first); high = juce::jmax (high, blocks[c][(size_t) k].second); }
            else for (int i = a; i < b; ++i) { const float v = s->at (c, i); low = juce::jmin (low, v); high = juce::jmax (high, v); }
            const float top = mid - tall * high, bottom = juce::jmax (top + 1.0f, mid - tall * low);
            (x >= x0 && x < x1 ? inside : outside).addWithoutMerging ({ x, top, 1.0f, bottom - top });
        }
        g.setColour (tone::soft.withAlpha (0.28f));
        g.fillRectList (outside);
        g.setColour (tone::leaf.withMultipliedSaturation (0.85f));
        g.fillRectList (inside);
    }

    // Los tiradores
    const auto flag = [&] (float x, juce::Colour colour, const juce::String& text, bool above, bool left, int id)
    {
        const bool hot = held == id || hover == id;
        g.setColour (colour.withAlpha (hot ? 1.0f : 0.85f));
        g.fillRect (x - (hot ? 1.5f : 1.0f), r.getY() - (above ? 14.0f : 0.0f), hot ? 3.0f : 2.0f, r.getHeight() + 14.0f);
        // Mientras se arrastra, dice dónde está
        const auto words = held == id && id < slice0 ? text + "  " + timeOf (heldAt) : text;
        const float wide = juce::GlyphArrangement::getStringWidth (font (11.5f, true), words) + 10.0f;
        const juce::Rectangle<float> tag (left ? x - wide : x, above ? r.getY() - 14.0f : r.getBottom(), wide, 15.0f);
        g.fillRect (tag);
        g.setColour (tone::deep);
        g.setFont (font (11.5f, true));
        g.drawText (words, tag, juce::Justification::centred, false);
    };
    if (looped)
    {
        if (z->crossfade > 0)
        {
            const float a = xOf (loopTo - z->crossfade), b = xOf (loopTo);
            juce::Path p;
            p.startNewSubPath (a, r.getY());
            p.quadraticTo ((a + b) * 0.5f, r.getY(), b, r.getBottom());
            p.startNewSubPath (a, r.getBottom());
            p.quadraticTo ((a + b) * 0.5f, r.getY(), b, r.getY());
            g.setColour (tone::gold.withAlpha (0.8f));
            g.strokePath (p, juce::PathStrokeType (1.2f));
        }
        flag (xOf (z->loopStart), tone::gold, "Loop", true, false, loopStart);
        flag (xOf (loopTo), tone::gold, "Loop End", true, true, loopEnd);
        if (z->loop != Loop::alternate) flag (xOf (loopTo - z->crossfade), tone::coral, "X-Fade", false, true, crossfade);
    }
    flag (x0, tone::ink, "Start", false, false, start);
    flag (x1, tone::ink, "End", false, true, end);
    if (slicing)
    {
        const auto& cuts = shared.program().slices;
        for (size_t i = 0; i < cuts.size(); ++i)
            if (cuts[i] >= z->start && cuts[i] < last) flag (xOf (cuts[i]), colourOf (Program::firstSlice + (int) i), juce::String (i + 1), true, false, slice0 + (int) i);
    }

    // Qué muestra es, y cuántas cambian con ella
    if (! shared.program().quick)
    {
        const auto& p = shared.program();
        auto name = juce::isPositiveAndBelow (z->sample, (int) p.samples.size()) ? p.samples[(size_t) z->sample].name : juce::String();
        if (const int n = (int) shared.edited().size(); n > 1) name << "  +" << (n - 1);
        g.setFont (font (11.5f));
        const auto label = r.reduced (5, 3).removeFromTop (16.0f).removeFromRight (juce::jmin (r.getWidth() * 0.5f, juce::GlyphArrangement::getStringWidth (font (11.5f), name) + 14.0f));
        g.setColour (tone::deep.withAlpha (0.82f));
        g.fillRoundedRectangle (label, 3.0f);
        g.setColour (tone::ink);
        g.drawText (name, label.reduced (5, 0), juce::Justification::centredRight, true);
    }

    // Por dónde va cada voz
    const int front = shared.front();
    const auto& view = shared.synth.getView();
    for (auto& h : view.heads)
    {
        const int which = h.zone.load();
        if (which < 0 || (! shared.program().quick && which != front)) continue;
        const float x = xOf (h.position.load());
        g.setColour (colourOf (view.lastNote.load()).withAlpha (0.35f + 0.65f * juce::jlimit (0.0f, 1.0f, h.level.load())));
        g.fillRect (x - 1.0f, r.getY(), 2.0f, r.getHeight());
    }
}

int WaveView::handleAt (juce::Point<float> p) const
{
    const auto s = shared.sample();
    const auto* z = shared.zone();
    if (s == nullptr || z == nullptr) return nothing;
    const auto& pr = shared.program();
    const bool slicing = pr.quick && pr.play == Program::Play::slice, looped = z->loop != Loop::off && ! slicing && ! (pr.quick && pr.play == Program::Play::oneShot);
    const auto r = area();
    const int last = z->end > 0 ? juce::jmin (z->end, s->length) : s->length, loopTo = z->loopEnd > 0 ? juce::jmin (z->loopEnd, last) : last;
    const auto onTag = [&] (double at, float wide, bool left) { const float x = xOf (at); return left ? p.x > x - wide && p.x < x + 6 : p.x > x - 6 && p.x < x + wide; };
    if (p.y < r.getY())
    {
        if (looped && onTag (z->loopStart, 40, false)) return loopStart;
        if (looped && onTag (loopTo, 62, true)) return loopEnd;
        if (slicing) for (size_t i = pr.slices.size(); i-- > 0;) if (onTag (pr.slices[i], 20, false)) return slice0 + (int) i;
    }
    if (p.y > r.getBottom())
    {
        if (onTag (z->start, 40, false)) return start;
        if (looped && z->loop != Loop::alternate && z->crossfade > 0 && onTag (loopTo - z->crossfade, 50, true)) return crossfade;
        if (onTag (last, 36, true)) return end;
        if (looped && z->loop != Loop::alternate && onTag (loopTo - z->crossfade, 50, true)) return crossfade;
    }
    // En la onda, la línea más cercana de las que están a mano. Si dos coinciden, arriba manda el bucle y abajo, el principio y el final
    int best = nothing;
    float distance = slicing ? 6.0f : 9.0f;
    const bool upper = p.y < r.getCentreY();
    const auto consider = [&] (int id, double at, bool preferred) { if (const float d = std::abs (p.x - xOf (at)) - (preferred ? 0.5f : 0.0f); d < distance) { distance = d; best = id; } };
    consider (start, z->start, ! upper);
    consider (end, last, ! upper);
    if (looped) { consider (loopStart, z->loopStart, upper); consider (loopEnd, loopTo, upper); }
    if (slicing) for (size_t i = 0; i < pr.slices.size(); ++i) consider (slice0 + (int) i, pr.slices[i], upper);
    return best;
}

void WaveView::mouseMove (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    setMouseCursor (h != nothing ? juce::MouseCursor::LeftRightResizeCursor : shared.sample() == nullptr ? juce::MouseCursor::NormalCursor : to - from < 0.999 ? juce::MouseCursor::DraggingHandCursor : juce::MouseCursor::PointingHandCursor);
    if (h != hover) { hover = h; repaint(); }
}

void WaveView::mouseDown (const juce::MouseEvent& e)
{
    const int h = handleAt (e.position);
    if (e.mods.isPopupMenu())
    {
        held = nothing;
        if (h >= slice0 && shared.program().slices.size() > 1)
            shared.edit ([&] (Program& p) { p.slices.erase (p.slices.begin() + (h - slice0)); }, "Delete Slice");
        else
        {
            juce::PopupMenu m;
            m.addItem ("Show All", [safe = juce::Component::SafePointer<WaveView> (this)] { if (safe != nullptr) safe->showAll(); });
            if (const auto* z = shared.zone(); z != nullptr && z->loop != Loop::off)
                m.addItem ("Zoom to Loop End", [safe = juce::Component::SafePointer<WaveView> (this)]
                {
                    const auto s = safe != nullptr ? safe->shared.sample() : nullptr;
                    const auto* zone = s != nullptr ? safe->shared.zone() : nullptr;
                    if (zone == nullptr) return;
                    const double at = (double) (zone->loopEnd > 0 ? zone->loopEnd : s->length) / s->length, wide = juce::jmin (0.5, 2000.0 / s->length);
                    safe->from = juce::jlimit (0.0, 1.0 - 2 * wide, at - wide);
                    safe->to = safe->from + 2 * wide;
                    safe->repaint();
                });
            m.showMenuAsync (juce::PopupMenu::Options().withMousePosition());
        }
        return;
    }
    held = h;
    heldFrom = from;
    heldTo = to;
    grabbed = sampleAt (e.position.x);
    offset = 0;
    if (h != nothing)
    {
        const auto s = shared.sample();
        const auto* z = shared.zone();
        const int last = z->end > 0 ? juce::jmin (z->end, s->length) : s->length, loopTo = z->loopEnd > 0 ? juce::jmin (z->loopEnd, last) : last;
        const double at = h == start ? z->start : h == end ? last : h == loopStart ? z->loopStart : h == loopEnd ? loopTo : h == crossfade ? loopTo - z->crossfade : shared.program().slices[(size_t) (h - slice0)];
        offset = at - grabbed;
        heldAt = (int) at;
        shared.busy = true;
    }
    else if (shared.sample() != nullptr && (to - from > 0.999 || (shared.program().quick && shared.program().play == Program::Play::slice)))
    {
        // Lo que no es un tirador se escucha mientras se aguanta
        const int which = shared.program().quick && shared.program().play == Program::Play::slice ? sliceAt (e.position.x) : shared.front();
        if (which >= 0) shared.listen (which);
    }
    repaint();
}

void WaveView::drag (double at, bool commit)
{
    const auto s = shared.sample();
    if (s == nullptr) return;
    // A un cruce por cero, si lo hay cerca (con Alt, donde se deje)
    const int reach = juce::ModifierKeys::getCurrentModifiers().isAltDown() || held == crossfade ? 0 : (int) juce::jmin (s->rate * 0.004, 3.0 * (to - from) * s->length / juce::jmax (1.0f, area().getWidth()));
    int p = juce::jlimit (0, s->length, juce::roundToInt (at));
    if (reach > 0 && p > 0 && p < s->length) p = nearestZero (*s, p, reach);
    if (held >= slice0)
    {
        const size_t i = (size_t) (held - slice0);
        shared.edit ([&] (Program& pr)
        {
            if (i >= pr.slices.size()) return;
            const int low = i > 0 ? pr.slices[i - 1] + 64 : 0, high = i + 1 < pr.slices.size() ? pr.slices[i + 1] - 64 : s->length - 64;
            pr.slices[i] = juce::jlimit (juce::jmin (low, high), juce::jmax (low, high), p);
        }, "Move Slice", commit);
        return;
    }
    heldAt = p;
    static const char* const names[] = { "", "Sample Start", "Sample End", "Loop Start", "Loop End", "Loop Crossfade" };
    shared.editZones ([&] (Zone& z)
    {
        const int last = z.end > 0 ? juce::jmin (z.end, s->length) : s->length, loopTo = z.loopEnd > 0 ? juce::jmin (z.loopEnd, last) : last;
        if (held == start)          z.start = juce::jlimit (0, last - 64, p);
        else if (held == end)       z.end = p >= s->length ? 0 : juce::jmax (z.start + 64, p);
        else if (held == loopStart) z.loopStart = juce::jlimit (0, loopTo - 16, p);
        else if (held == loopEnd)   z.loopEnd = juce::jlimit (z.loopStart + 16, last, p);
        else if (held == crossfade) z.crossfade = juce::jlimit (0, juce::jmin (z.loopStart, loopTo - z.loopStart), loopTo - p);
    }, names[held], commit);
}

void WaveView::mouseDrag (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) return;
    if (held != nothing) { drag (sampleAt (e.position.x) + offset, false); repaint(); return; }
    // El fondo se arrastra, si está ampliado
    if (heldTo - heldFrom > 0.999) return;
    if (shared.isListening() && e.mouseWasDraggedSinceMouseDown()) shared.listen (-1);
    const double wide = heldTo - heldFrom, move = -e.getDistanceFromDragStartX() / (double) area().getWidth() * wide;
    from = juce::jlimit (0.0, 1.0 - wide, heldFrom + move);
    to = from + wide;
    repaint();
}

void WaveView::mouseUp (const juce::MouseEvent& e)
{
    if (held != nothing && e.mouseWasDraggedSinceMouseDown()) drag (sampleAt (e.position.x) + offset, true);
    if (held != nothing) shared.busy = false;
    held = nothing;
    shared.listen (-1);
    repaint();
}

void WaveView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto& p = shared.program();
    const auto s = shared.sample();
    if (s == nullptr || ! p.quick || p.play != Program::Play::slice || handleAt (e.position) != nothing || p.slices.size() >= 92) return;
    const int at = nearestZero (*s, (int) sampleAt (e.position.x), (int) (s->rate * 0.002));
    shared.edit ([at] (Program& pr) { pr.slices.push_back (at); std::sort (pr.slices.begin(), pr.slices.end()); }, "Add Slice");
}

void WaveView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    const auto s = shared.sample();
    if (s == nullptr) return;
    const double wide = to - from, turn = std::abs (w.deltaX) > std::abs (w.deltaY) ? w.deltaX : w.deltaY;
    if (e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY))
        from = juce::jlimit (0.0, 1.0 - wide, from - turn * wide * 0.5);
    else
    {
        const double at = juce::jlimit (0.0, 1.0, (e.position.x - area().getX()) / (double) area().getWidth()), here = from + wide * at;
        const double next = juce::jlimit (juce::jmin (1.0, 60.0 / s->length), 1.0, wide * std::exp2 (-turn * 2.0));
        from = juce::jlimit (0.0, 1.0 - next, here - next * at);
        to = from + next;
        repaint();
        return;
    }
    to = from + wide;
    repaint();
}

void WaveView::tick()
{
    if (revision != shared.synth.getRevision() || selection != shared.selection)
    {
        if (selection != shared.selection) { from = 0; to = 1; }
        revision = shared.synth.getRevision();
        selection = shared.selection;
        if (shared.sample() != measured.lock()) { from = 0; to = 1; }
        repaint();
    }
    const bool now = shared.synth.getView().numVoices.load() > 0;
    if (now || sounding) repaint();
    sounding = now;
}

//==============================================================================
KeyMap::KeyMap (Shared& s)  : shared (s)
{
    setTitle ("Key Map");
    setTooltip ("Left to right, keys; bottom to top, velocity. Hold a zone to hear it; click again for the one underneath. Drag it to move it, or its edges to resize it. Ctrl+click to select more.");
}

int KeyMap::keyAt (float x) const           { const auto r = keys(); return juce::jlimit (0, 127, (int) std::floor ((x - r.getX()) / r.getWidth() * 128.0f)); }

juce::Rectangle<float> KeyMap::boundsOf (const Zone& z) const
{
    const auto r = grid();
    const float w = r.getWidth() / 128.0f, h = r.getHeight() / 127.0f;
    return juce::Rectangle<float>::leftTopRightBottom (r.getX() + w * (float) z.lowKey, r.getBottom() - h * (float) z.highVel, r.getX() + w * (float) (z.highKey + 1), r.getBottom() - h * (float) juce::jmax (0, z.lowVel - 1));
}

void KeyMap::paint (juce::Graphics& g)
{
    const auto k = keys();
    const float w = k.getWidth() / 128.0f;
    static constexpr bool black[] { false, true, false, true, false, false, true, false, true, false, true, false };
    const auto& program = shared.program();
    if (! onlyKeys)
    {
        const auto r = grid();
        well (g, r, 5.0f);
        g.setColour (tone::line.withAlpha (0.35f));
        for (int o = 0; o <= 10; ++o) g.fillRect (r.getX() + w * 12.0f * (float) o, r.getY(), 1.0f, r.getHeight());
        for (int v : { 32, 64, 96 }) g.fillRect (r.getX(), r.getBottom() - r.getHeight() * (float) v / 127.0f, r.getWidth(), 1.0f);

        if (! program.quick)
        {
            uint64_t playingZones[16] {};
            for (auto& h : shared.synth.getView().heads) if (const int z = h.zone.load(); z >= 0 && z < 1024) playingZones[z >> 6] |= 1ull << (z & 63);
            auto list = shared.chosen();
            if (list.empty() && shared.front() >= 0) list = { shared.front() };
            const auto draw = [&] (int i, bool chosen)
            {
                const auto& z = program.zones[(size_t) i];
                const auto b = boundsOf (z).reduced (0.5f);
                const bool on = i < 1024 && ((playingZones[i >> 6] >> (i & 63)) & 1) != 0;
                const auto colour = colourOf (z.root);
                g.setColour (colour.withAlpha (on ? 0.85f : chosen ? 0.60f : 0.26f));
                g.fillRect (b);
                g.setColour (chosen ? tone::ink : colour.withAlpha (0.75f));
                g.drawRect (b, chosen ? 1.6f : 0.8f);
                if (b.getWidth() > 34 && b.getHeight() > 13)
                {
                    g.setColour (chosen || on ? tone::ink : tone::ink.withAlpha (0.8f));
                    g.setFont (font (11.0f));
                    g.drawText (fx::noteName (z.root), b.reduced (3, 1), juce::Justification::topLeft, false);
                }
            };
            for (int i = 0; i < (int) program.zones.size(); ++i) if (std::find (list.begin(), list.end(), i) == list.end()) draw (i, false);
            for (int i : list) draw (i, true);
        }
        if (dropKey >= 0)
        {
            g.setColour (tone::gold.withAlpha (0.45f));
            g.fillRect (r.getX() + w * (float) dropKey, r.getY(), juce::jmax (2.0f, w), r.getHeight());
        }
        if (program.quick || program.zones.empty())
        {
            g.setColour (tone::soft);
            g.setFont (font (15.0f));
            g.drawText ("Drop a folder of samples to map it across the keyboard", r, juce::Justification::centred, false);
        }
    }

    // Las teclas
    g.setColour (juce::Colour (0xffdfe7dc));
    g.fillRect (k);
    const auto& view = shared.synth.getView();
    const uint64_t on[2] { view.keys[0].load(), view.keys[1].load() };
    const auto* z = shared.zone();
    for (int n = 0; n < 128; ++n)
    {
        const float x = k.getX() + w * (float) n;
        const bool dark = black[n % 12], pressed = ((on[n >> 6] >> (n & 63)) & 1) != 0 || playing == n;
        if (dark) { g.setColour (juce::Colour (0xff1f2a25)); g.fillRect (x, k.getY(), w, k.getHeight() * 0.62f); }
        if (pressed) { g.setColour (colourOf (n)); g.fillRect (x, k.getY(), juce::jmax (w, 4.0f), dark ? k.getHeight() * 0.62f : k.getHeight()); }
        if (n % 12 == 0 || n % 12 == 5) { g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRect (x, k.getY(), 0.8f, k.getHeight()); }
        if (n % 12 == 0)
        {
            g.setColour (juce::Colour (0xff33413a));
            g.setFont (font (10.0f));
            g.drawText (fx::noteName (n), juce::Rectangle<float> (x + 1.5f, k.getBottom() - 12.0f, 30.0f, 11.0f), juce::Justification::centredLeft, false);
        }
    }
    // Las teclas que cambian de articulación; la puesta, entera
    for (auto& [n, name] : program.switchNames)
    {
        const bool now = view.switchNow.load() == n;
        g.setColour (tone::gold.withAlpha (now ? 1.0f : 0.55f));
        g.fillRect (k.getX() + w * (float) n + 0.5f, now ? k.getY() : k.getBottom() - 16.0f, w - 1.0f, now ? k.getHeight() : 16.0f);
    }
    if (z != nullptr && ! (program.quick && program.play == Program::Play::slice))
    {
        const float x = k.getX() + w * ((float) z->root + 0.5f);
        juce::Path p;
        p.addTriangle (x - 5, k.getY(), x + 5, k.getY(), x, k.getY() + 8);
        g.setColour (tone::coral);
        g.fillPath (p);
    }
}

int KeyMap::zoneAt (juce::Point<float> p) const
{
    const auto& zones = shared.program().zones;
    const auto list = shared.chosen();
    // Si hay varias encima, primero la elegida; y al volver a pulsar, la siguiente
    for (int i : list) if (boundsOf (zones[(size_t) i]).expanded (2, 0).contains (p)) return i;
    int best = -1;
    float size = 1.0e9f;
    for (int i = 0; i < (int) zones.size(); ++i)
        if (const auto b = boundsOf (zones[(size_t) i]); b.contains (p) && b.getWidth() * b.getHeight() < size) { best = i; size = b.getWidth() * b.getHeight(); }
    return best;
}

KeyMap::Part KeyMap::partAt (juce::Point<float> p, int i) const
{
    if (i < 0) return none;
    const auto b = boundsOf (shared.program().zones[(size_t) i]);
    const float edge = juce::jmin (5.0f, b.getWidth() * 0.3f), rim = juce::jmin (5.0f, b.getHeight() * 0.3f);
    if (p.x < b.getX() + edge) return left;
    if (p.x > b.getRight() - edge) return right;
    if (p.y < b.getY() + rim) return top;
    if (p.y > b.getBottom() - rim) return bottom;
    return whole;
}

void KeyMap::play (int key, float velocity)
{
    if (key == playing) return;
    // Toca siempre este instrumento, aunque la pista elegida sea otra
    if (key >= 0 && playing < 0) shared.reach();
    if (playing >= 0) sendLiveMidi (shared.audio, juce::MidiMessage::noteOff (1, playing));
    playing = key;
    if (key >= 0) sendLiveMidi (shared.audio, juce::MidiMessage::noteOn (1, key, velocity));
    repaint();
}

void KeyMap::mouseMove (const juce::MouseEvent& e)
{
    auto cursor = juce::MouseCursor::NormalCursor;
    if (! onlyKeys && ! shared.program().quick && grid().contains (e.position))
        switch (partAt (e.position, zoneAt (e.position)))
        {
            case left: case right:  cursor = juce::MouseCursor::LeftRightResizeCursor; break;
            case top: case bottom:  cursor = juce::MouseCursor::UpDownResizeCursor; break;
            case whole:             cursor = juce::MouseCursor::DraggingHandCursor; break;
            case none:              break;
        }
    setMouseCursor (cursor);
}

void KeyMap::mouseDown (const juce::MouseEvent& e)
{
    held = -1;
    part = none;
    down = e.position;
    if (keys().contains (e.position))
    {
        const auto k = keys();
        play (keyAt (e.position.x), juce::jlimit (0.15f, 1.0f, (e.position.y - k.getY()) / k.getHeight() + 0.1f));
        return;
    }
    if (shared.program().quick) return;
    int i = zoneAt (e.position);
    const auto list = shared.chosen();
    // Fuera de las zonas no se queda todo sin elegir: se deja la que se veía
    if (i < 0) { if (list.size() > 1) shared.choose (list.front()); return; }
    // Otro clic en el mismo sitio: la que haya debajo (otra toma, otra capa)
    if (! e.mods.isCommandDown() && ! e.mods.isPopupMenu() && list.size() == 1 && list.front() == i && clicked.getDistanceFrom (e.position) < 3)
        for (int n = (int) shared.program().zones.size(), k = 1; k < n; ++k)
            if (const int next = (i + k) % n; boundsOf (shared.program().zones[(size_t) next]).contains (e.position)) { i = next; break; }
    clicked = e.position;
    const bool already = std::find (list.begin(), list.end(), i) != list.end();
    if (e.mods.isCommandDown() || ! already) shared.choose (i, e.mods.isCommandDown());
    if (e.mods.isPopupMenu())
    {
        juce::PopupMenu m;
        m.addItem ("Set Root to This Key", [&s = shared, keep = shared.keep, key = keyAt (e.position.x)] { s.editZones ([key] (Zone& z) { z.root = key; }, "Root Key"); });
        m.addItem ("Delete Zone", [&s = shared, keep = shared.keep]
        {
            const auto gone = s.chosen();
            s.edit ([&] (Program& p) { for (int k = (int) p.zones.size(); --k >= 0;) if (std::find (gone.begin(), gone.end(), k) != gone.end()) p.zones.erase (p.zones.begin() + k); }, "Delete Zone");
            s.choose (-1);
        });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (*this).withMousePosition());
        return;
    }
    held = i;
    part = partAt (e.position, i);
    originals = shared.program().zones;
    shared.busy = true;
    const auto& z = originals[(size_t) i];
    const auto r = grid();
    shared.listen (i, (float) juce::jlimit (juce::jmax (1, z.lowVel), juce::jmax (1, z.highVel), juce::roundToInt ((r.getBottom() - e.position.y) / r.getHeight() * 127.0f)) / 127.0f);
    repaint();
}

void KeyMap::mouseDrag (const juce::MouseEvent& e)
{
    if (playing >= 0) { if (keys().withTop (0).contains (e.position)) play (keyAt (e.position.x), 0.8f); return; }
    if (held < 0 || part == none || held >= (int) originals.size() || ! e.mouseWasDraggedSinceMouseDown()) return;
    shared.listen (-1);
    clicked = { -100, -100 };
    const auto r = grid();
    const int keysMoved = juce::roundToInt ((e.position.x - down.x) / r.getWidth() * 128.0f), force = juce::roundToInt ((down.y - e.position.y) / r.getHeight() * 127.0f);
    const auto list = shared.chosen();
    shared.edit ([&] (Program& p)
    {
        for (int i : list)
        {
            if (i >= (int) originals.size() || i >= (int) p.zones.size()) continue;
            const auto& o = originals[(size_t) i];
            auto& z = p.zones[(size_t) i];
            z = o;
            if (part == left)           z.lowKey = juce::jlimit (0, o.highKey, o.lowKey + keysMoved);
            else if (part == right)     z.highKey = juce::jlimit (o.lowKey, 127, o.highKey + keysMoved);
            else if (part == top)       z.highVel = juce::jlimit (o.lowVel, 127, o.highVel + force);
            else if (part == bottom)    z.lowVel = juce::jlimit (1, o.highVel, o.lowVel + force);
            else
            {
                // Entera: la nota original va con ella; con Alt se queda
                const int move = juce::jlimit (-o.lowKey, 127 - o.highKey, keysMoved);
                z.lowKey = o.lowKey + move;
                z.highKey = o.highKey + move;
                if (! e.mods.isAltDown()) z.root = juce::jlimit (0, 127, o.root + move);
            }
        }
    }, "Move Zone", false);
    repaint();
}

void KeyMap::mouseUp (const juce::MouseEvent& e)
{
    if (playing >= 0) { play (-1, 0); return; }
    if (held >= 0 && e.mouseWasDraggedSinceMouseDown() && ! (shared.program().zones == originals)) shared.edit ([] (Program&) {}, "Move Zone");
    if (held >= 0) shared.busy = false;
    held = -1;
    shared.listen (-1);
    repaint();
}

void KeyMap::tick()
{
    const auto& view = shared.synth.getView();
    const uint64_t now[2] { view.keys[0].load(), view.keys[1].load() };
    if (now[0] != lit[0] || now[1] != lit[1] || revision != shared.synth.getRevision() || selection != shared.selection || (! onlyKeys && view.numVoices.load() > 0))
    {
        lit[0] = now[0]; lit[1] = now[1];
        revision = shared.synth.getRevision();
        selection = shared.selection;
        repaint();
    }
}

//==============================================================================
namespace
{
    struct EnvParams { int a, h, d, s, r; };
    constexpr EnvParams envs[] = { { ampA, ampH, ampD, ampS, ampR }, { fltA, -1, fltD, fltS, fltR }, { modA, -1, modD, modS, modR } };
}

EnvView::EnvView (Shared& s)  : faces::DragArea (s.audio, s.synth, "Envelope", "Drag the corners: attack, hold, decay and sustain, release"), shared (s)
{
    axes = [this] (juce::Point<float> p) -> std::pair<Axis, Axis>
    {
        const auto& e = envs[env];
        const auto s_ = shape();
        const float x = p.x;
        const float per = 1.0f / juce::jmax (30.0f, (float) getWidth() * 0.27f), up = 1.0f / juce::jmax (20.0f, (float) getHeight() - 10.0f);
        if (x < (s_.x[1] + (e.h >= 0 ? s_.x[2] : s_.x[3])) * 0.5f && x < s_.x[1] + 14) return { { e.a, per }, {} };
        if (e.h >= 0 && x < s_.x[2] + 12) return { { e.h, per }, {} };
        if (x < (s_.x[3] + s_.x[4]) * 0.5f) return { { e.d, per }, { e.s, up } };
        return { { e.r, per }, {} };
    };
}

EnvView::Shape EnvView::shape() const
{
    const auto& e = envs[env];
    const auto n = [&] (int i) { return i < 0 ? 0.0f : shared.synth.getParam (i).getCurrentNormalisedValue(); };
    const float w = (float) getWidth() - 10.0f, each = w * 0.27f, most = w * (e.h >= 0 ? 0.22f : 0.27f);
    Shape s {};
    s.x[0] = 5;
    s.x[1] = s.x[0] + most * n (e.a);
    s.x[2] = s.x[1] + most * n (e.h);
    s.x[3] = s.x[2] + 6 + most * n (e.d);
    s.x[4] = juce::jmin (w + 5.0f, w - each + 5 + 6 + (each - 6) * n (e.r));
    s.sustain = shared.value (e.s) * 0.01f;
    return s;
}

void EnvView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    well (g, r);
    const auto s = shape();
    const float bottom = r.getBottom() - 5, tall = r.getHeight() - 10, w = r.getWidth() - 10, hold_ = w * 0.73f + 5;
    const auto y = [&] (float v) { return bottom - tall * v; };
    juce::Path p;
    p.startNewSubPath (s.x[0], bottom);
    p.lineTo (s.x[1], y (1));
    p.lineTo (s.x[2], y (1));
    for (int i = 1; i <= 20; ++i) { const float t = (float) i / 20; p.lineTo (s.x[2] + (s.x[3] - s.x[2]) * t, y (s.sustain + (1 - s.sustain) * std::exp (-5.0f * t))); }
    p.lineTo (hold_, y (s.sustain));
    for (int i = 1; i <= 20; ++i) { const float t = (float) i / 20; p.lineTo (hold_ + (s.x[4] - hold_) * t, y (s.sustain * std::exp (-5.0f * t))); }
    auto filled = p;
    filled.lineTo (s.x[4], bottom);
    filled.closeSubPath();
    const auto colour = env == 0 ? tone::leaf : env == 1 ? tone::sky : tone::gold;
    g.setColour (colour.withAlpha (0.16f));
    g.fillPath (filled);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (1.8f));
    for (auto c : { juce::Point<float> (s.x[1], y (1)), { s.x[3], y (s.sustain) }, { s.x[4], bottom } }) g.fillEllipse (juce::Rectangle<float> (7, 7).withCentre (c));
}

FilterView::FilterView (Shared& s)  : faces::DragArea (s.audio, s.synth, "Filter", "Drag left and right for cutoff, up and down for resonance"), shared (s)
{
    axes = [this] (juce::Point<float>) -> std::pair<Axis, Axis> { return { { cutoff, 1.0f / juce::jmax (1.0f, (float) getWidth()), 10.0f }, { resonance, 1.0f / juce::jmax (1.0f, (float) getHeight()) } }; };
}

void FilterView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    well (g, r);
    const bool on = shared.value (filterOn) > 0.5f;
    const int type = juce::roundToInt (shared.value (filterType));
    const float cut = shared.value (cutoff), res = shared.value (resonance) * 0.01f;
    const auto xOf = [&] (float hz) { return r.getX() + r.getWidth() * std::log2 (hz / 20.0f) / 10.0f; };
    const auto yOf = [&] (float dB) { return r.getY() + r.getHeight() * (24.0f - dB) / 66.0f; };
    g.setColour (tone::line.withAlpha (0.5f));
    for (float hz : { 100.0f, 1000.0f, 10000.0f }) g.fillRect (xOf (hz), r.getY(), 1.0f, r.getHeight());
    g.fillRect (r.getX(), yOf (0), r.getWidth(), 1.0f);
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (getLocalBounds().reduced (1));
    juce::Path p;
    for (float x = r.getX(); x <= r.getRight() + 2; x += 2)
    {
        const float hz = 20.0f * std::exp2 ((x - r.getX()) / r.getWidth() * 10.0f), y = juce::jlimit (r.getY() - 10, r.getBottom() + 20, yOf (Engine::filterGain (type, hz, cut, res)));
        x == r.getX() ? p.startNewSubPath (x, y) : p.lineTo (x, y);
    }
    auto filled = p;
    filled.lineTo (r.getRight() + 2, r.getBottom() + 20);
    filled.lineTo (r.getX(), r.getBottom() + 20);
    filled.closeSubPath();
    const auto colour = on ? tone::sky : tone::soft.withAlpha (0.4f);
    g.setColour (colour.withMultipliedAlpha (0.15f));
    g.fillPath (filled);
    g.setColour (colour);
    g.strokePath (p, juce::PathStrokeType (1.8f));
    if (on && seen > 0) { g.setColour (tone::ink.withAlpha (0.8f)); g.fillRect (xOf (seen) - 0.5f, r.getY(), 1.5f, r.getHeight()); }
}

void FilterView::mouseDown (const juce::MouseEvent& e)
{
    faces::DragArea::mouseDown (e);
    if (! e.mods.isPopupMenu()) shared.wakeFilter();
}

void FilterView::tick()
{
    const float now = shared.synth.getView().cutoff.load();
    if (std::abs (now - seen) > seen * 0.002f) { seen = now; repaint(); }
}

void LfoView::paint (juce::Graphics& g)
{
    const auto r = getLocalBounds().toFloat();
    well (g, r);
    const int shape_ = juce::roundToInt (shared.value (lfo (which, lfoShape)));
    const double phase = shared.value (lfo (which, lfoPhase)) / 360.0;
    juce::Path p;
    const float mid = r.getCentreY(), tall = r.getHeight() * 0.5f - 5;
    static constexpr float chance[] = { 0.3f, -0.7f, 0.9f, -0.2f, 0.55f, -0.9f, 0.1f, 0.6f, 0.3f };
    for (float x = 3; x <= r.getWidth() - 3; x += 1)
    {
        const double t = (x - 3) / (r.getWidth() - 6) * 2.0 + phase;
        float v = Engine::lfoWave (shape_, t);
        if (shape_ == hold || shape_ == wander)
        {
            const double u = t * 3;
            const int i = (int) u % 8;
            const float f = (float) (u - std::floor (u));
            v = shape_ == hold ? chance[i] : chance[i] + (chance[i + 1] - chance[i]) * (0.5f - 0.5f * std::cos (3.14159f * f));
        }
        const juce::Point<float> q (x, mid - tall * v);
        x == 3 ? p.startNewSubPath (q) : p.lineTo (q);
    }
    g.setColour (tone::line);
    g.fillRect (r.getX() + 3, mid, r.getWidth() - 6, 1.0f);
    g.setColour (tone::coral);
    g.strokePath (p, juce::PathStrokeType (1.8f));
    const float now = shared.synth.getView().lfo[which].load();
    g.setColour (tone::ink);
    g.fillEllipse (juce::Rectangle<float> (6, 6).withCentre ({ r.getRight() - 6, mid - tall * now }));
}

//==============================================================================
void Animal::tick()
{
    const auto& view = shared.synth.getView();
    if (const auto s = view.strikes.load(); s != strikes)
    {
        strikes = s;
        if (const int n = view.lastNote.load(); n >= 0) { goal = colourOf (n); tongue = 1.0f; }
    }
    const auto next = now.interpolatedWith (goal, 0.18f);
    if (next == now && tongue <= 0) return;
    now = next;
    tongue = juce::jmax (0.0f, tongue - 0.13f);
    repaint();
}

void Animal::paint (juce::Graphics& g)
{
    // Una caja de 100 × 60: la cola enroscada, el lomo con cresta, el casco y el ojo que gira
    const float k = juce::jmin ((float) getWidth() / 118.0f, (float) getHeight() / 60.0f);
    juce::Graphics::ScopedSaveState state (g);
    g.addTransform (juce::AffineTransform::scale (k));
    const auto path = [] (const char* d) { return juce::Drawable::parseSVGPath (d); };
    static const auto body = path ("M30 40C26 24 40 12 56 13C64 13 69 15 72 18L74 8C82 9 90 16 94 26C96 31 94 35 89 36L76 38C70 44 58 46 48 45C41 45 33 45 30 40Z");
    static const auto tail = path ("M32 40C24 47 10 47 6 38C3 30 9 23 16 24C22 25 24 32 20 35C17 37 13 35 14 32");
    static const auto legs = path ("M42 44L38 53L33 54M38 53L42 55M64 43L69 52L64 55M69 52L74 53");
    static const auto crest = path ("M36 22L38 17L42 18L45 13L49 14L53 10L57 13L62 10L65 14");
    static const auto mouth = path ("M92 31C87 33 82 33 78 31");
    static const auto branch = path ("M0 55C30 57 70 57 104 54");
    const juce::PathStrokeType thick (3.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), thin (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
    g.setColour (juce::Colour (0xff5b4632));
    g.strokePath (branch, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (now.darker (0.25f));
    g.strokePath (tail, juce::PathStrokeType (4.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.strokePath (legs, thick);
    g.strokePath (crest, thin);
    g.setGradientFill (juce::ColourGradient::vertical (now.brighter (0.15f), 10, now.darker (0.3f), 46));
    g.fillPath (body);
    g.setColour (now.withRotatedHue (0.45f).withAlpha (0.55f));
    for (auto [x, y, d] : { std::tuple { 42.0f, 27.0f, 5.0f }, { 52.0f, 22.0f, 6.0f }, { 54.0f, 34.0f, 4.5f }, { 64.0f, 28.0f, 5.0f }, { 40.0f, 37.0f, 3.5f } }) g.fillEllipse (x - d * 0.5f, y - d * 0.5f, d, d);
    g.setColour (now.darker (0.9f));
    g.strokePath (mouth, juce::PathStrokeType (1.4f));
    g.setColour (now.brighter (0.5f));
    g.fillEllipse (77, 17, 11, 11);
    g.setColour (tone::deep);
    g.fillEllipse (81.5f + tongue * 1.5f, 20.5f, 4, 4);
    if (tongue > 0)
    {
        const float reach = 94 + 20 * std::sin (3.14159f * juce::jmin (1.0f, tongue));
        g.setColour (juce::Colour (0xffff6f7d));
        g.drawLine (91, 31.5f, reach, 30, 2.0f);
        g.fillEllipse (reach - 2, 28, 5, 4);
    }
}
}
