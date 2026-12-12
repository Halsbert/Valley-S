#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /**
        Franja inferior (estilo Ableton): los controles del instrumento de la
        pista y el teclado para tocar con el ratón o con el teclado del ordenador.
    */
    class DevicePanel  : public juce::Component,
                         private juce::Timer
    {
    public:
        explicit DevicePanel (AudioEngine&);
        ~DevicePanel() override;

        void rebuild();

        void paint (juce::Graphics&) override;
        void resized() override;

        juce::MidiKeyboardComponent& getKeyboard()     { return keyboard; }

        /** Cambia la octava del teclado del ordenador (Z / X, como en Logic). */
        void shiftOctave (int delta);

    private:
        AudioEngine& audio;

        struct Knob;
        juce::OwnedArray<Knob> knobs;
        juce::Label titleLabel, octaveLabel;
        juce::TextButton octaveDown { "-" }, octaveUp { "+" };
        juce::MidiKeyboardComponent keyboard;
        int baseOctave = 5;

        void updateOctaveLabel();
        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (DevicePanel)
    };
}
