#include "AudioEngine.h"

namespace valley
{

namespace
{
    const char* virtualKeyboardName = "Valley S Teclado";

    // Sonido inicial del sinte provisional (4OSC de Tracktion): una sierra suave con algo de reverb.
    const char* initPatch = R"(<PLUGIN type="4osc" presetName="Valley Init" filterType="1" filterFreq="96.0" filterResonance="12.0"
        filterAmount="0.25" filterDecay="0.6" filterSustain="40.0" ampAttack="0.005" ampDecay="0.4" ampSustain="70.0" ampRelease="0.35"
        ampVelocity="60.0" waveShape1="3" voices1="2" detune1="0.12" spread1="60.0" waveShape2="1" tune2="-12.0" level2="-10.0"
        reverbOn="1" reverbSize="0.55" reverbMix="0.14" masterLevel="-9.0"><MODMATRIX/></PLUGIN>)";

    bool isMidiInstance (te::InputDeviceInstance& i)
    {
        auto& d = i.getInputDevice();
        auto type = d.getDeviceType();

        // "All MIDI Ins" repite lo que llega por los teclados físicos: lo saltamos para no duplicar notas
        if (d.getDeviceID() == "all_midi_in")
            return false;

        return type == te::InputDevice::physicalMidiDevice || type == te::InputDevice::virtualMidiDevice;
    }
}

//==============================================================================
juce::MidiMessageSequence ClipHelpers::takeToSequence (te::MidiClip& clip, int takeIndex)
{
    juce::MidiMessageSequence seq;
    auto* list = clip.getTakeSequence (takeIndex);

    if (list == nullptr)
        return seq;

    auto& tempo = clip.edit.tempoSequence;
    auto contentStart = clip.getContentStartBeat();
    auto channel = juce::jmax (1, list->getMidiChannel().getChannelNumber());

    for (auto* n : list->getNotes())
    {
        auto start = tempo.toTime (contentStart + toDuration (n->getStartBeat())).inSeconds();
        auto end   = tempo.toTime (contentStart + toDuration (n->getEndBeat())).inSeconds();

        seq.addEvent (juce::MidiMessage::noteOn (channel, n->getNoteNumber(), (juce::uint8) n->getVelocity()), start);
        seq.addEvent (juce::MidiMessage::noteOff (channel, n->getNoteNumber()), end);
    }

    seq.updateMatchedPairs();
    return seq;
}

//==============================================================================
/** Pasa las notas del teclado en pantalla al dispositivo MIDI virtual de Valley S. */
class AudioEngine::KeyboardForwarder  : private juce::MidiKeyboardState::Listener
{
public:
    KeyboardForwarder (AudioEngine& o) : owner (o)    { owner.keyboardState.addListener (this); }
    ~KeyboardForwarder() override                     { owner.keyboardState.removeListener (this); }

private:
    AudioEngine& owner;

    void send (const juce::MidiMessage& m)
    {
        for (auto& d : owner.engine.getDeviceManager().getMidiInDevices())
        {
            if (d != nullptr && d->getName() == virtualKeyboardName)
            {
                d->handleIncomingMidiMessage (m, d->getMPESourceID());
                return;
            }
        }
    }

    void handleNoteOn (juce::MidiKeyboardState*, int channel, int note, float velocity) override
    {
        send (juce::MidiMessage::noteOn (channel, note, velocity));
    }

    void handleNoteOff (juce::MidiKeyboardState*, int channel, int note, float velocity) override
    {
        send (juce::MidiMessage::noteOff (channel, note, velocity));
    }
};

//==============================================================================
AudioEngine::AudioEngine()
{
    auto& dm = engine.getDeviceManager();

    loadSettings();

    // Si el sistema no ha podido abrir la salida por defecto, buscamos una que funcione.
    refreshAudioReport();

    if (! audioReport.ok)
        repairAudio();

    // Dispositivo MIDI virtual para tocar con el teclado del ordenador (si ya existe, no pasa nada).
    [[maybe_unused]] auto r = dm.createVirtualMidiDevice (virtualKeyboardName);

    keyboardForwarder = std::make_unique<KeyboardForwarder> (*this);

    newProject();
    startTimer (100);
}

AudioEngine::~AudioEngine()
{
    stopTimer();
    saveSettings();
    discardAutosave();   // cierre normal: no hay nada que recuperar
    keyboardForwarder.reset();

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    edit.reset();
    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
}

//==============================================================================
void AudioEngine::loadSettings()
{
    juce::PropertiesFile::Options o;
    o.applicationName = "Valley S";
    o.filenameSuffix = ".settings";
    o.folderName = "Valley S";
    o.osxLibrarySubFolder = "Application Support";
    settingsFile = std::make_unique<juce::PropertiesFile> (o);

    recordSettings.mode     = (RecordMode) settingsFile->getIntValue ("recordMode", (int) RecordMode::takes);
    recordSettings.countIn  = settingsFile->getBoolValue ("countIn", true);
    recordSettings.quantise = settingsFile->getValue ("recordQuantise", "(none)");

    recentFiles.setMaxNumberOfItems (10);
    recentFiles.restoreFromString (settingsFile->getValue ("recentProjects"));
}

void AudioEngine::saveSettings()
{
    if (settingsFile == nullptr)
        return;

    settingsFile->setValue ("recordMode", (int) recordSettings.mode);
    settingsFile->setValue ("countIn", recordSettings.countIn);
    settingsFile->setValue ("recordQuantise", recordSettings.quantise);
    settingsFile->setValue ("recentProjects", recentFiles.toString());
    settingsFile->saveIfNeeded();
}

//==============================================================================
juce::File AudioEngine::getProjectsFolder() const
{
    auto f = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                .getChildFile ("Valley S").getChildFile ("Proyectos");
    f.createDirectory();
    return f;
}

juce::File AudioEngine::createUntitledFile() const
{
    auto dir = engine.getTemporaryFileManager().getTempDirectory();
    dir.createDirectory();
    return dir.getNonexistentChildFile ("Sin titulo", projectExtension, false);
}

juce::String AudioEngine::getProjectName() const
{
    if (edit == nullptr || untitled)
        return txt ("Sin título");

    return edit->editFileRetriever().getFileNameWithoutExtension();
}

bool AudioEngine::hasUnsavedChanges() const
{
    return edit != nullptr && edit->hasChangedSinceSaved();
}

void AudioEngine::newProject()
{
    auto file = createUntitledFile();
    setEdit (te::createEmptyEdit (engine, file), true);
}

bool AudioEngine::openProject (const juce::File& file)
{
    if (! file.existsAsFile())
        return false;

    auto loaded = te::loadEditFromFile (engine, file);

    if (loaded == nullptr)
        return false;

    setEdit (std::move (loaded), false);
    addToRecent (file);
    return true;
}

bool AudioEngine::saveProject (std::function<void (bool)> onDone)
{
    if (edit == nullptr || untitled)
        return false;

    te::EditFileOperations (*edit).save (true, true, false, [this, onDone] (bool ok)
    {
        if (ok)
            discardAutosave();

        if (onDone)
            onDone (ok);
    });

    return true;
}

void AudioEngine::saveProjectAs (const juce::File& target, std::function<void (bool)> onDone)
{
    if (edit == nullptr)
        return;

    auto file = target.withFileExtension (projectExtension);
    edit->editFileRetriever = [file] { return file; };
    untitled = false;
    addToRecent (file);

    te::EditFileOperations (*edit).save (true, true, false, [this, onDone] (bool ok)
    {
        if (ok)
            discardAutosave();

        if (onDone)
            onDone (ok);
    });
}

//==============================================================================
void AudioEngine::addToRecent (const juce::File& f)
{
    recentFiles.addFile (f);
    saveSettings();
}

juce::StringArray AudioEngine::getRecentProjects() const
{
    juce::StringArray result;

    for (int i = 0; i < recentFiles.getNumFiles(); ++i)
        if (recentFiles.getFile (i).existsAsFile())
            result.add (recentFiles.getFile (i).getFullPathName());

    return result;
}

juce::File AudioEngine::getAutosaveFile() const
{
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
             .getChildFile ("Valley S").getChildFile ("Autoguardado").getChildFile (juce::String ("autoguardado") + projectExtension);
}

juce::File AudioEngine::getAutosaveInfoFile() const
{
    return getAutosaveFile().withFileExtension (".txt");
}

void AudioEngine::autosaveNow()
{
    if (edit == nullptr || ! edit->hasChangedSinceSaved() || isRecording())
        return;

    auto f = getAutosaveFile();
    f.getParentDirectory().createDirectory();

    if (te::EditFileOperations (*edit).writeToFile (f, false))
        getAutosaveInfoFile().replaceWithText (untitled ? juce::String() : edit->editFileRetriever().getFullPathName());
}

bool AudioEngine::hasRecoverableAutosave() const
{
    return getAutosaveFile().existsAsFile();
}

void AudioEngine::discardAutosave()
{
    getAutosaveFile().deleteFile();
    getAutosaveInfoFile().deleteFile();
}

bool AudioEngine::recoverAutosave()
{
    auto f = getAutosaveFile();

    if (! f.existsAsFile())
        return false;

    // Se copia a la carpeta temporal para no pisar el autoguardado mientras se trabaja
    auto copy = createUntitledFile();
    f.copyFileTo (copy);
    auto original = juce::File (getAutosaveInfoFile().loadFileAsString().trim());

    auto loaded = te::loadEditFromFile (engine, copy);

    if (loaded == nullptr)
        return false;

    bool hasOriginal = original != juce::File() && original.getParentDirectory().isDirectory();
    setEdit (std::move (loaded), ! hasOriginal);

    if (hasOriginal)
        edit->editFileRetriever = [original] { return original; };

    edit->markAsChanged();   // lo recuperado aún no está guardado en el proyecto
    return true;
}

void AudioEngine::setEdit (std::unique_ptr<te::Edit> newEdit, bool isUntitledProject)
{
    keyboardState.allNotesOff (0);

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    edit = std::move (newEdit);
    untitled = isUntitledProject;
    wasRecording = false;
    selectedTrackID = {};

    auto file = edit->editFileRetriever ? edit->editFileRetriever() : juce::File();
    edit->editFileRetriever = [file] { return file; };

    prepareEdit();

    if (onProjectChanged)
        onProjectChanged();
}

void AudioEngine::prepareEdit()
{
    edit->playInStopEnabled = true;   // las notas en directo suenan aunque el transporte esté parado

    if (untitled)
    {
        setBpm (120.0);
        // Ciclo inicial: compases 1 a 5, desactivado
        setCycleRange ({ te::BeatPosition(), te::BeatPosition::fromBeats (16.0) });
        edit->getTransport().looping = false;
    }

    // Garantiza al menos una pista, y que todas tengan instrumento
    edit->ensureNumberOfAudioTracks (1);

    int n = 1;

    for (auto* track : getTracks())
    {
        if (track->getName().isEmpty() || track->getName().startsWith ("Track"))
            track->setName (txt ("Sinte ") + juce::String (n));

        addInstrumentTo (*track);
        ++n;
    }

    if (auto* first = getTracks().getFirst())
        selectedTrackID = first->itemID;

    edit->getTransport().ensureContextAllocated();
    applyRecordSettings();
    connectMidiInputs();
    edit->restartPlayback();

    if (untitled)
        edit->resetChangedStatus();
}

//==============================================================================
juce::Array<te::AudioTrack*> AudioEngine::getTracks() const
{
    return edit != nullptr ? te::getAudioTracks (*edit) : juce::Array<te::AudioTrack*>();
}

te::AudioTrack* AudioEngine::getSelectedTrack() const
{
    auto tracks = getTracks();

    for (auto* t : tracks)
        if (t->itemID == selectedTrackID)
            return t;

    return tracks.getFirst();
}

void AudioEngine::selectTrack (te::AudioTrack* t)
{
    if (t == nullptr || t->itemID == selectedTrackID)
        return;

    keyboardState.allNotesOff (0);   // evita notas colgadas en la pista anterior
    selectedTrackID = t->itemID;
    connectMidiInputs();

    if (onTracksChanged)
        onTracksChanged();
}

void AudioEngine::addInstrumentTo (te::AudioTrack& track)
{
    if (getInstrumentOf (track) != nullptr)
        return;

    auto plugin = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {});

    if (plugin != nullptr)
    {
        if (auto vt = juce::ValueTree::fromXml (initPatch); vt.isValid())
            plugin->restorePluginStateFromValueTree (vt);

        track.pluginList.insertPlugin (plugin, 0, nullptr);
    }
}

te::AudioTrack* AudioEngine::addInstrumentTrack()
{
    auto tracks = getTracks();
    edit->getUndoManager().beginNewTransaction (txt ("Añadir pista"));

    auto newTrack = edit->insertNewAudioTrack (te::TrackInsertPoint (nullptr, tracks.getLast()), nullptr);

    if (newTrack == nullptr)
        return nullptr;

    newTrack->setName (txt ("Sinte ") + juce::String (tracks.size() + 1));
    addInstrumentTo (*newTrack);

    selectedTrackID = {};   // fuerza el aviso de cambio
    selectTrack (newTrack.get());
    return newTrack.get();
}

void AudioEngine::deleteTrack (te::AudioTrack* t)
{
    if (t == nullptr || getTracks().size() <= 1)   // siempre queda al menos una pista
        return;

    keyboardState.allNotesOff (0);
    edit->getUndoManager().beginNewTransaction (txt ("Borrar pista"));

    bool wasSelected = (t->itemID == selectedTrackID);
    edit->deleteTrack (t);

    if (wasSelected)
        if (auto* first = getTracks().getFirst())
            selectedTrackID = first->itemID;

    connectMidiInputs();

    if (onTracksChanged)
        onTracksChanged();
}

te::Plugin* AudioEngine::getInstrumentOf (te::AudioTrack& track)
{
    for (auto* p : track.pluginList.getPlugins())
        if (p->isSynth())
            return p;

    return nullptr;
}

te::Plugin* AudioEngine::getInstrument()
{
    if (auto* track = getSelectedTrack())
        return getInstrumentOf (*track);

    return nullptr;
}

//==============================================================================
void AudioEngine::connectMidiInputs()
{
    if (edit == nullptr || isRecording())
        return;

    auto* track = getSelectedTrack();

    if (track == nullptr)
        return;

    // Activa las entradas MIDI (teclados físicos y el teclado virtual)
    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d == nullptr || d->getDeviceID() == "all_midi_in")
            continue;

        if (! d->isEnabled())
            d->setEnabled (true);

        if (d->getMonitorMode() != te::InputDevice::MonitorMode::on)
            d->setMonitorMode (te::InputDevice::MonitorMode::on);
    }

    bool changed = false;

    // Y las conecta (armadas para grabar) a la pista seleccionada
    for (auto* instance : edit->getAllInputDevices())
    {
        if (! isMidiInstance (*instance))
            continue;

        auto targets = instance->getTargets();

        if (targets.size() != 1 || targets.getFirst() != track->itemID)
        {
            [[maybe_unused]] auto res = instance->setTarget (track->itemID, true, nullptr);
            changed = true;
        }

        if (! instance->isRecordingEnabled (track->itemID))
            instance->setRecordingEnabled (track->itemID, true);
    }

    if (changed)
        edit->restartPlayback();
}

//==============================================================================
void AudioEngine::setRecordSettings (const RecordSettings& s)
{
    recordSettings = s;
    applyRecordSettings();
    saveSettings();
}

void AudioEngine::applyRecordSettings()
{
    if (edit == nullptr)
        return;

    edit->setCountInMode (recordSettings.countIn ? te::Edit::CountIn::oneBar : te::Edit::CountIn::none);

    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d == nullptr)
            continue;

        d->replaceExistingClips = (recordSettings.mode == RecordMode::replace);
        d->mergeRecordings      = (recordSettings.mode == RecordMode::merge);
        d->quantisation.setType (recordSettings.quantise);
    }
}

bool AudioEngine::isRecording() const
{
    return edit != nullptr && edit->getTransport().isRecording();
}

void AudioEngine::toggleRecord()
{
    auto& t = edit->getTransport();

    if (t.isRecording())
    {
        t.stop (false, false);
        return;
    }

    applyRecordSettings();
    connectMidiInputs();
    t.record (false);
}

void AudioEngine::recordingStarted()
{
    clipsBeforeRecording.clear();
    recordingTrackID = {};

    if (auto* track = getSelectedTrack())
    {
        recordingTrackID = track->itemID;

        for (auto* c : track->getClips())
            clipsBeforeRecording.add (c->itemID);
    }
}

void AudioEngine::recordingFinished()
{
    te::AudioTrack* track = nullptr;

    for (auto* t : getTracks())
        if (t->itemID == recordingTrackID)
            track = t;

    if (track == nullptr)
        return;

    // Separa los clips nuevos de los que ya estaban
    juce::Array<te::MidiClip*> newClips, oldClips;

    for (auto* c : track->getClips())
        if (auto* mc = dynamic_cast<te::MidiClip*> (c))
            (clipsBeforeRecording.contains (c->itemID) ? oldClips : newClips).add (mc);

    // Nombres en español
    for (auto* c : newClips)
        if (c->getName().contains ("Recording"))
            c->setName (c->getName().replace ("Recording", txt ("Grabación")));

    if (recordSettings.mode != RecordMode::takes)
        return;

    // Cada clip nuevo que pisa a uno anterior se convierte en una toma de ese clip
    for (auto* newClip : newClips)
    {
        auto newRange = newClip->getEditTimeRange();
        te::MidiClip* target = nullptr;
        double bestOverlap = 0.0;

        for (auto* old : oldClips)
        {
            auto overlap = old->getEditTimeRange().getIntersectionWith (newRange).getLength().inSeconds();

            if (overlap > bestOverlap)
            {
                bestOverlap = overlap;
                target = old;
            }
        }

        if (target == nullptr)
            continue;

        // Ajusta el clip existente para que abarque también la toma nueva
        auto oldRange = target->getEditTimeRange();

        if (newRange.getStart() < oldRange.getStart())
            target->extendStart (newRange.getStart());

        if (newRange.getEnd() > oldRange.getEnd())
            target->setEnd (newRange.getEnd(), true);

        int numNewTakes = juce::jmax (1, newClip->getNumTakes (false));

        for (int i = 0; i < numNewTakes; ++i)
        {
            auto seq = ClipHelpers::takeToSequence (*newClip, i);
            target->addTake (seq, te::MidiList::NoteAutomationType::none);
        }

        target->setCurrentTake (target->getNumTakes (false) - 1);
        newClip->removeFromParent();
    }
}

void AudioEngine::timerCallback()
{
    if (edit == nullptr)
        return;

    // Detecta el inicio y el final de cada grabación
    bool rec = edit->getTransport().isRecording();

    if (rec && ! wasRecording)
        recordingStarted();

    if (! rec && wasRecording && ! edit->getTransport().isRecordingStopping())
    {
        // Damos un momento a Tracktion para crear los clips grabados
        juce::Timer::callAfterDelay (250, [this] { recordingFinished(); });
    }

    if (! edit->getTransport().isRecordingStopping())
        wasRecording = rec;

    // Los teclados MIDI se pueden conectar con la app abierta: los enganchamos solos
    if (++timerTicks % 10 == 0)
        connectMidiInputs();

    // Autoguardado cada 2 minutos si hay cambios
    if (timerTicks % 1200 == 0)
        autosaveNow();
}

//==============================================================================
double AudioEngine::getBpm() const
{
    if (auto* t = edit->tempoSequence.getTempo (0))
        return t->getBpm();

    return 120.0;
}

void AudioEngine::setBpm (double bpm)
{
    if (auto* t = edit->tempoSequence.getTempo (0))
        t->setBpm (juce::jlimit (20.0, 300.0, bpm));
}

bool AudioEngine::isMetronomeOn() const        { return edit->clickTrackEnabled.get(); }
void AudioEngine::setMetronomeOn (bool on)     { edit->clickTrackEnabled = on; }

juce::String AudioEngine::getTimeSignature() const
{
    if (auto* ts = edit->tempoSequence.getTimeSig (0))
        return ts->getStringTimeSig();

    return "4/4";
}

void AudioEngine::setTimeSignature (const juce::String& s)
{
    if (auto* ts = edit->tempoSequence.getTimeSig (0))
    {
        edit->getUndoManager().beginNewTransaction (txt ("Cambiar compás"));
        ts->setStringTimeSig (s);
    }
}

//==============================================================================
namespace
{
    // Parámetros automatizables de una pista, en orden estable (plugin a plugin)
    std::vector<std::pair<te::Plugin*, juce::Array<te::AutomatableParameter*>>> getTrackParams (te::AudioTrack& t)
    {
        std::vector<std::pair<te::Plugin*, juce::Array<te::AutomatableParameter*>>> result;

        for (auto* p : t.pluginList.getPlugins())
            result.push_back ({ p, p->getAutomatableParameters() });

        return result;
    }
}

void AudioEngine::removeAutomation (te::AudioTrack& track, te::BeatRange range)
{
    auto timeRange = edit->tempoSequence.toTime (range);

    for (auto& [plugin, params] : getTrackParams (track))
        for (auto* param : params)
            if (param->getCurve().getNumPoints() > 0)
                param->getCurve().removePoints (te::EditTimeRange (timeRange), &edit->getUndoManager());
}

void AudioEngine::transferAutomation (te::AudioTrack& source, te::BeatRange sourceRange,
                                      te::AudioTrack& dest, double deltaBeats, bool copy)
{
    auto& tempo = edit->tempoSequence;
    auto* um = &edit->getUndoManager();
    auto srcTime = tempo.toTime (sourceRange);
    auto destRange = te::BeatRange (sourceRange.getStart() + te::BeatDuration::fromBeats (deltaBeats), sourceRange.getLength());
    auto destTime = tempo.toTime (destRange);

    auto srcParams = getTrackParams (source);
    auto dstParams = getTrackParams (dest);

    for (size_t pi = 0; pi < srcParams.size(); ++pi)
    {
        auto* srcPlugin = srcParams[pi].first;

        // El plugin equivalente en la pista de destino (mismo tipo, mismo orden)
        te::Plugin* dstPlugin = nullptr;
        juce::Array<te::AutomatableParameter*> dstList;

        if (&source == &dest)
        {
            dstPlugin = srcPlugin;
            dstList = srcParams[pi].second;
        }
        else
        {
            for (auto& [p, list] : dstParams)
            {
                if (p->getPluginType() == srcPlugin->getPluginType())
                {
                    dstPlugin = p;
                    dstList = list;
                    break;
                }
            }
        }

        auto& srcList = srcParams[pi].second;

        for (int i = 0; i < srcList.size(); ++i)
        {
            auto& srcCurve = srcList[i]->getCurve();

            if (srcCurve.getNumPoints() == 0)
                continue;

            // Puntos del tramo de origen
            struct Pt { double beat; float value, curve; };
            std::vector<Pt> pts;

            for (int k = 0; k < srcCurve.getNumPoints(); ++k)
            {
                auto t = srcCurve.getPointTime (k);

                if (t >= srcTime.getStart() && t < srcTime.getEnd())
                    pts.push_back ({ tempo.toBeats (t).inBeats(), srcCurve.getPointValue (k), srcCurve.getPointCurve (k) });
            }

            if (pts.empty())
                continue;

            if (! copy)
                srcCurve.removePoints (te::EditTimeRange (srcTime), um);

            if (dstPlugin == nullptr || i >= dstList.size())
                continue;

            auto& dstCurve = dstList[i]->getCurve();
            dstCurve.removePoints (te::EditTimeRange (destTime), um);

            for (auto& pt : pts)
                dstCurve.addPoint (tempo.toTime (te::BeatPosition::fromBeats (pt.beat + deltaBeats)), pt.value, pt.curve, um);
        }
    }
}

bool AudioEngine::isCycleOn() const            { return edit->getTransport().looping.get(); }
void AudioEngine::setCycleOn (bool on)         { edit->getTransport().looping = on; }

te::BeatRange AudioEngine::getCycleRange() const
{
    return edit->tempoSequence.toBeats (edit->getTransport().getLoopRange());
}

void AudioEngine::setCycleRange (te::BeatRange r)
{
    if (r.getLength() <= te::BeatDuration::fromBeats (0.25))
        return;

    edit->getTransport().setLoopRange (edit->tempoSequence.toTime (r));
}

//==============================================================================
void AudioEngine::refreshAudioReport()
{
    audioReport = describeCurrentDevice (getDeviceManager());
}

AudioDeviceReport AudioEngine::repairAudio()
{
    audioReport = findWorkingAudioSetup (getDeviceManager());

    if (audioReport.ok)
        engine.getDeviceManager().saveSettings();

    return audioReport;
}

}
