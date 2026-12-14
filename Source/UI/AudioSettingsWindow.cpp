#include "AudioSettingsWindow.h"

namespace valley
{

AudioSettingsPanel::AudioSettingsPanel (AudioEngine& a)
    : audio (a),
      selector (a.getDeviceManager(),
                0, 16,     // entradas (para grabar en pistas de audio)
                1, 2,      // salidas: mono o estéreo
                false,     // las entradas MIDI van en su propia sección (más abajo)
                false,     // sin salida MIDI
                true,      // canales estéreo por parejas
                false)
{
    statusLabel.setJustificationType (juce::Justification::centredLeft);
    statusLabel.setFont (juce::FontOptions (14.0f));
    addAndMakeVisible (statusLabel);

    repairButton.setTooltip (txt ("Prueba tipos de driver, salidas, frecuencias y buffers hasta que uno funcione"));
    repairButton.onClick = [this]
    {
        auto report = audio.repairAudio();

        log.setText (txt ("Intentos:\n") + report.attempts.joinIntoString ("\n"));
        log.moveCaretToEnd();
        updateStatus();
    };
    addAndMakeVisible (repairButton);

    midiTitle.setText (txt ("Teclados y controladores MIDI"), juce::dontSendNotification);
    midiTitle.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (midiTitle);
    midiActivityLabel.setFont (juce::FontOptions (13.0f));
    addAndMakeVisible (midiActivityLabel);
    refreshMidiList();
    startTimerHz (10);

    addAndMakeVisible (selector);

    log.setMultiLine (true);
    log.setReadOnly (true);
    log.setScrollbarsShown (true);
    log.setFont (juce::FontOptions (12.0f));
    log.setText (txt ("Consejo: si oyes cortes o clics, sube el tamaño del buffer (1024 o 2048)."));
    addAndMakeVisible (log);

    audio.getDeviceManager().addChangeListener (this);
    updateStatus();

    setSize (560, 780);
}

AudioSettingsPanel::~AudioSettingsPanel()
{
    stopTimer();
    audio.getDeviceManager().removeChangeListener (this);
    audio.getEngine().getDeviceManager().saveSettings();
}

void AudioSettingsPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateStatus();
}

void AudioSettingsPanel::refreshMidiList()
{
    auto inputs = audio.getMidiInputs();
    juce::StringArray names;

    for (auto& i : inputs)
        names.add (i.name);

    if (names == shownMidiInputs && midiToggles.size() == inputs.size())
    {
        for (int i = 0; i < inputs.size(); ++i)
            midiToggles[i]->setToggleState (inputs[i].enabled, juce::dontSendNotification);

        return;
    }

    shownMidiInputs = names;
    midiToggles.clear();

    for (auto& i : inputs)
    {
        auto* t = midiToggles.add (new juce::ToggleButton (i.name));
        t->setToggleState (i.enabled, juce::dontSendNotification);
        auto name = i.name;
        t->onClick = [this, t, name] { audio.setMidiInputEnabled (name, t->getToggleState()); };
        addAndMakeVisible (t);
    }

    resized();
}

void AudioSettingsPanel::timerCallback()
{
    // Enchufar o desenchufar un teclado se ve aquí sin cerrar la ventana
    static int ticks = 0;

    if (++ticks % 20 == 0)
        refreshMidiList();

    const auto ms = audio.getMsSinceMidiActivity();
    const bool active = ms < 300;
    midiActivityLabel.setText (shownMidiInputs.isEmpty() ? txt ("No hay ningún teclado MIDI conectado (se detecta solo al enchufarlo)")
                                                         : (active ? txt ("● Llegan notas") : txt ("○ Toca una tecla para comprobarlo")),
                               juce::dontSendNotification);
    midiActivityLabel.setColour (juce::Label::textColourId, active ? Colours::play : Colours::textDim);
}

void AudioSettingsPanel::updateStatus()
{
    audio.refreshAudioReport();
    auto& r = audio.getAudioReport();

    statusLabel.setText ((r.ok ? txt ("Funcionando: ") : txt ("Problema: ")) + r.getSummary(),
                         juce::dontSendNotification);
    statusLabel.setColour (juce::Label::textColourId, r.ok ? Colours::play : Colours::record);
}

void AudioSettingsPanel::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
}

void AudioSettingsPanel::resized()
{
    auto r = getLocalBounds().reduced (12);
    statusLabel.setBounds (r.removeFromTop (40));
    r.removeFromTop (6);
    repairButton.setBounds (r.removeFromTop (30).removeFromLeft (280));
    r.removeFromTop (10);
    log.setBounds (r.removeFromBottom (110));
    r.removeFromBottom (8);

    // Sección MIDI encima del registro
    const int rows = juce::jmax (1, midiToggles.size());
    auto midi = r.removeFromBottom (24 + 22 + rows * 24);
    midiTitle.setBounds (midi.removeFromTop (24));
    midiActivityLabel.setBounds (midi.removeFromTop (22));

    for (auto* t : midiToggles)
        t->setBounds (midi.removeFromTop (24));

    r.removeFromBottom (8);
    selector.setBounds (r);
}

void AudioSettingsPanel::show (AudioEngine& audio)
{
    juce::DialogWindow::LaunchOptions o;
    o.dialogTitle = txt ("Ajustes de audio");
    o.dialogBackgroundColour = Colours::panel;
    o.content.setOwned (new AudioSettingsPanel (audio));
    o.useNativeTitleBar = true;
    o.resizable = true;
    o.launchAsync();
}

}
