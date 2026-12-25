#pragma once

#include "Common.h"
#include "Engine/ClipAudio.h"
#include "Engine/Kick/Kickopotamus.h"
#include "Engine/Percu/PercuKit.h"

#include <array>
#include <mutex>

/*
    Percuspín: el constructor de percusiones (Resources/Percu/Percuspin.html) como instrumento de Valley S.

    Es un kit de 8 pads. Cada pad es un sonido por capas, como una caja de Suricaja, y suena con su nota. El kit va con el
    proyecto en el mismo JSON que usa la página. Funciona como Suricaja (Engine/Kick/Kickopotamus.h): de cada pad se
    calculan en segundo plano 5 niveles × 4 variantes y tocar es solo copiar muestras; el volumen sigue a la velocidad
    sin escalones y la variante depende de la semicorchea donde cae la nota. Al exportar se calcula lo que falte antes
    de sonar. Lo que cambia:
    - al cambiar un pad solo se recalcula ese, y al mover su mezcla (VOL, PAN, M, S, nota o grupo), ninguno;
    - los pads del mismo GRUPO se cortan entre sí con un fundido de 5 ms, y con CORTAR un pad se corta a sí mismo.
*/
namespace valley::percu
{
    /** Kits de fábrica, ya desempaquetados (Resources/Percu/PercuPresets.json.gz). */
    const kick::PresetLibrary& kits();

    class Percuspin  : public te::Plugin,
                       public kick::SampleUser,
                       private juce::Timer
    {
    public:
        static constexpr const char* xmlTypeName = "valleyPercuspin";
        static const char* getPluginName()                       { return "Percuspin"; }

        explicit Percuspin (te::PluginCreationInfo);
        ~Percuspin() override;

        juce::String getName() const override                    { return txt ("Percuspín"); }
        juce::String getPluginType() override                    { return xmlTypeName; }
        juce::String getShortName (int) override                 { return getName(); }
        juce::String getSelectableDescription() override         { return getName(); }
        bool isSynth() override                                  { return true; }
        bool takesMidiInput() override                           { return true; }
        bool takesAudioInput() override                          { return false; }
        bool producesAudioWhenNoAudioInput() override            { return true; }
        bool noTail() override                                   { return false; }
        double getTailLength() const override;
        int getNumOutputChannelsGivenInputs (int) override       { return 2; }
        BusLayout getBusses() const override                     { return BusLayout::singleStereoInOut(); }

        void initialise (const te::PluginInitialisationInfo&) override;
        void deinitialise() override {}
        void reset() override                                    { panic.store (true); }
        void midiPanic() override                                { panic.store (true); }
        void applyToBuffer (const te::PluginRenderContext&) override;
        void restorePluginStateFromValueTree (const juce::ValueTree&) override;

        /** La ventana con la página (UI/PercuEditor.cpp). */
        std::unique_ptr<EditorComponent> createEditor() override;

        //==============================================================================
        // El kit (hilo de la interfaz)
        juce::String getKitJson() const;
        /** presetIndex: el kit de fábrica del que sale (-1 si es otro). Con undoable, queda en el historial de Valley. */
        bool setKitJson (const juce::String& json, int presetIndex, bool undoable);
        void loadPreset (int index);
        int getPresetIndex() const;
        Kit getKit() const;

        /** El pad elegido (en la página o en el módulo): donde cae un audio soltado sin apuntar a ninguno. */
        int getSelectedPad() const                               { return selectedPad.load(); }
        void selectPad (int);

        static constexpr int maxLayers = 10;                     // por pad, como la página
        /** Añade al sonido de un pad una capa con ese audio (sus primeros 8 segundos). Se deshace de una vez. */
        bool addSampleLayer (int pad, const AudioPiece&, juce::String& error);
        juce::StringArray getSampleIds() const override;
        bool isMissingSamples() const                            { return samplesMissing; }
        juce::File getSamplesFolder() const;

        /** Sube cada vez que cambia algo que se ve. */
        uint32_t getRevision() const                             { return revision.load(); }
        bool isCalculating() const;
        double getBpm() const;
        bool waitUntilReady (int timeoutMs);

        //==============================================================================
        // Escucha desde la ventana y el módulo (no se exporta)
        void auditionHit (int pad, float velocity = 1.0f);
        /** El teclado de la página: el pad, transpuesto. */
        void auditionNote (int pad, int semitones, float velocity);
        /** REDOBLE: ocho semicorcheas de flojo a fuerte. */
        void auditionRoll (int pad);
        /** BUCLE: los ritmos del kit, con un bombo y una caja del mismo estilo si se quiere (bits de sus semicorcheas). */
        void setPreviewLoop (bool on, uint32_t kickSteps, uint32_t snareSteps, bool withKick, bool withSnare, float velocity);
        void setPreviewMonitor (int band, float volume);

        /** Último golpe de un pad. */
        struct HitInfo { uint32_t count = 0; float velocity = 0; double seconds = 0; };
        HitInfo getLastHit (int pad) const;
        /** Pico de cada trozo del golpe fuerte de un pad. */
        std::vector<float> getOverview (int pad, int points) const;

        //==============================================================================
        static constexpr int numLevels = kick::Kickopotamus::numLevels, numVariants = kick::Kickopotamus::numVariants,
                             golpes = numLevels * numVariants, refG = (numLevels - 1) * numVariants;
        /** Golpe (nivel × 4 + variante) con el que suena una velocidad en un pad con esa CURVA. */
        static int golpeFor (float velocity, double curva, int variant);
        /** Volumen que le falta a un golpe para esa velocidad. */
        static float gainFor (float velocity, double curva, double rango, int golpe);
        /** Segundos que se calculan de los demás golpes de un pad, sabiendo lo que dura el de referencia. */
        static double limitFor (int referenceSamples, double sampleRate);
        size_t getMemoryUsage() const;

    private:
        //==============================================================================
        struct Rendered
        {
            std::vector<float> L, R;
            int n = 0, pad = 0, g = 0, tr = 0;             // tr: la nota del teclado de la página (sin contar AFINAR)
            double bpm = 0, sr = 0, refGIn = 1, refAg = 1, refL = 0;
            uint64_t version = 0;
        };

        // Una ranura por pad y golpe; después, las notas del teclado de la página (−12 a 12), el bombo y la caja de acompañamiento
        static constexpr int noteSlot = numPads * golpes, numNotes = 25, kickSlot = noteSlot + numNotes, snareSlot = kickSlot + 1, numSlots = snareSlot + 1;
        static constexpr int maxVoices = 128 /* los platos duran segundos: con 48, el BUCLE los cortaba */, chunk = 1024, maxEvents = 256;

        struct PadSound { std::shared_ptr<const kick::Kick> snd; std::shared_ptr<const kick::SampleMap> samples; int tune = 0; uint64_t version = 0; };

        struct Desired
        {
            std::array<PadSound, numPads> pads;
            std::shared_ptr<const kick::Kick> snare;      // la caja de acompañamiento
            uint64_t snareVersion = 0;
            double bpm = 0, sr = 0;
            int notePad = -1, noteG = refG;               // el teclado de la página: su pad, su nivel y las notas pedidas
            uint32_t noteMask = 0;
            bool snareWanted = false, kickWanted = false;
        };

        mutable std::mutex desiredLock;
        Desired desired;
        std::array<uint8_t, numSlots> busy {};
        std::array<uint32_t, numPads> lastPlayed {};
        uint32_t playSerial = 0;

        std::array<std::atomic<Rendered*>, numSlots> slots {};

        /** Lo que usa el audio de un kit y no obliga a calcular. No cambia: con cada cambio se publica otro. */
        struct Live
        {
            struct Pad { int note = 0, grp = 0; bool cut = false; double rango = 24, curva = 0; Mix mix; };
            std::array<Pad, numPads> pads;
            std::vector<std::vector<Hit>> bars;
            uint64_t serial = 0;
        };
        std::atomic<const Live*> live { nullptr };

        // Lo que está usando el audio, que no se puede borrar todavía
        std::array<std::atomic<const void*>, maxVoices + 3> inUse {};
        struct Retired { std::function<void()> destroy; const void* p; double time; };
        std::mutex retiredLock;
        std::vector<Retired> retired;
        void retire (const void*, std::function<void()> destroy);
        void deleteRetired (bool all);

        std::shared_ptr<const Kit> kit;                   // hilo de la interfaz
        juce::String parsedText;
        uint64_t versionCounter = 0;
        std::array<std::atomic<uint64_t>, numPads> padVersion {};
        std::atomic<int> selectedPad { 0 };
        std::atomic<uint32_t> revision { 0 }, playedMask { 0 };
        std::atomic<bool> previewLoopUi { false };
        bool samplesMissing = false;
        uint32_t samplesRevision = 0;
        int samplesCountdown = 0;

        class RenderThread;
        std::vector<std::unique_ptr<RenderThread>> renderThreads;

        void parseCurrentKit();
        std::shared_ptr<const kick::SampleMap> findSamples (const kick::Kick&, bool& missing) const;
        void retrySamples();
        void wakeRenderer();
        bool isWanted (int slot, const Desired&) const;
        bool isStale (const Rendered*, int slot, const Desired&) const;
        bool nextJob (int& slot, Desired&);
        void jobDone (int slot);
        std::unique_ptr<Rendered> renderOne (int slot, const Desired&) const;
        void publish (int slot, std::unique_ptr<Rendered>);
        const Rendered* renderNow (int slot, double bpm);
        void timerCallback() override;
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

        //==============================================================================
        // Hilo de audio
        struct Voice { const Rendered* r = nullptr; int pad = 0, pos = 0, fadeLeft = -1, fadeTotal = 1; float gain = 1; bool preview = false; };
        struct Event { int pos = 0, type = 0, pad = 0; float vel = 1; int vari = 0; };
        enum EventType { padHit, previewHit, previewNote, accKick, accSnare, fadeAll };

        std::array<Voice, maxVoices> voices;
        struct Aux { const Rendered* r = nullptr; int pos = 0; float gain = 1; };
        std::array<Aux, 2> aux;                           // el bombo y la caja de acompañamiento
        std::array<int, numPads> roundRobin {};

        struct Command { int type = 0, pad = 0, tr = 0; float a = 0, vel = 1; uint32_t kick = 0, snare = 0; bool kickOn = false, snareOn = false; uint64_t version = 0; };
        enum CommandType { cmdHit, cmdNote, cmdRoll, cmdLoop, cmdMonitor };
        juce::AbstractFifo commandFifo { 64 };
        std::array<Command, 64> commands;
        std::mutex commandWriteLock;
        void pushCommand (const Command&);
        void readCommands();

        std::atomic<bool> panic { false }, snapMix { true };
        struct Pending { Command c; int wait = -1; };     // golpes de escucha que esperan a que su sonido esté calculado
        std::array<Pending, 8> pending;
        const Rendered* readyFor (const Command&) const;
        bool loopOn = false, loopKickOn = false, loopSnareOn = false;
        uint32_t loopKick = 0, loopSnare = 0;
        float loopVel = 1;
        double loopPos = 0;                               // por dónde va el compás (0..1)
        size_t loopIndex = 0, loopBarNumber = 0;
        int loopStep = 0;
        uint64_t loopSerial = 0;
        std::array<int, numPads> loopHits {};
        int rollStep = -1, rollPad = 0;
        double rollNext = 0;

        std::array<Mix, numPads> mix;                     // la mezcla de cada pad, que va hacia la suya sin escalones
        std::array<bool, numPads> mixMoving {};
        std::vector<std::array<Mix, numPads>> mixRamp;    // por muestra, solo mientras se mueve

        int monitorBand = 0;
        float monitorVolume = 1.0f;
        struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {}; };
        std::array<Biquad, 2> monitorFilters;
        void setMonitorFilters (int band);
        float previewL[chunk] {}, previewR[chunk] {};

        std::array<std::atomic<uint32_t>, numPads> hitCount {};
        std::array<std::atomic<float>, numPads> hitVelocity {};
        std::array<std::atomic<double>, numPads> hitSeconds {};

        const Rendered* rendererFor (int pad, int g, bool offline, double bpm);
        void startHit (const Live&, const Event&, bool offline, double bpm);
        void startVoice (const Live&, const Rendered*, int pad, float gain, bool preview, float velocity);
        void addPreviewEvents (const Live&, int num, double beatSamples, Event*, int& count);
        void fadeAllVoices();
        void moveMix (const Live&, int num, bool snap);
        void renderVoices (float* L, float* R, int from, int to);
        void processChunk (const Live&, float* L, float* R, int num, const Event*, int numEvents, bool offline, double bpm);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Percuspin)
    };

    void registerPercuspin (te::Engine&);
}
