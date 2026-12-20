#pragma once

#include "Engine/AudioEngine.h"

namespace valley
{
    /** Ventana «Monitor de CPU»: cuánto gasta cada pista (instrumento y efectos) y cada efecto, de más a menos.
        Sirve para ver qué congelar o qué cambiar cuando el ordenador va justo. */
    class CpuMonitorPanel  : public juce::Component,
                             private juce::Timer
    {
    public:
        explicit CpuMonitorPanel (AudioEngine&);
        ~CpuMonitorPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        void mouseUp (const juce::MouseEvent&) override;

        /** Abre la ventana (o la trae delante si ya está abierta). */
        static void show (AudioEngine&);

    private:
        AudioEngine& audio;
        AudioEngine::CpuReport report;
        juce::Viewport viewport;

        struct List;
        std::unique_ptr<List> list;
        juce::StringArray expanded;   // pistas desplegadas (se ven sus efectos)

        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CpuMonitorPanel)
    };
}
