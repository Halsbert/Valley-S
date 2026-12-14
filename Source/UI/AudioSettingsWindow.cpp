#include "AudioSettingsWindow.h"

namespace valley
{

AudioSettingsPanel::AudioSettingsPanel (AudioEngine& a)
    : audio (a),
      selector (a.getDeviceManager(),
                0, 16,     // entradas (para grabar en pistas de audio)
                1, 2,      // salidas: mono o estéreo
                true,      // mostrar entradas MIDI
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

    addAndMakeVisible (selector);

    log.setMultiLine (true);
    log.setReadOnly (true);
    log.setScrollbarsShown (true);
    log.setFont (juce::FontOptions (12.0f));
    log.setText (txt ("Consejo: si oyes cortes o clics, sube el tamaño del buffer (1024 o 2048)."));
    addAndMakeVisible (log);

    audio.getDeviceManager().addChangeListener (this);
    updateStatus();

    setSize (560, 640);
}

AudioSettingsPanel::~AudioSettingsPanel()
{
    audio.getDeviceManager().removeChangeListener (this);
    audio.getEngine().getDeviceManager().saveSettings();
}

void AudioSettingsPanel::changeListenerCallback (juce::ChangeBroadcaster*)
{
    updateStatus();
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
