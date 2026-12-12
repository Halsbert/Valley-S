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

    // Si el sistema no ha podido abrir la salida por defecto, buscamos una que funcione.
    refreshAudioReport();

    if (! audioReport.ok)
        repairAudio();

    // Dispositivo MIDI virtual para tocar con el teclado del ordenador (si ya existe, no pasa nada).
    [[maybe_unused]] auto r = dm.createVirtualMidiDevice (virtualKeyboardName);

    keyboardForwarder = std::make_unique<KeyboardForwarder> (*this);

    newProject();
    startTimer (1000);
}

AudioEngine::~AudioEngine()
{
    stopTimer();
    keyboardForwarder.reset();

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    edit.reset();
    engine.getTemporaryFileManager().getTempDirectory().deleteRecursively();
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
    return true;
}

bool AudioEngine::saveProject (std::function<void (bool)> onDone)
{
    if (edit == nullptr || untitled)
        return false;

    te::EditFileOperations (*edit).save (true, true, false, std::move (onDone));
    return true;
}

void AudioEngine::saveProjectAs (const juce::File& target, std::function<void (bool)> onDone)
{
    if (edit == nullptr)
        return;

    auto file = target.withFileExtension (projectExtension);
    edit->editFileRetriever = [file] { return file; };
    untitled = false;

    te::EditFileOperations (*edit).save (true, true, false, std::move (onDone));
}

void AudioEngine::setEdit (std::unique_ptr<te::Edit> newEdit, bool isUntitledProject)
{
    keyboardState.allNotesOff (0);

    if (edit != nullptr)
        edit->getTransport().stop (false, true);

    edit = std::move (newEdit);
    untitled = isUntitledProject;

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
        setBpm (120.0);

    // Garantiza al menos una pista con un instrumento
    edit->ensureNumberOfAudioTracks (1);

    if (auto* track = getInstrumentTrack())
    {
        if (track->getName().isEmpty() || track->getName().startsWith ("Track"))
            track->setName (txt ("Sinte 1"));

        if (getInstrument() == nullptr)
        {
            auto plugin = edit->getPluginCache().createNewPlugin (te::FourOscPlugin::xmlTypeName, {});

            if (plugin != nullptr)
            {
                if (auto vt = juce::ValueTree::fromXml (initPatch); vt.isValid())
                    plugin->restorePluginStateFromValueTree (vt);

                track->pluginList.insertPlugin (plugin, 0, nullptr);
            }
        }
    }

    edit->getTransport().ensureContextAllocated();
    connectMidiInputs();
    edit->restartPlayback();

    if (untitled)
        edit->resetChangedStatus();
}

void AudioEngine::connectMidiInputs()
{
    if (edit == nullptr)
        return;

    auto* track = getInstrumentTrack();

    if (track == nullptr)
        return;

    // Activa todas las entradas MIDI (teclados físicos y el teclado virtual)
    for (auto& d : engine.getDeviceManager().getMidiInDevices())
    {
        if (d == nullptr)
            continue;

        if (! d->isEnabled())
            d->setEnabled (true);

        if (d->getMonitorMode() != te::InputDevice::MonitorMode::on)
            d->setMonitorMode (te::InputDevice::MonitorMode::on);
    }

    bool changed = false;

    // Y las conecta a la pista del instrumento
    for (auto* instance : edit->getAllInputDevices())
    {
        auto type = instance->getInputDevice().getDeviceType();

        if (type != te::InputDevice::physicalMidiDevice && type != te::InputDevice::virtualMidiDevice)
            continue;

        if (! instance->getTargets().contains (track->itemID))
        {
            [[maybe_unused]] auto res = instance->setTarget (track->itemID, false, nullptr);
            changed = true;
        }
    }

    if (changed)
        edit->restartPlayback();
}

void AudioEngine::timerCallback()
{
    // Los teclados MIDI se pueden conectar con la app abierta: los enganchamos solos
    connectMidiInputs();
}

//==============================================================================
te::AudioTrack* AudioEngine::getInstrumentTrack()
{
    if (edit == nullptr)
        return nullptr;

    auto tracks = te::getAudioTracks (*edit);
    return tracks.isEmpty() ? nullptr : tracks.getFirst();
}

te::Plugin* AudioEngine::getInstrument()
{
    if (auto* track = getInstrumentTrack())
        for (auto* p : track->pluginList.getPlugins())
            if (p->isSynth())
                return p;

    return nullptr;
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
