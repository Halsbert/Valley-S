// Dividir y unir clips como en Ableton: un clic marca un punto, arrastrar en vacío (o con Mayús, también
// sobre los clips) marca un tramo; Ctrl+E divide ahí y Ctrl+J une lo marcado en un solo clip.
#include "TrackArea.h"

namespace valley
{

juce::Array<te::AudioTrack*> TrackArea::getTimeSelectionTracks() const
{
    juce::Array<te::AudioTrack*> r;

    for (auto* t : audio.getTracks())
        if (timeSelection.tracks.contains (t->itemID))
            r.add (t);

    return r;
}

void TrackArea::setTimeSelection (double start, double end, const juce::Array<te::EditItemID>& tracks)
{
    timeSelection = { juce::jmax (0.0, juce::jmin (start, end)), juce::jmax (0.0, start, end), tracks };
    repaint();
}

bool TrackArea::isInTimeSelection (te::Clip& c, double beat) const
{
    return timeSelection.isRange() && c.getTrack() != nullptr && timeSelection.tracks.contains (c.getTrack()->itemID)
            && beat >= timeSelection.start && beat <= timeSelection.end;
}

void TrackArea::updateRubberTimeSelection (juce::Point<int> now)
{
    juce::Array<te::EditItemID> rows;
    auto tracks = audio.getTracks();
    const int top = clipRubber.getY(), bottom = clipRubber.getBottom();

    for (int i = 0; i < tracks.size(); ++i)
        if (const int y = getRowTop (i), h = getRowHeight (*tracks[i]); h > 0 && ! audio.isHiddenInArrange (*tracks[i]) && y <= bottom && y + h > top)
            rows.add (tracks[i]->itemID);

    setTimeSelection (snapBeat (dragStartBeat), snapBeat (xToBeat ((float) now.x)), rows);
}

void TrackArea::paintTimeSelection (juce::Graphics& g)
{
    auto tracks = audio.getTracks();

    for (int i = 0; i < tracks.size(); ++i)
    {
        const int h = getRowHeight (*tracks[i]);

        if (h == 0 || ! timeSelection.tracks.contains (tracks[i]->itemID))
            continue;

        const float x1 = beatToX (timeSelection.start), x2 = beatToX (timeSelection.end), y = (float) getRowTop (i);

        if (timeSelection.isRange())
        {
            g.setColour (Colours::accent.withAlpha (0.16f));
            g.fillRect (juce::Rectangle<float> (x1, y, x2 - x1, (float) h - 1.0f));
        }

        g.setColour (Colours::accent);
        g.fillRect (juce::Rectangle<float> (std::floor (x1), y, 1.0f, (float) h - 1.0f));

        if (timeSelection.isRange())
            g.fillRect (juce::Rectangle<float> (std::floor (x2), y, 1.0f, (float) h - 1.0f));
    }
}

//==============================================================================
juce::Array<te::EditItemID> TrackArea::splitClips (juce::Array<te::Clip*> clips, const juce::Array<double>& beats)
{
    juce::Array<te::EditItemID> parts;

    for (double beat : beats)
        for (int i = 0; i < clips.size(); ++i)   // la lista crece: la mitad derecha también se puede volver a dividir
            if (auto* right = fades::split (*clips[i], te::BeatPosition::fromBeats (beat)))
            {
                parts.addIfNotAlreadyThere (clips[i]->itemID);
                parts.addIfNotAlreadyThere (right->itemID);
                clips.add (right);
            }

    return parts;
}

void TrackArea::splitAtPlayhead()
{
    auto& edit = audio.getEdit();
    auto clips = getSelectedClips();

    // Sin nada elegido: lo que haya bajo el cursor en la pista elegida
    if (clips.isEmpty())
        if (auto* t = audio.getSelectedTrack())
            clips.addArray (t->getClips());

    edit.getUndoManager().beginNewTransaction (txt ("Dividir clips"));
    fades::addEdgeFades (edit, splitClips (clips, { edit.tempoSequence.toBeats (audio.getTransport().getPosition()).inBeats() }));
    repaint();
}

void TrackArea::splitAtSelection()
{
    auto tracks = getTimeSelectionTracks();

    if (tracks.isEmpty())
    {
        splitAtPlayhead();
        return;
    }

    auto& edit = audio.getEdit();
    const double start = timeSelection.start, end = timeSelection.end;
    juce::Array<te::Clip*> clips;

    for (auto* t : tracks)
        clips.addArray (t->getClips());

    // Un punto dentro de un clip elegido: se dividen ahí todos los elegidos, estén en la pista que estén
    if (! timeSelection.isRange())
    {
        auto selected = getSelectedClips();

        for (auto* c : selected)
            if (const auto r = fades::getLogicalRange (*c); clips.contains (c) && start > r.getStart().inBeats() && start < r.getEnd().inBeats())
            {
                clips = selected;
                break;
            }
    }

    edit.getUndoManager().beginNewTransaction (txt ("Dividir clips"));
    juce::Array<double> beats { start };

    if (timeSelection.isRange())
        beats.add (end);

    fades::addEdgeFades (edit, splitClips (clips, beats));

    // Queda elegido lo de dentro del tramo
    if (timeSelection.isRange())
    {
        selectedClips.clear();

        for (auto* t : tracks)
            for (auto* c : t->getClips())
                if (const auto r = fades::getLogicalRange (*c); r.getStart().inBeats() > start - 1.0e-4 && r.getEnd().inBeats() < end + 1.0e-4)
                    selectedClips.add (c->itemID);
    }

    repaint();
}

bool TrackArea::canJoin() const
{
    if (timeSelection.isRange())
        for (auto* t : getTimeSelectionTracks())
            for (auto* c : t->getClips())
                if (const auto r = fades::getLogicalRange (*c); r.getStart().inBeats() < timeSelection.end - 1.0e-4 && r.getEnd().inBeats() > timeSelection.start + 1.0e-4)
                    return true;

    return ! getSelectedClips().isEmpty();
}

void TrackArea::joinSelectedClips()
{
    // Por pistas: el tramo marcado (con sus huecos) o, si no hay, de principio a fin de los clips elegidos
    struct Job { te::AudioTrack* track; juce::Array<te::Clip*> clips; double start, end; };
    std::vector<Job> jobs;

    auto& edit = audio.getEdit();
    auto& um = edit.getUndoManager();
    juce::Array<te::EditItemID> result, edges;
    juce::StringArray problems;
    um.beginNewTransaction (txt ("Unir clips"));

    if (timeSelection.isRange())
    {
        const double a = timeSelection.start, b = timeSelection.end;

        for (auto* t : getTimeSelectionTracks())
        {
            Job job { t, {}, a, b };
            bool takes = false;
            juce::Array<te::Clip*> touched;

            for (auto* c : t->getClips())
                if (const auto r = fades::getLogicalRange (*c); r.getStart().inBeats() < b - 1.0e-4 && r.getEnd().inBeats() > a + 1.0e-4)
                {
                    touched.add (c);
                    takes = takes || ClipHelpers::getNumTakes (*c) > 0;
                }

            if (touched.isEmpty())
                continue;

            if (takes)
            {
                problems.add (t->getName() + txt (": aplana antes los clips con tomas."));
                continue;
            }

            edges.addArray (splitClips (touched, { a, b }));

            for (auto* c : t->getClips())
                if (const auto r = fades::getLogicalRange (*c); r.getStart().inBeats() > a - 1.0e-3 && r.getEnd().inBeats() < b + 1.0e-3)
                    job.clips.add (c);

            if (! job.clips.isEmpty())
                jobs.push_back (std::move (job));
        }
    }
    else
    {
        for (auto* c : getSelectedClips())
            if (auto* t = dynamic_cast<te::AudioTrack*> (c->getTrack()))
            {
                auto r = fades::getLogicalRange (*c);
                auto found = std::find_if (jobs.begin(), jobs.end(), [t] (const Job& j) { return j.track == t; });

                if (found == jobs.end())
                {
                    jobs.push_back ({ t, { c }, r.getStart().inBeats(), r.getEnd().inBeats() });
                    continue;
                }

                found->clips.add (c);
                found->start = juce::jmin (found->start, r.getStart().inBeats());
                found->end = juce::jmax (found->end, r.getEnd().inBeats());
            }
    }

    for (auto& job : jobs)
    {
        std::sort (job.clips.begin(), job.clips.end(), [] (te::Clip* a, te::Clip* b) { return a->getStartBeat() < b->getStartBeat(); });
        juce::String err;

        if (auto* c = joinClips (*job.track, job.clips, job.start, job.end, err))
            result.add (c->itemID);
        else if (err.isNotEmpty())
            problems.add (err);
    }

    if (! result.isEmpty())
        selectedClips = result;

    edges.addArray (timeSelection.isRange() ? result : juce::Array<te::EditItemID>());
    fades::addEdgeFades (edit, edges);
    repaint();

    if (! problems.isEmpty())
        juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, txt ("Unir clips"), problems.joinIntoString ("\n"),
                {}, nullptr, juce::ModalCallbackFunction::create ([] (int) {}));
}

te::Clip* TrackArea::joinClips (te::AudioTrack& track, const juce::Array<te::Clip*>& clips, double start, double end, juce::String& error)
{
    auto& um = audio.getEdit().getUndoManager();
    auto& tempo = audio.getEdit().tempoSequence;
    const auto range = tempo.toTime (te::BeatRange (te::BeatPosition::fromBeats (start), te::BeatPosition::fromBeats (end)));
    const auto name = clips.getFirst()->getName();
    const auto colour = clips.getFirst()->state.getProperty ("valleyColour");
    bool allMidi = true;

    for (auto* c : clips)
        allMidi = allMidi && dynamic_cast<te::MidiClip*> (c) != nullptr;

    // Los crossfades con clips que no se unen se quitan: el resultado va de corte a corte
    for (auto& p : fades::findPairs (clips, false))
    {
        auto* l = dynamic_cast<te::AudioClipBase*> (findClip (p.left));
        auto* r = dynamic_cast<te::AudioClipBase*> (findClip (p.right));

        if (l != nullptr && r != nullptr && ! (clips.contains (l) && clips.contains (r)))
            fades::removeCrossfade (*l, *r, true);
    }

    auto finish = [&] (te::Clip& c)
    {
        if (! colour.isVoid())
            c.state.setProperty ("valleyColour", colour, &um);
    };

    if (allMidi)
    {
        // MIDI: un solo clip con todas las notas tal y como suenan (con sus bucles)
        auto joined = track.insertMIDIClip (name, range, nullptr);

        if (joined == nullptr)
            return nullptr;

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

        finish (*joined);
        return joined.get();
    }

    // Audio: se pasa a un solo archivo «en seco» (sin efectos ni fader) en la misma pista. Si todos seguían
    // el tempo, el resultado también (con el modo de warp del primero)
    bool followsTempo = std::abs (tempo.getBpmAt (range.getStart()) - tempo.getBpmAt (range.getEnd())) < 1.0e-6
                         && std::abs (range.getLength().inSeconds() * tempo.getBpmAt (range.getStart()) / 60.0 - (end - start)) < 1.0e-4;
    auto* first = dynamic_cast<te::AudioClipBase*> (clips.getFirst());

    for (auto* c : clips)
    {
        auto* a = dynamic_cast<te::AudioClipBase*> (c);
        followsTempo = followsTempo && a != nullptr && a->getAutoTempo();
    }

    const auto mode = followsTempo ? ClipHelpers::getWarpMode (*first) : ClipHelpers::WarpMode::beats;
    auto stretch = followsTempo ? ClipHelpers::getStretchParams (*first) : valley::stretch::Params();
    stretch.groove.clear();   // el groove ya está en el sonido unido
    const double bpm = tempo.getBpmAt (range.getStart());

    AudioEngine::BounceOptions o;
    o.newTrack = false;
    o.includeEffects = false;
    o.includeVolumePan = false;
    o.tailSeconds = 0.0;
    o.joinInPlace = true;
    o.range = range;
    juce::Array<te::EditItemID> before;

    for (auto* c : track.getClips())
        before.add (c->itemID);

    if (audio.bounceInPlace (track, clips, o, &error) == nullptr)
        return nullptr;

    for (auto* c : track.getClips())
        if (auto* a = dynamic_cast<te::AudioClipBase*> (c); a != nullptr && ! before.contains (c->itemID))
        {
            a->setName (name);
            finish (*a);
            ClipHelpers::prepareAudioClip (*a);

            if (followsTempo)
            {
                ClipHelpers::setClipBpm (*a, bpm);
                a->setAutoTempo (true);
                ClipHelpers::setWarpMode (*a, mode);
                ClipHelpers::setStretchParams (*a, stretch);
            }

            return a;
        }

    return nullptr;
}
}
