// Pista Máster en el arreglo (como en Ableton): tempo de la canción, volumen, panorama, crossfader
// y parámetros de sus efectos, cada uno en su carril. Y el menú para añadir pistas (botón «+ Pista»,
// clic derecho en el hueco de debajo de las pistas).
#include "TrackArea.h"
#include "Icons.h"
#include "Widgets.h"

namespace valley
{
//==============================================================================
/** Cabecera de la pista Máster: nombre, volumen y el selector de cada carril. */
struct TrackArea::MasterHeader  : public juce::Component,
                                  public juce::SettableTooltipClient
{
    MasterHeader (TrackArea& o, AudioEngine& a)  : owner (o), audio (a)
    {
        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volume.setRange (-60.0, 6.0, 0.1);
        volume.setSkewFactorFromMidPoint (-12.0);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip (txt ("Volumen del máster (doble clic: 0 dB)"));
        volume.setWantsKeyboardFocus (false);
        volume.onDragStart = [this] { audio.getEdit().getUndoManager().beginNewTransaction (txt ("Volumen del máster")); };
        volume.onValueChange = [this]
        {
            if (auto* v = audio.getMasterVolume())
                v->setVolumeDb ((float) volume.getValue());

            repaint();
        };
        addAndMakeVisible (volume);
        sync();
    }

    void sync()
    {
        if (auto* v = audio.getMasterVolume())
            if (! volume.isMouseButtonDown() && std::abs (volume.getValue() - v->getVolumeDb()) > 0.05)
                volume.setValue (v->getVolumeDb(), juce::dontSendNotification);
    }

    juce::Rectangle<int> chooserBounds (int lane) const
    {
        auto lanes = owner.getMasterLanes();

        if (! juce::isPositiveAndBelow (lane, lanes.size()))
            return {};

        const int top = lanes[lane].area.getY() - getY() - 4 + (lane == 0 ? 46 : 6);
        return { 25, top, getWidth() - 25 - (lane == 0 ? 36 : 34), 18 };
    }

    juce::Rectangle<int> sideButtonBounds (int lane) const
    {
        auto c = chooserBounds (lane);
        return { c.getRight() + 6, c.getY(), 20, 18 };
    }

    void paint (juce::Graphics& g) override
    {
        const bool selected = audio.isMasterSelected();
        g.fillAll (selected ? Colours::panelHi : Colours::panel);
        g.setColour (Colours::accent);
        g.fillRect (0, 0, 3, getHeight());

        // Nombre y volumen
        g.setColour (Colours::textFaint);
        g.setFont (juce::Font (Fonts::mono (10.0f)));
        g.drawText ("M", 3, 9, 22, 14, juce::Justification::centred);
        g.setColour (selected ? Colours::accent : Colours::text);
        g.setFont (juce::Font (Fonts::ui (12.5f, true)));
        g.drawText (txt ("Máster"), 25, 6, 120, 20, juce::Justification::centredLeft);

        if (auto* v = audio.getMasterVolume())
        {
            const float db = v->getVolumeDb();
            g.setColour (Colours::textDim);
            g.setFont (juce::Font (Fonts::mono (10.0f)));
            g.drawText (db <= -59.9f ? juce::String ("-inf") : juce::String (db, 1).replaceCharacter ('.', ','),
                        dbBounds, juce::Justification::centredRight);
        }

        // Selectores de carril
        auto lanes = owner.getMasterLanes();

        for (int i = 0; i < lanes.size(); ++i)
        {
            auto c = chooserBounds (i).toFloat();
            g.setColour (Colours::background);
            g.fillRoundedRectangle (c, 3.0f);
            g.setColour (Colours::outline);
            g.drawRoundedRectangle (c.reduced (0.5f), 3.0f, 1.0f);
            g.setColour (Colours::text);
            g.setFont (juce::Font (Fonts::ui (10.5f)));
            g.drawText (audio.getMasterParamName (lanes[i].id), c.reduced (7.0f, 0.0f).withTrimmedRight (12.0f),
                        juce::Justification::centredLeft, true);
            Icons::draw (g, "chev", c.removeFromRight (16.0f).withSizeKeepingCentre (10.0f, 10.0f), Colours::textDim);

            auto b = sideButtonBounds (i).toFloat();
            g.setColour (Colours::outline);
            g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f);
            Icons::draw (g, i == 0 ? "plus" : "close", b.withSizeKeepingCentre (10.0f, 10.0f), Colours::textDim);

            // Separación entre carriles
            if (i > 0)
            {
                g.setColour (Colours::line);
                g.fillRect (12, lanes[i].area.getY() - getY() - 3, getWidth() - 12, 1);
            }
        }

        g.setColour (Colours::line);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
    }

    void resized() override
    {
        auto row = juce::Rectangle<int> (25, 31, getWidth() - 25 - 8, 14);
        row.removeFromRight (78);   // como en las pistas, sitio para el tipo
        row.removeFromRight (6);
        dbBounds = row.removeFromRight (34);
        row.removeFromRight (4);
        volume.setBounds (row.expanded (0, 2));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto lanes = owner.getMasterLanes();

        for (int i = 0; i < lanes.size(); ++i)
        {
            if (chooserBounds (i).contains (e.getPosition()))
                return owner.showMasterLaneMenu (i, chooserBounds (i) + getPosition());

            if (sideButtonBounds (i).contains (e.getPosition()))
            {
                auto ids = audio.getMasterLanes();

                if (i == 0)
                {
                    // Carril nuevo: el primer parámetro que aún no se ve
                    for (auto& c : audio.getMasterParamChoices())
                        if (! ids.contains (c.id))
                        {
                            ids.add (c.id);
                            break;
                        }
                }
                else
                {
                    ids.remove (i);
                }

                audio.setMasterLanes (ids);
                owner.resized();
                owner.repaint();
                return;
            }
        }

        if (e.mods.isPopupMenu())
        {
            juce::PopupMenu m;
            m.addItem (1, txt ("Ocultar la pista Máster"));
            m.showMenuAsync (juce::PopupMenu::Options(), [safe = juce::Component::SafePointer<TrackArea> (&owner)] (int r)
            {
                if (r == 1 && safe != nullptr)
                    safe->audio.setMasterTrackShown (false);
            });
        }

        audio.selectMaster();   // lo último: rehace las cabeceras, y esta desaparece
    }

    TrackArea& owner;
    AudioEngine& audio;
    ValleySlider volume;
    juce::Rectangle<int> dbBounds;
};

//==============================================================================
int TrackArea::getMasterHeight() const
{
    if (! audio.isMasterTrackShown())
        return 0;

    // Sin el modo automatización, solo su fila (los carriles salen al activarlo, como en las pistas)
    if (! audio.isAutomationMode())
        return trackHeight;

    return masterMainHeight + (audio.getMasterLanes().size() - 1) * autoLaneHeight;
}

int TrackArea::getMasterTop() const
{
    return getRowTop (audio.getTracks().size());
}

juce::Array<TrackArea::MasterLane> TrackArea::getMasterLanes() const
{
    juce::Array<MasterLane> lanes;

    if (! audio.isMasterTrackShown() || ! audio.isAutomationMode())
        return lanes;

    auto tl = getTimelineBounds();
    int y = getMasterTop();
    auto ids = audio.getMasterLanes();

    for (int i = 0; i < ids.size(); ++i)
    {
        const int h = i == 0 ? masterMainHeight : autoLaneHeight;
        lanes.add ({ ids[i], juce::Rectangle<int> (tl.getX(), y + 4, tl.getWidth(), h - 8), i == 0 });
        y += h;
    }

    return lanes;
}

bool TrackArea::isInMasterArea (juce::Point<int> p) const
{
    if (! audio.isMasterTrackShown() || p.y < rulerHeight)
        return false;

    const int top = getMasterTop();
    return p.y >= top && p.y < top + getMasterHeight();
}

void TrackArea::layoutMasterHeader()
{
    if (! audio.isMasterTrackShown())
    {
        masterHeader.reset();
        return;
    }

    if (masterHeader == nullptr)
    {
        masterHeader = std::make_unique<MasterHeader> (*this, audio);
        addAndMakeVisible (*masterHeader);
        masterHeader->toBehind (&addTrackButton);
    }

    const int top = getMasterTop();
    masterHeader->setBounds (0, top, headerWidth, getMasterHeight());
    masterHeader->setVisible (top + getMasterHeight() > rulerHeight && top < getTimelineBounds().getBottom());
}

void TrackArea::syncMasterHeader()
{
    if (auto* h = dynamic_cast<MasterHeader*> (masterHeader.get()))
    {
        h->sync();
        h->repaint();
    }
}

void TrackArea::showMasterLaneMenu (int lane, juce::Rectangle<int> target)
{
    auto ids = audio.getMasterLanes();
    auto choices = audio.getMasterParamChoices();

    juce::PopupMenu m;
    std::map<juce::String, juce::PopupMenu> groups;
    juce::StringArray order;

    for (int i = 0; i < choices.size(); ++i)
    {
        auto& c = choices.getReference (i);
        const bool shown = ids.contains (c.id);

        if (c.group == txt ("Mezcla"))
        {
            m.addItem (i + 1, c.name, true, shown);
        }
        else
        {
            if (! order.contains (c.group))
                order.add (c.group);

            groups[c.group].addItem (i + 1, c.name, true, shown);
        }
    }

    if (! order.isEmpty())
    {
        m.addSeparator();

        for (auto& gname : order)
            m.addSubMenu (gname, groups[gname]);
    }

    m.showMenuAsync (juce::PopupMenu::Options().withTargetScreenArea (localAreaToGlobal (target)),
                     [this, lane, choices] (int r)
    {
        if (r <= 0 || r > choices.size())
            return;

        auto list = audio.getMasterLanes();
        const auto id = choices[r - 1].id;

        if (! juce::isPositiveAndBelow (lane, list.size()))
            return;

        // Si ya estaba en otro carril, se intercambian
        const int already = list.indexOf (id);

        if (already >= 0)
            list.set (already, list[lane]);

        list.set (lane, id);

        if (id == "xfade")
            audio.getCrossfaderParam (true);

        audio.setMasterLanes (list);
        resized();
        repaint();
    });
}

//==============================================================================
// Carril de tempo
juce::Range<double> TrackArea::getTempoDisplayRange() const
{
    if (tempoDragIndex >= 0)
        return tempoDragRange;   // quieto mientras se arrastra

    double lo = 1.0e9, hi = 0.0;

    for (auto& p : audio.getTempoPoints())
    {
        lo = juce::jmin (lo, p.bpm);
        hi = juce::jmax (hi, p.bpm);
    }

    lo = juce::jmax (20.0, std::floor (lo / 10.0) * 10.0 - 20.0);
    hi = juce::jmin (300.0, std::ceil (hi / 10.0) * 10.0 + 20.0);
    return { lo, juce::jmax (lo + 10.0, hi) };
}

float TrackArea::bpmToY (double bpm, juce::Rectangle<int> area) const
{
    auto r = getTempoDisplayRange();
    return (float) area.getBottom() - (float) juce::jlimit (0.0, 1.0, (bpm - r.getStart()) / r.getLength()) * (float) area.getHeight();
}

double TrackArea::yToBpm (float y, juce::Rectangle<int> area) const
{
    auto r = getTempoDisplayRange();
    return r.getStart() + juce::jlimit (0.0, 1.0, (double) ((float) area.getBottom() - y) / juce::jmax (1, area.getHeight())) * r.getLength();
}

int TrackArea::tempoPointAt (juce::Rectangle<int> area, juce::Point<int> pos) const
{
    auto pts = audio.getTempoPoints();

    for (int i = pts.size(); --i >= 0;)
        if (juce::Point<float> (beatToX (pts[i].beat), bpmToY (pts[i].bpm, area)).getDistanceFrom (pos.toFloat()) < 7.0f)
            return i;

    return -1;
}

void TrackArea::paintTempoLane (juce::Graphics& g, juce::Rectangle<int> area)
{
    auto pts = audio.getTempoPoints();
    auto range = getTempoDisplayRange();

    // Escala a la derecha
    g.setColour (Colours::textFaint);
    g.setFont (juce::Font (Fonts::mono (9.0f)));
    g.drawText (juce::String ((int) range.getEnd()), juce::Rectangle<int> (area.getRight() - 40, area.getY(), 36, 12),
                juce::Justification::topRight);
    g.drawText (juce::String ((int) range.getStart()), juce::Rectangle<int> (area.getRight() - 40, area.getBottom() - 12, 36, 12),
                juce::Justification::bottomRight);

    // La curva del tempo
    juce::Path path;
    bool started = false;

    for (int x = area.getX(); x <= area.getRight(); x += 2)
    {
        const float y = bpmToY (audio.getBpmAtBeat (xToBeat ((float) x)), area);

        if (! started)  { path.startNewSubPath ((float) x, y); started = true; }
        else            path.lineTo ((float) x, y);
    }

    g.setColour (Colours::accent);
    g.strokePath (path, juce::PathStrokeType (1.8f));

    for (int i = 0; i < pts.size(); ++i)
    {
        const float x = beatToX (pts[i].beat);

        if (x < area.getX() - 6 || x > area.getRight() + 6)
            continue;

        const float y = bpmToY (pts[i].bpm, area);
        const bool sel = (i == selectedTempoPoint);
        g.setColour (sel ? Colours::text : Colours::accent);
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);

        if (sel || i == tempoDragIndex)
        {
            g.setColour (Colours::accent);
            g.drawEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f, 1.0f);
            g.setColour (Colours::text);
            g.setFont (juce::Font (Fonts::mono (10.0f)));
            g.drawText (juce::String (pts[i].bpm, 2).replaceCharacter ('.', ',') + " BPM",
                        juce::Rectangle<float> (x + 8.0f, y - 16.0f, 90.0f, 14.0f), juce::Justification::centredLeft);
        }
    }

    if (pts.size() <= 1)
    {
        g.setColour (Colours::textDim);
        g.setFont (juce::Font (Fonts::ui (10.5f)));
        g.drawText (txt ("Tempo  ") + juce::String (audio.getBpm(), 2).replaceCharacter ('.', ',')
                      + txt (" BPM  ·  clic para añadir un cambio de tempo"), area.reduced (6, 2), juce::Justification::bottomLeft);
    }
}

void TrackArea::paintMasterRow (juce::Graphics& g)
{
    if (! audio.isMasterTrackShown())
        return;

    auto tl = getTimelineBounds();
    const int top = getMasterTop(), h = getMasterHeight();

    g.setColour (audio.isMasterSelected() ? Colours::panelHi.withAlpha (0.55f) : Colours::panel.withAlpha (0.55f));
    g.fillRect (tl.getX(), top, tl.getWidth(), h);
    g.setColour (Colours::accent.withAlpha (0.35f));
    g.fillRect (tl.getX(), top, tl.getWidth(), 1);
    g.setColour (Colours::line);
    g.drawHorizontalLine (top + h - 1, (float) tl.getX(), (float) tl.getRight());

    if (! audio.isAutomationMode())
    {
        g.setColour (Colours::textFaint);
        g.setFont (juce::Font (Fonts::ui (10.5f)));
        g.drawText (txt ("Tempo ") + juce::String (audio.getCurrentBpm(), 2).replaceCharacter ('.', ',')
                      + (audio.getTempoPoints().size() > 1 ? txt (" BPM (con cambios de tempo)") : txt (" BPM"))
                      + txt ("  ·  activa la automatización para ver y editar sus carriles"),
                    tl.getX() + 8, top, tl.getWidth() - 16, h, juce::Justification::centredLeft);
    }

    for (auto& lane : getMasterLanes())
    {
        if (! lane.isMain)
        {
            g.setColour (Colours::line);
            g.drawHorizontalLine (lane.area.getY() - 4, (float) tl.getX(), (float) tl.getRight());
        }

        if (lane.id == "tempo")
            paintTempoLane (g, lane.area);
    }
}

bool TrackArea::handleTempoMouseDown (const juce::MouseEvent& e)
{
    for (auto& lane : getMasterLanes())
    {
        if (lane.id != "tempo" || ! lane.area.expanded (0, 4).contains (e.getPosition()))
            continue;

        auto& um = audio.getEdit().getUndoManager();
        int i = tempoPointAt (lane.area, e.getPosition());

        if (e.mods.isPopupMenu())
        {
            if (i < 0)
                return true;

            selectedTempoPoint = i;
            repaint();
            auto pts = audio.getTempoPoints();
            juce::PopupMenu m;
            m.addItem (1, txt ("Escribir el BPM…"));
            m.addSeparator();
            m.addItem (2, txt ("Rampa hasta el siguiente punto"), i < pts.size() - 1, pts[i].ramp);
            m.addItem (3, txt ("Salto (sin rampa)"), i < pts.size() - 1, ! pts[i].ramp);
            m.addSeparator();
            m.addItem (4, txt ("Borrar el punto"), i > 0);

            m.showMenuAsync (juce::PopupMenu::Options(), [this, i, area = lane.area] (int r)
            {
                auto& u = audio.getEdit().getUndoManager();

                if (r == 1)  editTempoPointValue (i);
                if (r == 2)  { u.beginNewTransaction (txt ("Rampa de tempo")); audio.setTempoRamp (i, true); }
                if (r == 3)  { u.beginNewTransaction (txt ("Salto de tempo")); audio.setTempoRamp (i, false); }
                if (r == 4)  { u.beginNewTransaction (txt ("Borrar cambio de tempo")); audio.removeTempoPoint (i); selectedTempoPoint = -1; }

                repaint();
            });
            return true;
        }

        if (i < 0)
        {
            // Punto nuevo donde se pulsa (con el ajuste a la rejilla, salvo con Ctrl)
            const double beat = snapBeat (xToBeat ((float) e.x), ! e.mods.isCtrlDown());

            if (beat <= 0.0)
                return true;

            um.beginNewTransaction (txt ("Cambio de tempo"));
            const double bpm = std::round (yToBpm ((float) e.y, lane.area) * 2.0) / 2.0;
            i = audio.addTempoPoint (beat, bpm);
        }
        else
        {
            um.beginNewTransaction (txt ("Mover cambio de tempo"));
        }

        if (i < 0)
            return true;

        auto pts = audio.getTempoPoints();
        tempoDragRange = getTempoDisplayRange();
        tempoDragIndex = i;
        selectedTempoPoint = i;
        tempoDragStartBeat = pts[i].beat;
        tempoDragStartBpm = pts[i].bpm;
        tempoDragArea = lane.area;
        drag = Drag::tempoPoint;
        repaint();
        return true;
    }

    return false;
}

void TrackArea::handleTempoDrag (const juce::MouseEvent& e)
{
    if (tempoDragIndex < 0)
        return;

    // Arriba/abajo: BPM (Mayús: fino). A los lados: posición (con la rejilla, salvo Ctrl)
    const double perPixel = tempoDragRange.getLength() / juce::jmax (1, tempoDragArea.getHeight()) * (e.mods.isShiftDown() ? 0.1 : 1.0);
    double bpm = tempoDragStartBpm - e.getDistanceFromDragStartY() * perPixel;
    bpm = e.mods.isShiftDown() ? std::round (bpm * 100.0) / 100.0 : std::round (bpm * 2.0) / 2.0;

    double beat = tempoDragStartBeat;

    if (tempoDragIndex > 0)
        beat = snapBeat (tempoDragStartBeat + e.getDistanceFromDragStartX() / pixelsPerBeat, ! e.mods.isCtrlDown());

    audio.setTempoPoint (tempoDragIndex, beat, bpm);
    repaint();
}

void TrackArea::editTempoPointValue (int index)
{
    auto pts = audio.getTempoPoints();

    if (! juce::isPositiveAndBelow (index, pts.size()))
        return;

    auto* w = new juce::AlertWindow (txt ("Tempo"), txt ("BPM exacto de este punto (20 a 300):"), juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("bpm", juce::String (pts[index].bpm, 2));
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (txt ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TrackArea> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, index] (int r)
    {
        if (r == 1 && safe != nullptr)
        {
            const double bpm = w->getTextEditorContents ("bpm").replaceCharacter (',', '.').getDoubleValue();

            if (bpm >= 20.0 && bpm <= 300.0)
            {
                auto p = safe->audio.getTempoPoints();

                if (juce::isPositiveAndBelow (index, p.size()))
                {
                    safe->audio.getEdit().getUndoManager().beginNewTransaction (txt ("Tempo"));
                    safe->audio.setTempoPoint (index, p[index].beat, bpm);
                    safe->repaint();
                }
            }
        }
    }), true);
}

//==============================================================================
// Añadir pistas
void TrackArea::addNewTrack (int kind, te::EditItemID afterID)
{
    te::AudioTrack* t = nullptr;

    if (kind == 1)  t = audio.addInstrumentTrack();
    if (kind == 2)  t = audio.addAudioTrack();

    if (kind == 3)
    {
        audio.getEdit().getUndoManager().beginNewTransaction (txt ("Añadir Aux"));
        t = audio.getOrCreateAuxTrack (audio.getFreeBus());

        if (t != nullptr)
            audio.setTrackHidden (*t, false);   // pedida a mano: sí se ve en el arreglo
    }

    if (kind == 4)
    {
        audio.setMasterTrackShown (! audio.isMasterTrackShown());
        return;
    }

    if (t == nullptr)
        return;

    if (afterID.isValid())
        if (auto* after = findTrack (afterID))
            audio.moveTrackAfter (*t, after);

    audio.selectTrack (t);
}

void TrackArea::addNewTrackItems (juce::PopupMenu& m, int base)
{
    m.addItem (base + 1, txt ("Pista de instrumento"));
    m.addItem (base + 2, txt ("Pista de audio"));
    m.addItem (base + 3, txt ("Pista Aux (bus nuevo)"));
}

void TrackArea::showNewTrackMenu (juce::Component* target, te::EditItemID afterID)
{
    juce::PopupMenu m;
    m.addSectionHeader (txt ("Nueva pista"));
    addNewTrackItems (m, 0);
    m.addSeparator();
    m.addItem (4, txt ("Pista Máster (tempo, volumen, crossfader…)"), true, audio.isMasterTrackShown());

    auto hidden = audio.getHiddenTracks();

    if (! hidden.isEmpty())
    {
        m.addSeparator();
        juce::PopupMenu show;

        for (int i = 0; i < hidden.size(); ++i)
            show.addItem (100 + i, hidden[i]->getName());

        show.addSeparator();
        show.addItem (99, txt ("Mostrar todas"));
        m.addSubMenu (txt ("Mostrar pistas ocultas"), show);
    }

    auto opts = juce::PopupMenu::Options();

    if (target != nullptr)
        opts = opts.withTargetComponent (target);

    juce::Array<te::EditItemID> hiddenIDs;

    for (auto* h : hidden)
        hiddenIDs.add (h->itemID);

    m.showMenuAsync (opts, [this, afterID, hiddenIDs] (int r)
    {
        if (r >= 1 && r <= 4)
            return addNewTrack (r, afterID);

        if (r == 99 || r >= 100)
        {
            audio.getEdit().getUndoManager().beginNewTransaction (txt ("Mostrar pistas"));

            for (int i = 0; i < hiddenIDs.size(); ++i)
                if (r == 99 || r == 100 + i)
                    if (auto* t = findTrack (hiddenIDs[i]))
                        audio.setTrackHidden (*t, false);
        }
    });
}
}
