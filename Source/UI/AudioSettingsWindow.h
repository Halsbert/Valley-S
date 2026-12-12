#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /**
        Ajustes de audio con diagnóstico: muestra qué dispositivo está abierto,
        el motivo exacto si algo falla, y un botón que busca solo una
        configuración que funcione.
    */
    class AudioSettingsPanel  : public juce::Component,
                                private juce::ChangeListener
    {
    public:
        explicit AudioSettingsPanel (AudioEngine&);
        ~AudioSettingsPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Abre la ventana de ajustes de audio. */
        static void show (AudioEngine&);

    private:
        AudioEngine& audio;
        juce::Label statusLabel;
        juce::TextButton repairButton { valley::txt ("Buscar configuración que funcione") };
        juce::AudioDeviceSelectorComponent selector;
        juce::TextEditor log;

        void updateStatus();
        void changeListenerCallback (juce::ChangeBroadcaster*) override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioSettingsPanel)
    };
}
