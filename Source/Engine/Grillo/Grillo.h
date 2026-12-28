#pragma once

#include "Common.h"
#include "Engine/ClipAudio.h"
#include "Engine/ParameterCatalogue.h"
#include "GrilloLibrary.h"

#include <array>
#include <map>
#include <mutex>
#include <optional>

/*
    Grillo: la caja de ritmos y sintetizador de muestras GRILLO como instrumento de Valley S.

    El motor es el del original traducido a C++ (GrilloEngine y compañía; Tests/Grillo lo compara con él) y su
    proyecto se guarda con el de Valley en el mismo JSON que usa el original, partido en trozos (cada sonido, cada
    patrón, el máster y lo general) para que deshacer solo cambie lo que cambió.

    Valley manda en el transporte: el secuenciador de Grillo va siempre a la posición, al tempo y al bucle del
    proyecto. Las notas MIDI de la pista tocan el sonido elegido, como en el original.

    Desde Valley se automatiza todo: los volúmenes, el patrón, los punch-in y 16 macros están siempre; los demás mandos
    (más de mil) se crean al usarlos (ParameterCatalogue). Sus identificadores son «s3.cut», «s3.f2.mix», «master.m1.val»,
    «s3.mute», «s3.f2.active» o «swing».
*/
namespace valley::grillo
{
    /** Un mando escrito como en los proyectos de Grillo: sonido (0-15; -1, el máster) e id («cut», «f3.mix», «m2.val»). */
    struct ParamRef { int sound = 0; juce::String id; };

    class Grillo  : public te::Plugin,
                    public ParameterCatalogue,
                    private te::AutomatableParameter::Listener,
                    private juce::Timer
    {
    public:
        static constexpr const char* xmlTypeName = "valleyGrillo";
        static const char* getPluginName()  { return "Grillo"; }

        explicit Grillo (te::PluginCreationInfo);
        ~Grillo() override;

        juce::String getName() const override                    { return "Grillo"; }
        juce::String getPluginType() override                    { return xmlTypeName; }
        juce::String getShortName (int) override                 { return "Grillo"; }
        juce::String getSelectableDescription() override         { return "Grillo"; }
        bool isSynth() override                                  { return true; }
        bool takesMidiInput() override                           { return true; }
        bool takesAudioInput() override                          { return false; }
        bool producesAudioWhenNoAudioInput() override            { return true; }
        bool noTail() override                                   { return false; }
        double getTailLength() const override                    { return 6.0; }    // reverbs y ecos
        int getNumOutputChannelsGivenInputs (int) override       { return 2; }
        BusLayout getBusses() const override                     { return BusLayout::singleStereoInOut(); }

        void initialise (const te::PluginInitialisationInfo&) override;
        void deinitialise() override {}
        void reset() override                                    { panic.store (true); }
        void midiPanic() override                                { panic.store (true); }
        void applyToBuffer (const te::PluginRenderContext&) override;
        void restorePluginStateFromValueTree (const juce::ValueTree&) override;

        /** La ventana con la interfaz de Grillo (UI/GrilloEditor.cpp). */
        std::unique_ptr<EditorComponent> createEditor() override;

        //==============================================================================
        // El proyecto de Grillo (hilo de la interfaz)
        enum Part { soundPart = 0, patternPart = numTracks, masterPart = patternPart + numPatterns, generalPart, numParts };

        juce::String getPart (int part) const;
        /** Cambia una parte. Elegir otro patrón se guarda pero no se deshace: undoable falso. */
        bool setPart (int part, const juce::String& json, bool undoable = true);
        /** Sube cada vez que esa parte cambia (también al deshacer). */
        uint32_t getPartRevision (int part) const;
        uint32_t getRevision() const                             { return revision.load(); }

        /** El proyecto entero, como lo guarda el original. */
        juce::String getProject() const;
        bool setProject (const juce::String& json);

        /** Lo que se cambie a partir de aquí se deshace por separado de lo anterior. */
        void beginChange (const juce::String& what);

        //==============================================================================
        // Leer y cambiar cosas sueltas desde Valley
        juce::String getProjectName() const;
        juce::String getSoundName (int sound) const;
        /** Sus muestras (identificadores de la biblioteca). */
        juce::StringArray getSamplesOf (int sound) const;
        juce::StringArray getAllSamples() const;
        /** Pone ese audio en un sonido, como al soltar un archivo en su pad: va a la biblioteca y sustituye a su
            primera muestra. Se deshace de una vez. Si no puede, cuenta por qué. */
        bool setSampleOf (int sound, const AudioPiece&, juce::String& error);
        /** Los pasos con notas de un sonido (un bit por paso) y cuántos pasos tiene su pista. */
        struct Steps { uint64_t notes = 0; int length = 16; };
        Steps getSteps (int sound, int pattern) const;
        bool isPatternEmpty (int pattern) const;
        bool isMuted (int sound) const                           { return getFlag (sound, "mute"); }
        void setMuted (int sound, bool on)                       { setFlag (sound, "mute", on); }
        bool isSolo (int sound) const                            { return getFlag (sound, "solo"); }
        void setSolo (int sound, bool on)                        { setFlag (sound, "solo", on); }

        /** La cadena de patrones. Apagada, se repite el patrón elegido. */
        bool isChainOn() const;
        void setChainOn (bool);
        std::vector<int> getChain() const;

        /** De 0 a 1; negativo si ese mando no existe. */
        double getParam (const ParamRef&) const;
        void setParam (const ParamRef&, double n);
        juce::String getParamLabel (const ParamRef&) const;
        juce::String getParamText (const ParamRef&) const;
        /** Las macros de un sonido, en orden. */
        std::vector<ParamRef> getMacros (int sound) const;

        /** El sonido elegido (-1: el máster) es el que tocan las notas MIDI. */
        int getSelected() const                                  { return selected.load(); }
        void setSelected (int sound);
        int getPattern() const;
        void setPattern (int pattern);

        //==============================================================================
        // En directo
        void noteOn (int sound, int note, float velocity);
        void noteOff (int sound, int note);
        /** Punch-in mantenido (1-32); 0: el del patrón; -1: ninguno (y si se está grabando, lo borra). */
        void setPunch (int id)                                   { livePunch.store (id); }
        /** Graba en el patrón lo que se toca. */
        void setRecording (bool on)                              { recording.store (on); }
        bool isRecording() const                                 { return recording.load(); }
        /** Con la ventana abierta, los pasos grabados los escribe ella (es quien está cambiando ese patrón): si
            devuelve true, Grillo no los escribe. */
        std::function<bool (const Notice&)> onStepRecorded;

        /** Hace sonar una muestra de la biblioteca sin meterla en ningún sonido; vacío: la calla. */
        void audition (const juce::String& sampleId);

        /** El próximo control MIDI que se mueva se queda con ese mando. */
        void learnController (const ParamRef& ref)               { learning = std::make_unique<ParamRef> (ref); }
        void stopLearning()                                      { learning.reset(); }
        bool isLearning() const                                  { return learning != nullptr; }

        /** Avisos nuevos para enseñar en la pantalla de Grillo. */
        juce::StringArray takeMessages()                         { return std::exchange (messages, {}); }

        //==============================================================================
        // Grabar muestras de la entrada de Valley o de lo que suena en Grillo

        /** Abre la entrada de audio de Valley. Falso si Valley no tiene ninguna. */
        bool openInput();
        void closeInput();
        bool isInputOpen() const;
        /** Las entradas que tiene abiertas Valley. */
        juce::StringArray getInputNames() const;
        /** Cuáles dos se usan (iguales: en mono) y con cuánta ganancia. */
        void setInput (int left, int right, float gain);
        /** Que la entrada se oiga por la salida de Grillo. */
        void setMonitoring (bool on)                             { monitoring.store (on); }

        /** Con umbral, espera a que suene algo. */
        void startSampling (bool fromOutput, double threshold);
        void stopSampling();
        /** La deja sin guardar nada. */
        void cancelSampling()                                    { stopSampling(); sampling = false; }
        /** Saca lo grabado desde la última vez. Falso cuando ha terminado y ya no queda nada más. */
        bool readSampled (std::vector<float>& left, std::vector<float>& right);

        /** Lo que suena ahora, para la pantalla. */
        const Status& getStatus();

        //==============================================================================
        // Mandos que automatiza Valley
        te::AutomatableParameter& getVolumeParam (int sound) const   { return *volumes[(size_t) (sound < 0 ? numTracks : sound)]; }
        te::AutomatableParameter& getPatternParam() const            { return *patternParam; }
        te::AutomatableParameter& getPunchParam() const              { return *punchParam; }
        te::AutomatableParameter& getMacroParam (int index) const    { return *macros[(size_t) index]; }
        /** El mando de Valley que mueve ese mando de Grillo, si lo hay. */
        te::AutomatableParameter* findHostParam (const ParamRef&) const;
        juce::String getHostParamName (te::AutomatableParameter&) const;

        std::vector<Entry> getCatalogue() const override;
        te::AutomatableParameter* useParameter (const juce::String& id) override;
        te::AutomatableParameter* findParameter (const juce::String& id) const override;
        /** El identificador con el que Valley automatiza ese mando. */
        static juce::String getHostId (const ParamRef&);
        /** Un cambio que llega de la ventana. Con la automatización de Valley encendida, el mando que se mueve allí se
            enseña en su pista y, si está sonando, se graba, igual que uno de Valley; hasta finishWindowChange. */
        bool setPartFromWindow (int part, const juce::String& json, bool undoable);
        void finishWindowChange();
        /** Lo que suena ahora: si Valley lo está automatizando, lo que diga su curva. */
        bool isMutedNow (int sound) const                        { return getFlagNow (sound, "mute"); }
        bool isSoloNow (int sound) const                         { return getFlagNow (sound, "solo"); }

        /** Hace ya lo que normalmente espera al temporizador (pruebas y antes de exportar). */
        void update()                                            { timerCallback(); }

        /** Copia las muestras que usan los Grillos de un proyecto a su carpeta de audio. */
        static void saveSamplesWith (te::Edit&, const juce::File& project);

    private:
        //==============================================================================
        struct PartState { juce::String text; json::Value value; uint32_t revision = 0; };

        std::array<PartState, numParts> parts;
        mutable std::recursive_mutex modelLock;                  // nunca en el hilo de audio
        std::atomic<uint32_t> revision { 1 };
        std::atomic<int> selected { 0 };
        uint32_t libraryRevision = 0;
        juce::StringArray missing;                               // muestras que no se han encontrado

        static const juce::Identifier& partId (int part);
        static juce::String defaultPart (int part);
        void loadPart (int part);
        /** Guarda un valor que se ha cambiado aquí (y no viene de un texto). */
        void storePart (int part, bool undoable = true);
        juce::File getSamplesFolder() const;
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

        bool getFlag (int sound, const char* id) const;
        void setFlag (int sound, const char* id, bool);

        struct Found { int part = -1; json::Value* values = nullptr; const Param* param = nullptr; };
        Found findParam (const ParamRef&);
        /** Un efecto («f3») o un modulador («m2») de un sonido, y su tipo. */
        struct Module { json::Value* value = nullptr; const ParamList* params = nullptr; const char* name = nullptr; };
        Module findModule (int sound, const juce::String& id);

        //==============================================================================
        // Lo que usa el hilo de audio. Los datos nuevos se dejan en un buzón por parte: si llega otro antes de que
        // el audio recoja el anterior, lo sustituye, así que nunca se acumulan ni se pierde el último.
        struct Mailbox
        {
            std::array<std::atomic<Sound*>, numTracks + 1> sounds {};
            std::array<std::atomic<Pattern*>, numPatterns> patterns {};
            std::atomic<std::vector<PatternChange>*> changes { nullptr };
            std::atomic<Engine::Global*> global { nullptr };
            std::atomic<std::vector<double>*> times { nullptr };

            ~Mailbox();
            void collect (Engine&);
        };

        struct Live
        {
            explicit Live (double rate)  : engine (rate), compiler (rate) {}
            ~Live()                                              { delete pointTimes; }
            Engine engine;
            Compiler compiler;
            Mailbox mail;
            std::vector<double>* pointTimes = nullptr;           // solo el audio
        };

        std::unique_ptr<Live> live;
        juce::SpinLock liveLock;                                 // el audio solo lo intenta: nunca espera
        void deliver (Live&, int part, bool direct);
        void deliverPatternChanges (Live&, bool direct);
        void findPatternChanges();
        std::vector<PatternChange> patternChanges;               // de la curva de automatización del patrón
        /** Los instantes (en segundos) donde las curvas tienen un punto: ahí se corta el bloque, para que un salto caiga
            en su muestra y la nota de ese mismo instante ya lo note. */
        std::vector<double> findPointTimes() const;
        bool pointTimesPending = true;
        std::atomic<bool> panic { false }, recording { false };
        std::atomic<int> livePunch { 0 };
        std::atomic<double> loopEnd { INFINITY };                // fin del bucle de Valley, en semicorcheas

        struct NoteEvent { int sound = 0, note = 0; float velocity = 0; };      // velocidad 0: soltar
        juce::AbstractFifo noteFifo { 256 };
        std::array<NoteEvent, 256> notes;

        struct Controller { int channel = 0, number = 0, value = 0; };
        juce::AbstractFifo controllerFifo { 256 };
        std::array<Controller, 256> controllers;

        struct HeldNote { int sound = -100, note = 0; };         // qué tocó cada nota MIDI, para soltar eso mismo
        std::array<HeldNote, 128> held;
        double lastSteps = 0;
        void midiNoteOn (Engine&, int note, float velocity, int offset);
        void midiNoteOff (Engine&, int note, int offset);
        void readHostParams (Engine&, bool reading);

        // Muestra de la biblioteca que se está escuchando. La nueva entra por un buzón y la vieja sale por otro
        struct Audition { SamplePtr sample; double position = 0; };
        std::atomic<Audition*> nextAudition { nullptr }, oldAudition { nullptr };
        Audition* playingAudition = nullptr;                     // solo el audio
        void playAudition (float* L, float* R, int n);

        // Entrada de audio y grabación de muestras
        class Input;
        std::unique_ptr<Input> input;                            // siempre está; abierta o cerrada
        std::atomic<bool> monitoring { false };
        struct SamplingOrder { bool start = false, fromOutput = false; double threshold = 0; };
        juce::AbstractFifo samplingFifo { 16 };
        std::array<SamplingOrder, 16> samplingOrders;
        void orderSampling (SamplingOrder);
        bool sampling = false;                                   // hay una grabación en marcha o sin vaciar del todo
        int64_t sampledSoFar = 0, sampledTotal = -1;             // -1: todavía no ha terminado
        juce::uint32 samplingStopped = 0;

        std::unique_ptr<ParamRef> learning;
        juce::uint32 lastControllerTime = 0;
        juce::StringArray messages;
        std::array<juce::String, numTracks + 1> scriptErrors;

        // Estado para la pantalla: el audio escribe en uno, la interfaz lee otro y el tercero cambia de manos
        std::array<Status, 3> statuses;
        std::atomic<int> freshStatus { 1 };                      // con el bit 4 si está sin leer
        int writeStatus = 0, readStatus = 2, statusCountdown = 0;

        //==============================================================================
        // Mandos de Valley
        class HostParam;
        static float valueOf (const te::AutomatableParameter&, bool reading);
        std::array<te::AutomatableParameter::Ptr, numTracks + 1> volumes;
        std::array<te::AutomatableParameter::Ptr, maxHostMacros> macros;
        te::AutomatableParameter::Ptr patternParam, punchParam;
        bool syncing = false, paramsPending = true, patternChangesPending = true, wasReading = true;

        // Los que se crean al usarlos. No se borran nunca mientras exista Grillo, así que el audio los lee de una lista
        // fija que solo crece
        struct Target { int sound = -1; juce::String id; const Param* info = nullptr; HostValue value; };
        struct Slot { te::AutomatableParameter* param = nullptr; HostValue value; };
        static constexpr int maxSlots = 1024;
        std::vector<juce::ReferenceCountedObjectPtr<HostParam>> onDemand;     // con referencia: Tracktion suelta los suyos antes de que acabe ~Grillo
        std::vector<Slot> slots;
        std::vector<HostValue> hostValues;                       // solo el audio
        std::atomic<int> numSlots { 0 };
        HostParam* addHostParam (const juce::String& id, const juce::String& name, juce::Range<float>, int states, std::function<juce::String (float)>);
        std::optional<Target> findTarget (const juce::String& id) const;
        HostParam* createOnDemand (const juce::String& id);
        /** Lo que vale en el proyecto, de 0 a 1; negativo si ya no existe. */
        double getTargetValue (const Target&) const;
        void setTargetValue (const Target&, float);
        /** Qué mandos cambian si esa parte pasa a valer eso. Vacío si no es mover un mando, sino un cambio mayor. */
        juce::StringArray getMovedParams (int part, const juce::String& json) const;
        void followProject (te::AutomatableParameter&);          // pone el de Valley donde está ya el de Grillo
        std::map<juce::String, te::AutomatableParameter::Ptr> moving;
        juce::String getModuleName (int sound, const juce::String& id) const;
        bool getFlagNow (int sound, const char* id) const;

        void syncHostParams();
        void curveHasChanged (te::AutomatableParameter&) override;
        void parameterChanged (te::AutomatableParameter&, float) override;

        void timerCallback() override;
        void handleNotice (const Notice&);
        void handleController (const Controller&);
        void updateLoopEnd();
        double stepsAt (te::TimePosition) const;
        int64_t recordedRun = -1;
        int ticks = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Grillo)
    };

    /** Registra Grillo en el motor (una vez, al arrancar). */
    void registerGrillo (te::Engine&);
}
