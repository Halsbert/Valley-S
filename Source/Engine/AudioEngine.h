#pragma once

#include "Stretch/StretchCommon.h"

#include "Common.h"
#include "AudioDeviceHelper.h"
#include "NativeHelpers.h"
#include <set>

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
        juce::String audioInput;              // entrada para las pistas de audio (vacío = la primera)
        bool monitorInput = false;            // escuchar la entrada mientras se graba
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
        /** Las pistas del proyecto abierto cuyo instrumento ya no existe en Valley (el primer ORIGIN, borrado): sus notas siguen, pero no suenan. */
        juce::StringArray getTracksWithRemovedInstrument() const;
        juce::File getProjectsFolder() const;

        // Proyectos recientes, autoguardado y recuperación
        juce::StringArray getRecentProjects() const;

        /** Una copia de autoguardado (se guardan las 5 últimas). */
        struct AutosaveCopy { juce::File file; juce::String projectName; juce::Time time; juce::File original; };
        juce::Array<AutosaveCopy> getAutosaveCopies() const;

        /** true si la última sesión no se cerró bien (cuelgue o cierre forzado). */
        bool lastSessionCrashed() const     { return crashedLastTime; }
        bool recoverAutosave (const AutosaveCopy&);
        void autosaveNow();

        /** Se llama justo antes de cerrar el proyecto actual (para soltar lo que apunte a él). */
        std::function<void()> onProjectAboutToChange;

        /** Se llama cada vez que se crea o abre un proyecto (la interfaz se reconstruye). */
        std::function<void()> onProjectChanged;
        /** Se llama cuando se añaden, borran o seleccionan pistas. */
        std::function<void()> onTracksChanged;

        //==============================================================================
        // Pistas
        juce::Array<te::AudioTrack*> getTracks() const;
        te::AudioTrack* getSelectedTrack() const;
        void selectTrack (te::AudioTrack*);

        /** El máster también se puede elegir, para ver y poner sus efectos. La última pista sigue siendo la que se toca
            y se graba (getSelectedTrack); al elegir una pista, el máster deja de estarlo. */
        bool isMasterSelected() const                       { return masterSelected; }
        void selectMaster();
        /** La pista elegida, si no lo está el máster: para pintarla. */
        bool isSelected (const te::AudioTrack& t) const     { return ! masterSelected && getSelectedTrack() == &t; }
        te::AudioTrack* addInstrumentTrack();
        te::AudioTrack* addAudioTrack();
        static bool isAudioTrack (te::Track&);

        //==============================================================================
        // Enrutado (Routing.cpp): buses Aux, envíos, salidas, Track Stacks, grupos y bounce
        enum class TrackKind { instrument, audio, aux, stack };
        static TrackKind getTrackKind (te::Track&);
        /** Aux o Track Stack: pistas sin clips que suman lo que les llega. */
        static bool isBusTrack (te::Track&);
        static constexpr int maxBuses = 32;

        juce::String getBusName (int bus) const;
        /** Pista Aux que recibe el bus (null si no hay). */
        te::AudioTrack* getAuxTrack (int bus) const;
        te::AudioTrack* getOrCreateAuxTrack (int bus);
        static int getAuxBus (te::Track&);    // -1 si no es Aux
        /** Primer bus sin usar (ni Aux ni envíos). */
        int getFreeBus() const;

        // Envíos (antes o después del fader)
        static juce::Array<te::AuxSendPlugin*> getSends (te::AudioTrack&);
        te::AuxSendPlugin* addSend (te::AudioTrack&, int bus);
        void removeSend (te::AuxSendPlugin&);
        void setSendBus (te::AuxSendPlugin&, int bus);
        static bool isSendPreFader (te::AuxSendPlugin&);
        void setSendPreFader (te::AuxSendPlugin&, bool);

        // Salida de cada pista: al máster (null) o a un Aux / Track Stack
        static te::AudioTrack* getTrackDestination (te::AudioTrack&);
        bool setTrackOutput (te::AudioTrack&, te::AudioTrack* destination);
        void setTrackOutputToBus (te::AudioTrack&, int bus);

        // Track Stacks de suma (carpeta que suma sus pistas, con fader y efectos)
        te::AudioTrack* createTrackStack (juce::Array<te::AudioTrack*> tracks);
        te::AudioTrack* getStackOf (te::AudioTrack&) const;
        juce::Array<te::AudioTrack*> getStackChildren (te::AudioTrack& stack) const;
        void addToStack (te::AudioTrack&, te::AudioTrack& stack);
        void removeFromStack (te::AudioTrack&);
        /** Deshace el Track Stack: sus pistas vuelven al máster y se borra la carpeta. */
        void dissolveStack (te::AudioTrack& stack);
        static bool isStackFolded (te::AudioTrack&);
        void setStackFolded (te::AudioTrack&, bool);
        /** Pista oculta porque su Track Stack está plegado. */
        bool isHiddenInFoldedStack (te::AudioTrack&) const;

        // Pistas ocultas en el arreglo (como en Logic, las Aux de los envíos solo salen en el mezclador)
        static bool isTrackHidden (te::AudioTrack&);
        void setTrackHidden (te::AudioTrack&, bool hidden);
        /** No ocupa fila en el arreglo: oculta o dentro de un Track Stack plegado. */
        bool isHiddenInArrange (te::AudioTrack&) const;
        juce::Array<te::AudioTrack*> getHiddenTracks() const;

        // Pista Máster en el arreglo (como en Ableton): tempo de la canción, volumen, panorama,
        // crossfader y parámetros de sus efectos. Carriles: "tempo", "vol", "pan", "xfade" o "<plugin>/<parámetro>".
        bool isMasterTrackShown() const;
        void setMasterTrackShown (bool);
        juce::StringArray getMasterLanes() const;
        void setMasterLanes (const juce::StringArray&);
        struct MasterParamChoice { juce::String id, name, group; };
        juce::Array<MasterParamChoice> getMasterParamChoices();
        te::AutomatableParameter* getMasterParam (const juce::String& id);
        juce::String getMasterParamName (const juce::String& id);

        // Crossfader (como en Ableton): cada pista puede ir al lado A o B
        te::AutomatableParameter* getCrossfaderParam (bool create);
        static int getCrossfadeSide (te::AudioTrack&);   // 0 ninguno, 1 A, 2 B
        void setCrossfadeSide (te::AudioTrack&, int side);

        // Tempo de la canción: puntos (cada uno sube o baja en rampa hasta el siguiente, o salta)
        struct TempoPoint { double beat, bpm; bool ramp; };
        juce::Array<TempoPoint> getTempoPoints() const;
        int addTempoPoint (double beat, double bpm);
        void setTempoPoint (int index, double beat, double bpm);
        void setTempoRamp (int index, bool ramp);
        void removeTempoPoint (int index);
        double getBpmAtBeat (double beat) const;

        // Grabar en varias pistas (R) y tocar instrumentos no seleccionados (I)
        static bool isTrackArmed (te::AudioTrack&);
        void setTrackArmed (te::AudioTrack&, bool);
        static bool isTrackMonitoring (te::AudioTrack&);
        void setTrackMonitoring (te::AudioTrack&, bool);
        /** Pistas que grabarán: las armadas o, si no hay ninguna, la seleccionada. */
        juce::Array<te::AudioTrack*> getRecordTargets() const;
        void clearAllSolo();
        void clearAllMute();
        void clearAllArmed();

        // Más acciones de pista
        /** Duplica la pista (con sus clips o vacía) justo debajo. */
        te::AudioTrack* duplicateTrack (te::AudioTrack&, bool withContent);
        /** Mueve la pista arriba (-1) o abajo (+1) entre las demás. */
        void moveTrackBy (te::AudioTrack&, int delta);
        /** Coloca la pista justo detrás de otra (null: al principio). */
        void moveTrackAfter (te::AudioTrack&, te::AudioTrack* after);
        /** Arrastrar pistas (como en Logic): las coloca detrás de «after» (nullptr: al principio) y dentro de «stack»
            (nullptr: fuera de cualquier Track Stack). Conservan su orden; un Track Stack se lleva sus pistas; las Aux y
            los stacks no entran en un stack: se quedan detrás de él. Un solo paso de deshacer. false: no hay cambios. */
        bool moveTracks (const juce::Array<te::AudioTrack*>&, te::AudioTrack* after, te::AudioTrack* stack);
        /** Todas las pistas que cuelgan de un Track Stack, en el orden de la lista (también las de un stack dentro de otro). */
        juce::Array<te::AudioTrack*> getStackDescendants (te::AudioTrack& stack) const;
        /** Color de la pista: el elegido (paleta de 6) o el que le toca por su posición. */
        static juce::Colour getTrackColour (te::Track&, int index);
        static int getTrackColourIndex (te::Track&);   // -1 = automático
        void setTrackColourIndex (te::AudioTrack&, int paletteIndex);

        // Grupos de mezcla: volumen, mute y solo enlazados
        static constexpr int maxMixGroups = 8;
        static int getMixGroup (te::Track&);   // 0 = ninguno
        void setMixGroup (te::AudioTrack&, int group);
        void setTrackVolumeDb (te::AudioTrack&, float db);
        void setTrackMute (te::AudioTrack&, bool);
        void setTrackSolo (te::AudioTrack&, bool);

        // Entrada de las pistas de audio: la tarjeta (null) o la salida de otra pista o de un bus
        te::AudioTrack* getTrackInputSource (te::AudioTrack&) const;
        void setTrackInputSource (te::AudioTrack&, te::AudioTrack* source);

        // Bounce in situ
        struct BounceOptions
        {
            bool newTrack = true;            // false: reemplaza los clips en la misma pista
            bool includeEffects = true;
            bool includeVolumePan = false;
            bool muteOriginal = true;        // con pista nueva: la original queda silenciada
            double tailSeconds = 2.0;        // cola de reverbs y delays
            bool joinInPlace = false;        // unir (Ctrl+J): el resultado sustituye a los clips en su pista (sin abrir otro paso de deshacer)
            std::optional<te::TimeRange> range;   // el tramo exacto, con sus silencios; si no, el de los clips
        };
        /** Pasa a audio la pista (o solo esos clips). Devuelve la pista con el resultado. */
        te::AudioTrack* bounceInPlace (te::AudioTrack&, juce::Array<te::Clip*> clips, const BounceOptions&, juce::String* error = nullptr);

        /** Importa un archivo de audio como clip (con warp si es un loop, como Ableton). */
        te::WaveAudioClip* importAudio (const juce::File&, te::AudioTrack&, te::BeatPosition start);
        static bool isAudioFile (const juce::File&);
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
        /** BPM donde está el cursor (con cambios de tempo puede no ser el del principio). */
        double getCurrentBpm() const;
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
        /** Teclados y controladores MIDI (sin el teclado en pantalla). */
        struct MidiInputInfo { juce::String name; bool enabled = true; };
        juce::Array<MidiInputInfo> getMidiInputs();
        void setMidiInputEnabled (const juce::String& name, bool);
        /** Hace cuánto llegó la última nota de un teclado (ms; enorme si nunca). */
        juce::uint32 getMsSinceMidiActivity() const;

        /** Entradas de audio disponibles (para grabar en pistas de audio). */
        juce::StringArray getAudioInputNames();
        juce::String getChosenAudioInput();
        void setRecordSettings (const RecordSettings&);

        //==============================================================================
        // Modo automatización (como Ableton): se ve y se dibuja en las pistas, y al
        // mover un mando con el transporte en marcha se graba
        bool isAutomationMode() const       { return automationMode; }
        void setAutomationMode (bool);
        std::function<void()> onAutomationModeChanged;

        /** Llamar al empezar y terminar de mover un mando: marca el «último parámetro tocado»
            y permite grabar su automatización. */
        void beginParameterGesture (te::AutomatableParameter&);
        void endParameterGesture (te::AutomatableParameter&);
        te::AutomatableParameter* getLastTouchedParameter() const   { return lastTouched.get(); }
        std::function<void (te::AutomatableParameter&)> onParameterTouched;

        /** Parámetros automatizables de una pista, en orden, y su nombre en español. */
        static juce::Array<te::AutomatableParameter*> getTrackParameters (te::AudioTrack&);
        static juce::String getParameterDisplayName (te::AutomatableParameter&);
        static te::AudioTrack* getTrackOf (te::AutomatableParameter&);

        //==============================================================================
        // Automatización que acompaña a los clips (como en Ableton)
        /** Mueve (o copia) los puntos de automatización de un tramo de una pista a otra posición/pista. */
        void transferAutomation (te::AudioTrack& source, te::BeatRange sourceRange,
                                 te::AudioTrack& dest, double deltaBeats, bool copy);
        /** Borra los puntos de automatización de un tramo de la pista. */
        void removeAutomation (te::AudioTrack&, te::BeatRange);

        /** Envolventes de clip de audio (ganancia/panorama y transposición), al estilo Ableton.
            Se crean al principio de la cadena de la pista la primera vez que se usan. */
        juce::Array<te::Plugin*> ensureClipEnvelopePlugins (te::AudioTrack&);
        /** Los clips sin puntos propios empiezan en el valor neutro (no heredan la envolvente del anterior). */
        void normaliseClipEnvelopes (te::AudioTrack&, te::AutomatableParameter&);

        //==============================================================================
        // Carpetas de tomas (comping, como en Logic)
        /** Aplanar: lo que suena (comp o toma) queda en clips normales; «unir» lo deja en un solo clip. */
        void flattenTakeFolder (te::Clip&, bool merge);
        /** Exportar (o mover) una toma (take >= 0) o el comp que suena (take = -1) a una pista nueva. */
        te::AudioTrack* takeToNewTrack (te::Clip&, int take, bool move);
        /** Desempaquetar: cada toma a una pista nueva (silenciada) y aquí queda lo que suena, aplanado. */
        void unpackTakeFolder (te::Clip&);

        // Plugins externos (VST3)
        /** Plugins encontrados (instrumentos o efectos), ordenados por fabricante y nombre. */
        juce::Array<juce::PluginDescription> getExternalPlugins (bool instruments);
        te::Plugin* addExternalEffect (te::PluginList&, const juce::PluginDescription&);
        /** Cambia el instrumento de la pista (null = el sinte de Valley S.). */
        te::Plugin* setInstrument (te::AudioTrack&, const juce::PluginDescription*);
        /** Cambia el instrumento por uno propio de Valley S. por su tipo: el 4OSC o Kickopotamus. */
        te::Plugin* setNativeInstrument (te::AudioTrack&, const juce::String& xmlType);
        static bool isExternal (te::Plugin&);
        /** Los mandos tocados en la ventana de un plugin también cuentan como «último tocado». */
        void watchPluginParameters (te::Plugin&);
        juce::KnownPluginList& getKnownPlugins()        { return engine.getPluginManager().knownPluginList; }
        juce::AudioPluginFormatManager& getPluginFormats()  { return engine.getPluginManager().pluginFormatManager; }
        juce::File getPluginScanCrashFile() const;

        // Efectos (Source/Engine/Effects): van antes del fader de la pista o del máster
        static juce::Array<te::Plugin*> getEffects (te::PluginList&);
        te::Plugin* addEffect (te::PluginList&, const juce::String& xmlType);
        void removeEffect (te::Plugin&);
        void moveEffect (te::Plugin&, int delta);
        /** Coloca el efecto en esa posición entre los efectos de su cadena (arrastrando). */
        void moveEffectTo (te::Plugin&, int newIndex);
        /** Sidechain de un efecto (compresores): la pista que controla su detector (vacío: ninguna). */
        void setEffectSidechain (te::Plugin&, te::EditItemID sourceTrack);
        te::PluginList& getMasterPlugins();
        te::VolumeAndPanPlugin* getMasterVolume();
        /** Medidor de la salida general (null si aún no hay reproducción preparada). OJO: muere cada vez
            que la reproducción se rehace (exportar, rebotar, cambiar de tarjeta): la interfaz no debe
            guardarlo, sino apuntar su cliente con addMasterLevelClient. */
        te::LevelMeasurer* getMasterLevels();

        /** Los medidores del máster de la interfaz se apuntan aquí: el motor los engancha al medidor
            actual y los vuelve a enganchar cuando la reproducción se rehace, sin tocar nunca uno que
            ya no existe. */
        void addMasterLevelClient (te::LevelMeasurer::Client&);
        void removeMasterLevelClient (te::LevelMeasurer::Client&);
        /** Avisa a la interfaz de que ha cambiado una cadena de efectos. */
        std::function<void()> onEffectsChanged;

        //==============================================================================
        // Ajuste del motor para este ordenador (lo elige el autoajuste de la prueba de rendimiento)
        struct EngineTuning
        {
            int threadStrategy = -1;   // cómo se reparte el trabajo entre hilos (-1: la de Tracktion por defecto)
            int cpus = 0;              // hilos para el audio (0: todos los del procesador)

            bool operator== (const EngineTuning& o) const   { return threadStrategy == o.threadStrategy && cpus == o.cpus; }
        };

        EngineTuning getEngineTuning() const        { return tuning; }
        /** Aplica el ajuste (rehace la reproducción) y, si save, lo guarda para las próximas sesiones. */
        void setEngineTuning (const EngineTuning&, bool save);

        //==============================================================================
        // Congelar pistas: sus clips, con su instrumento y sus efectos, se renderizan a un archivo y suena el archivo
        // (casi sin CPU). El fader, el panorama y los envíos siguen en directo. Al editar la pista se descongela sola.
        // Los archivos van a «<proyecto> - Audio/Procesado», así que siguen congeladas al volver a abrir el proyecto.
        static bool canFreeze (te::Track&);
        static bool isFrozen (const te::Track&);
        /** Congela o descongela (renderiza en el momento). Devuelve el error, en español, si no se puede. */
        juce::String setFrozen (te::Track&, bool shouldBeFrozen);
        /** Se llama (en el hilo de la interfaz) cuando una pista congelada se descongela sola porque se ha editado. */
        std::function<void (const juce::String& trackName)> onTrackAutoUnfrozen;
        /** Descongela ya las pistas editadas que estaban pendientes (para la autoprueba). */
        void flushPendingUnfreezes();

        //==============================================================================
        // Monitor de CPU: lo que gasta cada pista (instrumento y efectos) y cada efecto, medido por Tracktion
        struct CpuReport
        {
            struct Item  { juce::String name; double load = 0.0; };
            struct Row   { juce::String name; double load = 0.0; bool frozen = false; std::vector<Item> plugins; };
            std::vector<Row> rows;     // de más a menos
            double deviceLoad = 0.0;   // la tarjeta: parte de cada búfer que tarda el audio (1,0 = corte)
            double total = 0.0;        // suma de todo (en núcleos: 1,0 = un núcleo entero)
        };
        CpuReport getCpuReport() const;

        //==============================================================================
        // Plugins externos que han fallado: Valley S. los desactiva y sigue (ver PatchTracktion.cmake)
        /** Se llama (en el hilo de la interfaz) cuando un plugin externo falla al procesar. */
        std::function<void (const juce::String& pluginName, const juce::String& trackName)> onPluginCrashed;
        /** Plugins que han fallado en esta sesión (nombre y pista). */
        juce::StringArray getCrashedPlugins() const     { return crashedPlugins; }

        //==============================================================================
        // Audio
        const AudioDeviceReport& getAudioReport() const    { return audioReport; }
        AudioDeviceReport repairAudio();                  // busca una configuración que funcione
        void refreshAudioReport();

    private:
        /** Comportamiento de interfaz para Tracktion: ejecuta sus tareas (p. ej. detectar tempo). */
        struct ValleyUIBehaviour  : public te::UIBehaviour
        {
            void runTaskWithProgressBar (te::ThreadPoolJobWithProgress& job) override
            {
                // Se ejecuta en el momento: son tareas cortas (detectar el tempo de un audio...)
                while (job.runJob() == juce::ThreadPoolJob::jobNeedsRunningAgain)
                {}
            }

            // Ventanas de los plugins externos (UI/PluginWindow.cpp)
            std::unique_ptr<juce::Component> createPluginWindow (te::PluginWindowState&) override;
            void recreatePluginWindowContentAsync (te::Plugin&) override;
        };

        /** Los plugins externos se buscan en otro proceso: si uno se cuelga, Valley S. sigue en pie. */
        struct ValleyEngineBehaviour  : public te::EngineBehaviour
        {
            bool canScanPluginsOutOfProcess() override   { return true; }

            // Audios con otra frecuencia de muestreo: conversión sinc (libsamplerate) en vez de Lagrange.
            // Al exportar se usa la mejor (VALLEY_SRC en PatchTracktion.cmake).
            ClipDefaults getClipDefaults() override
            {
                ClipDefaults d;
                d.resamplingQuality = te::ResamplingQuality::sincFast;
                return d;
            }

            // Hilos para el audio (0: todos). Lo ajusta el autoajuste de la prueba de rendimiento.
            std::atomic<int> audioCpus { 0 };
            int getNumberOfCPUsToUseForAudio() override
            {
                const int n = audioCpus.load();
                return n > 0 ? n : juce::jmax (1, juce::SystemStats::getNumCpus());
            }

            // Al reproducir, el proceso sube a prioridad alta (Windows)
            void setProcessPriority (int level) override  { nativeSetProcessPriority (level); }
        };

        te::Engine engine { appFolderName(), std::make_unique<ValleyUIBehaviour>(), std::make_unique<ValleyEngineBehaviour>() };
        std::unique_ptr<te::Edit> edit;
        bool untitled = true;
        AudioDeviceReport audioReport;
        te::EditItemID selectedTrackID;
        bool masterSelected = false;

        juce::MidiKeyboardState keyboardState;
        class KeyboardForwarder;
        std::unique_ptr<KeyboardForwarder> keyboardForwarder;

        RecordSettings recordSettings;
        std::unique_ptr<juce::PropertiesFile> settingsFile;
        static constexpr auto editRole = te::Edit::proxiesDisabled;   // warp siempre en tiempo real
    public:
        /** Ajustes de la aplicación (tamaños de paneles, favoritos...). */
        juce::PropertiesFile& getSettings()     { return *settingsFile; }
    private:

        // Seguimiento de la grabación para montar las carpetas de tomas
        bool wasRecording = false;
        juce::Array<te::EditItemID> recordingTrackIDs;
        void finishTrackRecording (te::AudioTrack&);
        bool syncTargets (te::InputDeviceInstance&, const juce::Array<te::EditItemID>& wanted, const juce::Array<te::EditItemID>& recording);
        juce::Array<te::EditItemID> clipsBeforeRecording;
        int timerTicks = 0;
        bool automationMode = false;
        te::AutomatableParameter::Ptr lastTouched;
        juce::RecentlyOpenedFilesList recentFiles;

        void addToRecent (const juce::File&);
        juce::File getAutosaveFolder() const;
        juce::File getSessionLockFile() const;
        bool crashedLastTime = false;
        EngineTuning tuning;
        juce::StringArray crashedPlugins;

        // Medidores del máster (ver addMasterLevelClient)
        struct PlaybackWatcher;
        std::unique_ptr<PlaybackWatcher> playbackWatcher;
        juce::Array<te::LevelMeasurer::Client*> masterLevelClients;
        te::LevelMeasurer* attachedMasterLevels = nullptr;
        void detachMasterLevels (bool measurerStillExists);
        void attachMasterLevels();
        std::set<juce::uint64> reportedCrashes;

        // Pistas congeladas (ver setFrozen)
        struct FreezeWatcher;
        std::unique_ptr<FreezeWatcher> freezeWatcher;
        juce::File getProcessedFolder() const;
        void unfreezeMissingFiles();
        int lastCrashCount = 0;
        juce::uint64 trackListSignature = 0;
        juce::uint64 computeTrackListSignature() const;
        /** Avisa a la interfaz de que han cambiado las pistas (y apunta cuáles hay). */
        void tracksChanged();
        void checkCrashedPlugins();

        // Autoguardado: a los 30 s de un cambio
        struct UndoWatcher;
        std::unique_ptr<UndoWatcher> undoWatcher;
        juce::uint32 firstUnsavedChange = 0;

        void setEdit (std::unique_ptr<te::Edit>, bool isUntitledProject);
        void prepareEdit();
        void addInstrumentTo (te::AudioTrack&);
        int removeInstrument (te::AudioTrack&);
        te::Plugin* insertInstrument (te::AudioTrack&, te::Plugin::Ptr, int index);
        void finishAudioRecording (te::AudioTrack&);
        juce::StringArray disabledMidiInputs;
        te::AudioTrack* addTrackLike (te::AudioTrack& source, const juce::String& name, te::AudioTrack* after);
        te::AudioTrack* insertBusTrack (const juce::String& kind, const juce::String& name, te::AudioTrack* after);
        void applyTrackInputs (te::AudioTrack& selected);
        juce::File getBounceFolder() const;
        void removeTake (te::Clip&, int take);
        struct GestureWatcher;
        std::unique_ptr<GestureWatcher> gestureWatcher;
        bool ownGesture = false;
        int compCheckCounter = 0;
        int fadeCheckCounter = 0;
        struct MidiActivity;
        std::unique_ptr<MidiActivity> midiActivity;
        juce::File getRecordingsFolder() const;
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

        /** Modos de stretch al estilo Ableton (los números se guardan en el proyecto: no cambiarlos).
            Beats, Texture y Complex Pro son propios (Engine/Stretch). */
        enum class WarpMode { beats = 0, tones = 1, complex = 2, repitch = 3, texture = 4, complexPro = 5 };
        WarpMode getWarpMode (te::AudioClipBase&);
        void setWarpMode (te::AudioClipBase&, WarpMode);
        juce::String getWarpModeName (WarpMode);

        /** Tomas de un clip (MIDI o audio), como las carpetas de tomas de Logic. 0 = sin tomas. */
        int getNumTakes (te::Clip&);
        te::MidiList* getMidiTake (te::MidiClip&, int);
        int getCurrentTake (te::Clip&);
        void setCurrentTake (te::Clip&, int);
        void keepOnlyCurrentTake (te::Clip&);
        juce::String getTakeName (te::Clip&, int);
        /** Tomas de audio: cada una es un archivo con su sitio en el proyecto. */
        void addAudioTake (te::WaveAudioClip&, const juce::File&, te::TimeRange, bool makeCurrent);

        /** Groove de un clip de audio (con Beats, Texture o Complex Pro y el warp activado). */
        bool supportsAudioGroove (te::AudioClipBase&);
        juce::String getAudioGroove (te::AudioClipBase&);
        double getAudioGrooveAmount (te::AudioClipBase&);
        void setAudioGroove (te::AudioClipBase&, const juce::String& name, double amount);

        /** Envolventes desligadas (como en Ableton): el patrón de los primeros N tiempos del clip
            se repite hasta el final. 0 = ligadas al clip. */
        double getEnvelopeLoopBeats (te::AudioClipBase&);
        void setEnvelopeLoopBeats (te::AudioClipBase&, double beats);
        /** Repite el patrón; si se ha editado un punto de una repetición, se lleva al patrón. */
        void applyEnvelopeLoop (te::AudioClipBase&, te::AutomatableParameter&, int editedPoint = -1);

        /** Ajustes del modo propio (Preservar, Bucle, Envolvente, Grano, Flux, Formantes…). */
        valley::stretch::Params getStretchParams (te::AudioClipBase&);
        void setStretchParams (te::AudioClipBase&, const valley::stretch::Params&);

        /** BPM original del audio del clip (0 si no se conoce). */
        double getClipBpm (te::AudioClipBase&);
        void setClipBpm (te::AudioClipBase&, double bpm);
        /** Ajusta la duración del clip a la del audio según su BPM (con warp). */
        void fitClipLengthToAudio (te::AudioClipBase&);
        /** Ajustes que necesitan todos los clips de audio de Valley S. */
        void prepareAudioClip (te::AudioClipBase&);
        /** Re-Pitch: ajusta el tono a la relación entre el tempo del proyecto y el del audio. */
        void updateRepitch (te::AudioClipBase&);

        /** Posición (segundos del archivo original) que suena en un instante del proyecto, o -1 si fuera del clip. */
        double editTimeToSourceTime (te::AudioClipBase&, te::TimePosition);

        // Eje del editor de audio: segundos del audio antes de los marcadores de warp
        double editTimeToWarpSeconds (te::AudioClipBase&, te::TimePosition);
        te::TimePosition warpSecondsToEditTime (te::AudioClipBase&, double warpSeconds);

        // Marcadores de inicio y fin del sample, y loop (en ese mismo eje)
        double getStartWarpSeconds (te::AudioClipBase&);
        void setStartWarpSeconds (te::AudioClipBase&, double);
        double getEndWarpSeconds (te::AudioClipBase&);
        void setEndWarpSeconds (te::AudioClipBase&, double);
        std::pair<double, double> getLoopWarpRange (te::AudioClipBase&);
        void setLoopWarpRange (te::AudioClipBase&, double start, double end);
        /** Bucle (como Logic): el contenido que se ve ahora del clip pasa a repetirse. */
        bool makeLoop (te::Clip&);

        /** Desplaza el contenido del clip (Nudge de Ableton). */
        void nudgeContent (te::AudioClipBase&, double warpSeconds);

        /** «Warp como loop de N compases». */
        void warpAsBarLoop (te::AudioClipBase&, int bars);
        /** «Warp desde aquí (recto)». */
        void warpStraightFrom (te::AudioClipBase&, double warpSeconds);
        /** Ajusta los marcadores de warp a semicorcheas. */
        void quantiseWarpMarkers (te::AudioClipBase&);
    }
}
