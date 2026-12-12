#pragma once

#include "Common.h"
#include "AudioDeviceHelper.h"

namespace valley
{
    /**
        El corazón de Valley S.: crea el motor de Tracktion, abre el audio,
        y mantiene el proyecto (Edit) abierto.

        La interfaz nunca toca Tracktion directamente para abrir o guardar:
        siempre pasa por aquí.
    */
    class AudioEngine  : private juce::Timer
    {
    public:
        AudioEngine();
        ~AudioEngine() override;

        te::Engine& getEngine()                         { return engine; }
        te::Edit& getEdit()                             { return *edit; }
        te::TransportControl& getTransport()            { return edit->getTransport(); }
        juce::AudioDeviceManager& getDeviceManager()    { return engine.getDeviceManager().deviceManager; }

        //==============================================================================
        // Proyecto
        void newProject();
        bool openProject (const juce::File&);
        /** Guarda el proyecto. Si no tiene título, no hace nada y devuelve false. */
        bool saveProject (std::function<void (bool ok)> onDone = nullptr);
        void saveProjectAs (const juce::File&, std::function<void (bool ok)> onDone = nullptr);
        bool isUntitled() const                         { return untitled; }
        bool hasUnsavedChanges() const;
        juce::String getProjectName() const;
        juce::File getProjectsFolder() const;

        /** Se llama cada vez que se crea o abre un proyecto (la interfaz se reconstruye). */
        std::function<void()> onProjectChanged;

        //==============================================================================
        // Instrumento y teclado
        te::AudioTrack* getInstrumentTrack();
        te::Plugin* getInstrument();

        /** Estado del teclado en pantalla / teclado del ordenador. Las notas que
            se pulsen aquí suenan en la pista del instrumento. */
        juce::MidiKeyboardState& getKeyboardState()     { return keyboardState; }

        //==============================================================================
        // Tempo y metrónomo
        double getBpm() const;
        void setBpm (double);
        bool isMetronomeOn() const;
        void setMetronomeOn (bool);

        //==============================================================================
        // Audio
        const AudioDeviceReport& getAudioReport() const    { return audioReport; }
        AudioDeviceReport repairAudio();                  // busca una configuración que funcione
        void refreshAudioReport();

    private:
        te::Engine engine { "Valley S" };
        std::unique_ptr<te::Edit> edit;
        bool untitled = true;
        AudioDeviceReport audioReport;

        juce::MidiKeyboardState keyboardState;
        class KeyboardForwarder;
        std::unique_ptr<KeyboardForwarder> keyboardForwarder;

        void setEdit (std::unique_ptr<te::Edit>, bool isUntitledProject);
        void prepareEdit();
        void connectMidiInputs();
        void timerCallback() override;
        juce::File createUntitledFile() const;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
    };
}
