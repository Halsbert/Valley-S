#include "DevicePanel.h"

namespace valley
{

//==============================================================================
/** Un mando giratorio conectado a un parámetro del instrumento. */
struct DevicePanel::Knob  : public juce::Component
{
    Knob (AudioEngine& a, te::AutomatableParameter::Ptr p, const juce::String& title)  : audio (a), param (p)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setRange (0.0, 1.0);
        slider.setValue (param->getCurrentNormalisedValue(), juce::dontSendNotification);
        slider.setMouseClickGrabsKeyboardFocus (false);
        slider.setWantsKeyboardFocus (false);

        if (auto def = param->getDefaultValue())
        {
            auto r = param->getValueRange();
            slider.setDoubleClickReturnValue (true, r.getLength() > 0.0f ? (*def - r.getStart()) / r.getLength() : 0.0);
        }

        slider.onDragStart = [this]
        {
            param->getEdit().getUndoManager().beginNewTransaction (param->getParameterName());
            audio.beginParameterGesture (*param);   // último parámetro tocado + grabación
        };
        slider.onDragEnd = [this] { audio.endParameterGesture (*param); };
        slider.onValueChange = [this]
        {
            param->setNormalisedParameter ((float) slider.getValue(), juce::sendNotificationSync);
            updateText();
        };

        addAndMakeVisible (slider);

        name.setText (title, juce::dontSendNotification);
        name.setJustificationType (juce::Justification::centred);
        name.setFont (juce::FontOptions (12.0f));
        name.setColour (juce::Label::textColourId, Colours::textDim);
        addAndMakeVisible (name);

        value.setJustificationType (juce::Justification::centred);
        value.setFont (juce::FontOptions (12.0f));
        addAndMakeVisible (value);

        updateText();
    }

    void updateText()
    {
        value.setText (param->getCurrentValueAsStringWithLabel(), juce::dontSendNotification);
    }

    /** Si el parámetro cambia desde fuera (automatización, otro control), lo reflejamos. */
    void syncFromParam()
    {
        auto v = (double) param->getCurrentNormalisedValue();

        if (std::abs (v - slider.getValue()) > 1.0e-4 && ! slider.isMouseButtonDown())
        {
            slider.setValue (v, juce::dontSendNotification);
            updateText();
        }
    }

    void resized() override
    {
        auto r = getLocalBounds();
        name.setBounds (r.removeFromTop (16));
        value.setBounds (r.removeFromBottom (16));
        slider.setBounds (r);
    }

    AudioEngine& audio;
    te::AutomatableParameter::Ptr param;
    juce::Slider slider;
    juce::Label name, value;
};

//==============================================================================
DevicePanel::DevicePanel (AudioEngine& a)
    : audio (a),
      keyboard (a.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard),
      pianoRoll (a),
      audioClipEditor (a)
{
    for (auto* b : { &instrumentTab, &pianoRollTab, &audioClipTab })
    {
        b->setWantsKeyboardFocus (false);
        b->setMouseClickGrabsKeyboardFocus (false);
        b->setColour (juce::TextButton::buttonOnColourId, Colours::accentAlt);
        b->setClickingTogglesState (false);
        addAndMakeVisible (b);
    }

    instrumentTab.setTooltip (txt ("Controles del instrumento de la pista"));
    pianoRollTab.setTooltip (txt ("Editor de notas del clip. Doble clic en un clip para abrirlo."));
    instrumentTab.onClick = [this] { showInstrument(); };
    pianoRollTab.onClick  = [this] { showPianoRoll (pianoRoll.getClip()); };
    audioClipTab.setTooltip (txt ("Warp, tono, ganancia y fundidos del clip de audio. Doble clic en un clip de audio para abrirlo."));
    audioClipTab.onClick  = [this] { showAudioClip (audioClipEditor.getClip()); };

    addChildComponent (pianoRoll);
    addChildComponent (audioClipEditor);

    titleLabel.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (titleLabel);

    keyboard.setAvailableRange (21, 108);
    keyboard.setLowestVisibleKey (48);
    keyboard.setKeyWidth (22.0f);
    keyboard.setOctaveForMiddleC (4);   // Do central = C4 (como en la mayoría de DAWs)
    keyboard.setKeyPressBaseOctave (baseOctave);   // la tecla A toca el Do central
    addAndMakeVisible (keyboard);

    octaveLabel.setJustificationType (juce::Justification::centred);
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

    updateOctaveLabel();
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

void DevicePanel::updateTabs()
{
    pianoRollVisible = (tab != Tab::instrument);
    instrumentTab.setToggleState (tab == Tab::instrument, juce::dontSendNotification);
    pianoRollTab.setToggleState (tab == Tab::pianoRoll, juce::dontSendNotification);
    audioClipTab.setToggleState (tab == Tab::audioClip, juce::dontSendNotification);

    pianoRoll.setVisible (tab == Tab::pianoRoll);
    audioClipEditor.setVisible (tab == Tab::audioClip);
    titleLabel.setVisible (tab == Tab::instrument);

    for (auto* k : knobs)
        k->setVisible (tab == Tab::instrument);

    resized();
    repaint();

    if (onTabChanged)
        onTabChanged();
}

juce::Rectangle<int> DevicePanel::getContentArea() const
{
    auto r = getLocalBounds().reduced (10, 0);
    r.removeFromTop (34);          // pestañas
    r.removeFromBottom (80 + 10);  // teclado
    r.removeFromBottom (6);
    return r;
}

DevicePanel::~DevicePanel()
{
    stopTimer();
}

void DevicePanel::rebuild()
{
    knobs.clear();

    auto* instrument = audio.getInstrument();

    if (instrument == nullptr)
    {
        auto* t = audio.getSelectedTrack();
        titleLabel.setText (t != nullptr && AudioEngine::isAudioTrack (*t)
                                ? txt ("Pista de audio: arrastra aquí archivos desde el explorador. Doble clic en un clip para editarlo.")
                                : txt ("Sin instrumento"), juce::dontSendNotification);
        resized();
        return;
    }

    titleLabel.setText (txt ("Instrumento · ") + instrument->getName() + txt ("  (sinte provisional)"),
                        juce::dontSendNotification);

    // Parámetros principales que se muestran como mandos
    const std::pair<const char*, const char*> wanted[] = {
        { "filterFreq",      "Corte" },
        { "filterResonance", "Resonancia" },
        { "ampAttack",       "Ataque" },
        { "ampDecay",        "Caída" },
        { "ampSustain",      "Sostén" },
        { "ampRelease",      "Liberación" },
        { "reverbMix",       "Reverb" },
        { "masterLevel",     "Volumen" }
    };

    auto params = instrument->getAutomatableParameters();

    for (auto& [id, title] : wanted)
        for (auto* p : params)
            if (p->paramID == id)
                addChildComponent (knobs.add (new Knob (audio, p, txt (title))));

    for (auto* k : knobs)
        k->setVisible (! pianoRollVisible);

    resized();
}

void DevicePanel::shiftOctave (int delta)
{
    baseOctave = juce::jlimit (1, 8, baseOctave + delta);
    keyboard.setKeyPressBaseOctave (baseOctave);

    // Desplaza la vista para que las teclas del ordenador queden visibles
    keyboard.setLowestVisibleKey (juce::jlimit (21, 96, baseOctave * 12 - 12));
    updateOctaveLabel();
}

void DevicePanel::updateOctaveLabel()
{
    // Con Do central = C4, la tecla A del ordenador toca C(baseOctave - 1)
    octaveLabel.setText (txt ("Teclado: C") + juce::String (baseOctave - 1), juce::dontSendNotification);
}

void DevicePanel::timerCallback()
{
    for (auto* k : knobs)
        k->syncFromParam();
}

void DevicePanel::paint (juce::Graphics& g)
{
    g.fillAll (Colours::panel);
    g.setColour (Colours::outline);
    g.drawHorizontalLine (0, 0.0f, (float) getWidth());

    if (! pianoRollVisible)
    {
        // Caja del instrumento
        auto box = getContentArea();
        g.setColour (Colours::panelLight);
        g.fillRoundedRectangle (box.toFloat(), 6.0f);
        g.setColour (Colours::accentAlt);
        g.fillRoundedRectangle (box.removeFromTop (3).toFloat(), 2.0f);
    }
}

void DevicePanel::resized()
{
    auto r = getLocalBounds().reduced (10);

    auto tabs = r.removeFromTop (24);
    instrumentTab.setBounds (tabs.removeFromLeft (110));
    tabs.removeFromLeft (4);
    pianoRollTab.setBounds (tabs.removeFromLeft (110));
    tabs.removeFromLeft (4);
    audioClipTab.setBounds (tabs.removeFromLeft (120));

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

    auto box = content.reduced (12, 8);
    titleLabel.setBounds (box.removeFromTop (24));

    const int knobWidth = 78;

    for (auto* k : knobs)
        k->setBounds (box.removeFromLeft (knobWidth).reduced (4, 0).withHeight (juce::jmin (box.getHeight(), 100)));
}

}
