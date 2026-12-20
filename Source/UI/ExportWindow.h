#pragma once

#include "Engine/AudioEngine.h"
#include "Engine/Exporter.h"

namespace valley
{
    /** Ventana «Exportar»: formato, calidad, tramo, destino y progreso. */
    class ExportPanel  : public juce::Component,
                         private juce::Timer
    {
    public:
        explicit ExportPanel (AudioEngine&);
        ~ExportPanel() override;

        void paint (juce::Graphics&) override;
        void resized() override;

        /** Abre la ventana de exportación. */
        static void show (AudioEngine&);

    private:
        AudioEngine& audio;
        Exporter exporter;
        std::unique_ptr<juce::FileChooser> chooser;
        juce::File lastExport;
        double progressValue = 0.0;

        juce::Label title, formatLabel, qualityLabel, rateLabel, rangeLabel, loudnessLabel, info, status;
        juce::ComboBox formatBox, qualityBox, rateBox, rangeBox, loudnessBox;
        juce::ProgressBar progressBar { progressValue };
        juce::TextButton exportButton { valley::txt ("Exportar…") }, cancelButton { valley::txt ("Cancelar") },
                         showButton { valley::txt ("Abrir carpeta") };

        ExportSettings getSettings() const;
        void updateQualityOptions();
        void updateInfo();
        void startExport();
        void timerCallback() override;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ExportPanel)
    };
}
