#pragma once

#include "Common.h"
#include "AudioDeviceHelper.h"

namespace valley
{
    /** Cómo se graba encima de lo que ya hay (como en Logic). */
    enum class RecordMode
    {
        replace,   // sustituye lo que había en la zona grabada
        merge,     // mezcla las notas nuevas con las que había
        takes      // guarda cada pasada como una toma (carpeta de tomas)
    };

    /** Opciones de grabación. Se guardan entre sesiones. */
    struct RecordSettings
    {
        RecordMode mode = RecordMode::takes;
        bool countIn = true;                  // un compás de cuenta atrás
        juce::String quantise = "(none)";     // tipo de cuantización de Tracktion ("(none)", "1/4 beat"...)
    };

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

        // Proyectos recientes, autoguardado y recuperación
        juce::StringArray getRecentProjects() const;
        bool hasRecoverableAutosave() const;
        bool recoverAutosave();
        void discardAutosave();
        void autosaveNow();

        /** Se llama cada vez que se crea o abre un proyecto (la interfaz se reconstruye). */
        std::function<void()> onProjectChanged;
        /** Se llama cuando se añaden, borran o seleccionan pistas. */
        std::function<void()> onTracksChanged;

        //==============================================================================
        // Pistas
        juce::Array<te::AudioTrack*> getTracks() const;
        te::AudioTrack* getSelectedTrack() const;
        void selectTrack (te::AudioTrack*);
        te::AudioTrack* addInstrumentTrack();
        void deleteTrack (te::AudioTrack*);

        /** Instrumento de la pista seleccionada. */
        te::Plugin* getInstrument();
        static te::Plugin* getInstrumentOf (te::AudioTrack&);

        /** Estado del teclado en pantalla / teclado del ordenador. Las notas que
            se pulsen aquí suenan en la pista seleccionada. */
        juce::MidiKeyboardState& getKeyboardState()     { return keyboardState; }

        //==============================================================================
        // Tempo, metrónomo y ciclo
        double getBpm() const;
        void setBpm (double);
        bool isMetronomeOn() const;
        void setMetronomeOn (bool);

        juce::String getTimeSignature() const;
        void setTimeSignature (const juce::String&);   // "4/4", "3/4", "6/8"...

        bool isCycleOn() const;
        void setCycleOn (bool);
        te::BeatRange getCycleRange() const;
        void setCycleRange (te::BeatRange);

        //==============================================================================
        // Grabación
        void toggleRecord();
        bool isRecording() const;
        const RecordSettings& getRecordSettings() const    { return recordSettings; }
        void setRecordSettings (const RecordSettings&);

        //==============================================================================
        // Automatización que acompaña a los clips (como en Ableton)
        /** Mueve (o copia) los puntos de automatización de un tramo de una pista a otra posición/pista. */
        void transferAutomation (te::AudioTrack& source, te::BeatRange sourceRange,
                                 te::AudioTrack& dest, double deltaBeats, bool copy);
        /** Borra los puntos de automatización de un tramo de la pista. */
        void removeAutomation (te::AudioTrack&, te::BeatRange);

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
        te::EditItemID selectedTrackID;

        juce::MidiKeyboardState keyboardState;
        class KeyboardForwarder;
        std::unique_ptr<KeyboardForwarder> keyboardForwarder;

        RecordSettings recordSettings;
        std::unique_ptr<juce::PropertiesFile> settingsFile;

        // Seguimiento de la grabación para montar las carpetas de tomas
        bool wasRecording = false;
        te::EditItemID recordingTrackID;
        juce::Array<te::EditItemID> clipsBeforeRecording;
        int timerTicks = 0;
        juce::RecentlyOpenedFilesList recentFiles;

        void addToRecent (const juce::File&);
        juce::File getAutosaveFile() const;
        juce::File getAutosaveInfoFile() const;

        void setEdit (std::unique_ptr<te::Edit>, bool isUntitledProject);
        void prepareEdit();
        void addInstrumentTo (te::AudioTrack&);
        void connectMidiInputs();
        void applyRecordSettings();
        void loadSettings();
        void saveSettings();
        void recordingStarted();
        void recordingFinished();
        void timerCallback() override;
        juce::File createUntitledFile() const;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioEngine)
    };

    /** Utilidades para clips MIDI. */
    namespace ClipHelpers
    {
        /** Convierte las notas de una toma de un clip en una secuencia con tiempos absolutos (segundos). */
        juce::MidiMessageSequence takeToSequence (te::MidiClip&, int takeIndex);
    }
}
