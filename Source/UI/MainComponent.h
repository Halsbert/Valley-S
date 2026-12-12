#pragma once

#include "Engine/AudioEngine.h"
#include "UI/ValleyLookAndFeel.h"
#include "UI/TransportBar.h"
#include "UI/TrackArea.h"
#include "UI/DevicePanel.h"

namespace valley
{
    /**
        Ventana principal de Valley S.

        +------------------------------------------------+
        |  Transporte (arriba)                           |
        +------------------------------------------------+
        |  Pistas + timeline (centro)                    |
        +------------------------------------------------+
        |  Instrumento / efectos + teclado (abajo)       |
        +------------------------------------------------+
    */
    class MainComponent  : public juce::Component,
                           private juce::Timer
    {
    public:
        explicit MainComponent (AudioEngine&);
        ~MainComponent() override;

        void paint (juce::Graphics&) override;
        void resized() override;
        bool keyPressed (const juce::KeyPress&) override;

        /** Pregunta si hay cambios sin guardar y, si se acepta, ejecuta la acción. */
        void confirmDiscardChanges (std::function<void()> action);

    private:
        AudioEngine& audio;
        ValleyLookAndFeel lookAndFeel;
        juce::TooltipWindow tooltips { this, 600 };

        TransportBar transportBar;
        TrackArea trackArea;
        DevicePanel devicePanel;

        std::unique_ptr<juce::FileChooser> chooser;

        void newProject();
        void openProject();
        void saveProject();
        void saveProjectAs();
        void onProjectChanged();
        void showSaveResult (bool ok);
        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainComponent)
    };
}
