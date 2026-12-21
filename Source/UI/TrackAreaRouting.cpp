// Menús de enrutado en las cabeceras de pista (como en Logic): salida, entrada, envíos,
// grupos de mezcla, Track Stacks y bounce in situ.
#include "TrackArea.h"

namespace valley
{
namespace
{
    enum
    {
        outMaster = 100, outBus = 101, outNewBus = 140,
        inCard = 200, inTrack = 201,
        sendBus = 300, sendNewBus = 340,
        groupBase = 400,
        stackCreate = 500, stackLeave = 501, stackDissolve = 502, stackJoin = 510,
        bounce = 600
    };

    /** Pistas que se pueden usar como entrada (los Aux primero: son los buses). */
    juce::Array<te::AudioTrack*> inputCandidates (AudioEngine& audio, te::AudioTrack& t)
    {
        juce::Array<te::AudioTrack*> list;

        for (auto* o : audio.getTracks())
            if (o != &t && AudioEngine::getTrackKind (*o) == AudioEngine::TrackKind::aux)
                list.add (o);

        for (auto* o : audio.getTracks())
            if (o != &t && AudioEngine::getTrackKind (*o) != AudioEngine::TrackKind::aux)
                list.add (o);

        return list;
    }

    juce::Array<te::AudioTrack*> stacks (AudioEngine& audio)
    {
        juce::Array<te::AudioTrack*> list;

        for (auto* o : audio.getTracks())
            if (AudioEngine::getTrackKind (*o) == AudioEngine::TrackKind::stack)
                list.add (o);

        return list;
    }

    /** Buses que existen o se usan, más el primero libre. */
    juce::Array<int> busesInUse (AudioEngine& audio)
    {
        juce::Array<int> buses;

        for (int b = 0; b < AudioEngine::maxBuses; ++b)
        {
            bool used = audio.getAuxTrack (b) != nullptr;

            for (auto* t : audio.getTracks())
                for (auto* s : AudioEngine::getSends (*t))
                    used = used || s->getBusNumber() == b;

            if (used)
                buses.add (b);
        }

        return buses;
    }
}

void TrackArea::addRoutingMenuItems (juce::PopupMenu& m, te::AudioTrack& t)
{
    const auto kind = AudioEngine::getTrackKind (t);
    auto* dest = AudioEngine::getTrackDestination (t);
    const auto buses = busesInUse (audio);

    // Salida
    juce::PopupMenu out;
    out.addItem (outMaster, txt ("Máster"), true, dest == nullptr);

    for (int b : buses)
    {
        auto* aux = audio.getAuxTrack (b);
        out.addItem (outBus + b, audio.getBusName (b) + (aux != nullptr ? txt ("  (") + aux->getName() + ")" : juce::String()),
                     aux != &t, aux != nullptr && dest == aux);
    }

    out.addItem (outNewBus, txt ("Bus nuevo"));

    if (auto* stack = audio.getStackOf (t))
        out.addItem (outNewBus + 1, txt ("Ahora va a su Track Stack: ") + stack->getName(), false, true);

    m.addSubMenu (txt ("Salida"), out);

    // Entrada (solo pistas de audio): la tarjeta o la salida de un bus / otra pista
    if (kind == AudioEngine::TrackKind::audio)
    {
        juce::PopupMenu in;
        auto* src = audio.getTrackInputSource (t);
        in.addItem (inCard, txt ("Tarjeta de audio (la entrada elegida en Grabación)"), true, src == nullptr);
        in.addSeparator();

        auto cands = inputCandidates (audio, t);

        for (int i = 0; i < cands.size(); ++i)
        {
            auto* c = cands[i];
            auto label = AudioEngine::getTrackKind (*c) == AudioEngine::TrackKind::aux
                           ? audio.getBusName (AudioEngine::getAuxBus (*c)) + txt (" (") + c->getName() + ")"
                           : txt ("Salida de «") + c->getName() + txt ("»");
            in.addItem (inTrack + i, label, true, src == c);
        }

        m.addSubMenu (txt ("Entrada para grabar"), in);
    }

    // Envíos (también desde un Aux a otro bus)
    {
        juce::PopupMenu sends;

        for (int b : buses)
            if (audio.getAuxTrack (b) != &t)
                sends.addItem (sendBus + b, audio.getBusName (b));

        sends.addItem (sendNewBus, txt ("Bus nuevo"));
        m.addSubMenu (txt ("Añadir envío"), sends);
    }

    // Grupo de mezcla
    juce::PopupMenu groups;
    const int g = AudioEngine::getMixGroup (t);
    groups.addItem (groupBase, txt ("Ninguno"), true, g == 0);

    for (int i = 1; i <= AudioEngine::maxMixGroups; ++i)
        groups.addItem (groupBase + i, txt ("Grupo ") + juce::String (i), true, g == i);

    m.addSubMenu (txt ("Grupo de mezcla (volumen, mute y solo enlazados)"), groups);

    // Track Stacks
    m.addSeparator();

    if (kind == AudioEngine::TrackKind::stack)
    {
        m.addItem (stackDissolve, txt ("Deshacer el Track Stack (sus pistas se quedan)"));
    }
    else if (kind != AudioEngine::TrackKind::aux)
    {
        const int n = juce::jmax (1, selectedTrackIDs.size());
        m.addItem (stackCreate, n > 1 ? txt ("Crear Track Stack con las ") + juce::String (n) + txt (" pistas seleccionadas")
                                      : txt ("Crear Track Stack (Ctrl + clic para elegir varias pistas)"),
                   audio.getStackOf (t) == nullptr);

        if (audio.getStackOf (t) != nullptr)
        {
            m.addItem (stackLeave, txt ("Sacar del Track Stack"));
        }
        else if (auto list = stacks (audio); ! list.isEmpty())
        {
            juce::PopupMenu join;

            for (int i = 0; i < list.size(); ++i)
                join.addItem (stackJoin + i, list[i]->getName());

            m.addSubMenu (txt ("Meter en el Track Stack"), join);
        }
    }

    m.addSeparator();
    m.addItem (bounce, txt ("Bounce in situ…"), kind != AudioEngine::TrackKind::aux);
}

void TrackArea::handleRoutingMenu (int r, te::EditItemID id)
{
    te::AudioTrack* t = nullptr;

    for (auto* o : audio.getTracks())
        if (o->itemID == id)
            t = o;

    if (t == nullptr)
        return;

    auto& um = audio.getEdit().getUndoManager();

    if (r == outMaster || (r >= outBus && r < outBus + AudioEngine::maxBuses) || r == outNewBus)
    {
        um.beginNewTransaction (txt ("Salida de la pista"));
        const int bus = r == outMaster ? -1 : r == outNewBus ? audio.getFreeBus() : r - outBus;

        if (audio.getStackOf (*t) != nullptr && bus >= 0)
            audio.removeFromStack (*t);

        audio.setTrackOutputToBus (*t, bus);
    }
    else if (r == inCard)
    {
        audio.setTrackInputSource (*t, nullptr);
    }
    else if (r >= inTrack && r < sendBus)
    {
        auto cands = inputCandidates (audio, *t);

        if (juce::isPositiveAndBelow (r - inTrack, cands.size()))
            audio.setTrackInputSource (*t, cands[r - inTrack]);
    }
    else if ((r >= sendBus && r < sendBus + AudioEngine::maxBuses) || r == sendNewBus)
    {
        um.beginNewTransaction (txt ("Añadir envío"));

        if (audio.addSend (*t, r == sendNewBus ? audio.getFreeBus() : r - sendBus) == nullptr)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::InfoIcon, txt ("Envío"),
                                                    txt ("Ese envío haría un bucle (el audio volvería a la misma pista)."),
                {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
    }
    else if (r >= groupBase && r <= groupBase + AudioEngine::maxMixGroups)
    {
        audio.setMixGroup (*t, r - groupBase);
    }
    else if (r == stackCreate)
    {
        juce::Array<te::AudioTrack*> chosen;

        for (auto* o : audio.getTracks())
            if (selectedTrackIDs.contains (o->itemID) || o == t)
                chosen.add (o);

        audio.createTrackStack (chosen);
        selectedTrackIDs.clear();
    }
    else if (r == stackLeave)
    {
        audio.removeFromStack (*t);
    }
    else if (r == stackDissolve)
    {
        audio.dissolveStack (*t);
    }
    else if (r >= stackJoin && r < bounce)
    {
        auto list = stacks (audio);

        if (juce::isPositiveAndBelow (r - stackJoin, list.size()))
            audio.addToStack (*t, *list[r - stackJoin]);
    }
    else if (r == bounce)
    {
        showBounceDialog (*t);
        return;
    }

    rebuild();
    repaint();
}

//==============================================================================
void TrackArea::paintBusRow (juce::Graphics& g, te::AudioTrack& t, int trackIndex)
{
    const auto kind = AudioEngine::getTrackKind (t);

    if (kind != AudioEngine::TrackKind::aux && kind != AudioEngine::TrackKind::stack)
        return;

    const int top = getRowTop (trackIndex);
    auto tl = getTimelineBounds();

    if (kind == AudioEngine::TrackKind::stack)
    {
        // Resumen de los clips de sus pistas (como la carpeta de Logic)
        for (auto* child : audio.getStackChildren (t))
            for (auto* c : child->getClips())
            {
                const auto range = fades::getLogicalRange (*c);
                const float x1 = beatToX (range.getStart().inBeats()), x2 = beatToX (range.getEnd().inBeats());

                if (x2 < tl.getX() || x1 > tl.getRight())
                    continue;

                auto r = juce::Rectangle<float> (x1, (float) top + 8.0f, juce::jmax (2.0f, x2 - x1), (float) getMainHeight() - 16.0f);
                g.setColour (Colours::accentAlt.withAlpha (0.22f));
                g.fillRoundedRectangle (r, 3.0f);
                g.setColour (Colours::accentAlt.withAlpha (0.5f));
                g.drawRoundedRectangle (r, 3.0f, 1.0f);
            }

        return;
    }

    // Aux: quién le manda audio
    juce::StringArray from;
    const int bus = AudioEngine::getAuxBus (t);

    for (auto* o : audio.getTracks())
    {
        bool feeds = AudioEngine::getTrackDestination (*o) == &t;

        for (auto* s : AudioEngine::getSends (*o))
            feeds = feeds || s->getBusNumber() == bus;

        if (feeds && o != &t)
            from.add (o->getName());
    }

    g.setColour (Colours::textDim.withAlpha (0.7f));
    g.setFont (juce::FontOptions (12.0f));
    g.drawText ((from.isEmpty() ? txt ("Aux: sin envíos todavía (añade un envío desde otra pista)")
                                : txt ("Recibe: ") + from.joinIntoString (", ")),
                tl.getX() + 12, top, tl.getWidth() - 24, getMainHeight(), juce::Justification::centredLeft, true);
}

//==============================================================================
namespace
{
    struct BouncePanel  : public juce::Component
    {
        BouncePanel (AudioEngine& a, te::AudioTrack& t, juce::Array<te::EditItemID> clipIDs)
            : audio (a), trackID (t.itemID), clips (std::move (clipIDs))
        {
            title.setText (txt ("Bounce in situ: ") + t.getName()
                             + (clips.isEmpty() ? txt ("  (toda la pista)") : txt ("  (") + juce::String (clips.size()) + txt (" clips seleccionados)")),
                           juce::dontSendNotification);
            title.setFont (juce::FontOptions (14.0f, juce::Font::bold));
            addAndMakeVisible (title);

            for (auto* b : { &newTrack, &replace })
            {
                b->setRadioGroupId (1);
                addAndMakeVisible (b);
            }

            newTrack.setToggleState (true, juce::dontSendNotification);
            effects.setToggleState (true, juce::dontSendNotification);
            muteOriginal.setToggleState (true, juce::dontSendNotification);

            for (auto* b : { &effects, &volumePan, &muteOriginal })
                addAndMakeVisible (b);

            newTrack.onStateChange = [this] { muteOriginal.setEnabled (newTrack.getToggleState()); };

            if (! clips.isEmpty())
                muteOriginal.setButtonText (clips.size() == 1 ? txt ("Silenciar el clip original") : txt ("Silenciar los clips originales"));

            tailLabel.setText (txt ("Cola (reverbs, delays):"), juce::dontSendNotification);
            addAndMakeVisible (tailLabel);
            int id = 1;

            for (auto sec : { 0, 1, 2, 4, 8 })
                tail.addItem (juce::String (sec) + " s", id++);

            tail.setSelectedId (3, juce::dontSendNotification);
            addAndMakeVisible (tail);

            go.onClick = [this] { run(); };
            cancel.onClick = [this] { close(); };
            addAndMakeVisible (go);
            addAndMakeVisible (cancel);
            setSize (460, 270);
        }

        void close()
        {
            if (auto* w = findParentComponentOfClass<juce::DialogWindow>())
                w->exitModalState (0);
        }

        void run()
        {
            te::AudioTrack* t = nullptr;

            for (auto* o : audio.getTracks())
                if (o->itemID == trackID)
                    t = o;

            if (t == nullptr)
                return close();

            juce::Array<te::Clip*> list;

            for (auto* tr : audio.getTracks())
                for (auto* c : tr->getClips())
                    if (clips.contains (c->itemID))
                        list.add (c);

            AudioEngine::BounceOptions o;
            o.newTrack = newTrack.getToggleState();
            o.includeEffects = effects.getToggleState();
            o.includeVolumePan = volumePan.getToggleState();
            o.muteOriginal = muteOriginal.getToggleState();
            o.tailSeconds = tail.getText().getDoubleValue();

            juce::String error;
            auto* result = audio.bounceInPlace (*t, list, o, &error);
            close();

            if (result == nullptr)
                juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, txt ("Bounce in situ"), error,
                {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
        }

        void paint (juce::Graphics& g) override   { g.fillAll (Colours::panel); }

        void resized() override
        {
            auto r = getLocalBounds().reduced (14);
            title.setBounds (r.removeFromTop (24));
            r.removeFromTop (8);
            auto row = r.removeFromTop (24);
            newTrack.setBounds (row.removeFromLeft (r.getWidth() / 2));
            replace.setBounds (row);
            r.removeFromTop (6);

            for (auto* b : { &effects, &volumePan, &muteOriginal })
                b->setBounds (r.removeFromTop (24));

            r.removeFromTop (6);
            row = r.removeFromTop (24);
            tailLabel.setBounds (row.removeFromLeft (170));
            tail.setBounds (row.removeFromLeft (90));
            auto buttons = r.removeFromBottom (28);
            cancel.setBounds (buttons.removeFromRight (100));
            buttons.removeFromRight (8);
            go.setBounds (buttons.removeFromRight (120));
        }

        AudioEngine& audio;
        te::EditItemID trackID;
        juce::Array<te::EditItemID> clips;
        juce::Label title, tailLabel;
        juce::ToggleButton newTrack { txt ("Pista nueva") }, replace { txt ("Reemplazar") },
                           effects { txt ("Incluir los efectos de la pista") },
                           volumePan { txt ("Incluir volumen y panorama") },
                           muteOriginal { txt ("Silenciar la pista original") };
        juce::ComboBox tail;
        juce::TextButton go { txt ("Pasar a audio") }, cancel { txt ("Cancelar") };
    };
}

void TrackArea::showBounceDialog (te::AudioTrack& t)
{
    // Si hay clips seleccionados de esta pista, solo esos; si no, toda la pista
    juce::Array<te::EditItemID> clips;

    for (auto* c : t.getClips())
        if (selectedClips.contains (c->itemID))
            clips.add (c->itemID);

    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = txt ("Bounce in situ");
    o.dialogBackgroundColour = Colours::panel;
    o.content.setOwned (new BouncePanel (audio, t, clips));
    o.useNativeTitleBar = true;
    o.resizable = false;
    o.launchAsync();
}

//==============================================================================
// Bucle, desactivar y unir clips
bool TrackArea::makeClipLoop (te::Clip& c)
{
    return ClipHelpers::makeLoop (c);
}

void TrackArea::toggleSelectedClipsActive()
{
    auto clips = getSelectedClips();

    if (clips.isEmpty())
        return;

    // Si alguno está activo, se desactivan todos; si no, se activan
    bool anyActive = false;

    for (auto* c : clips)
        anyActive = anyActive || ! c->isMuted();

    audio.getEdit().getUndoManager().beginNewTransaction (anyActive ? txt ("Desactivar clips") : txt ("Activar clips"));

    for (auto* c : clips)
        c->setMuted (anyActive);

    repaint();
}

void TrackArea::joinSelectedClips()
{
    // Por pistas: cada pista une sus clips seleccionados (hacen falta al menos dos)
    std::map<te::AudioTrack*, juce::Array<te::Clip*>> byTrack;

    for (auto* c : getSelectedClips())
        if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
            byTrack[t].add (c);

    auto& um = audio.getEdit().getUndoManager();
    auto& tempo = audio.getEdit().tempoSequence;
    juce::Array<te::EditItemID> result;
    juce::String problems;

    for (auto& [track, clips] : byTrack)
    {
        if (clips.size() < 2)
        {
            for (auto* c : clips)
                result.add (c->itemID);

            continue;
        }

        bool allMidi = true;

        for (auto* c : clips)
            allMidi = allMidi && dynamic_cast<te::MidiClip*> (c) != nullptr;

        um.beginNewTransaction (txt ("Unir clips"));

        // Los crossfades con clips que no se unen se quitan: el resultado va de corte a corte
        for (auto& p : fades::findPairs (clips, false))
        {
            auto* l = dynamic_cast<te::AudioClipBase*> (findClip (p.left));
            auto* r = dynamic_cast<te::AudioClipBase*> (findClip (p.right));

            if (l != nullptr && r != nullptr && ! (clips.contains (l) && clips.contains (r)))
                fades::removeCrossfade (*l, *r, true);
        }

        double start = 1.0e12, end = -1.0e12;

        for (auto* c : clips)
        {
            start = juce::jmin (start, c->getStartBeat().inBeats());
            end = juce::jmax (end, c->getEndBeat().inBeats());
        }

        if (allMidi)
        {
            // MIDI: un solo clip con todas las notas tal y como suenan (con sus bucles)
            um.beginNewTransaction (txt ("Unir clips MIDI"));
            auto range = tempo.toTime (te::BeatRange (te::BeatPosition::fromBeats (start), te::BeatPosition::fromBeats (end)));
            auto joined = track->insertMIDIClip (clips.getFirst()->getName(), range, nullptr);

            if (joined == nullptr)
                continue;

            auto& seq = joined->getSequence();

            for (auto* c : clips)
            {
                auto* mc = dynamic_cast<te::MidiClip*> (c);

                if (c->isMuted())
                    continue;

                const double cs = mc->getStartBeat().inBeats(), ce = mc->getEndBeat().inBeats();
                const double contentStart = mc->getContentStartBeat().inBeats();
                const bool looping = mc->isLooping() && mc->getLoopLengthBeats().inBeats() > 1.0e-3;
                const double ls = looping ? mc->getLoopStartBeats().inBeats() : 0.0;
                const double len = looping ? mc->getLoopLengthBeats().inBeats() : 1.0e12;

                for (double rep = contentStart; rep < ce; rep += len)
                {
                    for (auto* n : mc->getSequence().getNotes())
                    {
                        const double a = n->getStartBeat().inBeats();
                        double b = n->getEndBeat().inBeats();

                        if (looping)
                        {
                            if (a < ls || a >= ls + len)
                                continue;

                            b = juce::jmin (b, ls + len);
                        }

                        double s1 = rep + (a - ls), s2 = rep + (b - ls);

                        if (s2 <= cs || s1 >= ce)
                            continue;

                        s1 = juce::jmax (s1, cs);
                        s2 = juce::jmin (s2, ce);
                        seq.addNote (n->getNoteNumber(), te::BeatPosition::fromBeats (s1 - start), te::BeatDuration::fromBeats (s2 - s1),
                                     n->getVelocity(), n->getColour(), &um);
                    }

                    if (! looping)
                        break;
                }

                // Controladores (sin bucles)
                if (! looping)
                    for (auto* cc : mc->getSequence().getControllerEvents())
                    {
                        const double at = contentStart + cc->getBeatPosition().inBeats();

                        if (at >= cs && at < ce)
                            seq.addControllerEvent (te::BeatPosition::fromBeats (at - start), cc->getType(), cc->getControllerValue(), &um);
                    }
            }

            for (auto* c : clips)
                c->removeFromParent();

            result.add (joined->itemID);
        }
        else
        {
            // Audio: se pasa a un solo archivo «en seco» (sin efectos ni fader) en la misma pista
            AudioEngine::BounceOptions o;
            o.newTrack = false;
            o.includeEffects = false;
            o.includeVolumePan = false;
            o.tailSeconds = 0.0;
            o.joinInPlace = true;
            juce::String err;

            if (auto* t = audio.bounceInPlace (*track, clips, o, &err))
            {
                for (auto* c : t->getClips())
                    if (std::abs (c->getStartBeat().inBeats() - start) < 1.0e-3)
                        result.add (c->itemID);
            }
            else
            {
                problems << err << "\n";
            }
        }
    }

    selectedClips = result;
    repaint();

    if (problems.isNotEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, txt ("Unir clips"), problems.trim(),
                {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
}
}
