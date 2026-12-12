#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /** Barra superior: proyecto, transporte, tempo, metrónomo, posición y audio. */
    class TransportBar  : public juce::Component,
                          private juce::Timer
    {
    public:
        explicit TransportBar (AudioEngine&);
        ~TransportBar() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Refresca todo tras abrir o crear un proyecto. */
        void refreshFromProject();

        std::function<void()> onNew, onOpen, onSave, onSaveAs, onAudioSettings;

    private:
        AudioEngine& audio;

        juce::TextButton newButton    { valley::txt ("Nuevo") },
                         openButton   { valley::txt ("Abrir") },
                         saveButton   { valley::txt ("Guardar") },
                         saveAsButton { valley::txt ("Guardar como") };

        juce::TextButton toStartButton, playButton, stopButton;
        juce::TextButton metronomeButton { valley::txt ("Metrónomo") };
        juce::Slider bpmSlider { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
        juce::Label bpmLabel { {}, "BPM" };
        juce::Label positionLabel, projectLabel;
        juce::TextButton audioButton { valley::txt ("Audio") };

        void timerCallback() override;
        void updatePlayState();

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportBar)
    };
}
