#include "OriginSources.h"
#include "UI/AudioDrop.h"

namespace valley::origin2::ui
{
using namespace faces;

namespace
{
    enum { onTables = 1, onGrains = 2, onPartials = 4, onAll = 7 };

    /** El valor de un mando con lo que le suma ahora la matriz. */
    float liveValue (const Shared& s, int index, int dest)
    {
        const auto range = Range::of (params()[(size_t) index]);
        return s.sounding ? range.from (range.to (s.value (index)) + s.offset[(size_t) dest]) : s.value (index);
    }
    /** Una raya de puntos con su tirador arriba. */
    void marker (juce::Graphics& g, float x, juce::Rectangle<float> area, juce::Colour colour, bool dashed)
    {
        g.setColour (colour);
        if (dashed)
        {
            const float dashes[] = { 3.0f, 2.5f };
            g.drawDashedLine ({ x, area.getY(), x, area.getBottom() }, dashes, 2, 1.3f);
        }
        else g.fillRect (x - 0.6f, area.getY(), 1.2f, area.getHeight());
        const auto box = juce::Rectangle<float> (6.0f, 6.0f).withCentre ({ x, area.getY() + 1.0f });
        g.setColour (tone::screen);
        g.fillRect (box);
        g.setColour (colour);
        g.drawRect (box, 1.4f);
    }
}

//==============================================================================
GrainScreen::GrainScreen (Shared& s, int o, bool big)
    : shared (s), oscillator (o), large (big), name ("Grain Source", "Choose what the grains are cut from, or load a sample"), hear ("Listen", "Hear this audio as it is, without the synth", Icon::play),
      position (s, osc (o, oscPosition), "Pos", toPosition + o), size (s, osc (o, grainSize), "Size", toGrainSize + o), density (s, osc (o, grainDensity), "Density", toDensity + o),
      spray (s, osc (o, grainSpray), "Spray", toSpray + o), jitter (s, osc (o, grainJitter), "Jitter"), pitch (s, osc (o, grainPitch), "Pitch", toGrainPitch + o), shape (s, osc (o, grainShape), "Shape"),
      freeze (s, osc (o, grainFreeze), "Freeze")
{
    hear.flat = hear.onScreen = true;
    hear.onClick = [this] { if (shared.synth.isAuditioning()) shared.synth.stopAudition(); else shared.synth.audition (oscillator); };
    hear.setTitle ("Listen to OSC " + letterOf (o) + " Sample");
    addAndMakeVisible (hear);
    name.flat = name.onScreen = true;
    name.textSize = 12.5f;
    name.setTitle ("OSC " + letterOf (o) + " Grain Source");
    name.onClick = [this] { openMenu(); };
    addAndMakeVisible (name);
    position.setTooltip ("Where in the audio the grains start. You can also drag the waveform");
    size.setTooltip ("Length of each grain");
    density.setTooltip ("Grains per second");
    spray.setTooltip ("How far from Pos each grain may start");
    jitter.setTooltip ("Uneven timing between grains");
    pitch.setTooltip ("Random pitch of each grain, up or down by as much as this");
    shape.setTooltip ("Grain envelope: from square edges to a smooth bell");
    freeze.setTooltip ("On: the grains stay around Pos. Off: they move through the audio at its own speed");
    for (auto* r : { &position, &size, &density, &spray, &jitter, &pitch, &shape, &freeze })
    {
        r->setTitle ("OSC " + letterOf (o) + " " + (r == &position ? "Position" : r == &freeze ? "Freeze" : "Grain " + r->getName()));
        addChildComponent (r);
        r->setVisible (! large && r != &shape);
    }
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

juce::Rectangle<float> GrainScreen::plot() const
{
    const auto r = getLocalBounds().toFloat();
    return large ? r.reduced (12.0f, 0.0f).withTrimmedTop (34.0f).withTrimmedBottom (14.0f) : r.reduced (8.0f, 0.0f).withTrimmedTop (26.0f).withTrimmedBottom (24.0f);
}

void GrainScreen::resized()
{
    const int w = getWidth(), y = getHeight() - 20;
    size.setBounds (5, 4, 82, 17);
    density.setBounds (88, 4, 86, 17);
    jitter.setBounds (175, 4, 68, 17);
    position.setBounds (5, y, 70, 17);
    spray.setBounds (78, y, 86, 17);
    pitch.setBounds (167, y, 80, 17);
    shape.setBounds (5, y, 1, 17);
    freeze.setBounds (w - 62, y, 57, 17);
    if (large) { hear.setBounds (w - 270, 6, 22, 22); name.setBounds (w - 246, 6, 236, 22); }
    else       { hear.setBounds (246, 3, 18, 19); name.setBounds (265, 3, w - 270, 19); }
}

void GrainScreen::paint (juce::Graphics& g)
{
    clipTo (g, getLocalBounds().toFloat().reduced (1.0f));
    const auto r = plot();
    const auto audio = shared.synth.getTexture (oscillator);
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();

    if (audio != nullptr && audio->sound != nullptr)
    {
        const auto& sound = *audio->sound;
        if (wave.isNull() || waveScale != scale || drawn != audio.get())
        {
            // La onda, una vez: lo más alto y lo más bajo de cada columna de píxeles
            waveScale = scale;
            drawn = audio.get();
            const int columns = juce::jmax (1, juce::roundToInt (r.getWidth() * scale)), rows = juce::jmax (1, juce::roundToInt (r.getHeight() * scale));
            wave = juce::Image (juce::Image::ARGB, columns, rows, true);
            juce::Graphics w (wave);
            const float* const x = sound.levels[0].data[0].data() + granite::Sound::pad;
            for (int i = 0; i < columns; ++i)
            {
                const auto from = (juce::int64) i * sound.length / columns, to = juce::jmax (from + 1, (juce::int64) (i + 1) * sound.length / columns);
                float low = 0, high = 0, power = 0;
                for (auto k = from; k < to && k < sound.length; ++k) { low = juce::jmin (low, x[k]); high = juce::jmax (high, x[k]); power += x[k] * x[k]; }
                const float middle = (float) rows * 0.5f, body = std::sqrt (power / (float) (to - from));
                w.setColour (tone::trace.withAlpha (0.26f));
                w.fillRect ((float) i, middle - high * middle, 1.0f, juce::jmax (1.0f, (high - low) * middle));
                w.setColour (tone::trace.withAlpha (0.52f));
                w.fillRect ((float) i, middle - juce::jmin (body, high) * middle, 1.0f, (juce::jmin (body, high) + juce::jmin (body, -low)) * middle);
            }
        }

        // De dónde salen: Pos, y alrededor lo que da de sí Spray
        const auto seconds = (float) sound.seconds();
        const float place = juce::jlimit (0.0f, 1.0f, at) * (1.0f - juce::jmin (1.0f, shared.value (osc (oscillator, grainSize)) * 0.001f / juce::jmax (0.01f, seconds)));
        const float x = r.getX() + place * r.getWidth(), away = juce::jmin (1.0f, spread * 0.001f / juce::jmax (0.01f, seconds)) * r.getWidth();
        g.setColour (tone::amber.withAlpha (0.13f));
        g.fillRect (juce::Rectangle<float> (x - away, r.getY(), 2.0f * away, r.getHeight()).getIntersection (r));
        g.setOpacity (1.0f);
        g.drawImage (wave, r);

        // Los que suenan ahora, cada uno tan claro como fuerte va
        for (auto& d : dots)
            if (d.size > 0.02f)
            {
                const float gx = r.getX() + juce::jlimit (0.0f, 1.0f, d.place) * r.getWidth();
                g.setColour (tone::light.withAlpha (0.20f + 0.75f * d.size));
                g.fillRect (gx - 0.6f, r.getY() + 4.0f, 1.2f, r.getHeight() - 4.0f);
                g.fillEllipse (juce::Rectangle<float> (4.6f, 4.6f).withCentre ({ gx, r.getBottom() - r.getHeight() * 0.86f * d.size }));
            }
        marker (g, x, r, tone::amber, true);
    }

    if (loading || missing)
    {
        g.setColour (missing ? tone::amber : tone::faint);
        g.setFont (font (g, 12.5f));
        g.drawText (missing ? "Sample not found. Click to locate it" : "Preparing audio...", r, juce::Justification::centred, false);
    }
}

void GrainScreen::tick()
{
    auto& synth = shared.synth;
    const auto audio = synth.getTexture (oscillator);
    const bool lost = synth.isTextureMissing (oscillator), waiting = audio == nullptr && ! lost;
    bool changed = audio.get() != drawn || waiting != loading || lost != missing;
    loading = waiting;
    missing = lost;
    if (audio == nullptr) drawn = nullptr;
    if (const auto text = Origin2::textureName (synth.getTextureId (oscillator)); name.getButtonText() != text) name.setButtonText (text);

    const bool playing = synth.isAuditioning();
    if (const auto wanted = playing ? Icon::stop : Icon::play; hear.icon != wanted) { hear.icon = wanted; hear.repaint(); }
    hear.setEnabled (! lost);

    const float now = shared.value (osc (oscillator, oscPosition)) * 0.01f, wide = liveValue (shared, osc (oscillator, grainSpray), toSpray + oscillator);
    if (std::abs (now - at) > 1.0e-4f || std::abs (wide - spread) > 0.5f) { at = now; spread = wide; changed = true; }

    const auto& view = synth.getView();
    for (int i = 0; i < maxGrains; ++i)
    {
        auto& d = dots[(size_t) i];
        const Dot next { view.grains[oscillator][i].place.load (std::memory_order_relaxed), shared.sounding ? view.grains[oscillator][i].size.load (std::memory_order_relaxed) : 0.0f };
        if (next.size > 0.02f || d.size > 0.02f) changed = true;
        d = next;
    }
    if (changed) repaint();
}

void GrainScreen::mouseDown (const juce::MouseEvent& e)
{
    if (missing) { load(); return; }
    if (e.mods.isPopupMenu()) { position.showMenu(); return; }
    held = std::make_unique<Link> (shared.audio, shared.synth, osc (oscillator, oscPosition));
    held->begin();
    mouseDrag (e);
}

void GrainScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (held == nullptr) return;
    const auto r = plot();
    held->moveNormalised (juce::jlimit (0.0f, 1.0f, (e.position.x - r.getX()) / r.getWidth()));
}

void GrainScreen::mouseUp (const juce::MouseEvent&)
{
    if (held != nullptr) held->end();
    held.reset();
}

void GrainScreen::step (int by)
{
    const int n = Textures::count(), i = juce::jmax (0, Textures::indexOf (shared.synth.getTextureId (oscillator).toStdString()));
    shared.synth.getUndoManager()->beginNewTransaction ("Grain Source");
    shared.synth.setTextureId (oscillator, Textures::id ((i + by + n) % n));
}

void GrainScreen::openMenu()
{
    juce::PopupMenu m;
    const auto safe = juce::Component::SafePointer<GrainScreen> (this);
    const auto now = shared.synth.getTextureId (oscillator);
    if (Origin2::isSample (now)) { m.addItem (Origin2::textureName (now), true, true, [] {}); m.addSeparator(); }
    for (int i = 0; i < Textures::count(); ++i)
        m.addItem (Textures::name (i), true, now == Textures::id (i), [safe, i]
        {
            if (safe == nullptr) return;
            safe->shared.synth.getUndoManager()->beginNewTransaction ("Grain Source");
            safe->shared.synth.setTextureId (safe->oscillator, Textures::id (i));
        });
    m.addSeparator();
    if (missing) m.addItem ("Locate Missing Sample...", [safe] { if (safe != nullptr) safe->load(); });
    m.addItem ("Load Sample...", [safe] { if (safe != nullptr) safe->load(); });
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (name).withDeletionCheck (*this));
}

void GrainScreen::load()
{
    chooser = std::make_unique<juce::FileChooser> ("Load Sample for OSC " + letterOf (oscillator), juce::File::getSpecialLocation (juce::File::userMusicDirectory), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [safe = juce::Component::SafePointer<GrainScreen> (this)] (const juce::FileChooser& c)
    {
        if (safe == nullptr || c.getResult() == juce::File()) return;
        AudioPiece piece;
        juce::String error;
        if (! clipaudio::readFile (c.getResult(), piece, Origin2::maxSampleSeconds)) error = "Could not read " + c.getResult().getFileName() + ".";
        if (error.isNotEmpty() || ! safe->shared.synth.setSample (safe->oscillator, piece, error)) safe->shared.say (error);
    });
}

//==============================================================================
PartialScreen::PartialScreen (Shared& s, int o, bool big)
    : shared (s), oscillator (o), large (big), count (s, osc (o, partials), "Partials"), focusValue (s, osc (o, focus), "Focus", toFocus + o), stretchValue (s, osc (o, stretch), "Stretch", toStretch + o),
      position (s, osc (o, oscPosition), "Pos", toPosition + o), tiltFader (s, osc (o, tilt), "Tilt", toTilt + o), balance (s, osc (o, oddEven), "Odd/Even", toOddEven + o)
{
    const auto letter = "OSC " + letterOf (o) + " ";
    count.setTitle (letter + "Partials");
    focusValue.setTitle (letter + "Focus");
    stretchValue.setTitle (letter + "Stretch");
    position.setTitle (letter + "Position");
    tiltFader.setTitle (letter + "Tilt");
    balance.setTitle (letter + "Odd/Even");
    count.setTooltip ("How many sine waves are added together");
    focusValue.setTooltip ("How strongly the partials around Pos stand out");
    stretchValue.setTooltip ("Spreads the partials apart or squeezes them: away from 0 % they are no longer harmonic, like in a bell");
    position.setTooltip ("The partial that stands out, from the 1st to the 64th. You can also drag the graph");
    tiltFader.setTooltip ("How fast the partials get quieter as they go up");
    balance.setTooltip ("Right, only the odd partials: hollow, like a clarinet. Left, only the even ones and the note");
    for (juce::Component* c : std::initializer_list<juce::Component*> { &count, &focusValue, &stretchValue, &position, &tiltFader, &balance }) { addChildComponent (c); c->setVisible (! large); }
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

juce::Rectangle<float> PartialScreen::plot() const
{
    const auto r = getLocalBounds().toFloat();
    return large ? r.reduced (14.0f, 0.0f).withTrimmedTop (22.0f).withTrimmedBottom (12.0f) : r.withTrimmedRight (128.0f).withTrimmedLeft (10.0f).withTrimmedTop (27.0f).withTrimmedBottom (8.0f);
}

void PartialScreen::resized()
{
    focusValue.setBounds (5, 4, 78, 17);
    stretchValue.setBounds (86, 4, 92, 17);
    auto r = getLocalBounds().reduced (6, 5).removeFromRight (118);
    count.setBounds (r.removeFromTop (18).withTrimmedLeft (26));
    r.removeFromTop (3);
    const int h = r.getHeight() / 3;
    for (auto* f : { &position, &tiltFader, &balance }) f->setBounds (r.removeFromTop (h));
}

float PartialScreen::xOf (float partial) const
{
    const auto r = plot();
    const float most = juce::jmax (16.0f, std::ceil (seen[6])), gap = 1.0f + seen[4];
    return r.getX() + r.getWidth() * (0.6f + (partial - 1.0f) * gap) / most;
}

void PartialScreen::paint (juce::Graphics& g)
{
    clipTo (g, getLocalBounds().toFloat().reduced (1.0f));
    const auto r = plot();
    g.setColour (tone::grid);
    for (int i = 0; i <= 3; ++i) g.fillRect (r.getX(), r.getY() + r.getHeight() * (float) i / 3.0f, r.getWidth(), 0.8f);

    const int n = juce::jlimit (1, maxPartials, (int) std::ceil (seen[6]));
    std::array<float, maxPartials + 4> heights {};
    Oscillator::shapePartials (heights.data(), n, seen[0], seen[1], seen[2], seen[3]);
    heights[(size_t) n - 1] *= seen[6] - (float) (n - 1);
    const float wide = juce::jlimit (1.0f, 7.0f, 0.55f * (xOf (2.0f) - xOf (1.0f)));
    float loudest = 1.0e-9f;
    for (int h = 0; h < n; ++h) loudest = juce::jmax (loudest, heights[(size_t) h]);
    const float chosen = std::exp2 (6.0f * seen[0]);
    for (int h = 1; h <= n; ++h)
    {
        const float db = 20.0f * std::log10 (heights[(size_t) h - 1] / loudest + 1.0e-6f), tall = r.getHeight() * juce::jlimit (0.0f, 1.0f, 1.0f + db / 60.0f), x = xOf ((float) h);
        if (tall <= 0.5f || x > r.getRight() + 1.0f) continue;
        g.setColour (tone::trace.withAlpha (0.45f + 0.5f * tall / r.getHeight()));
        g.fillRect (x - wide * 0.5f, r.getBottom() - tall, wide, tall);
    }
    // El que destaca, si Focus hace que destaque alguno
    if (seen[3] > 0.005f && chosen <= (float) n + 0.5f) marker (g, juce::jmin (r.getRight(), xOf (chosen)), r.withTrimmedTop (-1.0f), tone::amber, true);

    g.setFont (font (g, 11.0f));
    g.setColour (tone::faint);
    if (large) g.drawText ("0 to -60 dB, one bar for each partial", r.withY (4.0f).withHeight (16.0f), juce::Justification::left, false);
}

void PartialScreen::tick()
{
    const auto live = [this] (int p, int dest) { return liveValue (shared, osc (oscillator, p), dest + oscillator); };
    const std::array<float, 7> now { live (oscPosition, toPosition) * 0.01f, live (tilt, toTilt), live (oddEven, toOddEven) * 0.01f, live (focus, toFocus) * 0.01f, live (stretch, toStretch) * 0.01f, 0.0f,
                                     shared.value (osc (oscillator, partials)) };
    bool changed = false;
    for (size_t i = 0; i < now.size(); ++i) changed = changed || std::abs (now[i] - seen[i]) > 0.002f;
    if (changed) { seen = now; repaint(); }
}

void PartialScreen::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { position.showMenu(); return; }
    held = std::make_unique<Link> (shared.audio, shared.synth, osc (oscillator, oscPosition));
    held->begin();
    mouseDrag (e);
}

void PartialScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (held == nullptr) return;
    // Al parcial que hay debajo del ratón
    const auto r = plot();
    const float most = juce::jmax (16.0f, std::ceil (seen[6])), gap = juce::jmax (0.2f, 1.0f + seen[4]), partial = 1.0f + ((e.position.x - r.getX()) / r.getWidth() * most - 0.6f) / gap;
    held->moveNormalised (juce::jlimit (0.0f, 1.0f, std::log2 (juce::jlimit (1.0f, 64.0f, partial)) / 6.0f));
}

void PartialScreen::mouseUp (const juce::MouseEvent&)
{
    if (held != nullptr) held->end();
    held.reset();
}

//==============================================================================
OscPanel::OscPanel (Shared& s, int o, bool big)
    : copy ("Copy OSC " + letterOf (o), "Copy or swap this oscillator", Icon::copy),
      shared (s), oscillator (o), large (big), motor (s, osc (o, oscEngine), "OSC " + letterOf (o) + " Engine"),
      before ("Previous Source", "Previous wavetable or grain source", Icon::left), after ("Next Source", "Next wavetable or grain source", Icon::right),
      expand (big ? "Close Editor" : "Open Editor", big ? "Back to the three oscillators" : "Open this oscillator with all its controls", big ? Icon::shrink : Icon::expand),
      solo (s, osc (o, oscSolo), "OSC " + letterOf (o) + " Solo", "S"), power (s, osc (o, oscOn), "OSC " + letterOf (o) + " On"),
      table (s, o, big), grains (s, o, big), partialScreen (s, o, big),
      level (s, osc (o, oscLevel), "Level", toLevel + o, big ? 42.0f : 32.0f), tune (s, osc (o, oscSemi), "Tune", toSemi + o, big ? 42.0f : 32.0f),
      fine (s, osc (o, oscFine), "Fine", toFine + o, big ? 42.0f : 32.0f), pan (s, osc (o, oscPan), "Pan", toPan + o, big ? 42.0f : 32.0f),
      routing (s, osc (o, oscRoute), "OSC " + letterOf (o) + " Route"),
      unison (s, osc (o, oscUnison), "Unison", 45), detune (s, osc (o, oscDetune), "Detune", 44, toDetune + o), width (s, osc (o, oscWidth), "Width", 38, toWidth + o), fold (s, osc (o, oscFold), "Fold", 29, toFold + o),
      modAmount (s, osc (o, oscModAmount), "Mod Amount", 0, toModAmount + o), warpAmount (s, osc (o, oscWarpAmount), "Warp Amount", 0, toWarp + o),
      modType (s, osc (o, oscModType), "Mod Type"), modSource (s, osc (o, oscModSource), "Mod Source"), warpType (s, osc (o, oscWarp), "Warp")
{
    setInterceptsMouseClicks (false, true);
    const auto letter = "OSC " + letterOf (o) + " ";
    motor.flat = true;
    motor.textSize = 13.0f;
    motor.group = [] (int i) { return juce::String (i == wavetable ? "Single cycles, from smooth to bright" : i == granular ? "Clouds of short pieces of audio" : "A sum of sine waves"); };
    for (auto* b : { &before, &after, &copy, &expand }) b->flat = true;
    before.setTitle ("Previous " + letter + "Source");
    after.setTitle ("Next " + letter + "Source");
    expand.setTitle ((large ? "Close " : "Open ") + letter + "Editor");
    before.onClick = [this] { if (engine == granular) grains.step (-1); else table.step (-1); };
    after.onClick = [this] { if (engine == granular) grains.step (1); else table.step (1); };
    copy.onClick = [this] { if (onCopy) onCopy(); };
    expand.onClick = [this] { if (onExpand) onExpand(); };
    solo.setTooltip ("Hear only the soloed sources. It is not saved in the preset");
    routing.setTooltip ("Where this oscillator goes: into Filter 1, into Filter 2, into both, or straight to the output");
    routeChoice (s, routing);
    unison.setTooltip ("Copies of the oscillator that play together. More copies leave room for fewer notes");
    detune.setTooltip ("How far apart the unison voices are tuned. The note stays in the middle");
    width.setTooltip ("Spreads unison voices, grains or partials across the stereo field");
    fold.setTooltip ("Folds the wave back on itself: adds harmonics as you turn it up");
    modType.setTooltip ("What the other source does to this oscillator");
    modSource.setTooltip ("Who modulates. If it is this same oscillator, it feeds back into itself");
    warpType.setTooltip ("Bends the cycle without changing the note");
    modType.words = [this] (float v) { return v < 0.5f && ! large ? juce::String ("Mod Off") : modType.spec().choices[juce::roundToInt (v)]; };
    warpType.words = [this] (float v) { return v < 0.5f && ! large ? juce::String ("Warp Off") : warpType.spec().choices[juce::roundToInt (v)]; };
    modSource.words = [this] (float v) { return juce::roundToInt (v) == oscillator ? juce::String ("Itself") : modSource.spec().choices[juce::roundToInt (v)]; };
    modType.allowed = [this] (int i) { return engine != granular || i != syncMod; };
    for (Control* c : std::initializer_list<Control*> { &level, &tune, &fine, &pan, &unison, &detune, &width, &fold, &modAmount, &warpAmount, &modType, &modSource, &warpType }) c->setTitle (letter + c->getName());

    for (juce::Component* c : std::initializer_list<juce::Component*> { &copy, &motor, &before, &after, &expand, &solo, &power, &level, &tune, &fine, &pan, &routing, &modType, &modSource, &warpType }) addAndMakeVisible (c);
    for (juce::Component* c : std::initializer_list<juce::Component*> { &table, &grains, &partialScreen }) addChildComponent (c);

    const int w = (int) (large ? largeWidth : smallWidth);
    motor.setBounds (69, 6, 100, 24);
    int x = w - 8;
    for (auto [c, wide] : { std::pair<juce::Component*, int> { &power, 24 }, { &solo, 22 }, { &copy, 24 }, { &expand, 24 }, { &after, 22 }, { &before, 22 } })
    {
        x -= wide;
        c->setBounds (x, c == &solo ? 7 : 6, wide, c == &solo ? 22 : 24);
        x -= c == &solo || c == &power ? 4 : 0;
    }

    if (! large)
    {
        for (juce::Component* c : { (juce::Component*) &table, (juce::Component*) &grains, (juce::Component*) &partialScreen }) c->setBounds (10, 36, 341, 124);
        for (juce::Component* c : std::initializer_list<juce::Component*> { &unison, &detune, &width, &fold, &modAmount, &warpAmount }) addAndMakeVisible (c);
        unison.setBounds (10, 165, 75, 22);
        detune.setBounds (92, 165, 96, 22);
        width.setBounds (195, 165, 80, 22);
        fold.setBounds (282, 165, 69, 22);
        modType.setBounds (10, 190, 76, 22);
        modSource.setBounds (88, 190, 66, 22);
        modAmount.setBounds (156, 190, 46, 22);
        warpType.setBounds (211, 190, 86, 22);
        warpAmount.setBounds (299, 190, 52, 22);
        int i = 0;
        for (auto* k : { &level, &tune, &fine, &pan }) k->setBounds (6 + 64 * i++, 214, 64, 76);
        routing.setBounds (265, 243, 86, 22);
    }
    else
    {
        for (juce::Component* c : { (juce::Component*) &table, (juce::Component*) &grains, (juce::Component*) &partialScreen }) c->setBounds (10, 36, 716, 246);
        int i = 0;
        for (auto* k : { &level, &tune, &fine, &pan }) k->setBounds (10 + 80 * i++, 392, 80, 94);
        routing.setBounds (338, 428, 92, 23);
        const auto knob = [&] (int param, const char* title, int dest, int engines, const char* tip, float diameter = 42.0f)
        {
            auto k = std::make_unique<Knob> (s, osc (o, param), title, dest == noDest ? noDest : dest + o, diameter, false);
            k->setTitle (letter + title);
            k->setTooltip (tip);
            addAndMakeVisible (*k);
            extras.push_back ({ std::move (k), engines });
            return (int) extras.size() - 1;
        };
        // Lo de siempre
        const auto place = [this] (int e, int px, int py) { extras[(size_t) e].control->setBounds (px, py, 80, 94); };
        place (knob (oscUnison, "Unison", noDest, 0, "Copies of the oscillator that play together. More copies leave room for fewer notes"), 474, 392);
        place (knob (oscDetune, "Detune", toDetune, 0, "How far apart the unison voices are tuned. The note stays in the middle"), 554, 392);
        place (knob (oscWidth, "Width", toWidth, 0, "Spreads unison voices, grains or partials across the stereo field"), 634, 392);
        place (knob (oscModAmount, "Amount", toModAmount, 0, "Depth of the modulation"), 1000, 66);
        place (knob (oscWarpAmount, "Amount", toWarp, 0, "How far the cycle is bent, both ways"), 1000, 210);
        place (knob (oscFold, "Fold", toFold, 0, "Folds the wave back on itself: adds harmonics as you turn it up"), 1000, 344);
        extras[3].control->setTitle (letter + "Mod Amount");
        extras[4].control->setTitle (letter + "Warp Amount");
        modType.setBounds (752, 84, 104, 24);
        modSource.setBounds (864, 84, 86, 24);
        warpType.setBounds (752, 228, 104, 24);
        // Lo de cada motor, en su orden
        knob (oscPosition, "Position", toPosition, onAll, "Where the sound is read from");
        knob (grainSize, "Size", toGrainSize, onGrains, "Length of each grain");
        knob (grainDensity, "Density", toDensity, onGrains, "Grains per second");
        knob (grainJitter, "Jitter", noDest, onGrains, "Uneven timing between grains");
        knob (grainSpray, "Spray", toSpray, onGrains, "How far from Position each grain may start");
        knob (grainPitch, "Pitch", toGrainPitch, onGrains, "Random pitch of each grain, up or down by as much as this");
        knob (grainShape, "Shape", noDest, onGrains, "Grain envelope: from square edges to a smooth bell");
        knob (grainSeed, "Seed", noDest, onGrains, "The same seed gives the same grains every time you play a note. 0: always different");
        auto still_ = std::make_unique<Switch> (s, osc (o, grainFreeze), letter + "Freeze", "Freeze");
        still_->setTooltip ("On: the grains stay around Position. Off: they move through the audio at its own speed");
        addAndMakeVisible (*still_);
        extras.push_back ({ std::move (still_), onGrains });
        knob (partials, "Partials", noDest, onPartials, "How many sine waves are added together");
        knob (tilt, "Tilt", toTilt, onPartials, "How fast the partials get quieter as they go up");
        knob (oddEven, "Odd/Even", toOddEven, onPartials, "Right, only the odd partials: hollow, like a clarinet. Left, only the even ones and the note");
        knob (focus, "Focus", toFocus, onPartials, "How strongly the partials around Position stand out");
        knob (stretch, "Stretch", toStretch, onPartials, "Spreads the partials apart or squeezes them: away from 0 % they are no longer harmonic, like in a bell");
        knob (oscPhase, "Phase", noDest, onTables | onPartials, "Phase where each note starts");
        knob (oscRandom, "Random", noDest, onTables | onPartials, "How much the start phase changes from note to note. At 0 % every hit is identical");
    }
    show (shared.choice (osc (oscillator, oscEngine)));
}

juce::Component* OscPanel::screenOf (int e)
{
    if (e == granular) return &grains;
    if (e == harmonic) return &partialScreen;
    return &table;
}

/** Cada motor enseña lo suyo en el mismo sitio. Lo de los otros se queda como estaba. */
void OscPanel::show (int e)
{
    if (engine == e) return;
    engine = e;
    for (int i = 0; i < numOscEngines; ++i) screenOf (i)->setVisible (i == engine);
    before.setVisible (engine != harmonic);
    after.setVisible (engine != harmonic);
    int x = 10;
    for (auto& extra : extras)
    {
        if (extra.engines == 0) continue;
        const bool mine = ((extra.engines >> engine) & 1) != 0;
        extra.control->setVisible (mine);
        if (! mine) continue;
        const bool button = dynamic_cast<Switch*> (extra.control.get()) != nullptr;
        extra.control->setBounds (button ? juce::Rectangle<int> (x + 6, 326, 66, 23) : juce::Rectangle<int> (x, 290, 80, 94));
        x += 80;
    }
    repaint();
}

void OscPanel::drawStill (juce::Image& image, juce::Graphics& t, float scale, juce::Point<float> at) const
{
    const auto area = juce::Rectangle<float> (large ? largeWidth : smallWidth, large ? largeHeight : smallHeight).withPosition (at);
    panel (image, scale, area);
    screen (image, scale, table.getBounds().toFloat() + at);
    const auto text = [&] (const juce::String& s, juce::Rectangle<float> r, float size, bool bold, juce::Justification j, juce::Colour c = tone::text)
    {
        t.setColour (c);
        t.setFont (font (t, size, bold));
        t.drawText (s, r + at, j, false);
    };
    text ("OSC " + letterOf (oscillator), { 12.0f, 7.0f, 60.0f, 22.0f }, 15.0f, true, juce::Justification::centredLeft);
    t.setColour (tone::line);
    t.fillRect (at.x + 64.0f, at.y + 11.0f, 1.0f, 14.0f);
    text ("Route", (routing.getBounds().toFloat().withHeight (16.0f)).translated (0.0f, -20.0f), 12.5f, false, juce::Justification::centred);
    if (! large) return;

    t.setColour (tone::line.withAlpha (0.55f));
    t.fillRect (at.x + 740.0f, at.y + 42.0f, 1.0f, 434.0f);
    t.fillRect (at.x + 752.0f, at.y + 194.0f, 328.0f, 1.0f);
    t.fillRect (at.x + 752.0f, at.y + 338.0f, 328.0f, 1.0f);
    t.fillRect (at.x + 452.0f, at.y + 402.0f, 1.0f, 74.0f);
    text ("Modulation", { 752.0f, 56.0f, 200.0f, 20.0f }, 13.5f, true, juce::Justification::centredLeft);
    text ("Warp", { 752.0f, 200.0f, 200.0f, 20.0f }, 13.5f, true, juce::Justification::centredLeft);
    text ("Fold", { 752.0f, 348.0f, 200.0f, 20.0f }, 13.5f, true, juce::Justification::centredLeft);
}

juce::String OscPanel::about() const
{
    const bool own = shared.choice (osc (oscillator, oscModSource)) == oscillator;
    switch (shared.choice (osc (oscillator, oscModType)))
    {
        case phaseMod: return own ? "Phase modulation, fed back: a sine turns gradually into a saw." : "Phase modulation. The depth is the same on every key, so low and high notes keep the same character. The pitch never moves.";
        case freqMod:  return own ? "Frequency modulation, fed back. It gets rough quickly." : "Frequency modulation. The lower the source, the deeper it sounds with the same Amount. Any offset in the source is removed, so the note stays in tune.";
        case ampMod:   return "The source raises and lowers the level. The note stays and new tones appear on both sides of it.";
        case ringMod:  return "Both signals are multiplied. At 100 % the note itself is gone and only the new tones are left.";
        case syncMod:  return own ? "Hard sync to its own note: Amount raises the pitch of the cycle, up to four octaves, and the note stays." : "Hard sync: every cycle of the source restarts this one. Amount raises its pitch, up to four octaves.";
        default:       return "Another source, or this same oscillator, can shape the sound: PM, FM, AM, Ring or Sync.";
    }
}

juce::String OscPanel::aboutWarp() const
{
    if (engine == granular) return "Not used with grains.";
    switch (shared.choice (osc (oscillator, oscWarp)))
    {
        case bendWarp:    return "Squeezes the cycle towards its middle or towards its ends.";
        case asymWarp:    return "Leans the cycle to one side, like the pulse width of any wave.";
        case formantWarp: return "Speeds the cycle up or down inside each period: the tone moves and the note stays.";
        default:          return "Bends the cycle without changing the note.";
    }
}

void OscPanel::paint (juce::Graphics& g)
{
    if (focused)
    {
        // La fuente elegida: su camino está marcado del mismo color en el panel de los filtros
        g.setColour (tone::ember);
        g.fillRoundedRectangle (12.0f, 27.0f, widthOf (font (g, 15.0f, true), "OSC A"), 2.0f, 1.0f);
    }
    if (audioOver)
    {
        const auto r = getLocalBounds().toFloat().reduced (3.0f);
        g.setColour (tone::amber.withAlpha (0.22f));
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (tone::ember);
        g.drawRoundedRectangle (r, 6.0f, 2.0f);
    }
    if (! large) return;
    g.setColour (tone::soft);
    g.setFont (font (g, 12.5f));
    g.drawFittedText (about(), { 752, 116, 236, 70 }, juce::Justification::topLeft, 4, 1.0f);
    g.drawFittedText (aboutWarp(), { 752, 260, 236, 70 }, juce::Justification::topLeft, 4, 1.0f);
    g.drawFittedText ("Folds the wave back on itself. A sine gets brighter with every fold; a bright wave turns metallic.", { 752, 374, 236, 80 }, juce::Justification::topLeft, 4, 1.0f);
}

void OscPanel::tick (bool heard)
{
    show (shared.choice (osc (oscillator, oscEngine)));
    if (const bool now = shared.focus == oscillator && ! large; now != focused) { focused = now; repaint (0, 20, 70, 12); }
    if (engine == granular) grains.tick(); else if (engine == harmonic) partialScreen.tick(); else table.tick();

    // Lo apagado, o lo que no hace nada con este motor, se ve apagado
    const bool on = shared.value (osc (oscillator, oscOn)) > 0.5f;
    const float base = on ? (heard ? 1.0f : 0.62f) : 0.42f;
    const auto dim = [] (juce::Component& c, float alpha, bool enabled) { if (c.getAlpha() != alpha) c.setAlpha (alpha); if (c.isEnabled() != enabled) c.setEnabled (enabled); };
    const bool modulated = shared.choice (osc (oscillator, oscModType)) != noMod, warped = shared.choice (osc (oscillator, oscWarp)) != noWarp, cloud = engine == granular;
    const bool stacked = shared.value (osc (oscillator, oscUnison)) > 1.5f;
    dim (*screenOf (engine), base, true);
    for (auto* k : { &level, &tune, &fine, &pan }) dim (*k, base, true);
    dim (routing, base, true);
    dim (modType, base, true);
    dim (modSource, modulated ? base : base * 0.45f, modulated);
    dim (warpType, cloud ? base * 0.45f : base, ! cloud);
    if (! large)
    {
        dim (unison, cloud ? base * 0.45f : base, ! cloud);
        dim (detune, cloud || ! stacked ? base * 0.55f : base, ! cloud);
        dim (width, cloud || stacked || engine == harmonic ? base : base * 0.55f, true);
        dim (fold, base, true);
        dim (modAmount, modulated ? base : base * 0.45f, modulated);
        dim (warpAmount, warped && ! cloud ? base : base * 0.45f, warped && ! cloud);
        return;
    }
    dim (*extras[0].control, cloud ? base * 0.45f : base, ! cloud);
    dim (*extras[1].control, cloud || ! stacked ? base * 0.55f : base, ! cloud);
    dim (*extras[2].control, cloud || stacked || engine == harmonic ? base : base * 0.55f, true);
    dim (*extras[3].control, modulated ? base : base * 0.45f, modulated);
    dim (*extras[4].control, warped && ! cloud ? base : base * 0.45f, warped && ! cloud);
    for (size_t i = 5; i < extras.size(); ++i) dim (*extras[i].control, base, true);
    if (const auto now = about() + aboutWarp(); now != seenAbout) { seenAbout = now; repaint (745, 110, 250, 380); }
}
}
