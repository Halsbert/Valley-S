#include "TransportBar.h"

namespace valley
{

TransportBar::TransportBar (AudioEngine& a)  : audio (a)
{
    for (auto* b : { &newButton, &openButton, &saveButton, &saveAsButton,
                     &toStartButton, &playButton, &stopButton, &metronomeButton, &audioButton })
        addAndMakeVisible (b);

    toStartButton.setButtonText (txt ("|◀"));
    playButton.setButtonText (txt ("▶"));
    stopButton.setButtonText (txt ("■"));

    toStartButton.setTooltip (txt ("Volver al inicio"));
    playButton.setTooltip (txt ("Reproducir (barra espaciadora)"));
    stopButton.setTooltip (txt ("Parar"));
    metronomeButton.setTooltip (txt ("Activar o desactivar el metrónomo"));
    audioButton.setTooltip (txt ("Ajustes de audio"));

    newButton.onClick    = [this] { if (onNew) onNew(); };
    openButton.onClick   = [this] { if (onOpen) onOpen(); };
    saveButton.onClick   = [this] { if (onSave) onSave(); };
    saveAsButton.onClick = [this] { if (onSaveAs) onSaveAs(); };
    audioButton.onClick  = [this] { if (onAudioSettings) onAudioSettings(); };

    toStartButton.onClick = [this] { audio.getTransport().setPosition (te::TimePosition()); };

    playButton.onClick = [this]
    {
        auto& t = audio.getTransport();

        if (t.isPlaying())  t.stop (false, false);
        else                t.play (false);
    };

    stopButton.onClick = [this]
    {
        auto& t = audio.getTransport();

        // Como en Logic: si ya está parado, vuelve al inicio
        if (t.isPlaying())  t.stop (false, false);
        else                t.setPosition (te::TimePosition());
    };

    metronomeButton.setClickingTogglesState (true);
    metronomeButton.onClick = [this] { audio.setMetronomeOn (metronomeButton.getToggleState()); };

    bpmSlider.setRange (20.0, 300.0, 0.1);
    bpmSlider.setTextBoxStyle (juce::Slider::TextBoxLeft, false, 60, 26);
    bpmSlider.onValueChange = [this] { audio.setBpm (bpmSlider.getValue()); };
    addAndMakeVisible (bpmSlider);

    bpmLabel.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (bpmLabel);

    positionLabel.setJustificationType (juce::Justification::centred);
    positionLabel.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    positionLabel.setColour (juce::Label::textColourId, Colours::accent);
    positionLabel.setColour (juce::Label::backgroundColourId, Colours::background);
    positionLabel.setColour (juce::Label::outlineColourId, Colours::outline);
    addAndMakeVisible (positionLabel);

    projectLabel.setColour (juce::Label::textColourId, Colours::textDim);
    projectLabel.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (projectLabel);

    refreshFromProject();
    startTimerHz (30);
}

TransportBar::~TransportBar()
{
    stopTimer();
}

void TransportBar::refreshFromProject()
{
    bpmSlider.setValue (audio.getBpm(), juce::dontSendNotification);
    metronomeButton.setToggleState (audio.isMetronomeOn(), juce::dontSendNotification);
    updatePlayState();
    timerCallback();
}

void TransportBar::updatePlayState()
{
    bool playing = audio.getTransport().isPlaying();
    playButton.setColour (juce::TextButton::buttonColourId, playing ? Colours::play : Colours::panelLight);
    playButton.setColour (juce::TextButton::textColourOffId, playing ? Colours::background : Colours::text);
}

void TransportBar::timerCallback()
{
    auto& edit = audio.getEdit();
    auto pos = audio.getTransport().getPosition();
    auto bb = edit.tempoSequence.toBarsAndBeats (pos);

    // Formato Logic: compás . tiempo . semicorchea
    auto beats = bb.beats.inBeats();
    int beat = (int) beats + 1;
    int sixteenth = (int) ((beats - std::floor (beats)) * 4.0) + 1;

    positionLabel.setText (juce::String (bb.bars + 1) + " . " + juce::String (beat) + " . " + juce::String (sixteenth),
                           juce::dontSendNotification);

    projectLabel.setText (audio.getProjectName() + (audio.hasUnsavedChanges() ? " *" : ""), juce::dontSendNotification);
    updatePlayState();
}

void TransportBar::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    g.setColour (Colours::outline);
    g.drawHorizontalLine (getHeight() - 1, 0.0f, (float) getWidth());

    g.setColour (Colours::accent);
    g.setFont (juce::FontOptions (18.0f, juce::Font::bold));
    g.drawText ("Valley S.", 12, 0, 100, getHeight(), juce::Justification::centredLeft);
}

void TransportBar::resized()
{
    auto r = getLocalBounds().reduced (8, 10);
    r.removeFromLeft (100);   // logotipo

    for (auto* b : { &newButton, &openButton, &saveButton })
    {
        b->setBounds (r.removeFromLeft (70));
        r.removeFromLeft (4);
    }

    saveAsButton.setBounds (r.removeFromLeft (110));

    audioButton.setBounds (r.removeFromRight (70));
    r.removeFromRight (8);
    projectLabel.setBounds (r.removeFromRight (180));

    // Centro: transporte + posición + tempo
    auto centreWidth = 44 * 3 + 12 + 150 + 12 + 40 + 110 + 12 + 100;
    auto c = r.withSizeKeepingCentre (juce::jmin (centreWidth, r.getWidth()), r.getHeight());

    toStartButton.setBounds (c.removeFromLeft (44));
    playButton.setBounds (c.removeFromLeft (44).reduced (2, 0));
    stopButton.setBounds (c.removeFromLeft (44));
    c.removeFromLeft (12);
    positionLabel.setBounds (c.removeFromLeft (150));
    c.removeFromLeft (12);
    bpmLabel.setBounds (c.removeFromLeft (40));
    bpmSlider.setBounds (c.removeFromLeft (110));
    c.removeFromLeft (12);
    metronomeButton.setBounds (c.removeFromLeft (100));
}

}
