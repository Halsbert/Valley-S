#include "TrackArea.h"
#include "Widgets.h"
#include "AutomationCurves.h"
#include "Icons.h"

namespace valley
{

namespace
{
    juce::Colour colourForTrack (int index)    { return Colours::forTrack (index); }

    /** Cursor de bucle (arriba a la derecha de un clip, como en Logic). */
    juce::MouseCursor getLoopCursor()
    {
        static juce::MouseCursor cursor = []
        {
            juce::Image img (juce::Image::ARGB, 22, 22, true);
            juce::Graphics g (img);
            juce::Path p;
            p.addCentredArc (11.0f, 11.0f, 6.5f, 6.5f, 0.0f, 0.6f, 5.6f, true);
            g.setColour (juce::Colours::black);
            g.strokePath (p, juce::PathStrokeType (3.6f));
            g.setColour (juce::Colours::white);
            g.strokePath (p, juce::PathStrokeType (1.6f));
            juce::Path head;
            head.addTriangle (14.5f, 2.0f, 20.0f, 6.0f, 14.0f, 9.0f);
            g.setColour (juce::Colours::black);
            g.strokePath (head, juce::PathStrokeType (2.0f));
            g.setColour (juce::Colours::white);
            g.fillPath (head);
            return juce::MouseCursor (img, 11, 11);
        }();

        return cursor;
    }

    te::MidiClip* asMidi (te::Clip* c)          { return dynamic_cast<te::MidiClip*> (c); }
}

//==============================================================================
struct TrackArea::TrackHeader  : public juce::Component
{
    TrackHeader (TrackArea& o, AudioEngine& a, te::AudioTrack& t, int idx)  : owner (o), audio (a), track (t), keepTrack (&t), index (idx)
    {
        // Selector del parámetro de automatización (visible en modo automatización)
        paramBox.setTooltip (txt ("Parámetro que se ve y se dibuja en la pista (el último mando que toques también lo elige)"));
        paramBox.setWantsKeyboardFocus (false);
        paramBox.setMouseClickGrabsKeyboardFocus (false);
        paramBox.onChange = [this]
        {
            auto params = AudioEngine::getTrackParameters (track);
            auto i = paramBox.getSelectedId() - 1;

            if (juce::isPositiveAndBelow (i, params.size()))
                owner.setShownParam (track, params[i]);
        };
        addChildComponent (paramBox);
        refreshParams();

        name.setText (track.getName(), juce::dontSendNotification);
        name.setFont (juce::Font (Fonts::ui (12.5f, true)));
        name.setBorderSize ({ 0, 0, 0, 0 });
        name.setEditable (false, true);   // doble clic para renombrar
        name.onTextChange = [this] { track.setName (name.getText()); };
        name.addMouseListener (this, false);
        addAndMakeVisible (name);

        volume.setSliderStyle (juce::Slider::LinearHorizontal);
        volume.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        volume.setRange (-60.0, 6.0, 0.1);
        volume.setSkewFactorFromMidPoint (-12.0);
        volume.setDoubleClickReturnValue (true, 0.0);
        volume.setTooltip (txt ("Volumen de la pista (doble clic: 0 dB)"));

        if (auto* vp = track.getVolumePlugin())
            volume.setValue (vp->getVolumeDb(), juce::dontSendNotification);

        volume.onDragStart = [this]
        {
            track.edit.getUndoManager().beginNewTransaction (txt ("Volumen de pista"));

            if (auto* vp = track.getVolumePlugin())
                audio.beginParameterGesture (*vp->volParam);
        };
        volume.onDragEnd = [this]
        {
            if (auto* vp = track.getVolumePlugin())
                audio.endParameterGesture (*vp->volParam);
        };
        volume.onValueChange = [this]
        {
            // Por el parámetro, para que se pueda grabar su automatización
            audio.setTrackVolumeDb (track, (float) volume.getValue());   // y las de su grupo de mezcla
            repaint();
        };
        volume.onRightClick = [this] (const juce::MouseEvent&)
        {
            juce::PopupMenu m;
            m.addItem (1, txt ("Volver a 0 dB"));
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (volume), [this] (int r)
            {
                if (r == 1)
                {
                    track.edit.getUndoManager().beginNewTransaction (txt ("Volumen de pista"));
                    volume.setValue (0.0, juce::sendNotificationSync);
                }
            });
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
        muteButton.setColour (juce::TextButton::buttonOnColourId, Colours::textDim);
        soloButton.setColour (juce::TextButton::buttonOnColourId, Colours::solo);

        // Grabar (R) y escuchar la entrada (I): la pista seleccionada es la que graba
        const auto kind = AudioEngine::getTrackKind (track);

        if (kind == AudioEngine::TrackKind::audio || kind == AudioEngine::TrackKind::instrument)
        {
            recButton.setTooltip (txt ("Armar para grabar (puedes armar varias). Sin ninguna armada, graba la pista seleccionada"));
            recButton.setColour (juce::TextButton::buttonOnColourId, Colours::record);
            recButton.setColour (juce::TextButton::textColourOnId, Colours::text);
            recButton.onClick = [this]
            {
                audio.setTrackArmed (track, ! AudioEngine::isTrackArmed (track));
                owner.repaintHeaders();
            };
            recButton.setWantsKeyboardFocus (false);
            addAndMakeVisible (recButton);
        }

        if (kind == AudioEngine::TrackKind::instrument)
        {
            monitorButton.setTooltip (txt ("Tocar este instrumento con el teclado aunque no esté seleccionado "
                                           "(p. ej. para grabar su sonido en una pista de audio)"));
            monitorButton.setColour (juce::TextButton::buttonOnColourId, Colours::monitor);
            monitorButton.onClick = [this]
            {
                audio.setTrackMonitoring (track, ! AudioEngine::isTrackMonitoring (track));
                owner.repaintHeaders();
            };
            monitorButton.setWantsKeyboardFocus (false);
            addAndMakeVisible (monitorButton);
        }

        if (kind == AudioEngine::TrackKind::audio)
        {
            monitorButton.setTooltip (txt ("Escuchar la entrada mientras se graba"));
            monitorButton.setColour (juce::TextButton::buttonOnColourId, Colours::monitor);
            monitorButton.onClick = [this]
            {
                auto s = audio.getRecordSettings();
                s.monitorInput = ! s.monitorInput;
                audio.setRecordSettings (s);
                owner.repaintHeaders();
            };
            monitorButton.setWantsKeyboardFocus (false);
            addAndMakeVisible (monitorButton);
        }
        muteButton.onClick = [this] { audio.setTrackMute (track, muteButton.getToggleState()); };
        soloButton.onClick = [this] { audio.setTrackSolo (track, soloButton.getToggleState()); };

        // Track Stack: triángulo para plegar o desplegar sus pistas
        if (AudioEngine::getTrackKind (track) == AudioEngine::TrackKind::stack)
        {
            foldButton.setWantsKeyboardFocus (false);
            foldButton.setTooltip (txt ("Plegar o desplegar las pistas del Track Stack"));
            foldButton.onClick = [this] { audio.setStackFolded (track, ! AudioEngine::isStackFolded (track)); };
            addAndMakeVisible (foldButton);
        }
    }

    int getIndent() const   { return audio.getStackOf (track) != nullptr ? 14 : 0; }

    void paint (juce::Graphics& g) override
    {
        bool selected = (audio.getSelectedTrack() == &track);

        g.fillAll (selected ? Colours::panelHi : Colours::panel);

        {
            const bool armed = AudioEngine::isTrackArmed (track);
            const bool implicit = ! armed && selected && audio.getRecordTargets().contains (&track);   // grabará por estar seleccionada
            recButton.setToggleState (armed, juce::dontSendNotification);
            recButton.setColour (juce::TextButton::textColourOffId, implicit ? Colours::record : Colours::textDim);

            const bool instrument = AudioEngine::getTrackKind (track) == AudioEngine::TrackKind::instrument;
            monitorButton.setToggleState (instrument ? AudioEngine::isTrackMonitoring (track)
                                                     : audio.getRecordSettings().monitorInput, juce::dontSendNotification);
        }

        // Número de pista y dB
        g.setColour (Colours::textFaint);
        g.setFont (juce::Font (Fonts::mono (10.0f)));
        int number = 0;   // número entre las pistas que se ven (las ocultas no cuentan)
        {
            auto all = audio.getTracks();

            for (int k = 0; k <= index && k < all.size(); ++k)
                if (! AudioEngine::isTrackHidden (*all[k]))
                    ++number;
        }

        g.drawText (juce::String (number), 3 + getIndent(), 9, 22, 14, juce::Justification::centred);

        if (auto* vp = track.getVolumePlugin())
        {
            const float db = vp->getVolumeDb();
            g.setColour (Colours::textDim);
            g.drawText (db <= -59.9f ? juce::String ("-inf") : juce::String (db, 1).replaceCharacter ('.', ','),
                        dbBounds, juce::Justification::centredRight);
        }

        // Tipo de pista, entrada/salida y grupo (abajo a la izquierda)
        {
            juce::String info;

            switch (AudioEngine::getTrackKind (track))
            {
                case AudioEngine::TrackKind::audio:  info = txt ("AUDIO"); break;
                case AudioEngine::TrackKind::aux:    info = txt ("AUX · ") + audio.getBusName (AudioEngine::getAuxBus (track)).toUpperCase(); break;
                case AudioEngine::TrackKind::stack:  info = txt ("TRACK STACK · ") + juce::String (audio.getStackChildren (track).size()) + txt (" PISTAS"); break;
                default: break;
            }

            if (auto* src = audio.getTrackInputSource (track))
                info << txt ("  ← ") << src->getName();

            if (auto* d = AudioEngine::getTrackDestination (track))
                if (AudioEngine::getTrackKind (*d) != AudioEngine::TrackKind::stack)
                    info << txt ("  → ") << d->getName();

            if (const int grp = AudioEngine::getMixGroup (track); grp > 0)
                info << "  G" << grp;

            if (info.isEmpty())
                info = txt ("INSTRUMENTO");

            const bool frozen = AudioEngine::isFrozen (track);

            if (frozen)
            {
                g.setColour (Colours::monitor.withAlpha (0.13f));
                g.fillRoundedRectangle (infoBounds.toFloat(), 4.f);
                g.setColour (Colours::monitor);
                g.fillRect (infoBounds.withWidth (3));
            }

            g.setColour (frozen ? Colours::monitor : Colours::textFaint);
            g.setFont (juce::Font (Fonts::ui (9.5f)));
            g.drawText (info, infoBounds.withTrimmedLeft (frozen ? 6 : 0), juce::Justification::centredLeft, true);
        }

        // Selección múltiple (para crear un Track Stack)
        if (owner.selectedTrackIDs.contains (track.itemID) && owner.selectedTrackIDs.size() > 1)
        {
            g.setColour (Colours::accent.withAlpha (0.12f));
            g.fillRect (getLocalBounds().withHeight (owner.getMainHeight()));
        }

        // Carriles extra de automatización: nombre y botón para quitarlo
        if (audio.isAutomationMode())
        {
            auto lanes = owner.getExtraLanes (track);
            auto y = owner.getLanesTop (index) - getY();

            for (int i = 0; i < lanes.size(); ++i, y += autoLaneHeight)
            {
                g.setColour (Colours::background.brighter (0.04f));
                g.fillRect (8, y + 2, getWidth() - 10, autoLaneHeight - 4);
                g.setColour (lanes[i]->getCurve().getNumPoints() > 0 ? Colours::accent : Colours::textDim);
                g.setFont (juce::FontOptions (12.0f));
                g.drawText (AudioEngine::getParameterDisplayName (*lanes[i]), 14, y + 4, getWidth() - 48, 18, juce::Justification::centredLeft, true);
                g.setColour (Colours::textDim);
                g.drawText (txt ("×"), getWidth() - 30, y + 4, 20, 18, juce::Justification::centred);
            }
        }

        g.setColour (AudioEngine::getTrackColour (track, index));
        g.fillRect (0, 0, 3, getHeight());

        // Pista dentro de un Track Stack: sangrada, con una línea del color del stack
        if (getIndent() > 0)
        {
            g.setColour (Colours::accentAlt.withAlpha (0.5f));
            g.fillRect (6, 0, 2, getHeight());
        }
        name.setColour (juce::Label::textColourId, selected ? Colours::accent : Colours::text);
        g.setColour (Colours::line);
        g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());
        g.drawVerticalLine (getWidth() - 1, 0.0f, (float) getHeight());
    }

    void refreshParams()
    {
        // Lista de parámetros, con ● delante de los que ya tienen automatización
        auto params = AudioEngine::getTrackParameters (track);
        auto* shown = owner.getShownParam (track);
        paramBox.clear (juce::dontSendNotification);

        for (int i = 0; i < params.size(); ++i)
        {
            auto name = AudioEngine::getParameterDisplayName (*params[i]);
            paramBox.addItem ((params[i]->getCurve().getNumPoints() > 0 ? txt ("● ") : juce::String()) + name, i + 1);

            if (params[i] == shown)
                paramBox.setSelectedId (i + 1, juce::dontSendNotification);
        }

        paramBox.setVisible (audio.isAutomationMode());
    }

    /** Si la automatización mueve el volumen, el deslizador lo acompaña; y el ● del selector
        se actualiza cuando cambia qué parámetros tienen automatización (grabar, deshacer...). */
    void syncFromModel()
    {
        if (audio.isAutomationMode() && ! paramBox.isPopupActive())
        {
            juce::String signature;

            for (auto* p : AudioEngine::getTrackParameters (track))
                signature << (p->getCurve().getNumPoints() > 0 ? "1" : "0");

            if (signature != automatedSignature)
            {
                automatedSignature = signature;
                refreshParams();
            }
        }

        if (auto* vp = track.getVolumePlugin())
            if (! volume.isMouseButtonDown() && std::abs (volume.getValue() - vp->getVolumeDb()) > 0.05)
                volume.setValue (vp->getVolumeDb(), juce::dontSendNotification);
    }

    void resized() override
    {
        auto r = getLocalBounds().withHeight (owner.getMainHeight()).reduced (0, 8).withTrimmedRight (8);
        r.removeFromLeft (25 + getIndent());

        auto top = r.removeFromTop (18);

        if (foldButton.isVisible())
        {
            foldButton.setButtonText (AudioEngine::isStackFolded (track) ? txt ("▸") : txt ("▾"));
            foldButton.setBounds (top.removeFromLeft (18));
            top.removeFromLeft (4);
        }

        for (auto* b : { &monitorButton, &recButton, &soloButton, &muteButton })
        {
            if (! b->isVisible())
                continue;

            b->setBounds (top.removeFromRight (19).withSizeKeepingCentre (19, 17));
            top.removeFromRight (3);
        }

        top.removeFromRight (2);
        name.setBounds (top);

        r.removeFromTop (7);
        auto row = r.removeFromTop (14);
        infoBounds = row.removeFromRight (78);
        row.removeFromRight (6);
        dbBounds = row.removeFromRight (34);
        row.removeFromRight (4);
        volume.setBounds (row.expanded (0, 2));
        r.removeFromTop (6);
        paramBox.setBounds (r.removeFromTop (22));
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        // ¿Clic en la × de un carril extra?
        if (audio.isAutomationMode() && e.eventComponent == this)
        {
            auto lanes = owner.getExtraLanes (track);
            auto y = owner.getLanesTop (index) - getY();

            for (int i = 0; i < lanes.size(); ++i, y += autoLaneHeight)
            {
                if (juce::Rectangle<int> (getWidth() - 30, y + 4, 20, 18).contains (e.getPosition()))
                {
                    owner.removeLane (track, i);
                    return;
                }
            }
        }

        // Ctrl o Mayús: varias pistas a la vez (para crear un Track Stack)
        if (e.mods.isCommandDown() || e.mods.isShiftDown())
        {
            if (owner.selectedTrackIDs.isEmpty())
                if (auto* cur = audio.getSelectedTrack())
                    owner.selectedTrackIDs.add (cur->itemID);

            if (owner.selectedTrackIDs.contains (track.itemID) && owner.selectedTrackIDs.size() > 1 && ! e.mods.isPopupMenu())
                owner.selectedTrackIDs.removeFirstMatchingValue (track.itemID);
            else
                owner.selectedTrackIDs.addIfNotAlreadyThere (track.itemID);
        }
        else if (! owner.selectedTrackIDs.contains (track.itemID))   // si ya está entre varias elegidas, se arrastran todas
        {
            owner.selectedTrackIDs = { track.itemID };
        }

        // Al elegir otra pista se rehacen las cabeceras: esta se conserva hasta soltar el ratón (headerPressed)
        const auto id = track.itemID;
        auto& area = owner;
        area.headerPressed (*this, e.getEventRelativeTo (&owner).getPosition(), ! e.mods.isPopupMenu());
        audio.selectTrack (&track);
        area.repaintHeaders();

        if (e.mods.isPopupMenu())
            area.showHeaderMenu (id);   // lo abre la cabecera nueva
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        owner.headerDragged (e.getEventRelativeTo (&owner).getPosition());
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        owner.headerReleased (track.itemID, e.mods);
    }

    void showMenu()
    {
        {
            auto* shown = owner.getShownParam (track);

            const auto kind = AudioEngine::getTrackKind (track);
            juce::PopupMenu m;
            m.addItem (1, txt ("Renombrar"));
            m.addItem (5, txt ("Duplicar pista\tCtrl+Mayús+D"), kind != AudioEngine::TrackKind::stack);
            m.addItem (6, txt ("Duplicar pista sin contenido"), kind != AudioEngine::TrackKind::stack);
            m.addItem (2, kind == AudioEngine::TrackKind::stack ? txt ("Eliminar el Track Stack y sus pistas")
                                                                : txt ("Eliminar pista"),
                       audio.getTracks().size() > 1);
            m.addSeparator();

            {
                juce::PopupMenu below;
                TrackArea::addNewTrackItems (below, 10);
                m.addSubMenu (txt ("Nueva pista debajo"), below);
            }

            {
                juce::PopupMenu colours;
                static const char* names[] = { "Pizarra", "Musgo", "Arcilla", "Ámbar", "Cielo", "Roca" };
                const int current = AudioEngine::getTrackColourIndex (track);

                for (int c = 0; c < 6; ++c)
                    colours.addColouredItem (20 + c, txt (names[c]), Colours::forTrack (c), true, current == c);

                colours.addSeparator();
                colours.addItem (26, txt ("Automático (según la posición)"), true, current < 0);
                m.addSubMenu (txt ("Color"), colours);
            }

            if (AudioEngine::canFreeze (track))
                m.addItem (40, txt ("Congelar pista (ahorra CPU)"), true, AudioEngine::isFrozen (track));

            m.addItem (7, txt ("Subir pista"));
            m.addItem (8, txt ("Bajar pista"));
            m.addItem (9, txt ("Ocultar en el arreglo (sigue en el mezclador)"));

            {
                juce::PopupMenu xf;
                const int side = AudioEngine::getCrossfadeSide (track);
                xf.addItem (30, txt ("Ninguno"), true, side == 0);
                xf.addItem (31, txt ("Lado A"), true, side == 1);
                xf.addItem (32, txt ("Lado B"), true, side == 2);
                m.addSubMenu (txt ("Crossfader"), xf);
            }

            m.addSeparator();
            owner.addRoutingMenuItems (m, track);
            m.addSeparator();
            m.addItem (3, txt ("Mostrar «") + (shown != nullptr ? AudioEngine::getParameterDisplayName (*shown) : juce::String())
                              + txt ("» en un carril aparte"), shown != nullptr);
            m.addItem (4, txt ("Borrar toda la automatización de este parámetro"),
                       shown != nullptr && shown->getCurve().getNumPoints() > 0);

            juce::Component::SafePointer<TrackHeader> self (this);

            m.showMenuAsync (juce::PopupMenu::Options(), [this, self, shown = te::AutomatableParameter::Ptr (shown)] (int r)
            {
                if (self == nullptr)   // las cabeceras se han rehecho con el menú abierto
                    return;

                if (r >= 100)
                {
                    owner.handleRoutingMenu (r, track.itemID);
                    return;
                }

                if (r == 1)  name.showEditor();
                // Acciones que rehacen las cabeceras (esta incluida): se hacen después, fuera de la cabecera
                if ((r >= 5 && r <= 9) || (r >= 11 && r <= 13) || (r >= 20 && r <= 26) || (r >= 30 && r <= 32) || r == 40)
                {
                    juce::Component::SafePointer<TrackArea> area (&owner);
                    const auto id = track.itemID;

                    juce::MessageManager::callAsync ([area, id, r]
                    {
                        if (area == nullptr)
                            return;

                        auto& a = area->audio;
                        auto* t = area->findTrack (id);

                        if (t == nullptr)
                            return;

                        if (r == 5)  a.duplicateTrack (*t, true);
                        if (r == 6)  a.duplicateTrack (*t, false);
                        if (r >= 11 && r <= 13)  area->addNewTrack (r - 10, id);
                        if (r >= 20 && r <= 25)  a.setTrackColourIndex (*t, r - 20);
                        if (r == 26)  a.setTrackColourIndex (*t, -1);
                        if (r == 7)  a.moveTrackBy (*t, -1);
                        if (r == 8)  a.moveTrackBy (*t, 1);
                        if (r == 9)  { a.getEdit().getUndoManager().beginNewTransaction (txt ("Ocultar pista")); a.setTrackHidden (*t, true); }
                        if (r >= 30 && r <= 32)  a.setCrossfadeSide (*t, r - 30);
                        if (r == 40)  TrackArea::toggleFreeze (a, *t);
                    });
                    return;
                }

                if (r == 2)
                {
                    if (AudioEngine::getTrackKind (track) == AudioEngine::TrackKind::stack)
                    {
                        // Primero sus pistas, luego el stack
                        for (auto* child : audio.getStackChildren (track))
                            audio.deleteTrack (child);
                    }

                    audio.deleteTrack (&track);
                }

                if (r == 3 && shown != nullptr)
                {
                    if (! audio.isAutomationMode())
                        audio.setAutomationMode (true);

                    owner.addLane (track, shown.get());
                }

                if (r == 4 && shown != nullptr)
                {
                    track.edit.getUndoManager().beginNewTransaction (txt ("Borrar automatización"));
                    shown->getCurve().clear (&track.edit.getUndoManager());
                    owner.repaint();
                }
            });
        }
    }

    TrackArea& owner;
    AudioEngine& audio;
    te::AudioTrack& track;
    te::Track::Ptr keepTrack;   // la pista sigue viva hasta que se rehaga la cabecera (p. ej. tras deshacer)
    int index;
    juce::Label name;
    valley::ValleySlider volume;
    juce::TextButton muteButton { "M" }, soloButton { "S" }, recButton { "R" }, monitorButton { "I" }, foldButton;
    juce::Rectangle<int> dbBounds, infoBounds;
    juce::ComboBox paramBox;
    juce::String automatedSignature;
};

void TrackArea::headerPressed (TrackHeader& h, juce::Point<int> p, bool canDrag)
{
    pressedHeader = &h;
    trackDrag.reset();

    if (canDrag)
        trackDrag = TrackDrag { {}, p, p, false };
}

void TrackArea::headerReleased (te::EditItemID id, const juce::ModifierKeys& mods)
{
    pressedHeader = nullptr;

    // Se borra después: ahora mismo está atendiendo al ratón
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<TrackArea> (this)]
    {
        if (safe != nullptr && safe->pressedHeader == nullptr)
            safe->retiredHeader.reset();
    });

    if (! trackDrag.has_value())
        return;

    const auto done = *trackDrag;
    trackDrag.reset();
    setMouseCursor (juce::MouseCursor::NormalCursor);
    repaint();

    if (! done.active)
    {
        // Un clic sin arrastrar en una de varias elegidas: se queda solo esa
        if (! mods.isCommandDown() && ! mods.isShiftDown() && selectedTrackIDs.size() > 1)
        {
            selectedTrackIDs = { id };
            repaintHeaders();
        }

        return;
    }

    // Se mueve después, fuera de la cabecera (al moverlas se rehacen todas)
    juce::MessageManager::callAsync ([safe = juce::Component::SafePointer<TrackArea> (this), done]
    {
        if (safe == nullptr)
            return;

        safe->trackDrag = done;   // para calcular el destino hay que saber qué se arrastra
        const auto drop = safe->getTrackDropAt (done.mouse.y);
        safe->trackDrag.reset();

        juce::Array<te::AudioTrack*> tracks;

        for (auto t : done.tracks)
            if (auto* at = safe->findTrack (t))
                tracks.add (at);

        if (drop.valid)
            safe->audio.moveTracks (tracks, drop.after, drop.stack);
    });
}

void TrackArea::showHeaderMenu (te::EditItemID id)
{
    for (auto* h : headers)
        if (h->track.itemID == id)
        {
            h->showMenu();
            return;
        }
}

void TrackArea::repaintHeaders()
{
    for (auto* h : headers)
        h->repaint();
}

//==============================================================================
TrackArea::TrackArea (AudioEngine& a)  : audio (a)
{
    addTrackButton.setTooltip (txt ("Añadir una pista (también con clic derecho debajo de las pistas)"));
    addTrackButton.setWantsKeyboardFocus (false);
    addTrackButton.setMouseClickGrabsKeyboardFocus (false);
    addTrackButton.onClick = [this] { showNewTrackMenu (&addTrackButton); };

    // Quitar de golpe todos los solos, mutes o armados (se encienden si hay alguno)
    clearSoloButton.setTooltip (txt ("Quitar todos los solos"));
    clearMuteButton.setTooltip (txt ("Quitar todos los mutes"));
    clearArmButton.setTooltip (txt ("Desarmar todas las pistas"));
    clearSoloButton.setColour (juce::TextButton::buttonOnColourId, Colours::solo);
    clearMuteButton.setColour (juce::TextButton::buttonOnColourId, Colours::textDim);
    clearArmButton.setColour (juce::TextButton::buttonOnColourId, Colours::record);
    clearSoloButton.onClick = [this] { audio.clearAllSolo(); repaintHeaders(); };
    clearMuteButton.onClick = [this] { audio.clearAllMute(); repaintHeaders(); };
    clearArmButton.onClick  = [this] { audio.clearAllArmed(); repaintHeaders(); };

    for (auto* b : { &clearSoloButton, &clearMuteButton, &clearArmButton })
    {
        b->setWantsKeyboardFocus (false);
        b->setClickingTogglesState (false);
        addAndMakeVisible (*b);
    }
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
    cancelClipEdit();
}

void TrackArea::clearTracks()
{
    cancelClipEdit();
    trackDrag.reset();
    pressedHeader = nullptr;
    retiredHeader.reset();
    headers.clear();
    masterHeader.reset();
}

void TrackArea::rebuild()
{
    // La cabecera pulsada se aparta (detrás de las nuevas) para que siga recibiendo el arrastre
    if (const int i = headers.indexOf (pressedHeader); pressedHeader != nullptr && i >= 0)
    {
        retiredHeader.reset (headers.removeAndReturn (i));
        retiredHeader->toBack();
    }

    headers.clear();
    masterHeader.reset();
    selectedTempoPoint = -1;

    int i = 0;

    for (auto* t : audio.getTracks())
        addAndMakeVisible (headers.add (new TrackHeader (*this, audio, *t, i++)));

    lastTrackCount = headers.size();

    // Quita de la selección los clips que ya no existen
    selectedClips.removeIf ([this] (auto id) { return findClip (id) == nullptr; });

    // Formas de onda: si el proyecto es otro, se tiran todas; si no, solo las de clips borrados
    if (&audio.getEdit() != thumbnailsEdit)
    {
        thumbnails.clear();
        thumbnailsEdit = &audio.getEdit();
    }

    if (thumbnails.size() > 200)   // por archivo: con muchos comps se acumulan
        thumbnails.clear();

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

te::Clip* TrackArea::getExpandedClipOn (te::AudioTrack& t) const
{
    for (auto* c : t.getClips())
        if (expandedClips.contains (c->itemID) && ClipHelpers::getNumTakes (*c) > 0)
            return c;

    return nullptr;
}

int TrackArea::getRowHeight (te::AudioTrack& t) const
{
    if (audio.isHiddenInArrange (t))   // oculta (p. ej. una Aux) o dentro de un Track Stack plegado
        return 0;

    auto h = getMainHeight();

    if (auto* mc = getExpandedClipOn (t))
        h += getFolderHeight (*mc);

    if (audio.isAutomationMode())
        h += getExtraLanes (t).size() * autoLaneHeight;

    return h;
}

int TrackArea::getLanesTop (int trackIndex) const
{
    auto tracks = audio.getTracks();
    auto top = getRowTop (trackIndex) + getMainHeight();

    if (juce::isPositiveAndBelow (trackIndex, tracks.size()))
        if (auto* mc = getExpandedClipOn (*tracks[trackIndex]))
            top += getFolderHeight (*mc);

    return top;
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

    return h + getMasterHeight();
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
    const auto range = fades::getLogicalRange (c);   // sin lo que se alarga por sus crossfades
    auto x1 = beatToX (range.getStart().inBeats());
    auto x2 = beatToX (range.getEnd().inBeats());
    return juce::Rectangle<float> (x1, (float) getRowTop (trackIndex) + 4.0f, juce::jmax (4.0f, x2 - x1), (float) getMainHeight() - 8.0f)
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
    if (p.y >= rowTop + getMainHeight())
    {
        if (auto* mc = getExpandedClipOn (track))
        {
            auto bar = getCompBarBounds (*mc, rowTop);

            if (bar.expanded (0, 1).contains (p))
            {
                h.type = Hit::compBar;
                h.clip = mc;

                // Botones a la izquierda de la barra: menú de comps y Quick Swipe
                const int bx = juce::jmax (bar.getX(), getTimelineBounds().getX());

                if (p.x < bx + 96)       h.compButton = 1;
                else if (p.x < bx + 124) h.compButton = 2;
                return h;
            }

            const int n = ClipHelpers::getNumTakes (*mc);

            for (int i = 0; i < n; ++i)
                if (getTakeLaneBounds (*mc, rowTop, i).expanded (0, 2).contains (p))
                {
                    h.type = Hit::takeLane;
                    h.clip = mc;
                    h.takeIndex = i;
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

        if (ClipHelpers::getNumTakes (*c) > 0
             && juce::Rectangle<int> (b.getX() + 3, b.getY() + 3, 40, 16).contains (p))
            h.type = Hit::takeBadge;
        else if (p.x >= b.getRight() - 6)
            h.type = (p.y < b.getY() + b.getHeight() / 2 && c->canLoop()) ? Hit::clipLoop : Hit::clipEdge;   // arriba: bucle; abajo: duración
        else if (p.x < b.getX() + 5 && b.getWidth() >= 26 && p.y >= b.getY() + b.getHeight() / 2 && ClipHelpers::getNumTakes (*c) == 0)
            h.type = Hit::clipStart;   // abajo a la izquierda: recortar el principio
        else
            h.type = Hit::clipBody;

        return h;
    }

    h.type = Hit::emptyTrack;
    return h;
}

//==============================================================================
// Automatización en las pistas
te::AutomatableParameter* TrackArea::getShownParam (te::AudioTrack& t)
{
    auto it = shownParam.find (t.itemID);

    if (it != shownParam.end() && it->second != nullptr)
        if (AudioEngine::getTrackParameters (t).contains (it->second.get()))
            return it->second.get();

    // Por defecto: el volumen de la pista
    if (auto* vp = t.getVolumePlugin())
        return vp->volParam.get();

    return nullptr;
}

void TrackArea::setShownParam (te::AudioTrack& t, te::AutomatableParameter* p)
{
    shownParam[t.itemID] = p;
    selectedPoints.clear();

    for (auto* h : headers)
        if (&h->track == &t)
            h->refreshParams();

    repaint();
}

juce::Array<te::AutomatableParameter*> TrackArea::getExtraLanes (te::AudioTrack& t) const
{
    juce::Array<te::AutomatableParameter*> result;
    auto it = extraLanes.find (t.itemID);

    if (it != extraLanes.end())
    {
        auto valid = AudioEngine::getTrackParameters (t);

        for (auto& p : it->second)
            if (valid.contains (p.get()))
                result.add (p.get());
    }

    return result;
}

void TrackArea::addLane (te::AudioTrack& t, te::AutomatableParameter* p)
{
    if (p == nullptr)
        return;

    auto& lanes = extraLanes[t.itemID];

    for (auto& existing : lanes)
        if (existing.get() == p)
            return;

    lanes.add (p);
    resized();
    repaint();
}

void TrackArea::removeLane (te::AudioTrack& t, int index)
{
    auto& lanes = extraLanes[t.itemID];
    auto current = getExtraLanes (t);

    if (juce::isPositiveAndBelow (index, current.size()))
        lanes.removeIf ([p = current[index]] (auto& x) { return x.get() == p; });

    resized();
    repaint();
}

void TrackArea::automationModeChanged()
{
    selectedPoints.clear();

    for (auto* h : headers)
        h->refreshParams();

    resized();
    repaint();
}

juce::Array<TrackArea::AutoLane> TrackArea::getAutomationLanes() const
{
    juce::Array<AutoLane> lanes;
    auto tracks = audio.getTracks();
    auto tl = getTimelineBounds();

    for (int i = 0; audio.isAutomationMode() && i < tracks.size(); ++i)
    {
        auto* t = tracks[i];
        auto top = getRowTop (i);

        if (auto* p = const_cast<TrackArea*> (this)->getShownParam (*t))
            lanes.add ({ t, p, juce::Rectangle<int> (tl.getX(), top + 4, tl.getWidth(), getMainHeight() - 8), true });

        auto y = getLanesTop (i);

        for (auto* p : getExtraLanes (*t))
        {
            lanes.add ({ t, p, juce::Rectangle<int> (tl.getX(), y + 3, tl.getWidth(), autoLaneHeight - 6), false });
            y += autoLaneHeight;
        }
    }

    // Carriles de la pista Máster (siempre editables, como en Ableton); el de tempo va aparte
    for (auto& ml : getMasterLanes())
        if (ml.id != "tempo")
            if (auto* p = audio.getMasterParam (ml.id))
                lanes.add ({ nullptr, p, ml.area, false });

    return lanes;
}

int TrackArea::laneAt (juce::Point<int> p) const
{
    auto lanes = getAutomationLanes();

    for (int i = 0; i < lanes.size(); ++i)
        if (lanes[i].area.expanded (0, 3).contains (p))
            return i;

    return -1;
}

float TrackArea::autoValueToY (te::AutomatableParameter& p, float value, juce::Rectangle<int> area) const
{
    auto r = p.getValueRange();
    auto norm = r.getLength() > 0.0f ? (value - r.getStart()) / r.getLength() : 0.0f;
    return area.getBottom() - juce::jlimit (0.0f, 1.0f, norm) * area.getHeight();
}

float TrackArea::autoYToValue (te::AutomatableParameter& p, float y, juce::Rectangle<int> area) const
{
    auto norm = juce::jlimit (0.0f, 1.0f, (area.getBottom() - y) / (float) juce::jmax (1, area.getHeight()));
    auto r = p.getValueRange();
    return p.snapToState (r.getStart() + norm * r.getLength());
}

int TrackArea::autoPointAt (const AutoLane& lane, juce::Point<int> pos) const
{
    auto& curve = lane.param->getCurve();
    auto& tempo = audio.getEdit().tempoSequence;

    for (int i = curve.getNumPoints(); --i >= 0;)
    {
        auto x = beatToX (tempo.toBeats (curve.getPointTime (i)).inBeats());
        auto y = autoValueToY (*lane.param, curve.getPointValue (i), lane.area);

        if (juce::Point<float> (x, y).getDistanceFrom (pos.toFloat()) < 7.0f)
            return i;
    }

    return -1;
}

bool TrackArea::isPointSelected (te::AutomatableParameter* p, double time) const
{
    for (auto& s : selectedPoints)
        if (s.param == p && std::abs (s.time - time) < 1.0e-6)
            return true;

    return false;
}

void TrackArea::paintAutomationLane (juce::Graphics& g, const AutoLane& lane)
{
    auto& curve = lane.param->getCurve();
    auto& tempo = audio.getEdit().tempoSequence;
    auto area = lane.area;

    if (lane.isMain)
    {
        // Los clips quedan de fondo, más apagados
        g.setColour (Colours::background.withAlpha (0.55f));
        g.fillRect (area.expanded (0, 4));
    }
    else
    {
        g.setColour (Colours::background.brighter (0.035f));
        g.fillRect (area);
        g.setColour (Colours::gridBeat);
        g.drawHorizontalLine (area.getBottom() + 2, (float) area.getX(), (float) area.getRight());
    }

    // Línea base del valor actual si no hay puntos
    if (curve.getNumPoints() == 0)
    {
        auto y = autoValueToY (*lane.param, lane.param->getCurrentValue(), area);
        float dashes[] = { 4.0f, 4.0f };
        g.setColour (Colours::accent.withAlpha (0.55f));
        g.drawDashedLine ({ (float) area.getX(), y, (float) area.getRight(), y }, dashes, 2, 1.2f);

        g.setColour (Colours::textDim);
        g.setFont (juce::FontOptions (11.0f));
        auto pname = AudioEngine::getParameterDisplayName (*lane.param);

        if (lane.track == nullptr)
            pname = pname.replace (txt ("Pista"), txt ("Máster"));

        g.drawText (pname + "  " + lane.param->getCurrentValueAsStringWithLabel()
                      + txt ("  ·  clic para añadir puntos"), area.reduced (6, 2),
                    lane.isMain ? juce::Justification::bottomRight : juce::Justification::topLeft);
        return;
    }

    juce::Path path;
    bool started = false;

    for (int x = area.getX(); x <= area.getRight(); x += 2)
    {
        auto t = tempo.toTime (te::BeatPosition::fromBeats (xToBeat ((float) x)));
        auto y = autoValueToY (*lane.param, curve.getValueAt (t, lane.param->getCurrentValue()), area);

        if (! started)  { path.startNewSubPath ((float) x, y); started = true; }
        else            path.lineTo ((float) x, y);
    }

    g.setColour (Colours::accent);
    g.strokePath (path, juce::PathStrokeType (1.8f));

    for (int i = 0; i < curve.getNumPoints(); ++i)
    {
        auto time = curve.getPointTime (i);
        auto x = beatToX (tempo.toBeats (time).inBeats());

        if (x < area.getX() - 6 || x > area.getRight() + 6)
            continue;

        auto y = autoValueToY (*lane.param, curve.getPointValue (i), area);
        bool sel = isPointSelected (lane.param, time.inSeconds());
        g.setColour (sel ? Colours::text : Colours::accent);
        g.fillEllipse (x - 4.0f, y - 4.0f, 8.0f, 8.0f);

        if (sel)
        {
            g.setColour (Colours::accent);
            g.drawEllipse (x - 6.0f, y - 6.0f, 12.0f, 12.0f, 1.0f);
        }
    }

    // En la pista, el nombre ya está en el selector de la cabecera; en los carriles, en su etiqueta
    // Valor del punto que se arrastra
    if (drag == Drag::autoPoints && ! movingPoints.empty() && movingPoints.front().param == lane.param)
    {
        g.setColour (Colours::text);
        g.drawText (lane.param->valueToString (movingPoints.front().value) + " " + lane.param->getLabel(),
                    area.reduced (6, 2), juce::Justification::topRight);
    }
}

bool TrackArea::handleAutomationMouseDown (const juce::MouseEvent& e)
{
    auto lanes = getAutomationLanes();
    auto li = laneAt (e.getPosition());

    if (li < 0)
        return false;

    auto& lane = lanes.getReference (li);

    if (lane.track != nullptr)
        audio.selectTrack (lane.track);

    selectedTempoPoint = -1;
    dragLane = li;
    autoDragStart = e.getPosition();
    dragMoved = false;

    auto pi = autoPointAt (lane, e.getPosition());
    auto& curve = lane.param->getCurve();

    // Alt + arrastrar un tramo: curvarlo (como Ableton)
    if (pi < 0 && e.mods.isAltDown())
    {
        auto t = audio.getEdit().tempoSequence.toTime (te::BeatPosition::fromBeats (xToBeat ((float) e.x)));
        curveIndex = AutomationCurves::segmentAt (curve, t);

        if (AutomationCurves::canBend (curve, curveIndex))
        {
            audio.getEdit().getUndoManager().beginNewTransaction (txt ("Curvar automatización"));
            curveStart = curve.getPointCurve (curveIndex);
            curveStartY = e.y;
            drag = Drag::autoCurve;
        }

        repaint();
        return true;
    }

    if (pi >= 0)
    {
        auto time = curve.getPointTime (pi).inSeconds();

        if (e.mods.isShiftDown())
        {
            if (isPointSelected (lane.param, time))
                selectedPoints.removeIf ([&] (auto& s) { return s.param == lane.param && std::abs (s.time - time) < 1.0e-6; });
            else
                selectedPoints.add ({ lane.param, time, curve.getPointValue (pi), curve.getPointCurve (pi) });
        }
        else if (! isPointSelected (lane.param, time))
        {
            selectedPoints.clear();
            selectedPoints.add ({ lane.param, time, curve.getPointValue (pi), curve.getPointCurve (pi) });
        }

        // Se mueven los puntos seleccionados de este parámetro
        movingPoints.clear();

        for (auto& s : selectedPoints)
            if (s.param == lane.param)
                movingPoints.push_back (s);

        audio.getEdit().getUndoManager().beginNewTransaction (txt ("Mover automatización"));
        drag = Drag::autoPoints;
    }
    else
    {
        if (! e.mods.isShiftDown())
            selectedPoints.clear();

        drag = Drag::autoRubber;
        autoRubber = { e.getPosition(), e.getPosition() };
    }

    repaint();
    return true;
}

void TrackArea::deleteSelectedPoints()
{
    if (selectedPoints.isEmpty())
        return;

    auto* um = &audio.getEdit().getUndoManager();
    um->beginNewTransaction (txt ("Borrar automatización"));

    for (auto& s : selectedPoints)
    {
        auto& curve = s.param->getCurve();

        for (int i = curve.getNumPoints(); --i >= 0;)
            if (std::abs (curve.getPointTime (i).inSeconds() - s.time) < 1.0e-6)
                curve.removePoint (i, um);
    }

    selectedPoints.clear();
    repaint();
}

//==============================================================================
void TrackArea::resized()
{
    auto tl = getTimelineBounds();

    addTrackButton.setBounds (juce::Rectangle<int> (10, 4, 64, overviewHeight - 9));

    {
        auto row = juce::Rectangle<int> (0, overviewHeight, headerWidth - 8, rulerHeight - overviewHeight).withSizeKeepingCentre (headerWidth - 16, 17);

        for (auto* b : { &clearArmButton, &clearSoloButton, &clearMuteButton })
        {
            b->setBounds (row.removeFromRight (19));
            row.removeFromRight (3);
        }
    }

    auto tracks = audio.getTracks();

    for (int i = 0; i < headers.size() && i < tracks.size(); ++i)
    {
        auto top = getRowTop (i);
        headers[i]->setBounds (0, top, headerWidth, getRowHeight (*tracks[i]));
        headers[i]->setVisible (headers[i]->getHeight() > 0 && top + headers[i]->getHeight() > rulerHeight && top < tl.getBottom());
    }

    layoutMasterHeader();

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

void TrackArea::nudgeSelected (int direction)
{
    // Un paso de la rejilla (con la rejilla apagada, una semicorchea)
    const double step = getSnapSize() > 0.0 ? getSnapSize() : 0.25;
    auto& tempo = audio.getEdit().tempoSequence;
    audio.getEdit().getUndoManager().beginNewTransaction (txt ("Mover clips"));
    beginClipEdit();

    for (auto* c : getSelectedClips())
    {
        const double b = juce::jmax (0.0, c->getStartBeat().inBeats() + direction * step);
        c->setStart (tempo.toTime (te::BeatPosition::fromBeats (b)), false, true);
    }

    endClipEdit (false);
    repaint();
}

void TrackArea::renameClip (te::Clip& clip)
{
    auto* w = new juce::AlertWindow (txt ("Renombrar clip"), {}, juce::MessageBoxIconType::NoIcon);
    w->addTextEditor ("name", clip.getName());
    w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton (txt ("Cancelar"), 0, juce::KeyPress (juce::KeyPress::escapeKey));

    juce::Component::SafePointer<TrackArea> safe (this);
    const auto id = clip.itemID;

    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, id] (int r)
    {
        if (r != 1 || safe == nullptr)
            return;

        if (auto* c = safe->findClip (id))
        {
            const auto name = w->getTextEditorContents ("name").trim();

            if (name.isNotEmpty())
            {
                safe->audio.getEdit().getUndoManager().beginNewTransaction (txt ("Renombrar clip"));
                c->setName (name);
                safe->repaint();
            }
        }
    }), true);
}

void TrackArea::zoomHorizontal (double factor)
{
    auto tl = getTimelineBounds();
    zoomAround ((float) tl.getCentreX(), factor);
}

void TrackArea::zoomVertical (double factor)
{
    zoomBeforeFit.reset();
    rowHeight = juce::jlimit (46, 220, juce::roundToInt (rowHeight * factor));
    rebuild();
}

void TrackArea::zoomToFit()
{
    // Otra Z: vuelve al zoom de antes
    if (zoomBeforeFit.has_value())
    {
        pixelsPerBeat = zoomBeforeFit->pixelsPerBeat;
        scrollBeats = zoomBeforeFit->scrollBeats;
        rowHeight = zoomBeforeFit->rowHeight;
        scrollY = zoomBeforeFit->scrollY;
        zoomBeforeFit.reset();
        rebuild();
        return;
    }

    const ZoomState before { pixelsPerBeat, scrollBeats, rowHeight, scrollY };

    // Qué se ajusta: los clips seleccionados o, si no hay, toda la canción
    auto clips = getSelectedClips();
    auto tracks = audio.getTracks();
    juce::Array<te::AudioTrack*> rows;

    if (clips.isEmpty())
    {
        for (auto* t : tracks)
        {
            if (! audio.isHiddenInArrange (*t))
                rows.add (t);

            for (auto* c : t->getClips())
                clips.add (c);
        }
    }
    else
    {
        for (auto* c : clips)
            if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                rows.addIfNotAlreadyThere (t);
    }

    double start = 0.0, end = 16.0 * getBeatsPerBar();

    if (! clips.isEmpty())
    {
        start = 1.0e12;
        end = -1.0e12;

        for (auto* c : clips)
        {
            start = juce::jmin (start, c->getStartBeat().inBeats());
            end = juce::jmax (end, c->getEndBeat().inBeats());
        }
    }

    auto tl = getTimelineBounds();
    const double len = juce::jmax (1.0, end - start);
    pixelsPerBeat = juce::jlimit (3.0, 400.0, tl.getWidth() / (len * 1.06));
    scrollBeats = juce::jmax (0.0, start - len * 0.02);

    // En vertical: que quepan esas pistas
    if (! rows.isEmpty())
    {
        int extra = 0;   // carriles abiertos (automatización, tomas) que no cambian de alto

        for (auto* t : rows)
            extra += getRowHeight (*t) - getMainHeight();

        rowHeight = juce::jlimit (46, 220, (tl.getHeight() - getMasterHeight() - extra) / rows.size());
    }

    zoomBeforeFit = before;
    rebuild();

    if (! rows.isEmpty())
        scrollY = juce::jmax (0, getRowTop (tracks.indexOf (rows.getFirst())) - rulerHeight);

    resized();
    repaint();
}

void TrackArea::zoomAround (float x, double factor)
{
    zoomBeforeFit.reset();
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

    // Esquina superior izquierda: «+ Pista», vista general y cuántas pistas hay
    g.setColour (Colours::panel);
    g.fillRect (0, 0, headerWidth, rulerHeight);
    g.setColour (Colours::line);
    g.fillRect (0, overviewHeight - 1, headerWidth, 1);
    g.fillRect (0, rulerHeight - 1, headerWidth, 1);
    g.setColour (Colours::textFaint);
    g.setFont (juce::Font (Fonts::ui (9.5f)));
    g.drawText (txt ("VISTA GENERAL"), 0, 0, headerWidth - 12, overviewHeight, juce::Justification::centredRight);
    g.setFont (juce::Font (Fonts::ui (10.5f)));
    {
        const int hiddenCount = audio.getHiddenTracks().size(), shownCount = tracks.size() - hiddenCount;
        g.drawText (juce::String (shownCount) + (shownCount == 1 ? txt (" pista") : txt (" pistas"))
                      + (hiddenCount > 0 ? txt ("  ·  ") + juce::String (hiddenCount) + (hiddenCount == 1 ? txt (" oculta") : txt (" ocultas")) : juce::String()),
                    12, overviewHeight, headerWidth - 24, rulerHeight - overviewHeight, juce::Justification::centredLeft);
    }

    {
        juce::Graphics::ScopedSaveState s (g);
        g.reduceClipRegion (tl);

        // Fondo de las filas (la seleccionada, un poco más clara)
        for (int i = 0; i < tracks.size(); ++i)
        {
            auto top = getRowTop (i);
            auto h = getRowHeight (*tracks[i]);
            auto c = tracks[i] == audio.getSelectedTrack() ? Colours::background.brighter (0.035f) : Colours::background;
            g.setColour (c);
            g.fillRect (tl.getX(), top, tl.getWidth(), h);
            g.setColour (Colours::line);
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

            const bool everyFour = isBar && (beat / beatsPerBar) % 4 == 0;
            g.setColour (everyFour ? Colours::outline : isBar ? Colours::line : juce::Colour (0x07ffffff));
            g.drawVerticalLine ((int) beatToX (beat), (float) tl.getY(), (float) tl.getBottom());
        }

        // Ciclo sombreado sobre las pistas
        if (audio.isCycleOn())
        {
            auto cr = audio.getCycleRange();
            auto x1 = beatToX (cr.getStart().inBeats()), x2 = beatToX (cr.getEnd().inBeats());
            g.setColour (Colours::accent.withAlpha (0.035f));
            g.fillRect (juce::Rectangle<float> (x1, (float) tl.getY(), x2 - x1, (float) tl.getHeight()));
            g.setColour (Colours::accent.withAlpha (0.25f));
            g.drawVerticalLine ((int) x1, (float) tl.getY(), (float) tl.getBottom());
            g.drawVerticalLine ((int) x2, (float) tl.getY(), (float) tl.getBottom());
        }

        // Clips y carpetas de tomas
        for (int i = 0; i < tracks.size(); ++i)
        {
            if (getRowHeight (*tracks[i]) == 0)
                continue;

            paintBusRow (g, *tracks[i], i);
            const bool frozenRow = AudioEngine::isFrozen (*tracks[i]);

            for (auto* c : tracks[i]->getClips())
            {
                auto b = getClipBounds (*c, i);

                if (b.getRight() < tl.getX() || b.getX() > tl.getRight())
                    continue;

                paintClip (g, *c, b);
                if (frozenRow)
                {
                    juce::Graphics::ScopedSaveState save (g);
                    const auto area = b.reduced (2).getIntersection (g.getClipBounds());
                    if (g.reduceClipRegion (area))
                    {
                        g.setColour (Colours::panel.withAlpha (0.24f));
                        g.fillRect (area);
                        g.setColour (Colours::monitor.withAlpha (0.13f));
                        for (int x = area.getX() - area.getHeight() - (area.getX() - b.getX()) % 10;
                             x < area.getRight(); x += 10)
                            g.drawLine ((float) x, (float) area.getBottom(),
                                        (float) (x + area.getHeight()), (float) area.getY());
                    }
                }
            }

            if (! audio.isAutomationMode())
                paintFades (g, *tracks[i], i);

            if (auto* mc = getExpandedClipOn (*tracks[i]))
                paintTakeLanes (g, *mc, getRowTop (i));
        }

        if (! audio.isAutomationMode())
            paintTimeSelection (g);

        // Pista Máster (tempo; sus otros carriles se pintan con la automatización)
        paintMasterRow (g);

        // Automatización (modo automatización y carriles del máster)
        for (auto& lane : getAutomationLanes())
            paintAutomationLane (g, lane);

        if (drag == Drag::autoRubber)
        {
            g.setColour (Colours::accent.withAlpha (0.15f));
            g.fillRect (autoRubber);
            g.setColour (Colours::accent);
            g.drawRect (autoRubber, 1);
        }

        if (drag == Drag::clipRubber && ! clipRubber.isEmpty() && timeSelection.tracks.isEmpty())
        {
            g.setColour (Colours::accent.withAlpha (0.10f));
            g.fillRect (clipRubber);
            g.setColour (Colours::accent.withAlpha (0.8f));
            g.drawRect (clipRubber, 1);
        }

        // Zona que se está grabando (los clips aparecen al parar)
        if (recordStartBeat >= 0.0)
        {
            auto idx = tracks.indexOf (audio.getSelectedTrack());
            auto now = edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();

            if (idx >= 0 && now > recordStartBeat)
            {
                auto x1 = beatToX (recordStartBeat), x2 = beatToX (now);
                auto r = juce::Rectangle<float> (x1, (float) getRowTop (idx) + 4.0f, x2 - x1, (float) getMainHeight() - 8.0f);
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
                        tl.getX() + 16, getRowTop (0), tl.getWidth() - 32, getMainHeight(), juce::Justification::centredLeft);
        }
    }

    paintRuler (g);

    // Cursor de reproducción
    auto beat = edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();
    lastPlayheadX = beatToX (beat);

    if (lastPlayheadX >= tl.getX() && lastPlayheadX <= tl.getRight())
    {
        g.setColour (audio.isRecording() ? Colours::record : Colours::text.withAlpha (0.85f));
        g.fillRect (juce::Rectangle<float> (std::floor (lastPlayheadX), (float) rulerHeight - 8.0f, 1.0f, (float) tl.getBottom() - rulerHeight + 8.0f));

        juce::Path tri;
        tri.addTriangle (lastPlayheadX - 5.5f, (float) rulerHeight - 9.0f, lastPlayheadX + 5.5f, (float) rulerHeight - 9.0f,
                         lastPlayheadX, (float) rulerHeight - 1.0f);
        g.fillPath (tri);
    }

    paintOverview (g);

    // Separación entre cabeceras y timeline
    g.setColour (Colours::line);
    g.drawVerticalLine (headerWidth - 1, 0.0f, (float) getHeight());
}

void TrackArea::paintRuler (juce::Graphics& g)
{
    auto tl = getTimelineBounds();
    auto ruler = juce::Rectangle<int> (tl.getX(), overviewHeight, tl.getWidth(), rulerHeight - overviewHeight);
    const int beatsPerBar = getBeatsPerBar();
    const int top = overviewHeight, cycleBottom = overviewHeight + cycleZoneHeight;

    juce::Graphics::ScopedSaveState s (g);
    g.reduceClipRegion (ruler);

    g.setColour (Colours::panel);
    g.fillRect (ruler);

    // Ciclo: una franja fina arriba de la regla
    auto cr = audio.getCycleRange();
    auto x1 = beatToX (cr.getStart().inBeats()), x2 = beatToX (cr.getEnd().inBeats());
    auto cycleRect = juce::Rectangle<float> (x1, (float) top + 3.0f, x2 - x1, 6.0f);

    if (audio.isCycleOn())
    {
        g.setColour (Colours::accent);
        g.fillRoundedRectangle (cycleRect, 2.0f);
    }
    else
    {
        // Desactivado: solo el contorno, para que no se confunda con una barra de desplazamiento
        g.setColour (Colours::accent.withAlpha (0.10f));
        g.fillRoundedRectangle (cycleRect, 2.0f);
        g.setColour (Colours::accent.withAlpha (0.4f));
        g.drawRoundedRectangle (cycleRect.reduced (0.5f), 2.0f, 1.0f);
    }

    // Números de compás y marcas (cifras de JetBrains Mono)
    g.setFont (juce::Font (Fonts::mono (10.0f)));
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
            g.setColour (bar % 4 == 0 ? Colours::outline.brighter (0.2f) : Colours::outline);
            g.drawVerticalLine ((int) x, (float) rulerHeight - 10.0f, (float) rulerHeight);

            if (bar % barStep == 0)
            {
                g.setColour (bar % 4 == 0 ? Colours::textDim : Colours::textFaint);
                g.drawText (juce::String (bar + 1), (int) x + 4, cycleBottom, 40, rulerHeight - cycleBottom - 2,
                            juce::Justification::centredLeft);
            }
        }
        else if (pixelsPerBeat >= 8.0)
        {
            g.setColour (Colours::line);
            g.drawVerticalLine ((int) x, (float) rulerHeight - 4.0f, (float) rulerHeight);
        }
    }

    g.setColour (Colours::outline);
    g.drawHorizontalLine (rulerHeight - 1, (float) tl.getX(), (float) tl.getRight());
}

juce::Range<double> TrackArea::getOverviewRange() const
{
    // Toda la canción y un poco más (al menos 32 compases)
    double end = 32.0 * getBeatsPerBar();

    for (auto* t : audio.getTracks())
        for (auto* c : t->getClips())
            end = juce::jmax (end, c->getEndBeat().inBeats() + 4.0 * getBeatsPerBar());

    return { 0.0, end };
}

void TrackArea::paintOverview (juce::Graphics& g)
{
    auto tl = getTimelineBounds();
    auto area = juce::Rectangle<int> (tl.getX(), 0, tl.getWidth(), overviewHeight);
    g.setColour (Colours::panel);
    g.fillRect (area);

    const auto range = getOverviewRange();
    const int columns = juce::jmax (1, area.getWidth() / 3);
    std::vector<float> h ((size_t) columns + 1, 0.0f);
    auto tracks = audio.getTracks();

    // Cuánto suena en cada momento: pistas con clips (las de audio pesan más), suavizado
    for (auto* t : tracks)
    {
        if (t->isMuted (false))
            continue;

        for (auto* c : t->getClips())
        {
            const double a = c->getStartBeat().inBeats(), b = c->getEndBeat().inBeats();
            const int i0 = juce::jmax (0, (int) ((a - range.getStart()) / range.getLength() * columns));
            const int i1 = juce::jmin (columns, (int) ((b - range.getStart()) / range.getLength() * columns));
            const float w = dynamic_cast<te::WaveAudioClip*> (c) != nullptr ? 1.2f : 1.0f;

            for (int i = i0; i <= i1; ++i)
                h[(size_t) i] += w;
        }
    }

    float peak = 1.0f;

    for (auto v : h)
        peak = juce::jmax (peak, v);

    juce::Path p;
    const float bottom = (float) area.getBottom() - 2.0f, maxH = (float) area.getHeight() - 6.0f;
    p.startNewSubPath ((float) area.getX(), bottom);

    for (int i = 0; i <= columns; ++i)
    {
        float v = h[(size_t) i];

        if (i > 0)          v = 0.5f * v + 0.25f * h[(size_t) i - 1];
        if (i < columns)    v += 0.25f * h[(size_t) i + 1];

        p.lineTo ((float) area.getX() + i * 3.0f, bottom - (v > 0.0f ? 3.0f + maxH * v / peak * 0.85f : 0.0f));
    }

    p.lineTo ((float) area.getRight(), bottom);
    p.closeSubPath();
    g.setColour (Colours::textDim.withAlpha (0.16f));
    g.fillPath (p);
    g.setColour (Colours::textDim.withAlpha (0.45f));
    g.strokePath (p, juce::PathStrokeType (1.0f));

    // Lo que se ve ahora en el timeline
    auto toX = [&] (double beat) { return (float) area.getX() + (float) ((beat - range.getStart()) / range.getLength() * area.getWidth()); };
    const float v1 = toX (scrollBeats), v2 = toX (xToBeat ((float) tl.getRight()));
    auto view = juce::Rectangle<float> (v1, 1.5f, juce::jmax (4.0f, v2 - v1), (float) overviewHeight - 3.0f);
    g.setColour (Colours::accent.withAlpha (0.06f));
    g.fillRoundedRectangle (view, 2.0f);
    g.setColour (Colours::accent.withAlpha (0.6f));
    g.drawRoundedRectangle (view, 2.0f, 1.0f);

    // Cursor de reproducción
    const auto play = audio.getEdit().tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats();
    g.setColour (Colours::text.withAlpha (0.7f));
    g.fillRect (toX (play), 2.0f, 1.0f, (float) overviewHeight - 4.0f);

    g.setColour (Colours::line);
    g.fillRect (area.getX(), area.getBottom() - 1, area.getWidth(), 1);
}

void TrackArea::paintClip (juce::Graphics& g, te::Clip& c, juce::Rectangle<int> b)
{
    auto tracks = audio.getTracks();
    int trackIndex = tracks.indexOf (dynamic_cast<te::AudioTrack*> (c.getTrack()));
    auto colour = c.getTrack() != nullptr ? AudioEngine::getTrackColour (*c.getTrack(), juce::jmax (0, trackIndex)) : colourForTrack (0);
    bool selected = isSelected (c);
    auto bf = b.toFloat();

    if (const int ci = (int) c.state.getProperty ("valleyColour", -1); ci >= 0)   // color propio del clip
        colour = Colours::forTrack (ci);

    if (c.isMuted())   // desactivado (tecla 0): gris
        colour = juce::Colour (0xff6a7078);

    // Como en la maqueta «Precisión»: fondo tenue del color de la pista, borde fino y cabecera
    g.setColour (colour.withAlpha (selected ? 0.22f : 0.13f));
    g.fillRoundedRectangle (bf, 4.0f);

    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clipShape;
        clipShape.addRoundedRectangle (bf, 4.0f);
        g.reduceClipRegion (clipShape);
        g.setColour (colour.withAlpha (selected ? 0.42f : 0.28f));
        g.fillRect (bf.withHeight (15.0f));
    }

    g.setColour (selected ? Colours::accent : colour.withAlpha (0.6f));
    g.drawRoundedRectangle (bf.reduced (0.5f), 4.0f, 1.0f);

    // El clip abierto en el piano roll lleva una marca ámbar abajo
    if (c.itemID == editedClip)
    {
        g.setColour (Colours::accent);
        g.fillRect (bf.removeFromBottom (3.0f).reduced (2.0f, 0.0f));
    }

    // Cabecera del clip con el nombre
    auto header = b.removeFromTop (15);
    auto* mc = asMidi (&c);
    int nameX = header.getX() + 5;

    if (const int numTakes = ClipHelpers::getNumTakes (c); numTakes > 0)
    {
        // Distintivo de carpeta de tomas: "▾ 3" (clic para desplegar)
        auto badge = juce::Rectangle<int> (header.getX() + 3, header.getY() + 2, 32, 11);
        g.setColour (Colours::background.withAlpha (0.55f));
        g.fillRoundedRectangle (badge.toFloat(), 2.0f);
        g.setColour (Colours::text);
        g.setFont (juce::Font (Fonts::mono (9.0f)));
        bool expanded = expandedClips.contains (c.itemID);
        g.drawText ((expanded ? txt ("▾ ") : txt ("▸ ")) + juce::String (numTakes),
                    badge, juce::Justification::centred);
        nameX = badge.getRight() + 5;
    }

    g.setColour (Colours::text);
    g.setFont (juce::Font (Fonts::ui (10.5f)));
    g.drawText (c.getName(), nameX, header.getY(), juce::jmax (0, header.getRight() - nameX - 4), header.getHeight(),
                juce::Justification::centredLeft, true);

    if (mc != nullptr)
        paintNotes (g, *mc, mc->getSequence(), b.reduced (2, 3), colour);
    else if (auto* wc = dynamic_cast<te::WaveAudioClip*> (&c))
        paintWaveform (g, *wc, b.reduced (1, 2), colour);

    // Bucle: una muesca en cada vuelta (como en Logic)
    if (c.isLooping())
    {
        const double len = c.getLoopLengthBeats().inBeats();

        if (len > 1.0e-3)
        {
            const double clipStart = c.getStartBeat().inBeats(), clipEnd = c.getEndBeat().inBeats();
            const double offset = clipStart - c.getContentStartBeat().inBeats();
            const auto top = (float) b.getY() - 15.0f, bottom = (float) b.getBottom();

            for (double k = clipStart - offset + len; k < clipEnd - 1.0e-6; k += len)
            {
                if (k <= clipStart + 1.0e-6)
                    continue;

                const float x = beatToX (k);
                g.setColour (Colours::background.withAlpha (0.55f));
                g.fillRect (x - 0.5f, top, 1.5f, bottom - top);
                juce::Path notch;
                notch.addTriangle (x - 4.0f, top, x + 4.0f, top, x, top + 5.0f);
                notch.addTriangle (x - 4.0f, bottom, x + 4.0f, bottom, x, bottom - 5.0f);
                g.fillPath (notch);
            }

            // Asa de bucle (arriba a la derecha)
            g.setColour (colour.withAlpha (0.9f));
            Icons::draw (g, "loop", juce::Rectangle<float> ((float) b.getRight() - 14.0f, top + 2.0f, 11.0f, 11.0f), Colours::text.withAlpha (0.8f));
        }
    }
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

    // En bucle: se dibuja cada vuelta con las notas que caen dentro del bucle
    if (clip.isLooping() && &list == &clip.getSequence() && clip.getLoopLengthBeats().inBeats() > 1.0e-3)
    {
        const double ls = clip.getLoopStartBeats().inBeats(), len = clip.getLoopLengthBeats().inBeats();

        for (double rep = contentStart; rep < clipEnd; rep += len)
            for (auto* n : notes)
            {
                const double a = n->getStartBeat().inBeats(), b = juce::jmin (n->getEndBeat().inBeats(), ls + len);

                if (a < ls || a >= ls + len)
                    continue;

                auto s1 = rep + (a - ls), s2 = rep + (b - ls);

                if (s2 <= clipStart || s1 >= clipEnd)
                    continue;

                auto x1 = beatToX (s1), x2 = beatToX (s2);
                auto y = area.getBottom() - (n->getNoteNumber() - lo + 1) * (area.getHeight() / range);
                g.fillRect (juce::Rectangle<float> (x1, y, juce::jmax (1.5f, x2 - x1 - 0.5f), noteH));
            }

        return;
    }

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

void TrackArea::paintTakeLanes (juce::Graphics& g, te::Clip& clip, int rowTop)
{
    auto tracks = audio.getTracks();
    int trackIndex = tracks.indexOf (dynamic_cast<te::AudioTrack*> (clip.getTrack()));
    auto colour = clip.getTrack() != nullptr ? AudioEngine::getTrackColour (*clip.getTrack(), juce::jmax (0, trackIndex)) : colourForTrack (0);
    const int numTakes = ClipHelpers::getNumTakes (clip);
    const int activeComp = comp::getActiveComp (clip);
    const int current = ClipHelpers::getCurrentTake (clip);
    const auto secs = activeComp >= 0 ? comp::getSections (clip) : std::vector<comp::Section>();
    const bool qs = comp::getSettings (clip).quickSwipe;

    paintCompBar (g, clip, rowTop);

    for (int i = 0; i < numTakes; ++i)
    {
        auto lane = getTakeLaneBounds (clip, rowTop, i);
        const bool isCurrent = activeComp < 0 && i == current;
        bool usedInComp = false;

        for (auto& x : secs)
            usedInComp = usedInComp || x.take == i;

        // Fondo: apagado; lo que suena de esta toma, encendido
        g.setColour (colour.withAlpha (isCurrent ? 0.42f : 0.12f));
        g.fillRoundedRectangle (lane.toFloat(), 3.0f);

        for (auto& x : secs)
            if (x.take == i)
            {
                const float x1 = juce::jmax ((float) lane.getX(), unitToX (clip, x.start));
                const float x2 = juce::jmin ((float) lane.getRight(), unitToX (clip, x.end));

                if (x2 > x1)
                {
                    g.setColour (colour.withAlpha (0.5f));
                    g.fillRect (juce::Rectangle<float> (x1, (float) lane.getY(), x2 - x1, (float) lane.getHeight()));
                    g.setColour (Colours::accent);
                    g.drawRect (juce::Rectangle<float> (x1, (float) lane.getY(), x2 - x1, (float) lane.getHeight()), 1.5f);
                }
            }

        // Recorte de la toma (Quick Swipe apagado): fuera queda tachado
        const auto trim = comp::getTakeTrim (clip, i);
        const auto range = comp::getRange (clip);

        if (trim.getStart() > range.getStart() + 1.0e-6 || trim.getEnd() < range.getEnd() - 1.0e-6)
        {
            g.setColour (Colours::background.withAlpha (0.55f));
            const float t1 = unitToX (clip, trim.getStart()), t2 = unitToX (clip, trim.getEnd());

            if (t1 > lane.getX())     g.fillRect (juce::Rectangle<float> ((float) lane.getX(), (float) lane.getY(), t1 - lane.getX(), (float) lane.getHeight()));
            if (t2 < lane.getRight()) g.fillRect (juce::Rectangle<float> (t2, (float) lane.getY(), lane.getRight() - t2, (float) lane.getHeight()));
        }

        paintTakeContent (g, clip, i, lane.withTrimmedTop (12).reduced (1, 2),
                          isCurrent || usedInComp ? colour.brighter (0.6f) : colour.withAlpha (0.55f));

        g.setColour (isCurrent ? Colours::accent : colour.withAlpha (0.5f));
        g.drawRoundedRectangle (lane.toFloat().reduced (0.5f), 3.0f, isCurrent ? 1.5f : 1.0f);

        if (! qs)
        {
            // Asas para recortar la toma
            g.setColour (Colours::text.withAlpha (0.7f));
            const float t1 = unitToX (clip, trim.getStart()), t2 = unitToX (clip, trim.getEnd());
            g.fillRect (juce::Rectangle<float> (t1, (float) lane.getY() + 4.0f, 3.0f, (float) lane.getHeight() - 8.0f));
            g.fillRect (juce::Rectangle<float> (t2 - 3.0f, (float) lane.getY() + 4.0f, 3.0f, (float) lane.getHeight() - 8.0f));
        }

        g.setColour (isCurrent || usedInComp ? Colours::text : Colours::textDim);
        g.setFont (juce::FontOptions (11.0f, isCurrent ? juce::Font::bold : juce::Font::plain));
        auto label = comp::isMidi (clip) ? txt ("Toma ") + juce::String (i + 1) : ClipHelpers::getTakeName (clip, i);
        const int lx = juce::jmax (lane.getX(), getTimelineBounds().getX()) + 5;
        g.drawText (label, lx, lane.getY() + 1, juce::jmax (60, lane.getRight() - lx - 5), 12, juce::Justification::centredLeft, true);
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

    // Pista Máster: tempo y sus carriles de automatización
    if (isInMasterArea (e.getPosition()) && e.x >= headerWidth)
    {
        if (handleTempoMouseDown (e))
            return;

        if (! e.mods.isPopupMenu())
            handleAutomationMouseDown (e);

        return;
    }

    // En modo automatización, las pistas son para dibujar la automatización
    if (audio.isAutomationMode() && ! e.mods.isPopupMenu() && e.y >= rulerHeight && handleAutomationMouseDown (e))
        return;

    if (handleFadeMouseDown (e))
        return;

    auto hit = hitTest (e.getPosition());

    // Clic derecho en el hueco de debajo de las pistas: pistas nuevas (como en Logic)
    if (e.mods.isPopupMenu() && hit.type == Hit::nothing && e.y >= rulerHeight
         && e.y >= getRowTop (audio.getTracks().size()) + getMasterHeight())
    {
        showNewTrackMenu (nullptr);
        return;
    }
    auto tracks = audio.getTracks();
    auto& tempo = audio.getEdit().tempoSequence;
    auto* const trackBefore = audio.getSelectedTrack();
    clipDrop.reset();

    if (juce::isPositiveAndBelow (hit.trackIndex, tracks.size()))
        audio.selectTrack (tracks[hit.trackIndex]);

    // Carpeta de tomas desplegada: comping
    if ((hit.type == Hit::takeLane || hit.type == Hit::compBar) && hit.clip != nullptr && handleCompMouseDown (e, hit))
        return;

    switch (hit.type)
    {
        case Hit::ruler:
        {
            auto beat = xToBeat ((float) e.x);

            if (e.y < overviewHeight)
            {
                // Vista general: centra el timeline donde se pulsa (y se puede arrastrar)
                drag = Drag::overview;
                const auto range = getOverviewRange();
                const double target = range.getStart() + (e.x - getTimelineBounds().getX()) / (double) getTimelineBounds().getWidth() * range.getLength();
                const double visible = getTimelineBounds().getWidth() / pixelsPerBeat;
                scrollBeats = juce::jmax (0.0, target - visible * 0.5);
                updateScrollBars();
                resized();
                repaint();
            }
            else if (e.y < overviewHeight + cycleZoneHeight)
            {
                auto cr = audio.getCycleRange();
                cycleAtDragStart = cr;
                dragStartBeat = beat;
                const int edge = cycleEdgeAt (e.getPosition());

                // Bordes: se estira o se encoge (a cualquier longitud); dentro: se mueve; fuera: uno nuevo
                if (edge < 0)       drag = Drag::cycleStart;
                else if (edge > 0)  drag = Drag::cycleEnd;
                else                drag = (beat >= cr.getStart().inBeats() && beat <= cr.getEnd().inBeats()) ? Drag::moveCycle : Drag::newCycle;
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
            if (hit.clip != nullptr)
            {
                audio.getEdit().getUndoManager().beginNewTransaction (txt ("Elegir toma"));
                ClipHelpers::setCurrentTake (*hit.clip, hit.takeIndex);
                selectOnly (hit.clip);
            }
            break;

        case Hit::clipBody:
        case Hit::clipStart:
        case Hit::clipEdge:
        case Hit::clipLoop:
        {
            // El clic derecho dentro del tramo marcado lo conserva (para dividirlo o unirlo desde el menú)
            if (e.mods.isPopupMenu() && ! isInTimeSelection (*hit.clip, xToBeat ((float) e.x)))
                setTimeSelection (snapBeat (xToBeat ((float) e.x)), snapBeat (xToBeat ((float) e.x)), { tracks[hit.trackIndex]->itemID });
            else if (! e.mods.isPopupMenu())
                timeSelection = {};

            if (e.mods.isShiftDown() || e.mods.isCtrlDown())
            {
                if (isSelected (*hit.clip))  selectedClips.removeFirstMatchingValue (hit.clip->itemID);
                else                         selectedClips.add (hit.clip->itemID);
            }
            else if (! isSelected (*hit.clip))
            {
                selectOnly (hit.clip);
            }

            // El editor de abajo sigue al clip pulsado (sin cambiar de pestaña)
            if (! e.mods.isShiftDown() && ! e.mods.isCtrlDown() && onClipClicked)
                onClipClicked (*hit.clip);

            if (e.mods.isPopupMenu())
            {
                showClipMenu (*hit.clip);
                break;
            }

            // Mayús + arrastrar sobre un clip: marcar un tramo de tiempo
            if (e.mods.isShiftDown() && hit.type == Hit::clipBody)
            {
                drag = Drag::clipRubber;
                clipRubber = { e.x, e.y, 0, 0 };
                dragStartBeat = xToBeat ((float) e.x);
                rubberStartSelection = selectedClips;
                break;
            }

            drag = hit.type == Hit::clipEdge ? Drag::resizeClips : hit.type == Hit::clipLoop ? Drag::loopClips
                 : hit.type == Hit::clipStart ? Drag::trimStart : Drag::moveClips;
            loopStarted = false;
            dragStartBeat = xToBeat ((float) e.x);
            dragStartTrack = hit.trackIndex;
            dragOriginals.clear();

            for (auto* c : getSelectedClips())
                dragOriginals.add ({ c->itemID, fades::getLogicalRange (*c).getStart().inBeats(), fades::getLogicalRange (*c).getEnd().inBeats(),
                                     tracks.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack())) });

            audio.getEdit().getUndoManager().beginNewTransaction (drag == Drag::resizeClips || drag == Drag::trimStart ? txt ("Cambiar duración")
                                                                  : drag == Drag::loopClips ? txt ("Bucle del clip")
                                                                                            : txt ("Mover clips"));

            if (drag == Drag::moveClips)
                prepareClipDrop (*hit.clip, trackBefore);
            break;
        }

        case Hit::emptyTrack:
            timeSelection = {};

            if (! e.mods.isShiftDown() && ! e.mods.isCtrlDown())
                selectOnly (nullptr);

            // Arrastrar en vacío: recuadro para seleccionar varios clips
            if (! e.mods.isPopupMenu())
            {
                drag = Drag::clipRubber;
                clipRubber = { e.x, e.y, 0, 0 };
                dragStartBeat = xToBeat ((float) e.x);
                rubberStartSelection = selectedClips;
            }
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

    if (drag == Drag::compSwipe || drag == Drag::compBoundary || drag == Drag::compSection
         || drag == Drag::takeTrimStart || drag == Drag::takeTrimEnd)
    {
        handleCompDrag (e);
        return;
    }

    if (drag == Drag::tempoPoint)
    {
        handleTempoDrag (e);
        return;
    }

    if (drag == Drag::fade)
    {
        handleFadeDrag (e);
        repaint();
        return;
    }

    // Encima de un instrumento que admite audio, el clip no se mueve: se le da a él
    if (drag == Drag::moveClips && handleClipDrop (e))
    {
        repaint();
        return;
    }

    if (dragMoved && (drag == Drag::moveClips || drag == Drag::resizeClips || drag == Drag::loopClips || drag == Drag::trimStart))
        beginClipEdit();

    switch (drag)
    {
        case Drag::autoCurve:
        {
            auto lanes = getAutomationLanes();

            if (juce::isPositiveAndBelow (dragLane, lanes.size()))
            {
                auto& lane = lanes.getReference (dragLane);
                auto& curve = lane.param->getCurve();

                if (AutomationCurves::canBend (curve, curveIndex))
                {
                    const auto dyUp = (float) (curveStartY - e.y) / (float) juce::jmax (1, lane.area.getHeight());
                    curve.setCurveValue (curveIndex, AutomationCurves::bend (curve, curveIndex, curveStart, dyUp), &edit.getUndoManager());
                }
            }
            break;
        }

        case Drag::autoPoints:
        {
            auto lanes = getAutomationLanes();

            if (! juce::isPositiveAndBelow (dragLane, lanes.size()) || movingPoints.empty())
                break;

            auto& lane = lanes.getReference (dragLane);
            auto& curve = lane.param->getCurve();
            auto* um = &edit.getUndoManager();

            // Desplazamiento en tiempo (ajustado a la rejilla, Ctrl: libre) y en valor
            auto startBeat = xToBeat ((float) autoDragStart.x);
            auto deltaBeats = snapBeat (beat - startBeat + 10000.0, allowSnap) - 10000.0;
            auto deltaValue = autoYToValue (*lane.param, (float) e.y, lane.area) - autoYToValue (*lane.param, (float) autoDragStart.y, lane.area);

            if (std::abs (e.x - autoDragStart.x) < 4)   deltaBeats = 0.0;   // arrastre vertical: solo valor

            // Se quitan los puntos en su posición actual y se vuelven a poner en la nueva
            std::vector<SelPoint> updated;
            auto range = lane.param->getValueRange();

            for (auto& m : movingPoints)
            {
                for (int i = curve.getNumPoints(); --i >= 0;)
                    if (std::abs (curve.getPointTime (i).inSeconds() - m.time) < 1.0e-6)
                        curve.removePoint (i, um);
            }

            // Valores de origen: los de la selección al empezar a arrastrar
            for (auto& s : selectedPoints)
            {
                if (s.param != lane.param)
                    continue;

                auto newBeat = juce::jmax (0.0, tempo.toBeats (te::TimePosition::fromSeconds (s.time)).inBeats() + deltaBeats);
                auto newTime = tempo.toTime (te::BeatPosition::fromBeats (newBeat));
                auto newValue = juce::jlimit (range.getStart(), range.getEnd(), s.value + deltaValue);
                curve.addPoint (newTime, newValue, s.curve, um);   // la curva del tramo viaja con el punto
                updated.push_back ({ lane.param, newTime.inSeconds(), newValue, s.curve });
            }

            movingPoints = updated;
            break;
        }

        case Drag::autoRubber:
        {
            autoRubber = juce::Rectangle<int> (autoDragStart, e.getPosition());

            for (auto& lane : getAutomationLanes())
            {
                auto& curve = lane.param->getCurve();

                for (int i = 0; i < curve.getNumPoints(); ++i)
                {
                    auto time = curve.getPointTime (i);
                    juce::Point<float> pt (beatToX (tempo.toBeats (time).inBeats()),
                                           autoValueToY (*lane.param, curve.getPointValue (i), lane.area));

                    if (autoRubber.toFloat().contains (pt) && ! isPointSelected (lane.param, time.inSeconds()))
                        selectedPoints.add ({ lane.param, time.inSeconds(), curve.getPointValue (i), curve.getPointCurve (i) });
                }
            }
            break;
        }

        case Drag::scrub:
            audio.getTransport().setPosition (tempo.toTime (te::BeatPosition::fromBeats (snapBeat (beat, ! e.mods.isAltDown()))));
            break;

        case Drag::overview:
        {
            const auto range = getOverviewRange();
            const double target = range.getStart() + (e.x - getTimelineBounds().getX()) / (double) getTimelineBounds().getWidth() * range.getLength();
            const double visible = getTimelineBounds().getWidth() / pixelsPerBeat;
            scrollBeats = juce::jmax (0.0, target - visible * 0.5);
            updateScrollBars();
            resized();
            repaint();
            break;
        }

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

        case Drag::cycleStart:
        case Drag::cycleEnd:
        {
            if (! dragMoved)
                break;

            // Longitud mínima: una división de la rejilla (con Alt, libre hasta 1/64 de tiempo)
            const double minLen = allowSnap ? getSnapSize() : 1.0 / 64.0;
            const double b = snapBeat (beat, allowSnap);
            auto s0 = cycleAtDragStart.getStart().inBeats(), e0 = cycleAtDragStart.getEnd().inBeats();

            if (drag == Drag::cycleStart)  s0 = juce::jlimit (0.0, e0 - minLen, b);
            else                           e0 = juce::jmax (s0 + minLen, b);

            audio.setCycleRange ({ te::BeatPosition::fromBeats (s0), te::BeatPosition::fromBeats (e0) });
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
                std::map<te::EditItemID, te::EditItemID> copies;

                for (auto& o : dragOriginals)
                {
                    if (auto* c = findClip (o.id))
                    {
                        if (auto copy = te::duplicateClip (*c))
                        {
                            copies[o.id] = copy->itemID;
                            o.id = copy->itemID;
                            selectedClips.add (copy->itemID);
                        }
                    }
                }

                clipsCopied (copies);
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

                    if (target != nullptr && c->getClipTrack() != target && ! AudioEngine::isBusTrack (*target))   // Aux y stacks no llevan clips
                        c->moveTo (*target);
                }
            }
            break;
        }

        case Drag::loopClips:
        {
            if (! dragMoved)
                break;

            // La primera vez, los clips pasan a repetirse (su contenido de ahora es el bucle)
            if (! loopStarted)
            {
                loopStarted = true;

                for (auto& o : dragOriginals)
                    if (auto* c = findClip (o.id))
                        makeClipLoop (*c);
            }

            auto delta = snapBeat (beat - dragStartBeat + 10000.0, allowSnap) - 10000.0;
            auto minLength = allowSnap ? getSnapSize() : 0.1;

            for (auto& o : dragOriginals)
                if (auto* c = findClip (o.id))
                    c->setEnd (tempo.toTime (te::BeatPosition::fromBeats (juce::jmax (o.startBeat + minLength, o.endBeat + delta))), true);
            break;
        }

        case Drag::clipRubber:
        {
            if (! dragMoved)
                break;

            clipRubber = juce::Rectangle<int> (e.getMouseDownPosition(), e.getPosition());
            clipRubber.setSize (juce::jmax (1, clipRubber.getWidth()), juce::jmax (1, clipRubber.getHeight()));
            updateRubberTimeSelection (e.getPosition());
            selectedClips = rubberStartSelection;
            auto all = audio.getTracks();

            for (int ti = 0; ti < all.size(); ++ti)
                if (! audio.isHiddenInArrange (*all[ti]))
                    for (auto* c : all[ti]->getClips())
                        if (getClipBounds (*c, ti).intersects (clipRubber) && ! selectedClips.contains (c->itemID))
                            selectedClips.add (c->itemID);
            break;
        }

        case Drag::trimStart:
        {
            if (! dragMoved)
                break;

            const auto delta = snapBeat (beat - dragStartBeat + 10000.0, allowSnap) - 10000.0;
            const double minLength = allowSnap ? getSnapSize() : 0.1;

            for (auto& o : dragOriginals)
                if (auto* c = findClip (o.id); c != nullptr && ClipHelpers::getNumTakes (*c) == 0)
                    fades::trimStart (*c, te::BeatPosition::fromBeats (juce::jmin (o.startBeat + delta, juce::jmax (o.startBeat, o.endBeat - minLength))));
            break;
        }

        case Drag::resizeClips:
        {
            if (! dragMoved)
                break;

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

void TrackArea::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Drag::tempoPoint)
    {
        drag = Drag::none;
        tempoDragIndex = -1;
        repaint();
        return;
    }

    if (drag == Drag::compSwipe || drag == Drag::compBoundary || drag == Drag::compSection
         || drag == Drag::takeTrimStart || drag == Drag::takeTrimEnd)
    {
        handleCompMouseUp (e);
        drag = Drag::none;
        resized();
        repaint();
        return;
    }

    if (drag == Drag::fade)
    {
        drag = Drag::none;
        fades::setEditing (false);
        repaint();
        return;
    }

    if (drag == Drag::clipRubber)
    {
        // Clic en vacío: marca el punto (con Mayús sobre un clip, solo cambia la selección)
        if (! dragMoved && ! e.mods.isShiftDown() && ! e.mods.isCtrlDown())
            if (auto* t = audio.getTracks()[getTrackIndexAt (e.y)])
                setTimeSelection (snapBeat (dragStartBeat), snapBeat (dragStartBeat), { t->itemID });

        drag = Drag::none;
        clipRubber = {};
        repaint();
        return;
    }

    if (drag == Drag::moveClips && finishClipDrop (e))
    {
        drag = Drag::none;
        dragOriginals.clear();
        resized();
        repaint();
        return;
    }

    // Automatización: clic sin arrastrar en vacío = punto nuevo
    if (drag == Drag::autoRubber && ! dragMoved)
    {
        auto lanes = getAutomationLanes();

        if (juce::isPositiveAndBelow (dragLane, lanes.size()))
        {
            auto& lane = lanes.getReference (dragLane);
            auto& tempo = audio.getEdit().tempoSequence;
            auto beat = snapBeat (xToBeat ((float) e.x), ! e.mods.isCtrlDown());
            auto time = tempo.toTime (te::BeatPosition::fromBeats (beat));
            auto value = autoYToValue (*lane.param, (float) e.y, lane.area);

            audio.getEdit().getUndoManager().beginNewTransaction (txt ("Añadir punto de automatización"));
            lane.param->getCurve().addPoint (time, value, AutomationCurves::startingCurve (*lane.param), &audio.getEdit().getUndoManager());
            selectedPoints.clear();
            selectedPoints.add ({ lane.param, time.inSeconds(), value, AutomationCurves::startingCurve (*lane.param) });

            for (auto* h : headers)
                h->refreshParams();   // el ● del selector
        }
    }

    if (drag == Drag::autoPoints)
    {
        // La selección queda en las posiciones nuevas
        selectedPoints.removeIf ([this] (auto& s) { return ! movingPoints.empty() && s.param == movingPoints.front().param; });

        for (auto& m : movingPoints)
            selectedPoints.add (m);

        movingPoints.clear();
    }

    if (drag == Drag::autoPoints || drag == Drag::autoRubber || drag == Drag::autoCurve)
    {
        drag = Drag::none;
        dragLane = -1;
        repaint();
        return;
    }

    // Clic sin arrastrar sobre el ciclo: lo activa o desactiva (como en Logic)
    if (drag == Drag::moveCycle && ! dragMoved)
        audio.setCycleOn (! audio.isCycleOn());

    // Clic sin arrastrar en un clip: marca el punto donde lo dividiría Ctrl+E
    if (drag == Drag::moveClips && ! dragMoved && ! e.mods.isShiftDown() && ! e.mods.isCtrlDown())
        if (auto* t = audio.getTracks()[dragStartTrack])
            setTimeSelection (snapBeat (dragStartBeat), snapBeat (dragStartBeat), { t->itemID });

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

    endClipEdit (drag != Drag::moveClips);
    drag = Drag::none;
    dragOriginals.clear();
    resized();
    repaint();
}

int TrackArea::cycleEdgeAt (juce::Point<int> p) const
{
    if (p.y < overviewHeight || p.y >= overviewHeight + cycleZoneHeight)
        return 0;

    auto cr = audio.getCycleRange();
    const float x1 = beatToX (cr.getStart().inBeats()), x2 = beatToX (cr.getEnd().inBeats());
    const float grab = juce::jmin (6.0f, (x2 - x1) / 3.0f);   // ciclos muy cortos: el centro sigue sirviendo para moverlo

    if (std::abs ((float) p.x - x1) <= grab)  return -1;
    if (std::abs ((float) p.x - x2) <= grab)  return 1;
    return 0;
}

void TrackArea::mouseMove (const juce::MouseEvent& e)
{
    auto hit = hitTest (e.getPosition());
    updateFadeHover (e.getPosition());

    if (hoverFade.kind != FadeHandle::none)
    {
        setMouseCursor (hoverFade.kind == FadeHandle::curve ? juce::MouseCursor::UpDownLeftRightResizeCursor
                                                            : juce::MouseCursor::LeftRightResizeCursor);
        return;
    }

    if (hit.type == Hit::ruler && cycleEdgeAt (e.getPosition()) != 0)
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (hit.type == Hit::clipEdge || hit.type == Hit::clipStart)    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    else if (hit.type == Hit::clipLoop)                                  setMouseCursor (getLoopCursor());
    else if (hit.type == Hit::takeLane || hit.type == Hit::compBar)
    {
        auto hint = compCursorHint (hit, e.getPosition());
        setMouseCursor (hint == "edge" ? juce::MouseCursor::LeftRightResizeCursor
                      : hint == "move" ? juce::MouseCursor::DraggingHandCursor
                      : hint == "swipe" ? juce::MouseCursor::IBeamCursor
                                        : juce::MouseCursor::PointingHandCursor);
    }
    else if (hit.type == Hit::takeBadge) setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else                                                            setMouseCursor (juce::MouseCursor::NormalCursor);
}

void TrackArea::mouseDoubleClick (const juce::MouseEvent& e)
{
    // Doble clic en un asa de fundido: en la de la curva, recta otra vez (y nunca abre el clip)
    if (const auto h = fadeHandleAt (e.getPosition()); h.kind != FadeHandle::none)
    {
        if (auto* c = getFadeClip (h); c != nullptr && h.kind == FadeHandle::curve)
        {
            audio.getEdit().getUndoManager().beginNewTransaction (txt ("Forma del fundido"));
            fades::setCurve (*c, h.side, te::AudioFadeCurve::linear);
            repaint();
        }

        return;
    }

    // Doble clic en un punto de tempo: escribir el BPM exacto
    for (auto& ml : getMasterLanes())
        if (ml.id == "tempo" && ml.area.expanded (0, 4).contains (e.getPosition()))
        {
            const int i = tempoPointAt (ml.area, e.getPosition());

            if (i >= 0)
                editTempoPointValue (i);

            return;
        }

    if (! audio.isAutomationMode())
    {
        auto hit = hitTest (e.getPosition());

        if (hit.type == Hit::takeLane && hit.clip != nullptr)
        {
            mouseDoubleClickOnTake (*hit.clip, hit.takeIndex);
            return;
        }

        if (hit.type == Hit::compBar)
            return;

        // Doble clic en el nombre del clip (su franja de arriba): renombrar
        if ((hit.type == Hit::clipBody || hit.type == Hit::clipLoop) && hit.clip != nullptr
             && e.y < getClipBounds (*hit.clip, hit.trackIndex).getY() + 15)
        {
            renameClip (*hit.clip);
            return;
        }
    }

    if (audio.isAutomationMode() || isInMasterArea (e.getPosition()))
    {
        auto lanes = getAutomationLanes();
        auto li = laneAt (e.getPosition());

        if (li >= 0)
        {
            auto& lane = lanes.getReference (li);
            auto pi = autoPointAt (lane, e.getPosition());

            if (pi >= 0)
            {
                audio.getEdit().getUndoManager().beginNewTransaction (txt ("Borrar punto de automatización"));
                lane.param->getCurve().removePoint (pi, &audio.getEdit().getUndoManager());
                selectedPoints.clear();
                repaint();
            }
            else if (e.mods.isAltDown())
            {
                // Alt + doble clic en un tramo: recto otra vez
                auto t = audio.getEdit().tempoSequence.toTime (te::BeatPosition::fromBeats (xToBeat ((float) e.x)));
                auto seg = AutomationCurves::segmentAt (lane.param->getCurve(), t);

                if (seg >= 0)
                {
                    audio.getEdit().getUndoManager().beginNewTransaction (txt ("Enderezar automatización"));
                    lane.param->getCurve().setCurveValue (seg, 0.0f, &audio.getEdit().getUndoManager());
                    repaint();
                }
            }

            return;   // en modo automatización, el doble clic no abre clips
        }
    }

    auto hit = hitTest (e.getPosition());

    if (hit.type == Hit::emptyTrack && hit.trackIndex >= 0)
        createClipAt (hit.trackIndex, xToBeat ((float) e.x));
    else if (hit.type == Hit::clipBody && hit.clip != nullptr
              && e.y < getClipBounds (*hit.clip, hit.trackIndex).getY() + 18)
        showRenameEditor (*hit.clip, getClipBounds (*hit.clip, hit.trackIndex).removeFromTop (18));   // doble clic en el nombre: renombrar
    else if ((hit.type == Hit::clipBody || hit.type == Hit::clipStart || hit.type == Hit::clipEdge || hit.type == Hit::clipLoop) && asMidi (hit.clip) != nullptr && onClipDoubleClicked)
        onClipDoubleClicked (*asMidi (hit.clip));
    else if ((hit.type == Hit::clipBody || hit.type == Hit::clipStart || hit.type == Hit::clipEdge || hit.type == Hit::clipLoop) && onAudioClipDoubleClicked)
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

    // Alt + rueda: alto de las pistas
    if (e.mods.isAltDown())
    {
        zoomVertical (w.deltaY > 0 ? 1.12 : 1.0 / 1.12);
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
    return getFileThumbnail (clip.getAudioFile().getFile());
}

te::SmartThumbnail* TrackArea::getFileThumbnail (const juce::File& f)
{
    auto& t = thumbnails[f.getFullPathName()];

    if (t == nullptr)
        t = std::make_unique<te::SmartThumbnail> (audio.getEngine(), te::AudioFile (audio.getEngine(), f), *this, &audio.getEdit());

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

    // Como en Ableton: el audio nuevo recorta el que tapa
    fades::addEdgeFades (edit, fades::trimOverlapped (*target, getSelectedClips()));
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

    if (! juce::isPositiveAndBelow (trackIndex, tracks.size()) || AudioEngine::isBusTrack (*tracks[trackIndex]))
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
    beginClipEdit();

    for (auto* c : clips)
    {
        // Con el clip se va su automatización
        if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
            audio.removeAutomation (*t, c->getEditBeatRange());

        c->removeFromParent();
    }

    selectedClips.clear();
    endClipEdit (false);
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
        firstBeat = juce::jmin (firstBeat, fades::getLogicalRange (*c).getStart().inBeats());
        firstTrack = juce::jmin (firstTrack, tracks.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack())));
    }

    clipboard.clear();
    clipboardPairs = fades::findPairs (clips, true);

    for (auto* c : clips)
        clipboard.push_back ({ te::ClipCopy::fromClip (*c),
                               fades::getLogicalRange (*c).getStart().inBeats() - firstBeat,
                               tracks.indexOf (dynamic_cast<te::AudioTrack*> (c->getTrack())) - firstTrack,
                               c->getTrack()->itemID, fades::getLogicalRange (*c), c->itemID });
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
    beginClipEdit();
    std::map<te::EditItemID, te::EditItemID> copies;

    for (auto& item : clipboard)
    {
        auto* track = tracks[juce::jlimit (0, tracks.size() - 1, baseTrack + item.trackOffset)];

        if (auto* c = te::insertClipCopy (*track, item.copy.withNewItemID (edit)))
        {
            auto newStart = baseBeat + item.beatOffset;
            fades::detachCopy (*c);
            copies[item.sourceClip] = c->itemID;
            c->setStart (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (newStart)), false, true);
            selectedClips.add (c->itemID);

            if (auto* source = findTrack (item.sourceTrack))
                audio.transferAutomation (*source, item.sourceRange, *track,
                                          newStart - item.sourceRange.getStart().inBeats(), true);
        }
    }

    editPairs = clipboardPairs;   // los crossfades entre los clips copiados, ahora entre los pegados

    for (auto& p : editPairs)
    {
        p.left = copies[p.left];
        p.right = copies[p.right];
    }

    endClipEdit (false);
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
        first = juce::jmin (first, fades::getLogicalRange (*c).getStart().inBeats());
        last = juce::jmax (last, fades::getLogicalRange (*c).getEnd().inBeats());
    }

    // La copia va justo detrás, ajustada a la rejilla
    auto offset = std::ceil ((last - first) / getSnapSize() - 1.0e-6) * getSnapSize();

    edit.getUndoManager().beginNewTransaction (txt ("Duplicar"));
    beginClipEdit();
    selectedClips.clear();
    std::map<te::EditItemID, te::EditItemID> copies;

    for (auto* c : clips)
    {
        if (auto copy = te::duplicateClip (*c))
        {
            copy->setStart (edit.tempoSequence.toTime (te::BeatPosition::fromBeats (c->getStartBeat().inBeats() + offset)), false, true);
            selectedClips.add (copy->itemID);
            copies[c->itemID] = copy->itemID;

            if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                audio.transferAutomation (*t, c->getEditBeatRange(), *t, offset, true);
        }
    }

    clipsCopied (copies);
    endClipEdit (false);
    updateScrollBars();
    repaint();
}

void TrackArea::showClipMenu (te::Clip& clip)
{
    bool hasTakes = ClipHelpers::getNumTakes (clip) > 0;
    auto id = clip.itemID;

    // El clic derecho actúa sobre el clip pulsado (y los que ya estuvieran seleccionados con él)
    if (! isSelected (clip))
        selectOnly (&clip);

    juce::PopupMenu m;
    m.addItem (1, txt ("Copiar\tCtrl+C"));
    m.addItem (2, txt ("Duplicar\tCtrl+D"));
    m.addItem (3, txt ("Borrar\tSupr"));
    m.addSeparator();
    m.addItem (6, getSelectedClips().size() > 1 ? txt ("Bounce in situ de los clips seleccionados…")
                                                : txt ("Bounce in situ del clip…"));
    m.addItem (12, timeSelection.isRange() ? txt ("Dividir en los bordes de la selección\tCtrl+E") : txt ("Dividir aquí\tCtrl+E"), ! hasTakes);
    m.addItem (11, txt ("Dividir en el cursor\tCtrl+T"), ! hasTakes);
    m.addItem (7, timeSelection.isRange() ? txt ("Unir la selección en un clip\tCtrl+J") : txt ("Unir en un clip\tCtrl+J"), canJoin());
    m.addSeparator();
    m.addItem (8, clip.isMuted() ? txt ("Activar el clip\t0") : txt ("Desactivar el clip\t0"));
    addFadeMenuItems (m, clip);
    m.addItem (10, txt ("Renombrar…"));

    {
        juce::PopupMenu colours;
        static const char* names[] = { "Pizarra", "Musgo", "Arcilla", "Ámbar", "Cielo", "Roca" };
        const int current = (int) clip.state.getProperty ("valleyColour", -1);

        for (int ci = 0; ci < 6; ++ci)
            colours.addColouredItem (40 + ci, txt (names[ci]), Colours::forTrack (ci), true, current == ci);

        colours.addSeparator();
        colours.addItem (46, txt ("El de la pista"), true, current < 0);
        m.addSubMenu (txt ("Color"), colours);
    }

    if (clip.isLooping())
        m.addItem (9, txt ("Quitar el bucle"));

    if (hasTakes)
    {
        m.addSeparator();
        m.addItem (4, expandedClips.contains (id) ? txt ("Plegar tomas") : txt ("Desplegar tomas"));
        juce::PopupMenu folder;
        addCompMenuItems (folder, clip, ClipHelpers::getCurrentTake (clip), 1000);
        m.addSubMenu (txt ("Carpeta de tomas"), folder);
    }

    const int currentTake = ClipHelpers::getCurrentTake (clip);

    m.showMenuAsync (juce::PopupMenu::Options(), [this, id, currentTake] (int r)
    {
        auto* c = findClip (id);

        if (c == nullptr)
            return;

        if (r >= 1000)
        {
            handleCompMenuResult (r, id, currentTake, 1000);
            return;
        }

        if (handleFadeMenu (r))
            return;

        switch (r)
        {
            case 1: copySelected(); break;
            case 2: duplicateSelected(); break;
            case 3: deleteSelected(); break;
            case 4: toggleExpanded (*c); break;
            case 6:
                if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
                    showBounceDialog (*t);
                break;
            case 7: joinSelectedClips(); break;
            case 10: renameClip (*c); break;
            case 11: splitAtPlayhead(); break;
            case 12: splitAtSelection(); break;
            case 40: case 41: case 42: case 43: case 44: case 45: case 46:
                audio.getEdit().getUndoManager().beginNewTransaction (txt ("Color del clip"));

                for (auto* sc : getSelectedClips())
                {
                    if (r == 46)  sc->state.removeProperty ("valleyColour", &audio.getEdit().getUndoManager());
                    else          sc->state.setProperty ("valleyColour", r - 40, &audio.getEdit().getUndoManager());
                }

                repaint();
                break;
            case 8: toggleSelectedClipsActive(); break;
            case 9:
                audio.getEdit().getUndoManager().beginNewTransaction (txt ("Quitar el bucle"));
                beginClipEdit();

                for (auto* sc : getSelectedClips())
                    if (sc->isLooping())
                        sc->disableLooping();

                endClipEdit (true);

                repaint();
                break;
            case 5:
                {
                    audio.getEdit().getUndoManager().beginNewTransaction (txt ("Aplanar tomas"));
                    ClipHelpers::keepOnlyCurrentTake (*c);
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

    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) && selectedTempoPoint > 0)
    {
        audio.getEdit().getUndoManager().beginNewTransaction (txt ("Borrar cambio de tempo"));
        audio.removeTempoPoint (selectedTempoPoint);
        selectedTempoPoint = -1;
        repaint();
        return true;
    }

    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) && ! selectedPoints.isEmpty()
         && (audio.isAutomationMode() || audio.isMasterTrackShown()))
    {
        deleteSelectedPoints();
        return true;
    }

    // Con un asa de fundido elegida, Supr quita ese fundido (no el clip)
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey) && getFadeClip (selectedFade) != nullptr)
    {
        resetFade (selectedFade);
        return true;
    }

    if (key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)   { deleteSelected(); return true; }

    if (key == juce::KeyPress::escapeKey && trackDrag.has_value() && trackDrag->active)   // cancela el arrastre de pistas
    {
        trackDrag.reset();
        repaint();
        return true;
    }

    if (key == juce::KeyPress::escapeKey)                                          { selectedFade = {}; timeSelection = {}; selectOnly (nullptr); return true; }

    if (cmd && key.getModifiers().isAltDown() && code == 'F' && ! getSelectedClips().isEmpty())
    {
        createFadesForSelection();
        return true;
    }

    if (cmd && code == 'T')   { splitAtPlayhead(); return true; }
    if (cmd && ! key.getModifiers().isShiftDown() && code == 'E')   { splitAtSelection(); return true; }
    if (cmd && code == 'C')   { copySelected(); return true; }
    if (cmd && code == 'V')   { paste(); return true; }
    // 0: activar o desactivar los clips seleccionados (como en Ableton); Ctrl+J: unirlos
    if (! cmd && key.getKeyCode() == '0' && ! selectedClips.isEmpty())
    {
        toggleSelectedClipsActive();
        return true;
    }

    // Zoom (como en Logic) y nudge (Alt + flechas)
    if (cmd && key.isKeyCode (juce::KeyPress::rightKey))  { zoomHorizontal (1.25); return true; }
    if (cmd && key.isKeyCode (juce::KeyPress::leftKey))   { zoomHorizontal (1.0 / 1.25); return true; }
    if (cmd && key.isKeyCode (juce::KeyPress::downKey))   { zoomVertical (1.2); return true; }
    if (cmd && key.isKeyCode (juce::KeyPress::upKey))     { zoomVertical (1.0 / 1.2); return true; }

    if (key.getModifiers().isAltDown() && ! selectedClips.isEmpty()
         && (key.isKeyCode (juce::KeyPress::leftKey) || key.isKeyCode (juce::KeyPress::rightKey)))
    {
        nudgeSelected (key.isKeyCode (juce::KeyPress::rightKey) ? 1 : -1);
        return true;
    }

    if (cmd && code == 'J' && canJoin())
    {
        joinSelectedClips();
        return true;
    }

    if (cmd && key.getModifiers().isShiftDown() && code == 'D')
    {
        if (auto* t = audio.getSelectedTrack())
            if (AudioEngine::getTrackKind (*t) != AudioEngine::TrackKind::stack)
                audio.duplicateTrack (*t, true);

        return true;
    }

    if (cmd && code == 'D')   { duplicateSelected(); return true; }

    if (cmd && code == 'A')
    {
        timeSelection = {};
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

    autoScrollTrackDrag();
    updateClipDrop();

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
    for (auto* h : headers)
        h->syncFromModel();

    syncMasterHeader();

    {
        bool anySolo = false, anyMute = false, anyArm = false;

        for (auto* t : audio.getTracks())
        {
            anySolo = anySolo || t->isSolo (false);
            anyMute = anyMute || t->isMuted (false);
            anyArm  = anyArm  || AudioEngine::isTrackArmed (*t);
        }

        clearSoloButton.setToggleState (anySolo, juce::dontSendNotification);
        clearMuteButton.setToggleState (anyMute, juce::dontSendNotification);
        clearArmButton.setToggleState (anyArm, juce::dontSendNotification);
    }

    // Mientras se graba automatización, la curva cambia sola
    if (audio.isAutomationMode() && audio.getTransport().isPlaying())
        repaint();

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

//==============================================================================
void TrackArea::toggleFreeze (AudioEngine& audio, te::Track& track)
{
    const bool freeze = ! AudioEngine::isFrozen (track);
    const auto name = track.getName();

    juce::MouseCursor::showWaitCursor();
    const auto error = audio.setFrozen (track, freeze);
    juce::MouseCursor::hideWaitCursor();

    if (error.isNotEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon,
                                                freeze ? txt ("Congelar pista") : txt ("Descongelar pista"), error,
                                                {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));

    if (audio.onTracksChanged)
        audio.onTracksChanged();
}

}
