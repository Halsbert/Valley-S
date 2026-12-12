#include "DevicePanel.h"

namespace valley
{

//==============================================================================
/** Un mando giratorio conectado a un parámetro del instrumento. */
struct DevicePanel::Knob  : public juce::Component
{
    Knob (te::AutomatableParameter::Ptr p, const juce::String& title)  : param (p)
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

    te::AutomatableParameter::Ptr param;
    juce::Slider slider;
    juce::Label name, value;
};

//==============================================================================
DevicePanel::DevicePanel (AudioEngine& a)
    : audio (a),
      keyboard (a.getKeyboardState(), juce::MidiKeyboardComponent::horizontalKeyboard)
{
    titleLabel.setFont (juce::FontOptions (14.0f, juce::Font::bold));
    addAndMakeVisible (titleLabel);

    keyboard.setAvailableRange (21, 108);
    keyboard.setLowestVisibleKey (48);
    keyboard.setKeyWidth (22.0f);
    keyboard.setOctaveForMiddleC (4);   // Do central = C4 (como en la mayoría de DAWs)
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
    rebuild();
    startTimerHz (15);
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
        titleLabel.setText (txt ("Sin instrumento"), juce::dontSendNotification);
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
                addAndMakeVisible (knobs.add (new Knob (p, txt (title))));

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

    // Caja del instrumento
    auto box = getLocalBounds().reduced (10).withTrimmedBottom (keyboard.getHeight() + 6);
    g.setColour (Colours::panelLight);
    g.fillRoundedRectangle (box.toFloat(), 6.0f);
    g.setColour (Colours::accentAlt);
    g.fillRoundedRectangle (box.removeFromTop (3).toFloat(), 2.0f);
}

void DevicePanel::resized()
{
    auto r = getLocalBounds().reduced (10);

    auto keysRow = r.removeFromBottom (80);
    auto side = keysRow.removeFromLeft (90);
    octaveLabel.setBounds (side.removeFromTop (26));
    side.removeFromTop (6);
    octaveDown.setBounds (side.removeFromLeft (42).withHeight (28));
    side.removeFromLeft (6);
    octaveUp.setBounds (side.withHeight (28));
    keysRow.removeFromLeft (8);
    keyboard.setBounds (keysRow);

    r.removeFromBottom (6);
    auto box = r.reduced (12, 8);
    titleLabel.setBounds (box.removeFromTop (24));

    const int knobWidth = 78;

    for (auto* k : knobs)
        k->setBounds (box.removeFromLeft (knobWidth).reduced (4, 0));
}

}
