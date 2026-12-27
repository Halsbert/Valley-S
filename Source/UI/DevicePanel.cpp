#include "DevicePanel.h"
#include "Widgets.h"
#include "ComputerKeyboard.h"

namespace valley
{

//==============================================================================
DevicePanel::DevicePanel (AudioEngine& a)
    : audio (a),
      keyboard (a.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard),
      pianoRoll (a),
      audioClipEditor (a),
      rack (a, &keyboard),
      mixer (a)
{
    for (auto* b : { &instrumentTab, &mixerTab, &pianoRollTab, &audioClipTab })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        b->getProperties().set ("valleyTab", true);
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }

    instrumentTab.setTooltip (txt ("Instrumento y efectos de la pista seleccionada"));
    mixerTab.setTooltip (txt ("Mezclador: todas las pistas y el máster"));
    mixerTab.onClick = [this] { showMixer(); };
    pianoRollTab.setTooltip (txt ("Editor de notas del clip. Doble clic en un clip para abrirlo."));
    instrumentTab.onClick = [this] { showInstrument(); };
    pianoRollTab.onClick  = [this] { showPianoRoll (pianoRoll.getClip()); };
    audioClipTab.setTooltip (txt ("Warp, tono, ganancia y fundidos del clip de audio. Doble clic en un clip de audio para abrirlo."));
    audioClipTab.onClick  = [this] { showAudioClip (audioClipEditor.getClip()); };

    addChildComponent (pianoRoll);
    addChildComponent (audioClipEditor);
    addChildComponent (rack);
    addChildComponent (mixer);

    mixer.onShowDevices = [this] (te::AudioTrack* t)
    {
        if (t != nullptr)
            audio.selectTrack (t);

        showDevices (t == nullptr);
    };

    keyboard.setAvailableRange (21, 108);
    keyboard.setLowestVisibleKey (48);
    keyboard.setKeyWidth (22.0f);
    // Teclado sobrio, a juego con el tema: blancas grises claras, negras casi negras, pulsadas en ámbar
    keyboard.setColour (juce::MidiKeyboardComponent::whiteNoteColourId, juce::Colour (0xffc9ced5));
    keyboard.setColour (juce::MidiKeyboardComponent::blackNoteColourId, juce::Colour (0xff15181c));
    keyboard.setColour (juce::MidiKeyboardComponent::keySeparatorLineColourId, juce::Colour (0xff8a929c));
    keyboard.setColour (juce::MidiKeyboardComponent::mouseOverKeyOverlayColourId, Colours::accent.withAlpha (0.25f));
    keyboard.setColour (juce::MidiKeyboardComponent::keyDownOverlayColourId, Colours::accent.withAlpha (0.85f));
    keyboard.setColour (juce::MidiKeyboardComponent::textLabelColourId, juce::Colour (0xff4a525c));
    keyboard.setColour (juce::MidiKeyboardComponent::shadowColourId, juce::Colours::transparentBlack);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonBackgroundColourId, Colours::panelLight);
    keyboard.setColour (juce::MidiKeyboardComponent::upDownButtonArrowColourId, Colours::textDim);
    keyboard.setOctaveForMiddleC (4);   // Do central = C4 (como en la mayoría de DAWs)
    keyboard.setKeyPressBaseOctave (baseOctave);   // la tecla A toca el Do central
    addAndMakeVisible (keyboard);

    octaveLabel.setJustificationType (juce::Justification::centred);
    octaveLabel.setFont (juce::Font (Fonts::ui (11.0f)));
    octaveLabel.setColour (juce::Label::textColourId, Colours::textDim);
    addAndMakeVisible (octaveLabel);

    for (auto* b : { &octaveDown, &octaveUp })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        addAndMakeVisible (b);
    }

    octaveDown.setTooltip (txt ("Bajar una octava (tecla Z)"));
    octaveUp.setTooltip (txt ("Subir una octava (tecla X)"));
    octaveDown.onClick = [this] { shiftOctave (-1); };
    octaveUp.onClick   = [this] { shiftOctave (+1); };

    auto& keys = ComputerKeyboard::get();
    keys.component = &keyboard;
    keys.state = &a.getKeyboardState();
    keys.shiftOctave = [this] (int delta) { shiftOctave (delta); };
    keys.baseOctave = baseOctave;
    setComputerKeyboardOn (audio.getSettings().getBoolValue ("computerKeyboard", true));

    updateTabs();
    rebuild();
    startTimerHz (15);
}

void DevicePanel::showPianoRoll (te::MidiClip* clip)
{
    if (clip != nullptr)
        pianoRoll.setClip (clip);

    tab = Tab::pianoRoll;
    updateTabs();
}

void DevicePanel::showAudioClip (te::WaveAudioClip* clip)
{
    if (clip != nullptr)
        audioClipEditor.setClip (clip);

    tab = Tab::audioClip;
    updateTabs();
}

void DevicePanel::showInstrument()
{
    tab = Tab::instrument;
    updateTabs();
}

void DevicePanel::showMixer()
{
    tab = Tab::mixer;
    updateTabs();
}

void DevicePanel::showDevices (bool master)
{
    if (master)                             audio.selectMaster();
    else if (audio.isMasterSelected())      audio.selectTrack (audio.getSelectedTrack());

    rack.showMaster (master);
    showInstrument();
}

void DevicePanel::updateTabs()
{
    pianoRollVisible = (tab != Tab::instrument);
    instrumentTab.setToggleState (tab == Tab::instrument, juce::dontSendNotification);
    mixerTab.setToggleState (tab == Tab::mixer, juce::dontSendNotification);
    pianoRollTab.setToggleState (tab == Tab::pianoRoll, juce::dontSendNotification);
    audioClipTab.setToggleState (tab == Tab::audioClip, juce::dontSendNotification);

    pianoRoll.setVisible (tab == Tab::pianoRoll);
    audioClipEditor.setVisible (tab == Tab::audioClip);
    rack.setVisible (tab == Tab::instrument);
    mixer.setVisible (tab == Tab::mixer);

    resized();
    repaint();

    if (onTabChanged)
        onTabChanged();
}

juce::Rectangle<int> DevicePanel::getContentArea() const
{
    auto r = getLocalBounds().reduced (10, 0);
    r.removeFromTop (43);          // pestañas
    r.removeFromBottom (80 + 10);  // teclado
    r.removeFromBottom (6);
    return r;
}

DevicePanel::~DevicePanel()
{
    stopTimer();

    if (auto& keys = ComputerKeyboard::get(); keys.component == &keyboard)
    {
        keys.release();
        keys.component = nullptr;
        keys.state = nullptr;
        keys.shiftOctave = nullptr;
    }
}

void DevicePanel::rebuild()
{
    // Los dispositivos de lo que esté elegido: la pista o el máster
    rack.showMaster (audio.isMasterSelected());

    mixer.rebuild();
}

void DevicePanel::shiftOctave (int delta)
{
    baseOctave = juce::jlimit (1, 8, baseOctave + delta);
    keyboard.setKeyPressBaseOctave (baseOctave);
    ComputerKeyboard::get().baseOctave = baseOctave;

    // Desplaza la vista para que las teclas del ordenador queden visibles
    keyboard.setLowestVisibleKey (juce::jlimit (21, 96, baseOctave * 12 - 12));
    updateOctaveLabel();
}

bool DevicePanel::isComputerKeyboardOn()
{
    return ComputerKeyboard::get().on;
}

void DevicePanel::setComputerKeyboardOn (bool on)
{
    auto& keys = ComputerKeyboard::get();
    keys.release();
    keys.on = on;

    // Apagado, el teclado de abajo no atiende a las letras: quedan libres para los atajos
    keyboard.clearKeyMappings();

    if (on)
    {
        const char* letters = "awsedftgyhujkolp;";

        for (int i = 0; i < ComputerKeyboard::numKeys; ++i)
            keyboard.setKeyPressForNote (juce::KeyPress (letters[i], 0, 0), i);
    }

    audio.getSettings().setValue ("computerKeyboard", on);
    updateOctaveLabel();
}

void DevicePanel::updateOctaveLabel()
{
    if (! isComputerKeyboardOn())
    {
        octaveLabel.setText (txt ("Teclado: apagado"), juce::dontSendNotification);
        return;
    }

    // Con Do central = C4, la tecla A del ordenador toca C(baseOctave - 1)
    octaveLabel.setText (txt ("Teclado: C") + juce::String (baseOctave - 1), juce::dontSendNotification);
}

void DevicePanel::timerCallback()
{
}

void DevicePanel::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    g.setColour (Colours::line);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());
    g.drawHorizontalLine (34, 0.0f, (float) getWidth());   // bajo las pestañas

}

void DevicePanel::resized()
{
    auto r = getLocalBounds().reduced (10);

    auto tabs = getLocalBounds().withHeight (35).withTrimmedLeft (10).withTrimmedTop (6);
    instrumentTab.setBounds (tabs.removeFromLeft (100));
    mixerTab.setBounds (tabs.removeFromLeft (96));
    pianoRollTab.setBounds (tabs.removeFromLeft (100));
    audioClipTab.setBounds (tabs.removeFromLeft (110));

    auto keysRow = r.removeFromBottom (80);
    auto side = keysRow.removeFromLeft (90);
    octaveLabel.setBounds (side.removeFromTop (26));
    side.removeFromTop (6);
    octaveDown.setBounds (side.removeFromLeft (42).withHeight (28));
    side.removeFromLeft (6);
    octaveUp.setBounds (side.withHeight (28));
    keysRow.removeFromLeft (8);
    keyboard.setBounds (keysRow);

    auto content = getContentArea();
    pianoRoll.setBounds (content);
    audioClipEditor.setBounds (content);
    rack.setBounds (content);
    mixer.setBounds (content);
}

}
