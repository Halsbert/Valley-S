// Enrutado como en Logic: buses Aux con envíos (antes o después del fader), salida de cada
// pista al máster o a un bus, Track Stacks de suma, grupos de mezcla, grabar desde otra pista
// o bus, y bounce in situ.
#include "AudioEngine.h"

namespace valley
{
namespace
{
    const juce::Identifier typeID ("valleyTrackType"), foldedID ("valleyFolded"), groupID ("valleyMixGroup"),
                           inputID ("valleyInputTrack");

    te::VolumeAndPanPlugin* trackFader (te::AudioTrack& t)
    {
        // El fader de la pista: el último VolumeAndPan sin papel especial (los de clip llevan valleyRole)
        te::VolumeAndPanPlugin* fader = nullptr;

        for (auto* p : t.pluginList.getPlugins())
            if (auto* vp = dynamic_cast<te::VolumeAndPanPlugin*> (p))
                if (vp->state.getProperty ("valleyRole").toString().isEmpty())
                    fader = vp;

        return fader;
    }

    int faderIndex (te::AudioTrack& t)
    {
        if (auto* f = trackFader (t))
            return t.pluginList.getPlugins().indexOf (te::Plugin::Ptr (f));

        return t.pluginList.size();
    }
}

//==============================================================================
AudioEngine::TrackKind AudioEngine::getTrackKind (te::Track& t)
{
    const auto type = t.state.getProperty (typeID).toString();

    if (type == "audio")  return TrackKind::audio;
    if (type == "aux")    return TrackKind::aux;
    if (type == "stack")  return TrackKind::stack;
    return TrackKind::instrument;
}

bool AudioEngine::isBusTrack (te::Track& t)
{
    const auto k = getTrackKind (t);
    return k == TrackKind::aux || k == TrackKind::stack;
}

juce::String AudioEngine::getBusName (int bus) const
{
    if (edit != nullptr)
    {
        auto name = edit->getAuxBusName (bus);

        if (name.isNotEmpty())
            return name;
    }

    return "Bus " + juce::String (bus + 1);
}

int AudioEngine::getAuxBus (te::Track& t)
{
    if (getTrackKind (t) != TrackKind::aux)
        return -1;

    if (auto* at = dynamic_cast<te::AudioTrack*> (&t))
        for (auto* p : at->pluginList.getPlugins())
            if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (p))
                return r->busNumber.get();

    return -1;
}

te::AudioTrack* AudioEngine::getAuxTrack (int bus) const
{
    for (auto* t : getTracks())
        if (getAuxBus (*t) == bus)
            return t;

    return nullptr;
}

int AudioEngine::getFreeBus() const
{
    for (int b = 0; b < maxBuses; ++b)
    {
        bool used = getAuxTrack (b) != nullptr;

        for (auto* t : getTracks())
            for (auto* s : getSends (*t))
                used = used || s->getBusNumber() == b;

        if (! used)
            return b;
    }

    return -1;
}

te::AudioTrack* AudioEngine::insertBusTrack (const juce::String& kind, const juce::String& name, te::AudioTrack* after)
{
    auto tracks = getTracks();
    auto t = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, after != nullptr ? after : tracks.getLast()), nullptr);

    if (t == nullptr)
        return nullptr;

    t->state.setProperty (typeID, kind, &edit->getUndoManager());
    t->setName (name);
    return t.get();
}

te::AudioTrack* AudioEngine::getOrCreateAuxTrack (int bus)
{
    if (! juce::isPositiveAndBelow (bus, maxBuses))
        return nullptr;

    if (auto* t = getAuxTrack (bus))
        return t;

    // Como Logic: al usar un bus aparece su pista Aux (al final)
    auto* t = insertBusTrack ("aux", "Aux " + juce::String (bus + 1), nullptr);

    if (t == nullptr)
        return nullptr;

    if (auto p = edit->getPluginCache().createNewPlugin (te::AuxReturnPlugin::xmlTypeName, {}))
    {
        if (auto* r = dynamic_cast<te::AuxReturnPlugin*> (p.get()))
            r->busNumber = bus;

        t->pluginList.insertPlugin (p, 0, nullptr);
    }

    if (onTracksChanged)
        onTracksChanged();

    return t;
}

//==============================================================================
namespace
{
    /** ¿Llega el audio de «from» a «to» (por salidas o envíos)? Para no crear bucles. */
    bool reaches (AudioEngine& a, te::AudioTrack* from, te::AudioTrack* to, int depth = 0)
    {
        if (from == nullptr || depth > 64)
            return false;

        if (from == to)
            return true;

        if (reaches (a, AudioEngine::getTrackDestination (*from), to, depth + 1))
            return true;

        for (auto* s : AudioEngine::getSends (*from))
            if (reaches (a, a.getAuxTrack (s->getBusNumber()), to, depth + 1))
                return true;

        return false;
    }
}

juce::Array<te::AuxSendPlugin*> AudioEngine::getSends (te::AudioTrack& t)
{
    juce::Array<te::AuxSendPlugin*> sends;

    for (auto* p : t.pluginList.getPlugins())
        if (auto* s = dynamic_cast<te::AuxSendPlugin*> (p))
            sends.add (s);

    return sends;
}

te::AuxSendPlugin* AudioEngine::addSend (te::AudioTrack& t, int bus)
{
    auto* aux = getOrCreateAuxTrack (bus);

    if (aux == nullptr || reaches (*this, aux, &t))   // no se puede mandar a sí misma ni hacer bucles
        return nullptr;

    auto p = edit->getPluginCache().createNewPlugin (te::AuxSendPlugin::xmlTypeName, {});
    auto* send = dynamic_cast<te::AuxSendPlugin*> (p.get());

    if (send == nullptr)
        return nullptr;

    send->busNumber = bus;
    send->setGainDb (0.0f);

    // Después del fader (lo normal en Logic); justo detrás de los otros envíos post
    t.pluginList.insertPlugin (p, juce::jmin (faderIndex (t) + 1, t.pluginList.size()), nullptr);

    if (onEffectsChanged)
        onEffectsChanged();

    return send;
}

void AudioEngine::removeSend (te::AuxSendPlugin& s)
{
    s.deleteFromParent();

    if (onEffectsChanged)
        onEffectsChanged();
}

void AudioEngine::setSendBus (te::AuxSendPlugin& s, int bus)
{
    auto* t = dynamic_cast<te::AudioTrack*> (s.getOwnerTrack());
    auto* aux = getOrCreateAuxTrack (bus);

    if (t == nullptr || aux == nullptr || reaches (*this, aux, t))
        return;

    s.busNumber = bus;
    edit->restartPlayback();
}

bool AudioEngine::isSendPreFader (te::AuxSendPlugin& s)
{
    auto* t = dynamic_cast<te::AudioTrack*> (s.getOwnerTrack());

    if (t == nullptr)
        return false;

    return t->pluginList.getPlugins().indexOf (te::Plugin::Ptr (&s)) < faderIndex (*t);
}

void AudioEngine::setSendPreFader (te::AuxSendPlugin& s, bool pre)
{
    auto* t = dynamic_cast<te::AudioTrack*> (s.getOwnerTrack());

    if (t == nullptr || isSendPreFader (s) == pre)
        return;

    te::Plugin::Ptr keep (&s);
    s.removeFromParent();
    // Antes del fader: detrás de los efectos (como en Logic, los pre siguen llevando los insertos)
    const int index = pre ? faderIndex (*t) : faderIndex (*t) + 1;
    t->pluginList.insertPlugin (keep, juce::jlimit (0, t->pluginList.size(), index), nullptr);

    if (onEffectsChanged)
        onEffectsChanged();
}

//==============================================================================
te::AudioTrack* AudioEngine::getTrackDestination (te::AudioTrack& t)
{
    return t.getOutput().getDestinationTrack();
}

bool AudioEngine::setTrackOutput (te::AudioTrack& t, te::AudioTrack* dest)
{
    if (dest == &t || (dest != nullptr && reaches (*this, dest, &t)))
        return false;

    if (dest == nullptr)
        t.getOutput().setOutputToDefaultDevice (false);
    else
        t.getOutput().setOutputToTrack (dest);

    if (onTracksChanged)
        onTracksChanged();

    return true;
}

void AudioEngine::setTrackOutputToBus (te::AudioTrack& t, int bus)
{
    setTrackOutput (t, bus < 0 ? nullptr : getOrCreateAuxTrack (bus));
}

//==============================================================================
te::AudioTrack* AudioEngine::createTrackStack (juce::Array<te::AudioTrack*> chosen)
{
    auto all = getTracks();
    juce::Array<te::AudioTrack*> members;

    // Solo pistas de instrumento o de audio que no estén ya en otro stack, en el orden de la lista
    for (auto* t : all)
        if (chosen.contains (t) && ! isBusTrack (*t) && getStackOf (*t) == nullptr)
            members.add (t);

    if (members.isEmpty())
        return nullptr;

    edit->getUndoManager().beginNewTransaction (txt ("Crear Track Stack"));
    const int firstIndex = all.indexOf (members.getFirst());
    auto* before = firstIndex > 0 ? all[firstIndex - 1] : nullptr;

    int n = 1;

    for (auto* t : all)
        if (getTrackKind (*t) == TrackKind::stack)
            ++n;

    auto stackPtr = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, before), nullptr);

    if (stackPtr == nullptr)
        return nullptr;

    auto* stack = stackPtr.get();
    stack->state.setProperty (typeID, "stack", &edit->getUndoManager());
    stack->setName ("Stack " + juce::String (n));

    // La salida del stack va donde iba la primera pista (máster o un bus)
    if (auto* d = getTrackDestination (*members.getFirst()))
        stack->getOutput().setOutputToTrack (d);

    te::Track* prev = stack;

    for (auto* t : members)
    {
        edit->moveTrack (t, te::TrackInsertPoint (nullptr, prev));
        t->getOutput().setOutputToTrack (stack);
        prev = t;
    }

    selectedTrackID = {};
    selectTrack (stack);
    return stack;
}

te::AudioTrack* AudioEngine::getStackOf (te::AudioTrack& t) const
{
    if (auto* d = getTrackDestination (t))
        if (getTrackKind (*d) == TrackKind::stack)
            return d;

    return nullptr;
}

juce::Array<te::AudioTrack*> AudioEngine::getStackChildren (te::AudioTrack& stack) const
{
    juce::Array<te::AudioTrack*> children;

    for (auto* t : getTracks())
        if (t != &stack && getTrackDestination (*t) == &stack)
            children.add (t);

    return children;
}

void AudioEngine::addToStack (te::AudioTrack& t, te::AudioTrack& stack)
{
    if (isBusTrack (t) || getTrackKind (stack) != TrackKind::stack || reaches (*this, &stack, &t))
        return;

    edit->getUndoManager().beginNewTransaction (txt ("Meter en el Track Stack"));
    auto children = getStackChildren (stack);
    edit->moveTrack (&t, te::TrackInsertPoint (nullptr, children.isEmpty() ? &stack : children.getLast()));
    t.getOutput().setOutputToTrack (&stack);

    if (onTracksChanged)
        onTracksChanged();
}

void AudioEngine::removeFromStack (te::AudioTrack& t)
{
    auto* stack = getStackOf (t);

    if (stack == nullptr)
        return;

    edit->getUndoManager().beginNewTransaction (txt ("Sacar del Track Stack"));
    auto children = getStackChildren (*stack);

    // Sale a donde va el stack, y se coloca detrás del último de sus hermanos
    if (auto* d = getTrackDestination (*stack))
        t.getOutput().setOutputToTrack (d);
    else
        t.getOutput().setOutputToDefaultDevice (false);

    if (children.getLast() != &t)
        edit->moveTrack (&t, te::TrackInsertPoint (nullptr, children.getLast()));

    if (onTracksChanged)
        onTracksChanged();
}

void AudioEngine::dissolveStack (te::AudioTrack& stack)
{
    if (getTrackKind (stack) != TrackKind::stack)
        return;

    edit->getUndoManager().beginNewTransaction (txt ("Deshacer el Track Stack"));
    auto* dest = getTrackDestination (stack);

    for (auto* t : getStackChildren (stack))
    {
        if (dest != nullptr)
            t->getOutput().setOutputToTrack (dest);
        else
            t->getOutput().setOutputToDefaultDevice (false);
    }

    const bool wasSelected = stack.itemID == selectedTrackID;
    edit->deleteTrack (&stack);

    if (wasSelected)
        if (auto* first = getTracks().getFirst())
            selectedTrackID = first->itemID;

    if (onTracksChanged)
        onTracksChanged();
}

bool AudioEngine::isStackFolded (te::AudioTrack& t)
{
    return (bool) t.state.getProperty (foldedID, false);
}

void AudioEngine::setStackFolded (te::AudioTrack& t, bool folded)
{
    t.state.setProperty (foldedID, folded, nullptr);

    if (onTracksChanged)
        onTracksChanged();
}

bool AudioEngine::isHiddenInFoldedStack (te::AudioTrack& t) const
{
    for (auto* s = getStackOf (t); s != nullptr; s = getStackOf (*s))
        if (isStackFolded (*s))
            return true;

    return false;
}

//==============================================================================
int AudioEngine::getMixGroup (te::Track& t)
{
    return (int) t.state.getProperty (groupID, 0);
}

void AudioEngine::setMixGroup (te::AudioTrack& t, int group)
{
    edit->getUndoManager().beginNewTransaction (txt ("Grupo de mezcla"));
    t.state.setProperty (groupID, juce::jlimit (0, maxMixGroups, group), &edit->getUndoManager());

    if (onTracksChanged)
        onTracksChanged();
}

void AudioEngine::setTrackVolumeDb (te::AudioTrack& t, float db)
{
    auto* vp = t.getVolumePlugin();

    if (vp == nullptr)
        return;

    const float delta = db - vp->getVolumeDb();
    vp->volParam->setParameter (te::decibelsToVolumeFaderPosition (db), juce::sendNotification);

    // Las demás del grupo se mueven lo mismo (conservando sus diferencias, como en Logic)
    if (const int g = getMixGroup (t); g > 0 && std::abs (delta) > 1.0e-4f)
        for (auto* other : getTracks())
            if (other != &t && getMixGroup (*other) == g)
                if (auto* ov = other->getVolumePlugin())
                    ov->volParam->setParameter (te::decibelsToVolumeFaderPosition (juce::jlimit (-100.0f, 6.0f, ov->getVolumeDb() + delta)),
                                                juce::sendNotification);
}

void AudioEngine::setTrackMute (te::AudioTrack& t, bool m)
{
    t.setMute (m);

    if (const int g = getMixGroup (t); g > 0)
        for (auto* other : getTracks())
            if (other != &t && getMixGroup (*other) == g)
                other->setMute (m);
}

void AudioEngine::setTrackSolo (te::AudioTrack& t, bool s)
{
    t.setSolo (s);

    if (const int g = getMixGroup (t); g > 0)
        for (auto* other : getTracks())
            if (other != &t && getMixGroup (*other) == g)
                other->setSolo (s);
}

//==============================================================================
te::AudioTrack* AudioEngine::getTrackInputSource (te::AudioTrack& t) const
{
    const auto id = t.state.getProperty (inputID).toString();

    if (id.isEmpty())
        return nullptr;

    for (auto* other : getTracks())
        if (other->itemID.toString() == id && other != &t)
            return other;

    return nullptr;
}

void AudioEngine::setTrackInputSource (te::AudioTrack& t, te::AudioTrack* source)
{
    if (source == &t || (source != nullptr && reaches (*this, &t, source)))   // grabar de sí misma haría un bucle
        return;

    edit->getUndoManager().beginNewTransaction (txt ("Entrada de la pista"));

    if (source != nullptr)
        t.state.setProperty (inputID, source->itemID.toString(), &edit->getUndoManager());
    else
        t.state.removeProperty (inputID, &edit->getUndoManager());

    applyTrackInputs (t);

    if (onTracksChanged)
        onTracksChanged();
}

void AudioEngine::applyTrackInputs (te::AudioTrack& selected)
{
    // La salida de cada pista elegida como entrada se ofrece como «dispositivo» para grabar
    bool changed = false;

    for (auto* t : getTracks())
    {
        bool used = false;

        for (auto* other : getTracks())
            used = used || getTrackInputSource (*other) == t;

        auto& dev = t->getWaveInputDevice();

        if (dev.isEnabled() != used)
        {
            dev.setEnabled (used);
            changed = true;
        }
    }

    // Las entradas de la reproducción se crean con el contexto: se rehace para que aparezcan
    if (changed)
    {
        edit->getTransport().freePlaybackContext();
        edit->getTransport().ensureContextAllocated();
    }

    juce::ignoreUnused (selected);
    connectMidiInputs();
}

//==============================================================================
juce::File AudioEngine::getBounceFolder() const
{
    auto f = getRecordingsFolder();
    f.createDirectory();
    return f;
}

te::AudioTrack* AudioEngine::bounceInPlace (te::AudioTrack& track, juce::Array<te::Clip*> clips, const BounceOptions& o, juce::String* error)
{
    auto fail = [error] (const juce::String& e) -> te::AudioTrack*
    {
        if (error != nullptr)
            *error = e;

        return nullptr;
    };

    if (getTrackKind (track) == TrackKind::aux)
        return fail (txt ("Un Aux no se puede pasar a audio (recibe envíos de otras pistas). Usa un Track Stack o graba desde el bus."));

    // Pistas que suenan: la pista y, si es un Track Stack, las suyas
    juce::Array<te::AudioTrack*> sources { &track };

    if (getTrackKind (track) == TrackKind::stack)
        sources.addArray (getStackChildren (track));

    const bool wholeTrack = clips.isEmpty();

    if (wholeTrack)
        for (auto* s : sources)
            for (auto* c : s->getClips())
                clips.add (c);

    if (clips.isEmpty())
        return fail (txt ("No hay clips que pasar a audio."));

    auto range = clips.getFirst()->getEditTimeRange();

    for (auto* c : clips)
        range = range.getUnionWith (c->getEditTimeRange());

    range = range.withEnd (range.getEnd() + te::TimeDuration::fromSeconds (juce::jmax (0.0, o.tailSeconds)));

    auto& um = edit->getUndoManager();
    um.beginNewTransaction (txt ("Bounce in situ"));

    // Lo que no se incluye se apaga solo durante el render
    juce::Array<te::Plugin*> disabled;

    for (auto* p : track.pluginList.getPlugins())
    {
        const bool isFader = p == trackFader (track);
        const bool isEffect = dynamic_cast<te::LevelMeterPlugin*> (p) == nullptr && dynamic_cast<te::AuxSendPlugin*> (p) == nullptr
                               && dynamic_cast<te::VolumeAndPanPlugin*> (p) == nullptr && ! p->isSynth();
        const bool off = (isFader && ! o.includeVolumePan) || (isEffect && ! o.includeEffects);

        if (off && p->isEnabled())
        {
            p->setEnabled (false);
            disabled.add (p);
        }
    }

    juce::Array<te::Track*> toDo;

    for (auto* s : sources)
        toDo.add (s);

    te::Renderer::Parameters params (*edit);
    juce::WavAudioFormat wav;
    params.destFile = getBounceFolder().getNonexistentChildFile (juce::File::createLegalFileName (track.getName()) + " bounce", ".wav");
    params.audioFormat = &wav;
    params.bitDepth = 24;
    params.sampleRateForAudio = juce::jmax (44100.0, engine.getDeviceManager().getSampleRate());
    params.blockSizeForAudio = 512;
    params.time = range;
    params.tracksToDo = te::toBitSet (toDo);

    if (! wholeTrack)
        params.allowedClips = clips;

    params.usePlugins = true;
    params.useMasterPlugins = false;
    params.canRenderInMono = false;
    params.checkNodesForAudio = false;

    // Durante el render, la pista sale directa (si va a un stack o a un bus, el render no la vería)
    auto* dest = getTrackDestination (track);

    if (dest != nullptr)
        track.getOutput().setOutputToDefaultDevice (false);

    auto file = te::Renderer::renderToFile (txt ("Bounce in situ"), params);

    if (dest != nullptr)
        track.getOutput().setOutputToTrack (dest);

    for (auto* p : disabled)
        p->setEnabled (true);

    if (! file.existsAsFile())
        return fail (txt ("No se pudo pasar a audio."));

    // Resultado
    const auto name = track.getName() + txt (" (bounce)");
    const te::ClipPosition pos { range, {} };

    auto placeOn = [&] (te::AudioTrack& t) -> bool
    {
        if (auto c = t.insertWaveClip (name, file, pos, false))
        {
            c->setAutoTempo (false);
            return true;
        }

        return false;
    };

    const bool allClips = wholeTrack || [&]
    {
        for (auto* s : sources)
            for (auto* c : s->getClips())
                if (! clips.contains (c))
                    return false;

        return true;
    }();

    if (! o.newTrack && ! allClips && getTrackKind (track) == TrackKind::audio)
    {
        // Reemplazar unos clips de audio en su pista: lo incluido se quita de la pista para no duplicarlo
        for (auto* c : clips)
            c->removeFromParent();

        if (! placeOn (track))
            return fail (txt ("No se pudo colocar el audio."));

        if (o.includeEffects)
            for (auto* p : getEffects (track.pluginList))
                p->setEnabled (false);

        if (o.includeVolumePan)
            if (auto* f = trackFader (track))
            {
                f->setVolumeDb (0.0f);
                f->setPan (0.0f);
            }

        return &track;
    }

    // Pista de audio nueva, debajo (o en el sitio de la original al reemplazarla entera)
    te::Track* after = &track;

    if (getTrackKind (track) == TrackKind::stack)
        if (auto children = getStackChildren (track); ! children.isEmpty())
            after = children.getLast();

    auto newPtr = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, after), nullptr);

    if (newPtr == nullptr)
        return fail (txt ("No se pudo crear la pista."));

    auto* nt = newPtr.get();
    nt->state.setProperty (typeID, "audio", &um);
    nt->setName (name);

    if (dest != nullptr)
        nt->getOutput().setOutputToTrack (dest);

    if (! placeOn (*nt))
        return fail (txt ("No se pudo colocar el audio."));

    if (o.newTrack)
    {
        if (o.muteOriginal)
            track.setMute (true);
    }
    else if (allClips)
    {
        // Reemplazar la pista entera (y, si era un stack, también sus pistas)
        for (auto* s : sources)
            if (s != &track)
                edit->deleteTrack (s);

        nt->setName (track.getName());
        edit->deleteTrack (&track);
    }
    else
    {
        for (auto* c : clips)
            c->removeFromParent();
    }

    selectedTrackID = {};
    selectTrack (nt);
    return nt;
}
}
