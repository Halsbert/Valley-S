#include "TrackArea.h"

namespace valley
{

namespace
{
    // Colores de pista (se repiten en ciclo)
    const juce::Colour trackColours[] = { juce::Colour (0xff4fb3c9), juce::Colour (0xff9b7fe0), juce::Colour (0xff5cc46a),
                                          juce::Colour (0xffe0884a), juce::Colour (0xffd9658f), juce::Colour (0xffc9c24f) };

    juce::Colour colourForTrack (int index)    { return trackColours[(size_t) index % std::size (trackColours)]; }

    te::MidiClip* asMidi (te::Clip* c)          { return dynamic_cast<te::MidiClip*> (c); }
}

//==============================================================================
struct TrackArea::TrackHeader  : public juce::Component
{
    TrackHeader (AudioEngine& a, te::AudioTrack& t, int idx)  : audio (a), track (t), index (idx)
    {
        name.setText (track.getName(), juce::dontSendNotification);
        name.setFont (juce::FontOptions (15.0f, juce::Font::bold));
        name.setEditable (false, true);   // doble clic para renombrar
        name.onTextChange = [this] { track.setName (name.getText()); };
        name.addMouseListener (this, false);
        addAndMakeVisible (name);

        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::TextBoxRight, false, 56, 20);
        volume.setRange (-60.0, 6.0, 0.1);
        volume.setTextValueSuffix (" dB");
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip (txt ("Volumen de la pista (doble clic: 0 dB)"));

        if (auto* vp = track.getVolumePlugin())
            volume.setValue (vp->getVolumeDb(), juce::dontSendNotification);

        volume.onDragStart = [this] { track.edit.getUndoManager().beginNewTransaction (txt ("Volumen de pista")); };
        volume.onValueChange = [this]
        {
            if (auto* vp = track.getVolumePlugin())
                vp->setVolumeDb ((float) volume.getValue());
        };
        addAndMakeVisible (volume);

        for (auto* b : { &muteButton, &soloButton })
        {
            b->setClickingTogglesState (true);
            b->setWantsKeyboardFocus (false);
            b->setMouseClickGrabsKeyboardFocus (false);
            addAndMakeVisible (b);
        }

        muteButton.setTooltip (txt ("Silenciar pista"));
        soloButton.setTooltip (txt ("Solo"));
        muteButton.setToggleState (track.isMuted (false), juce::dontSendNotification);
        soloButton.setToggleState (track.isSolo (false), juce::dontSendNotification);
        muteButton.setColour (juce::TextButton::buttonOnColourId, Colours::accentAlt);
        soloButton.setColour (juce::TextButton::buttonOnColourId, Colours::accent);
        muteButton.onClick = [this] { track.setMute (muteButton.getToggleState()); };
        soloButton.onClick = [this] { track.setSolo (soloButton.getToggleState()); };
    }

    void paint (juce::Graphics& g) override
    {
        bool selected = (audio.getSelectedTrack() == &track);

        g.fillAll (selected ? Colours::panelLight : Colours::panel);

        if (AudioEngine::isAudioTrack (track))
        {
            g.setColour (Colours::textDim);
            g.setFont (juce::FontOptions (10.0f));
            g.drawText (txt ("AUDIO"), 12, trackHeight - 16, 40, 12, juce::Justification::centredLeft);
        }
        g.setColour (colourForTrack (index));
        g.fillRect (0, 0, selected ? 6 : 4, getHeight());
        name.setColour (juce::Label::textColourId, selected ? Colours::accent : Colours::text);
        g.setColour (Colours::outline);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
    }

    void resized() override
    {
        auto r = getLocalBounds().withHeight (trackHeight).reduced (10, 8);
        r.removeFromLeft (2);

        auto top = r.removeFromTop (24);
        soloButton.setBounds (top.removeFromRight (24));
        top.removeFromRight (3);
        muteButton.setBounds (top.removeFromRight (24));
        top.removeFromRight (4);
        name.setBounds (top);

        r.removeFromTop (6);
        volume.setBounds (r.removeFromTop (22));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        audio.selectTrack (&track);

        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, txt ("Renombrar"));
            m.addItem (2, txt ("Eliminar pista"), audio.getTracks().size() > 1);

            m.showMenuAsync (juce::PopupMenu::Options(), [this] (int r)
            {
                if (r == 1)  name.showEditor();
                if (r == 2)  audio.deleteTrack (&track);
            });
        }
    }

    AudioEngine& audio;
    te::AudioTrack& track;
    int index;
    juce::Label name;
    juce::Slider volume;
    juce::TextButton muteButton { "M" }, soloButton { "S" };
};

//==============================================================================
TrackArea::TrackArea (AudioEngine& a)  : audio (a)
{
    addTrackButton.setTooltip (txt ("Añadir una pista con instrumento"));
    addTrackButton.setWantsKeyboardFocus (false);
    addTrackButton.setMouseClickGrabsKeyboardFocus (false);
    addTrackButton.onClick = [this]
    {
        juce::PopupMenu m;
        m.addItem (1, txt ("Pista de instrumento (sinte)"));
        m.addItem (2, txt ("Pista de audio"));
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (addTrackButton), [this] (int r)
        {
            if (r == 1)  audio.addInstrumentTrack();
            if (r == 2)  audio.addAudioTrack();
        });
    };
    addAndMakeVisible (addTrackButton);

    for (auto* s : { &hScroll, &vScroll })
    {
        s->setAutoHide (false);
        s->addListener (this);
        addAndMakeVisible (s);
    }

    rebuild();
    startTimerHz (30);
}

TrackArea::~TrackArea()
{
    stopTimer();
}

void TrackArea::rebuild()
{
    headers.clear();

    int i = 0;

    for (auto* t : audio.getTracks())
        addAndMakeVisible (headers.add (new TrackHeader (audio, *t, i++)));

    lastTrackCount = headers.size();

    // Quita de la selección los clips que ya no existen
    selectedClips.removeIf ([this] (auto id) { return findClip (id) == nullptr; });

    // Formas de onda: si el proyecto es otro, se tiran todas; si no, solo las de clips borrados
    if (&audio.getEdit() != thumbnailsEdit)
    {
        thumbnails.clear();
        thumbnailsEdit = &audio.getEdit();
    }

    for (auto it = thumbnails.begin(); it != thumbnails.end();)
        it = findClip (it->first) == nullptr ? thumbnails.erase (it) : std::next (it);

    resized();
    repaint();
}

//==============================================================================
juce::Rectangle<int> TrackArea::getTimelineBounds() const
{
    return { headerWidth, rulerHeight,
             juce::jmax (0, getWidth() - headerWidth - scrollBarSize),
             juce::jmax (0, getHeight() - rulerHeight - scrollBarSize) };
}

float TrackArea::beatToX (double beat) const
{
    return (float) (headerWidth + (beat - scrollBeats) * pixelsPerBeat);
}

double TrackArea::xToBeat (float x) const
{
    return juce::jmax (0.0, scrollBeats + (x - headerWidth) / pixelsPerBeat);
}

int TrackArea::getBeatsPerBar() const
{
    if (auto* ts = audio.getEdit().tempoSequence.getTimeSig (0))
        return juce::jmax (1, ts->numerator.get());

    return 4;
}

double TrackArea::getSnapSize() const
{
    if (pixelsPerBeat >= 90.0)  return 0.25;
    if (pixelsPerBeat >= 45.0)  return 0.5;
    if (pixelsPerBeat >= 12.0)  return 1.0;
    return getBeatsPerBar();
}

double TrackArea::snapBeat (double beat, bool allowSnap) const
{
    if (! allowSnap)
        return juce::jmax (0.0, beat);

    auto s = getSnapSize();
    return juce::jmax (0.0, std::round (beat / s) * s);
}

te::MidiClip* TrackArea::getExpandedClipOn (te::AudioTrack& t) const
{
    for (auto* c : t.getClips())
        if (expandedClips.contains (c->itemID))
            if (auto* mc = asMidi (c); mc != nullptr && mc->hasAnyTakes())
                return mc;

    return nullptr;
}

int TrackArea::getRowHeight (te::AudioTrack& t) const
{
    if (auto* mc = getExpandedClipOn (t))
        return trackHeight + mc->getNumTakes (false) * laneHeight + 6;

    return trackHeight;
}

int TrackArea::getRowTop (int trackIndex) const
{
    int y = rulerHeight - scrollY;
    auto tracks = audio.getTracks();

    for (int i = 0; i < trackIndex && i < tracks.size(); ++i)
        y += getRowHeight (*tracks[i]);

    return y;
}

int TrackArea::getTotalRowsHeight() const
{
    int h = 0;

    for (auto* t : audio.getTracks())
        h += getRowHeight (*t);

    return h;
}

int TrackArea::getTrackIndexAt (int y) const
{
    auto tracks = audio.getTracks();
    int top = rulerHeight - scrollY;

    for (int i = 0; i < tracks.size(); ++i)
    {
        auto h = getRowHeight (*tracks[i]);

        if (y >= top && y < top + h)
            return i;

        top += h;
    }

    return -1;
}

juce::Rectangle<int> TrackArea::getClipBounds (te::Clip& c, int trackIndex) const
{
    auto x1 = beatToX (c.getStartBeat().inBeats());
    auto x2 = beatToX (c.getEndBeat().inBeats());
    return juce::Rectangle<float> (x1, (float) getRowTop (trackIndex) + 4.0f, juce::jmax (4.0f, x2 - x1), (float) trackHeight - 8.0f)
              .toNearestInt();
}

//==============================================================================
te::Clip* TrackArea::findClip (te::EditItemID id) const
{
    for (auto* t : audio.getTracks())
        for (auto* c : t->getClips())
            if (c->itemID == id)
                return c;

    return nullptr;
}

juce::Array<te::Clip*> TrackArea::getSelectedClips() const
{
    juce::Array<te::Clip*> result;

    for (auto id : selectedClips)
        if (auto* c = findClip (id))
            result.add (c);

    return result;
}

void TrackArea::selectOnly (te::Clip* c)
{
    selectedClips.clear();

    if (c != nullptr)
        selectedClips.add (c->itemID);

    repaint();
}

TrackArea::Hit TrackArea::hitTest (juce::Point<int> p) const
{
    Hit h;
    auto tl = getTimelineBounds();

    if (p.x < headerWidth || p.x >= tl.getRight())
        return h;

    if (p.y < rulerHeight)
    {
        h.type = Hit::ruler;
        return h;
    }

    h.trackIndex = getTrackIndexAt (p.y);
    auto tracks = audio.getTracks();

    if (! juce::isPositiveAndBelow (h.trackIndex, tracks.size()))
        return h;

    auto& track = *tracks[h.trackIndex];
    auto rowTop = getRowTop (h.trackIndex);

    // Carriles de tomas desplegados
    if (p.y >= rowTop + trackHeight)
    {
        if (auto* mc = getExpandedClipOn (track))
        {
            auto b = getClipBounds (*mc, h.trackIndex);

            if (p.x >= b.getX() && p.x <= b.getRight())
            {
                h.type = Hit::takeLane;
                h.clip = mc;
                h.takeIndex = juce::jlimit (0, mc->getNumTakes (false) - 1, (p.y - rowTop - trackHeight - 3) / laneHeight);
                return h;
            }
        }

        h.type = Hit::emptyTrack;
        return h;
    }

    auto& clips = track.getClips();

    for (int i = clips.size(); --i >= 0;)
    {
        auto* c = clips.getUnchecked (i);
        auto b = getClipBounds (*c, h.trackIndex);

        if (! b.contains (p))
            continue;

        h.clip = c;

        if (auto* mc = asMidi (c); mc != nullptr && mc->hasAnyTakes()
             && juce::Rectangle<int> (b.getX() + 3, b.getY() + 3, 40, 16).contains (p))
            h.type = Hit::takeBadge;
        else if (p.x >= b.getRight() - 6)
            h.type = Hit::clipEdge;
        else
            h.type = Hit::clipBody;

        return h;
    }

    h.type = Hit::emptyTrack;
    return h;
}

//==============================================================================
void TrackArea::resized()
{
    auto tl = getTimelineBounds();

    addTrackButton.setBounds (juce::Rectangle<int> (0, 0, headerWidth, rulerHeight).reduced (6, 4).removeFromLeft (90));

    auto tracks = audio.getTracks();

    for (int i = 0; i < headers.size() && i < tracks.size(); ++i)
    {
        auto top = getRowTop (i);
        headers[i]->setBounds (0, top, headerWidth, getRowHeight (*tracks[i]));
        headers[i]->setVisible (top + headers[i]->getHeight() > rulerHeight && top < tl.getBottom());
    }

    hScroll.setBounds (headerWidth, getHeight() - scrollBarSize, tl.getWidth(), scrollBarSize);
    vScroll.setBounds (getWidth() - scrollBarSize, rulerHeight, scrollBarSize, tl.getHeight());
    updateScrollBars();
}

void TrackArea::updateScrollBars()
{
    auto tl = getTimelineBounds();
    double visibleBeats = tl.getWidth() / pixelsPerBeat;

    // El timeline siempre llega al menos hasta el último clip + 16 compases
    double endBeat = 64.0 * 4;

    for (auto* t : audio.getTracks())
        for (auto* c : t->getClips())
            endBeat = juce::jmax (endBeat, c->getEndBeat().inBeats() + 64.0);

    endBeat = juce::jmax (endBeat, scrollBeats + visibleBeats);

    hScroll.setRangeLimits (0.0, endBeat, juce::dontSendNotification);
    hScroll.setCurrentRange (scrollBeats, visibleBeats, juce::dontSendNotification);

    auto total = (double) juce::jmax (getTotalRowsHeight(), tl.getHeight());
    vScroll.setRangeLimits (0.0, total, juce::dontSendNotification);
    vScroll.setCurrentRange (scrollY, tl.getHeight(), juce::dontSendNotification);
}

void TrackArea::scrollBarMoved (juce::ScrollBar* s, double start)
{
    if (s == &hScroll)  scrollBeats = juce::jmax (0.0, start);
    else                scrollY = juce::jmax (0, (int) start);

    resized();
    repaint();
}

void TrackArea::zoomAround (float x, double factor)
{
    auto beatAtMouse = xToBeat (x);
    pixelsPerBeat = juce::jlimit (3.0, 400.0, pixelsPerBeat * factor);
    scrollBeats = juce::jmax (0.0, beatAtMouse - (x - headerWidth) / pixelsPerBeat);
    resized();
    repaint();
}

//==============================================================================
void TrackArea::paint (juce::Graphics& g)
{
    auto& edit = audio.getEdit();
    auto tl = getTimelineBounds();
    auto tracks = audio.getTracks();
    const int beatsPerBar = getBeatsPerBar();

    g.fillAll (Colours::background);

    // Esquina superior izquierda
    g.setColour (Colours::panel);
    g.fillRect (0, 0, headerWidth, rulerHeight);

    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (tl);

        // Fondo de las filas (la seleccionada, un poco más clara)
        for (int i = 0; i < tracks.size(); ++i)
        {
            auto top = getRowTop (i);
            auto h = getRowHeight (*tracks[i]);
            auto c = tracks[i] == audio.getSelectedTrack() ? Colours::background.brighter (0.06f)
                                                           : (i % 2 == 0 ? Colours::background : Colours::background.brighter (0.025f));
            g.setColour (c);
            g.fillRect (tl.getX(), top, tl.getWidth(), h);
            g.setColour (Colours::gridBeat);
            g.drawHorizontalLine (top + h - 1, (float) tl.getX(), (float) tl.getRight());
        }

        // Rejilla
        auto firstBeat = (int) std::floor (scrollBeats);
        auto lastBeat = (int) std::ceil (xToBeat ((float) tl.getRight()));
        bool showBeats = pixelsPerBeat >= 8.0;

        for (int beat = firstBeat; beat <= lastBeat; ++beat)
        {
            bool isBar = (beat % beatsPerBar) == 0;

            if (! isBar && ! showBeats)
                continue;

            g.setColour (isBar ? Colours::gridBar : Colours::gridBeat);
            g.drawVerticalLine ((int) beatToX (beat), (float) tl.getY(), (float) tl.getBottom());
        }

        // Ciclo sombreado sobre las pistas
        if (audio.isCycleOn())
        {
            auto cr = audio.getCycleRange();
            auto x1 = beatToX (cr.getStart().inBeats()), x2 = beatToX (cr.getEnd().inBeats());
            g.setColour (Colours::accent.withAlpha (0.06f));
            g.fillRect (juce::Rectangle<float> (x1, (float) tl.getY(), x2 - x1, (float) tl.getHeight()));
        }

        // Clips y carpetas de tomas
        for (int i = 0; i < tracks.size(); ++i)
        {
            for (auto* c : tracks[i]->getClips())
            {
                auto b = getClipBounds (*c, i);

                if (b.getRight() < tl.getX() || b.getX() > tl.getRight())
                    continue;

                paintClip (g, *c, b);
            }

            if (auto* mc = getExpandedClipOn (*tracks[i]))
                paintTakeLanes (g, *mc, getRowTop (i));
        }

        // Zona que se está grabando (los clips aparecen al parar)
        if (recordStartBeat >= 0.0)
        {
            auto idx = tracks.indexOf (audio.getSelectedTrack());
            auto now = edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();

            if (idx >= 0 && now > recordStartBeat)
            {
                auto x1 = beatToX (recordStartBeat), x2 = beatToX (now);
                auto r = juce::Rectangle<float> (x1, (float) getRowTop (idx) + 4.0f, x2 - x1, (float) trackHeight - 8.0f);
                g.setColour (Colours::record.withAlpha (0.25f));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (Colours::record);
                g.drawRoundedRectangle (r, 4.0f, 1.2f);
            }
        }

        // Indicador al arrastrar audio desde el explorador
        if (dropPosition.x >= 0)
        {
            auto x = beatToX (snapBeat (xToBeat ((float) dropPosition.x)));
            g.setColour (Colours::accent);
            g.drawLine (x, (float) tl.getY(), x, (float) tl.getBottom(), 2.0f);
            g.setFont (juce::FontOptions (12.0f));
            g.drawText (txt ("Soltar para importar audio"), (int) x + 6, dropPosition.y - 8, 200, 16, juce::Justification::centredLeft);
        }

        if (tracks.size() == 1 && tracks[0]->getClips().isEmpty())
        {
            g.setColour (Colours::textDim.withAlpha (0.6f));
            g.setFont (juce::FontOptions (13.0f));
            g.drawText (txt ("Doble clic para crear un clip, pulsa R para grabar, o arrastra aquí un archivo de audio."),
                        tl.getX() + 16, getRowTop (0), tl.getWidth() - 32, trackHeight, juce::Justification::centredLeft);
        }
    }

    paintRuler (g);

    // Cursor de reproducción
    auto beat = edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();
    lastPlayheadX = beatToX (beat);

    if (lastPlayheadX >= tl.getX() && lastPlayheadX <= tl.getRight())
    {
        g.setColour (audio.isRecording() ? Colours::record : Colours::accent);
        g.drawLine (lastPlayheadX, (float) cycleZoneHeight, lastPlayheadX, (float) tl.getBottom(), 1.5f);

        juce::Path tri;
        tri.addTriangle (lastPlayheadX - 6.0f, (float) cycleZoneHeight, lastPlayheadX + 6.0f, (float) cycleZoneHeight,
                         lastPlayheadX, (float) cycleZoneHeight + 9.0f);
        g.fillPath (tri);
    }

    // Separación entre cabeceras y timeline
    g.setColour (Colours::outline);
    g.drawVerticalLine (headerWidth - 1, 0.0f, (float) getHeight());
}

void TrackArea::paintRuler (juce::Graphics& g)
{
    auto tl = getTimelineBounds();
    auto ruler = juce::Rectangle<int> (tl.getX(), 0, tl.getWidth(), rulerHeight);
    const int beatsPerBar = getBeatsPerBar();

    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (ruler);

    g.setColour (Colours::panelLight);
    g.fillRect (ruler);
    g.setColour (Colours::panel);
    g.fillRect (ruler.withHeight (cycleZoneHeight));

    // Ciclo
    auto cr = audio.getCycleRange();
    auto x1 = beatToX (cr.getStart().inBeats()), x2 = beatToX (cr.getEnd().inBeats());
    auto cycleRect = juce::Rectangle<float> (x1, 1.0f, x2 - x1, (float) cycleZoneHeight - 2.0f);
    if (audio.isCycleOn())
    {
        g.setColour (Colours::accent);
        g.fillRoundedRectangle (cycleRect, 3.0f);
    }
    else
    {
        // Desactivado: solo el contorno, para que no se confunda con una barra de desplazamiento
        g.setColour (Colours::accent.withAlpha (0.12f));
        g.fillRoundedRectangle (cycleRect, 3.0f);
        g.setColour (Colours::accent.withAlpha (0.45f));
        g.drawRoundedRectangle (cycleRect.reduced (0.5f), 3.0f, 1.0f);
    }

    // Números de compás y marcas
    g.setFont (juce::FontOptions (11.0f));
    auto firstBeat = (int) std::floor (scrollBeats);
    auto lastBeat = (int) std::ceil (xToBeat ((float) tl.getRight()));
    int barStep = pixelsPerBeat * beatsPerBar < 30.0 ? 4 : 1;   // con poco zoom, numera cada 4 compases

    for (int beat = firstBeat; beat <= lastBeat; ++beat)
    {
        auto x = beatToX (beat);
        bool isBar = (beat % beatsPerBar) == 0;

        if (isBar)
        {
            int bar = beat / beatsPerBar;
            g.setColour (Colours::textDim);
            g.drawVerticalLine ((int) x, (float) cycleZoneHeight, (float) rulerHeight);

            if (bar % barStep == 0)
            {
                g.setColour (Colours::text);
                g.drawText (juce::String (bar + 1), (int) x + 4, cycleZoneHeight, 40, rulerHeight - cycleZoneHeight,
                            juce::Justification::centredLeft);
            }
        }
        else if (pixelsPerBeat >= 8.0)
        {
            g.setColour (Colours::outline);
            g.drawVerticalLine ((int) x, (float) rulerHeight - 6.0f, (float) rulerHeight);
        }
    }

    g.setColour (Colours::outline);
    g.drawHorizontalLine (rulerHeight - 1, (float) tl.getX(), (float) tl.getRight());
}

void TrackArea::paintClip (juce::Graphics& g, te::Clip& c, juce::Rectangle<int> b)
{
    auto tracks = audio.getTracks();
    int trackIndex = tracks.indexOf (dynamic_cast<te::AudioTrack*> (c.getTrack()));
    auto colour = colourForTrack (juce::jmax (0, trackIndex));
    bool selected = isSelected (c);
    auto bf = b.toFloat();

    g.setColour (colour.withAlpha (selected ? 0.55f : 0.35f));
    g.fillRoundedRectangle (bf, 4.0f);

    g.setColour (selected ? Colours::text : colour);
    g.drawRoundedRectangle (bf.reduced (0.5f), 4.0f, selected ? 1.6f : 1.0f);

    // El clip abierto en el piano roll lleva una marca ámbar abajo
    if (c.itemID == editedClip)
    {
        g.setColour (Colours::accent);
        g.fillRect (bf.removeFromBottom (3.0f).reduced (2.0f, 0.0f));
    }

    // Cabecera del clip con el nombre
    auto header = b.removeFromTop (18);
    auto* mc = asMidi (&c);
    int nameX = header.getX() + 5;

    if (mc != nullptr && mc->hasAnyTakes())
    {
        // Distintivo de carpeta de tomas: "▾ 3" (clic para desplegar)
        auto badge = juce::Rectangle<int> (header.getX() + 3, header.getY() + 3, 40, 14);
        g.setColour (Colours::background.withAlpha (0.7f));
        g.fillRoundedRectangle (badge.toFloat(), 3.0f);
        g.setColour (Colours::accent);
        g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
        bool expanded = expandedClips.contains (c.itemID);
        g.drawText ((expanded ? txt ("▾ ") : txt ("▸ ")) + juce::String (mc->getNumTakes (false)),
                    badge, juce::Justification::centred);
        nameX = badge.getRight() + 5;
    }

    g.setColour (Colours::text);
    g.setFont (juce::FontOptions (12.0f));
    g.drawText (c.getName(), nameX, header.getY(), juce::jmax (0, header.getRight() - nameX - 4), header.getHeight(),
                juce::Justification::centredLeft, true);

    if (mc != nullptr)
        paintNotes (g, *mc, mc->getSequence(), b.reduced (2, 3), colour.brighter (0.6f));
    else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&c))
        paintWaveform (g, *wc, b.reduced (1, 2), colour.brighter (0.5f));
}

void TrackArea::paintNotes (juce::Graphics& g, te::MidiClip& clip, te::MidiList& list,
                            juce::Rectangle<int> area, juce::Colour colour)
{
    auto& notes = list.getNotes();

    if (notes.isEmpty() || area.getHeight() < 4)
        return;

    int lo = 127, hi = 0;

    for (auto* n : notes)
    {
        lo = juce::jmin (lo, n->getNoteNumber());
        hi = juce::jmax (hi, n->getNoteNumber());
    }

    // Margen para que un solo tono no ocupe todo el alto
    lo = juce::jmax (0, lo - 2);
    hi = juce::jmin (127, hi + 2);
    auto range = (float) juce::jmax (8, hi - lo + 1);
    auto noteH = juce::jlimit (1.5f, 5.0f, area.getHeight() / range);

    auto contentStart = clip.getContentStartBeat().inBeats();
    auto clipStart = clip.getStartBeat().inBeats(), clipEnd = clip.getEndBeat().inBeats();

    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (area);
    g.setColour (colour);

    for (auto* n : notes)
    {
        auto s1 = contentStart + n->getStartBeat().inBeats();
        auto s2 = contentStart + n->getEndBeat().inBeats();

        if (s2 <= clipStart || s1 >= clipEnd)
            continue;

        auto x1 = beatToX (s1), x2 = beatToX (s2);
        auto y = area.getBottom() - (n->getNoteNumber() - lo + 1) * (area.getHeight() / range);
        g.fillRect (juce::Rectangle<float> (x1, y, juce::jmax (1.5f, x2 - x1 - 0.5f), noteH));
    }
}

void TrackArea::paintTakeLanes (juce::Graphics& g, te::MidiClip& clip, int rowTop)
{
    auto tracks = audio.getTracks();
    int trackIndex = tracks.indexOf (dynamic_cast<te::AudioTrack*> (clip.getTrack()));
    auto colour = colourForTrack (juce::jmax (0, trackIndex));
    auto clipBounds = getClipBounds (clip, trackIndex);
    int numTakes = clip.getNumTakes (false);
    int current = clip.getCurrentTake();

    for (int i = 0; i < numTakes; ++i)
    {
        auto lane = juce::Rectangle<int> (clipBounds.getX(), rowTop + trackHeight + 3 + i * laneHeight,
                                          clipBounds.getWidth(), laneHeight - 4);
        bool isCurrent = (i == current);

        g.setColour (colour.withAlpha (isCurrent ? 0.45f : 0.15f));
        g.fillRoundedRectangle (lane.toFloat(), 3.0f);
        g.setColour (isCurrent ? Colours::accent : colour.withAlpha (0.5f));
        g.drawRoundedRectangle (lane.toFloat().reduced (0.5f), 3.0f, isCurrent ? 1.5f : 1.0f);

        g.setColour (isCurrent ? Colours::text : Colours::textDim);
        g.setFont (juce::FontOptions (11.0f, isCurrent ? juce::Font::bold : juce::Font::plain));
        g.drawText (txt ("Toma ") + juce::String (i + 1), lane.getX() + 5, lane.getY() + 1, 60, 12,
                    juce::Justification::centredLeft);

        if (auto* list = clip.getTakeSequence (i))
            paintNotes (g, clip, *list, lane.withTrimmedTop (12).reduced (2, 2),
                        isCurrent ? colour.brighter (0.6f) : colour.withAlpha (0.6f));
    }
}

//==============================================================================
void TrackArea::mouseDown (const juce::MouseEvent& e)
{
    if (onActivated)
        onActivated();

    drag = Drag::none;
    dragMoved = false;
    dragCopied = false;
    auto hit = hitTest (e.getPosition());
    auto tracks = audio.getTracks();
    auto& tempo = audio.getEdit().tempoSequence;

    if (juce::isPositiveAndBelow (hit.trackIndex, tracks.size()))
        audio.selectTrack (tracks[hit.trackIndex]);

    switch (hit.type)
    {
        case Hit::ruler:
        {
            auto beat = xToBeat ((float) e.x);

            if (e.y < cycleZoneHeight)
            {
                auto cr = audio.getCycleRange();
                cycleAtDragStart = cr;
                dragStartBeat = beat;
                drag = (beat >= cr.getStart().inBeats() && beat <= cr.getEnd().inBeats()) ? Drag::moveCycle : Drag::newCycle;
            }
            else
            {
                drag = Drag::scrub;
                audio.getTransport().setPosition (tempo.toTime (te::BeatPosition::fromBeats (snapBeat (beat, ! e.mods.isAltDown()))));
            }
            break;
        }

        case Hit::takeBadge:
            selectOnly (hit.clip);
            toggleExpanded (*hit.clip);
            break;

        case Hit::takeLane:
            if (auto* mc = asMidi (hit.clip))
            {
                audio.getEdit().getUndoManager().beginNewTransaction (txt ("Elegir toma"));
                mc->setCurrentTake (hit.takeIndex);
                selectOnly (mc);
            }
            break;

        case Hit::clipBody:
        case Hit::clipEdge:
        {
            if (e.mods.isShiftDown())
            {
                if (isSelected (*hit.clip))  selectedClips.removeFirstMatchingValue (hit.clip->itemID);
                else                         selectedClips.add (hit.clip->itemID);
            }
            else if (! isSelected (*hit.clip))
            {
                selectOnly (hit.clip);
            }

            if (e.mods.isPopupMenu())
            {
                showClipMenu (*hit.clip);
                break;
            }

            drag = (hit.type == Hit::clipEdge) ? Drag::resizeClips : Drag::moveClips;
            dragStartBeat = xToBeat ((float) e.x);
            dragStartTrack = hit.trackIndex;
            dragOriginals.clear();

            for (auto* c : getSelectedClips())
                dragOriginals.add ({ c->itemID, c->getStartBeat().inBeats(), c->getEndBeat().inBeats(),
                                     tracks.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack())) });

            audio.getEdit().getUndoManager().beginNewTransaction (drag == Drag::resizeClips ? txt ("Cambiar duración")
                                                                                            : txt ("Mover clips"));
            break;
        }

        case Hit::emptyTrack:
            if (! e.mods.isShiftDown())
                selectOnly (nullptr);
            break;

        case Hit::nothing:
        default:
            break;
    }

    repaint();
}

void TrackArea::mouseDrag (const juce::MouseEvent& e)
{
    auto& edit = audio.getEdit();
    auto& tempo = edit.tempoSequence;
    bool allowSnap = ! e.mods.isCtrlDown();
    auto beat = xToBeat ((float) e.x);

    if (e.getDistanceFromDragStart() > 2)
        dragMoved = true;

    switch (drag)
    {
        case Drag::scrub:
            audio.getTransport().setPosition (tempo.toTime (te::BeatPosition::fromBeats (snapBeat (beat, ! e.mods.isAltDown()))));
            break;

        case Drag::newCycle:
        {
            if (! dragMoved)
                break;

            auto a = snapBeat (dragStartBeat, allowSnap), b = snapBeat (beat, allowSnap);

            if (std::abs (b - a) >= getSnapSize() * 0.5)
            {
                audio.setCycleRange ({ te::BeatPosition::fromBeats (juce::jmin (a, b)), te::BeatPosition::fromBeats (juce::jmax (a, b)) });
                audio.setCycleOn (true);
            }
            break;
        }

        case Drag::moveCycle:
        {
            if (! dragMoved)
                break;

            auto delta = snapBeat (beat - dragStartBeat + 10000.0, allowSnap) - 10000.0;   // ajusta también deltas negativos
            delta = juce::jmax (delta, -cycleAtDragStart.getStart().inBeats());
            audio.setCycleRange (cycleAtDragStart.withStart (cycleAtDragStart.getStart() + te::BeatDuration::fromBeats (delta))
                                                 .withLength (cycleAtDragStart.getLength()));
            break;
        }

        case Drag::moveClips:
        {
            if (! dragMoved)
                break;

            auto tracks = audio.getTracks();

            // Alt + arrastrar = copiar (como en Logic): se duplican y se mueven las copias
            if (e.mods.isAltDown() && ! dragCopied)
            {
                dragCopied = true;
                selectedClips.clear();

                for (auto& o : dragOriginals)
                {
                    if (auto* c = findClip (o.id))
                    {
                        if (auto copy = te::duplicateClip (*c))
                        {
                            o.id = copy->itemID;
                            selectedClips.add (copy->itemID);
                        }
                    }
                }
            }

            auto delta = snapBeat (beat - dragStartBeat + 10000.0, allowSnap) - 10000.0;
            int trackIndex = getTrackIndexAt (e.y);
            int trackDelta = trackIndex >= 0 ? trackIndex - dragStartTrack : 0;

            // Que ningún clip se salga por la izquierda o por arriba/abajo
            for (auto& o : dragOriginals)
            {
                delta = juce::jmax (delta, -o.startBeat);
                trackDelta = juce::jlimit (-o.trackIndex, tracks.size() - 1 - o.trackIndex, trackDelta);
            }

            for (auto& o : dragOriginals)
            {
                if (auto* c = findClip (o.id))
                {
                    c->setStart (tempo.toTime (te::BeatPosition::fromBeats (o.startBeat + delta)), false, true);

                    auto* target = tracks[o.trackIndex + trackDelta];

                    if (target != nullptr && c->getClipTrack() != target)
                        c->moveTo (*target);
                }
            }
            break;
        }

        case Drag::resizeClips:
        {
            auto delta = snapBeat (beat - dragStartBeat + 10000.0, allowSnap) - 10000.0;
            auto minLength = allowSnap ? getSnapSize() : 0.1;

            for (auto& o : dragOriginals)
                if (auto* c = findClip (o.id))
                    c->setEnd (tempo.toTime (te::BeatPosition::fromBeats (juce::jmax (o.startBeat + minLength, o.endBeat + delta))), true);
            break;
        }

        case Drag::none:
        default:
            break;
    }

    // Desplazamiento automático si se arrastra fuera del borde
    if (drag != Drag::none && drag != Drag::scrub)
    {
        auto tl = getTimelineBounds();

        if (e.x > tl.getRight() - 10)   scrollBeats += 0.5;
        if (e.x < tl.getX() + 10)       scrollBeats = juce::jmax (0.0, scrollBeats - 0.5);

        updateScrollBars();
    }

    repaint();
}

void TrackArea::mouseUp (const juce::MouseEvent&)
{
    // Clic sin arrastrar sobre el ciclo: lo activa o desactiva (como en Logic)
    if (drag == Drag::moveCycle && ! dragMoved)
        audio.setCycleOn (! audio.isCycleOn());

    // La automatización dibujada bajo un clip viaja con él (como en Ableton)
    if (drag == Drag::moveClips && dragMoved)
    {
        auto tracks = audio.getTracks();

        for (auto& o : dragOriginals)
        {
            auto* c = findClip (o.id);
            auto* sourceTrack = tracks[o.trackIndex];
            auto* destTrack = c != nullptr ? dynamic_cast<te::AudioTrack*> (c->getTrack()) : nullptr;

            if (c == nullptr || sourceTrack == nullptr || destTrack == nullptr)
                continue;

            auto delta = c->getStartBeat().inBeats() - o.startBeat;

            if (std::abs (delta) > 1.0e-6 || sourceTrack != destTrack || dragCopied)
                audio.transferAutomation (*sourceTrack,
                                          { te::BeatPosition::fromBeats (o.startBeat), te::BeatPosition::fromBeats (o.endBeat) },
                                          *destTrack, delta, dragCopied);
        }
    }

    drag = Drag::none;
    dragOriginals.clear();
    resized();
    repaint();
}

void TrackArea::mouseMove (const juce::MouseEvent& e)
{
    auto hit = hitTest (e.getPosition());

    if (hit.type == Hit::clipEdge)                                  setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (hit.type == Hit::takeBadge || hit.type == Hit::takeLane) setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else                                                            setMouseCursor (juce::MouseCursor::NormalCursor);
}

void TrackArea::mouseDoubleClick (const juce::MouseEvent& e)
{
    auto hit = hitTest (e.getPosition());

    if (hit.type == Hit::emptyTrack && hit.trackIndex >= 0)
        createClipAt (hit.trackIndex, xToBeat ((float) e.x));
    else if (hit.type == Hit::clipBody && hit.clip != nullptr
              && e.y < getClipBounds (*hit.clip, hit.trackIndex).getY() + 18)
        showRenameEditor (*hit.clip, getClipBounds (*hit.clip, hit.trackIndex).removeFromTop (18));   // doble clic en el nombre: renombrar
    else if ((hit.type == Hit::clipBody || hit.type == Hit::clipEdge) && asMidi (hit.clip) != nullptr && onClipDoubleClicked)
        onClipDoubleClicked (*asMidi (hit.clip));
    else if ((hit.type == Hit::clipBody || hit.type == Hit::clipEdge) && onAudioClipDoubleClicked)
        if (auto* wc = dynamic_cast<te::WaveAudioClip*> (hit.clip))
            onAudioClipDoubleClicked (*wc);
}

void TrackArea::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    auto tl = getTimelineBounds();

    if (e.mods.isCommandDown() || e.mods.isCtrlDown())
    {
        zoomAround ((float) juce::jlimit (tl.getX(), tl.getRight(), e.x), w.deltaY > 0 ? 1.15 : 1.0 / 1.15);
        return;
    }

    bool horizontal = e.mods.isShiftDown() || std::abs (w.deltaX) > std::abs (w.deltaY)
                       || getTotalRowsHeight() <= tl.getHeight();

    if (horizontal)
    {
        auto d = (std::abs (w.deltaX) > 0.0f ? w.deltaX : w.deltaY);
        scrollBeats = juce::jmax (0.0, scrollBeats - d * 300.0 / pixelsPerBeat);
    }
    else
    {
        auto maxY = juce::jmax (0, getTotalRowsHeight() - tl.getHeight());
        scrollY = juce::jlimit (0, maxY, scrollY - (int) (w.deltaY * 200.0f));
    }

    resized();
    repaint();
}

//==============================================================================
te::AudioTrack* TrackArea::findTrack (te::EditItemID id) const
{
    for (auto* t : audio.getTracks())
        if (t->itemID == id)
            return t;

    return nullptr;
}

void TrackArea::showRenameEditor (te::Clip& clip, juce::Rectangle<int> area)
{
    auto id = clip.itemID;
    renameEditor = std::make_unique<juce::TextEditor>();
    renameEditor->setText (clip.getName(), false);
    renameEditor->selectAll();
    renameEditor->setFont (juce::FontOptions (12.0f));
    renameEditor->setBounds (area.withWidth (juce::jmax (140, area.getWidth())).expanded (0, 2));
    addAndMakeVisible (*renameEditor);
    renameEditor->grabKeyboardFocus();

    auto commit = [this, id] (bool apply)
    {
        if (renameEditor == nullptr)
            return;

        auto text = renameEditor->getText().trim();

        if (apply && text.isNotEmpty())
        {
            if (auto* c = findClip (id))
            {
                audio.getEdit().getUndoManager().beginNewTransaction (txt ("Renombrar clip"));
                c->setName (text);
            }
        }

        // Se borra después, para no destruir el editor dentro de su propio aviso
        juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<TrackArea> (this)]
        {
            if (safe != nullptr)
            {
                safe->renameEditor.reset();
                safe->repaint();
            }
        });
    };

    renameEditor->onReturnKey = [commit] { commit (true); };
    renameEditor->onEscapeKey = [commit] { commit (false); };
    renameEditor->onFocusLost = [commit] { commit (true); };
}

te::SmartThumbnail* TrackArea::getThumbnail (te::WaveAudioClip& clip)
{
    auto& t = thumbnails[clip.itemID];

    if (t == nullptr)
        t = std::make_unique<te::SmartThumbnail> (audio.getEngine(), clip.getAudioFile(), *this, &audio.getEdit());

    return t.get();
}

void TrackArea::paintWaveform (juce::Graphics& g, te::WaveAudioClip& clip, juce::Rectangle<int> area, juce::Colour colour)
{
    auto* thumb = getThumbnail (clip);

    if (thumb == nullptr || area.getHeight() < 4)
        return;

    if (thumb->getTotalLength() <= 0.0)
    {
        g.setColour (Colours::textDim);
        g.setFont (juce::FontOptions (11.0f));
        g.drawText (txt ("Cargando…"), area, juce::Justification::centred);
        return;
    }

    auto& tempo = audio.getEdit().tempoSequence;
    auto tl = getTimelineBounds();
    auto x0 = juce::jmax (area.getX(), tl.getX());
    auto x1 = juce::jmin (area.getRight(), tl.getRight());
    auto midY = (float) area.getCentreY();
    auto halfH = area.getHeight() * 0.5f;
    auto gain = juce::Decibels::decibelsToGain (clip.getGainDB());

    g.setColour (colour.withAlpha (0.85f));

    // Una columna por píxel: se mira qué trozo del archivo suena ahí (warp, loop, reverse...)
    for (int x = x0; x < x1; ++x)
    {
        auto tA = tempo.toTime (te::BeatPosition::fromBeats (xToBeat ((float) x)));
        auto tB = tempo.toTime (te::BeatPosition::fromBeats (xToBeat ((float) x + 1.0f)));
        auto sA = ClipHelpers::editTimeToSourceTime (clip, tA);
        auto sB = ClipHelpers::editTimeToSourceTime (clip, tB);

        if (sA < 0.0 || sB < 0.0)
            continue;

        float mn = 0.0f, mx = 0.0f;
        thumb->getApproximateMinMax (juce::jmin (sA, sB), juce::jmax (sA, sB) + 1.0e-4, 0, mn, mx);
        mn = juce::jlimit (-1.0f, 1.0f, mn * gain);
        mx = juce::jlimit (-1.0f, 1.0f, mx * gain);
        g.drawVerticalLine (x, midY - mx * halfH, midY - mn * halfH + 1.0f);
    }

    // Modo de warp y tono, abajo a la izquierda
    juce::String info;

    if (clip.getAutoTempo())
        info << ClipHelpers::getWarpModeName (ClipHelpers::getWarpMode (clip));

    if (clip.getPitchChange() != 0.0f)
        info << (info.isEmpty() ? "" : "  ") << (clip.getPitchChange() > 0 ? "+" : "") << juce::String (clip.getPitchChange(), 2) << " st";

    if (clip.getIsReversed())
        info << (info.isEmpty() ? "" : "  ") << "Rev";

    if (info.isNotEmpty())
    {
        g.setColour (Colours::text.withAlpha (0.75f));
        g.setFont (juce::FontOptions (10.0f));
        g.drawText (info, area.reduced (4, 1), juce::Justification::bottomLeft);
    }
}

//==============================================================================
bool TrackArea::isInterestedInFileDrag (const juce::StringArray& files)
{
    for (auto& f : files)
        if (AudioEngine::isAudioFile (juce::File (f)))
            return true;

    return false;
}

void TrackArea::fileDragEnter (const juce::StringArray&, int x, int y)   { dropPosition = { x, y }; repaint(); }
void TrackArea::fileDragMove (const juce::StringArray&, int x, int y)    { dropPosition = { x, y }; repaint(); }
void TrackArea::fileDragExit (const juce::StringArray&)                  { dropPosition = { -1, -1 }; repaint(); }

void TrackArea::filesDropped (const juce::StringArray& files, int x, int y)
{
    dropPosition = { -1, -1 };
    juce::Array<juce::File> audioFiles;

    for (auto& f : files)
        if (AudioEngine::isAudioFile (juce::File (f)))
            audioFiles.add (juce::File (f));

    importFilesAt (audioFiles, getTrackIndexAt (y), snapBeat (xToBeat ((float) x)));
}

void TrackArea::importFiles (const juce::Array<juce::File>& files)
{
    auto tracks = audio.getTracks();
    auto beat = snapBeat (audio.getEdit().tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats());
    importFilesAt (files, tracks.indexOf (audio.getSelectedTrack()), beat);
}

void TrackArea::importFilesAt (const juce::Array<juce::File>& files, int trackIndex, double beat)
{
    if (files.isEmpty())
        return;

    auto& edit = audio.getEdit();
    edit.getUndoManager().beginNewTransaction (txt ("Importar audio"));

    // El audio va a una pista de audio: la de debajo del ratón si lo es; si no, una nueva
    auto tracks = audio.getTracks();
    te::AudioTrack* target = juce::isPositiveAndBelow (trackIndex, tracks.size()) ? tracks[trackIndex] : nullptr;

    if (target == nullptr || ! AudioEngine::isAudioTrack (*target))
        target = audio.addAudioTrack();

    if (target == nullptr)
        return;

    selectedClips.clear();
    auto position = te::BeatPosition::fromBeats (beat);

    // Varios archivos: uno detrás de otro en la misma pista
    for (auto& f : files)
    {
        if (auto* clip = audio.importAudio (f, *target, position))
        {
            selectedClips.add (clip->itemID);
            position = clip->getEndBeat();
        }
    }

    rebuild();
    updateScrollBars();
    repaint();
}

void TrackArea::toggleExpanded (te::Clip& c)
{
    if (expandedClips.contains (c.itemID))
        expandedClips.removeFirstMatchingValue (c.itemID);
    else
        expandedClips.add (c.itemID);

    resized();
    repaint();
}

void TrackArea::createClipAt (int trackIndex, double beat)
{
    auto tracks = audio.getTracks();

    if (! juce::isPositiveAndBelow (trackIndex, tracks.size()))
        return;

    auto& edit = audio.getEdit();
    auto bpb = (double) getBeatsPerBar();
    auto start = std::floor (beat / bpb) * bpb;   // empieza en el compás
    auto range = edit.tempoSequence.toTime (te::BeatRange (te::BeatPosition::fromBeats (start), te::BeatDuration::fromBeats (bpb)));

    edit.getUndoManager().beginNewTransaction (txt ("Crear clip"));

    if (auto clip = tracks[trackIndex]->insertMIDIClip (txt ("Clip MIDI"), range, nullptr))
        selectOnly (clip.get());

    updateScrollBars();
    repaint();
}

void TrackArea::deleteSelected()
{
    auto clips = getSelectedClips();

    if (clips.isEmpty())
        return;

    audio.getEdit().getUndoManager().beginNewTransaction (txt ("Borrar clips"));

    for (auto* c : clips)
    {
        // Con el clip se va su automatización
        if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
            audio.removeAutomation (*t, c->getEditBeatRange());

        c->removeFromParent();
    }

    selectedClips.clear();
    resized();
    repaint();
}

void TrackArea::copySelected()
{
    auto clips = getSelectedClips();

    if (clips.isEmpty())
        return;

    auto tracks = audio.getTracks();
    double firstBeat = 1.0e9;
    int firstTrack = 1000;

    for (auto* c : clips)
    {
        firstBeat = juce::jmin (firstBeat, c->getStartBeat().inBeats());
        firstTrack = juce::jmin (firstTrack, tracks.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack())));
    }

    clipboard.clear();

    for (auto* c : clips)
        clipboard.push_back ({ te::ClipCopy::fromClip (*c),
                               c->getStartBeat().inBeats() - firstBeat,
                               tracks.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack())) - firstTrack,
                               c->getTrack()->itemID, c->getEditBeatRange() });
}

void TrackArea::paste()
{
    if (clipboard.empty())
        return;

    auto& edit = audio.getEdit();
    auto tracks = audio.getTracks();
    int baseTrack = juce::jmax (0, tracks.indexOf (audio.getSelectedTrack()));
    auto baseBeat = snapBeat (edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats());

    edit.getUndoManager().beginNewTransaction (txt ("Pegar"));
    selectedClips.clear();

    for (auto& item : clipboard)
    {
        auto* track = tracks[juce::jlimit (0, tracks.size() - 1, baseTrack + item.trackOffset)];

        if (auto* c = te::insertClipCopy (*track, item.copy.withNewItemID (edit)))
        {
            auto newStart = baseBeat + item.beatOffset;
            c->setStart (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (newStart)), false, true);
            selectedClips.add (c->itemID);

            if (auto* source = findTrack (item.sourceTrack))
                audio.transferAutomation (*source, item.sourceRange, *track,
                                          newStart - item.sourceRange.getStart().inBeats(), true);
        }
    }

    updateScrollBars();
    repaint();
}

void TrackArea::duplicateSelected()
{
    auto clips = getSelectedClips();

    if (clips.isEmpty())
        return;

    auto& edit = audio.getEdit();
    double first = 1.0e9, last = 0.0;

    for (auto* c : clips)
    {
        first = juce::jmin (first, c->getStartBeat().inBeats());
        last = juce::jmax (last, c->getEndBeat().inBeats());
    }

    // La copia va justo detrás, ajustada a la rejilla
    auto offset = std::ceil ((last - first) / getSnapSize() - 1.0e-6) * getSnapSize();

    edit.getUndoManager().beginNewTransaction (txt ("Duplicar"));
    selectedClips.clear();

    for (auto* c : clips)
    {
        if (auto copy = te::duplicateClip (*c))
        {
            copy->setStart (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (c->getStartBeat().inBeats() + offset)), false, true);
            selectedClips.add (copy->itemID);

            if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                audio.transferAutomation (*t, c->getEditBeatRange(), *t, offset, true);
        }
    }

    updateScrollBars();
    repaint();
}

void TrackArea::showClipMenu (te::Clip& clip)
{
    auto* mc = asMidi (&clip);
    bool hasTakes = mc != nullptr && mc->hasAnyTakes();
    auto id = clip.itemID;

    juce::PopupMenu m;
    m.addItem (1, txt ("Copiar\tCtrl+C"));
    m.addItem (2, txt ("Duplicar\tCtrl+D"));
    m.addItem (3, txt ("Borrar\tSupr"));

    if (hasTakes)
    {
        m.addSeparator();
        m.addItem (4, expandedClips.contains (id) ? txt ("Plegar tomas") : txt ("Desplegar tomas"));
        m.addItem (5, txt ("Quedarse solo con la toma actual"));
    }

    m.showMenuAsync (juce::PopupMenu::Options(), [this, id] (int r)
    {
        auto* c = findClip (id);

        if (c == nullptr)
            return;

        switch (r)
        {
            case 1: copySelected(); break;
            case 2: duplicateSelected(); break;
            case 3: deleteSelected(); break;
            case 4: toggleExpanded (*c); break;
            case 5:
                if (auto* midi = asMidi (c))
                {
                    audio.getEdit().getUndoManager().beginNewTransaction (txt ("Aplanar tomas"));
                    midi->clearTakes();
                    expandedClips.removeFirstMatchingValue (id);
                    resized();
                    repaint();
                }
                break;
            default: break;
        }
    });
}

bool TrackArea::handleKey (const juce::KeyPress& key)
{
    auto cmd = key.getModifiers().isCommandDown();
    auto code = (int) juce::CharacterFunctions::toUpperCase ((juce::juce_wchar) key.getKeyCode());

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)   { deleteSelected(); return true; }
    if (key == juce::KeyPress::escapeKey)                                          { selectOnly (nullptr); return true; }
    if (cmd && code == 'C')   { copySelected(); return true; }
    if (cmd && code == 'V')   { paste(); return true; }
    if (cmd && code == 'D')   { duplicateSelected(); return true; }

    if (cmd && code == 'A')
    {
        selectedClips.clear();

        for (auto* t : audio.getTracks())
            for (auto* c : t->getClips())
                selectedClips.add (c->itemID);

        repaint();
        return true;
    }

    return false;
}

//==============================================================================
void TrackArea::timerCallback()
{
    // Reconstruye las cabeceras si cambia el número de pistas (añadir, borrar, deshacer...)
    if (audio.getTracks().size() != lastTrackCount)
        rebuild();

    auto& edit = audio.getEdit();
    auto beat = edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();

    // Al reproducir, la vista sigue al cursor (pasa de página como en Logic)
    if (audio.getTransport().isPlaying() && drag == Drag::none)
    {
        auto tl = getTimelineBounds();
        auto visible = tl.getWidth() / pixelsPerBeat;

        if (beat > scrollBeats + visible * 0.95 || beat < scrollBeats)
        {
            scrollBeats = juce::jmax (0.0, beat - visible * 0.05);
            updateScrollBars();
            repaint();
            return;
        }
    }

    auto x = beatToX (beat);

    // Durante la grabación los clips crecen: repintamos siempre
    if (audio.isRecording())
    {
        if (recordStartBeat < 0.0)
            recordStartBeat = beat;   // primer instante grabando (tras la cuenta atrás)
    }
    else
    {
        recordStartBeat = -1.0;
    }

    if (std::abs (x - lastPlayheadX) > 0.5f || audio.isRecording())
        repaint();
}

}
