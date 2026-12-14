#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /** Barra superior: proyecto, transporte, grabación, ciclo, tempo, metrónomo y audio. */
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

        std::function<void()> onNew, onOpen, onSave, onSaveAs, onAudioSettings, onExport;
        std::function<void (const juce::File&)> onOpenRecent;
        std::function<void()> onImportAudio;
        std::function<void (int)> onRecoverAutosave;

    private:
        AudioEngine& audio;

        juce::TextButton fileButton { valley::txt ("Archivo ▾") };
        juce::TextButton toStartButton, playButton, stopButton, recordButton;
        juce::TextButton recordOptionsButton { valley::txt ("Grabación ▾") };
        juce::TextButton cycleButton { valley::txt ("Ciclo") };
        juce::TextButton metronomeButton { valley::txt ("Metrónomo") };
        juce::TextButton automationButton { valley::txt ("Automatización") };
        juce::Slider bpmSlider { juce::Slider::IncDecButtons, juce::Slider::TextBoxLeft };
        juce::Label bpmLabel { {}, "BPM" };
        juce::ComboBox timeSigBox;
        juce::Label positionLabel, projectLabel, midiLed;
        juce::TextButton audioButton { valley::txt ("Audio") };

        void showFileMenu();
        void showRecordMenu();
        void timerCallback() override;
        void updateStates();

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TransportBar)
    };
}
