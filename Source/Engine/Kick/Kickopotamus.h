#pragma once

#include "Common.h"
#include "Engine/ClipAudio.h"
#include "Engine/Kick/KickCore.h"

#include <array>
#include <mutex>

/*
    Kickopotamus: el constructor de bombos BOMBO como instrumento de Valley S.

    El bombo (el «K» de Bombo, en el mismo JSON que guarda Bombo) va con el proyecto. Cada vez que cambia
    el bombo, el tempo o la frecuencia de muestreo, se calcula de nuevo en segundo plano con el motor de
    Bombo traducido a C++ (Engine/Kick), y cada nota MIDI lo toca entero desde el principio. Tocar es solo
    copiar muestras: casi no gasta CPU. Al exportar o congelar se calcula antes de sonar, así que el archivo
    lleva siempre el bombo exacto.

    Una nota nueva corta la anterior con el fundido final del bombo (el de Bombo, 5 ms por defecto), como
    un bombo de caja de ritmos. Con «TECLADO» encendido, la nota afina el bombo: la nota del bombo (su
    NOTA en Bombo, en cualquier octava) suena tal cual y las demás lo transponen a la octava más cercana.
    Solo siguen la nota las capas que en Bombo tienen la «P» encendida.

    Suricaja (el constructor de cajas) es el mismo instrumento con otra página y otros presets. Cambia esto:
    - la velocidad: el volumen sigue a la velocidad sin escalones (RANGO y CURVA de su TOQUE) y el timbre va por
      niveles: de cada nota se calculan 5 niveles × 4 variantes y suena el nivel más cercano;
    - la variante: con el transporte en marcha (y al exportar) depende de la semicorchea donde cae la nota, así que
      la canción suena siempre igual; tocando en directo con el transporte parado, van una detrás de otra;
    - las colas se solapan (redobles), salvo con CORTAR, que corta la anterior con el fundido final.
*/
namespace valley::kick
{
    enum class Family { bombo, caja };

    /** Presets de fábrica, ya desempaquetados: los de Bombo (Resources/Kick/KickPresets.json.gz) o los de Suricaja
        (Resources/Caja/CajaPresets.json.gz). */
    struct PresetLibrary
    {
        struct Style  { juce::String id, name; };
        struct Preset { juce::String name, style, json; };

        std::vector<Style> styles;
        std::vector<Preset> presets;

        static const PresetLibrary& get (Family = Family::bombo);
        /** Lee una biblioteca comprimida (Tests/Kick/make_presets.js). También la usa Percuspín para sus kits. */
        static PresetLibrary load (const void* data, int size, const char* firstStyle);
        juce::String styleName (const juce::String& id) const;
        /** El que carga la página la primera vez: el primero de RUMBLE en Bombo y de DNB en Suricaja. */
        int defaultIndex() const;
        juce::String firstStyle;
    };

    /** El bombo de acompañamiento de la escucha de Suricaja y de Percuspín. */
    Kick accompanimentKick();

    /** Un instrumento con capas MUESTRA: sus audios se guardan con el proyecto (Kickopotamus::saveSamplesWith). */
    struct SampleUser
    {
        virtual ~SampleUser() = default;
        virtual juce::StringArray getSampleIds() const = 0;
    };

    /** Un golpe ya calculado: el bombo en una nota, a un tempo y a una frecuencia de muestreo. */
    struct Rendered
    {
        std::vector<float> L, R;
        int n = 0, tr = 0, fadeSamples = 1;
        int slot = 0, g = 0;                          // ranura y golpe (Suricaja: nivel × 4 + variante)
        double bpm = 0, sr = 0, lenBeats = 1;
        double refGIn = 1, refAg = 1, refL = 0;       // ganancias del golpe de referencia (Suricaja)
        uint64_t version = 0;
    };

    class Kickopotamus  : public te::Plugin,
                          public SampleUser,
                          private juce::Timer
    {
    public:
        static constexpr const char* xmlTypeName = "valleyKickopotamus";
        static const char* getPluginName()  { return "Kickopotamus"; }

        explicit Kickopotamus (te::PluginCreationInfo info)  : Kickopotamus (info, Family::bombo) {}
        Kickopotamus (te::PluginCreationInfo, Family);
        ~Kickopotamus() override;

        juce::String getName() const override                    { return isCaja() ? "Suricaja" : "Kickopotamus"; }
        juce::String getPluginType() override;
        juce::String getShortName (int) override                 { return isCaja() ? "Suricaja" : "Kickopot"; }
        juce::String getSelectableDescription() override         { return getName(); }

        Family getFamily() const                                 { return family; }
        bool isCaja() const                                      { return family == Family::caja; }
        const PresetLibrary& presets() const                     { return PresetLibrary::get (family); }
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
        void reset() override;
        void midiPanic() override;
        void applyToBuffer (const te::PluginRenderContext&) override;
        void restorePluginStateFromValueTree (const juce::ValueTree&) override;

        /** La ventana con la interfaz de Bombo o de Suricaja (UI/KickEditor.cpp). */
        std::unique_ptr<EditorComponent> createEditor() override;

        //==============================================================================
        // El bombo (hilo de la interfaz)
        juce::String getKickJson() const;
        /** Cambia el bombo. presetIndex: el preset de fábrica del que sale (-1 si es otro).
            Con undoable, queda en el historial de Valley (presets elegidos en el dispositivo); los cambios
            que llegan de la ventana de Bombo no, porque Bombo tiene su propio deshacer. */
        bool setKickJson (const juce::String& json, int presetIndex, bool undoable);
        void loadPreset (int index);
        int getPresetIndex() const;
        juce::String getKickName() const;
        juce::String getStyleId() const;
        int getKey() const                          { return keyNote.load(); }
        double getLengthBeats() const;

        bool followsNotes() const;
        void setFollowNotes (bool);
        /** (Suricaja) CORTAR: una nota corta la anterior. Va dentro de la caja (su «cut»). */
        bool cutsNotes() const                      { return cutOn.load(); }
        void setCutNotes (bool);
        //==============================================================================
        // Capas MUESTRA: audio propio (hilo de la interfaz; el audio está en SampleStore)
        static constexpr int maxLayers = 10;             // como la página
        /** Añade una capa con ese audio (sus primeros 8 segundos). Se deshace de una vez. Si no puede, cuenta por qué. */
        bool addSampleLayer (const AudioPiece&, juce::String& error);
        /** Las muestras que usan sus capas. */
        juce::StringArray getSampleIds() const override;
        /** Le falta el audio de alguna capa (esa capa no suena). */
        bool isMissingSamples() const               { return samplesMissing; }
        juce::File getSamplesFolder() const;
        /** Copia las muestras que usan los Kickopotamus, Suricajas y Percuspines de un proyecto a su carpeta de audio. */
        static void saveSamplesWith (te::Edit&, const juce::File& project);

        /** Transposición con la que suena una nota MIDI (0 si TECLADO está apagado). */
        int transpositionFor (int midiNote) const;

        /** Sube cada vez que cambia el bombo (para que la interfaz se entere). */
        uint32_t getRevision() const                { return revision.load(); }
        /** Hay algún golpe pendiente de calcular. */
        bool isCalculating() const;
        /** Tempo con el que se calcula ahora (el del proyecto). */
        double getBpm() const;

        //==============================================================================
        // Previsualización desde la ventana de Bombo (no se exporta)
        void auditionHit (int tr, float velocity = 1.0f);
        void setPreviewLoop (bool on, bool hat);
        /** (Suricaja) La vuelta de la escucha: un compás en semicorcheas con el ritmo del estilo (bits de los pasos),
            el bombo de acompañamiento, el charles y la VEL de escucha. */
        void setPreviewPattern (bool on, uint32_t snareSteps, uint32_t kickSteps, bool kick, bool hat, float velocity);
        /** (Suricaja) REDOBLE: ocho semicorcheas de flojo a fuerte. */
        void auditionRoll();
        bool isPreviewLooping() const               { return previewLoopUi.load(); }
        /** Escucha solo una banda (0 todo, 1 sub, 2 cuerpo, 3 sin sub) y volumen de la escucha. */
        void setPreviewMonitor (int band, float volume);

        /** Último golpe (para animar el hipopótamo). */
        struct HitInfo { uint32_t count = 0; float velocity = 0; int tr = 0; double seconds = 0; };
        HitInfo getLastHit() const;

        /** Forma de onda del golpe sin transponer: pico de cada trozo (hilo de la interfaz). */
        std::vector<float> getOverview (int points) const;

        /** Calcula ya los golpes pendientes (pruebas y antes de exportar). */
        bool waitUntilReady (int timeoutMs);

        /** (Suricaja) Niveles del timbre y golpe de referencia (el más fuerte, variante 0). */
        static constexpr int numLevels = 5, numVariants = 4;
        static constexpr double levels[numLevels] = { 0.2, 0.4, 0.6, 0.8, 1.0 };
        /** Golpe (nivel × 4 + variante) y ganancia con los que suena una velocidad (0..1) en Suricaja. */
        std::pair<int, float> hitFor (float velocity, int variant) const;
        /** Variante de una nota que cae en ese tiempo (en negras desde el principio). */
        static int variantAt (double beats);
        /** Memoria que ocupan los golpes calculados (bytes). */
        size_t getMemoryUsage() const;

    private:
        //==============================================================================
        struct Desired
        {
            std::shared_ptr<const Kick> kick;
            std::shared_ptr<const SampleMap> samples;    // las de sus capas MUESTRA
            uint64_t version = 0;
            double bpm = 0, sr = 0;
            uint32_t wanted = 1u << 12;              // bit tr + 12; el 25 es el charles y el 26 el bombo de acompañamiento
        };

        static constexpr int maxVoices = 16, chunk = 1024, hatBit = 25, accBit = 26;

        const Family family;
        const int golpes;                             // golpes por nota: 1 en Bombo, 20 en Suricaja
        const int refG;                               // el golpe de referencia
        const int numSlots, hatSlot, accSlot, voicesUsed;

        int slotIndex (int tr, int g) const          { return (juce::jlimit (-12, 12, tr) + 12) * golpes + g; }
        int trOfSlot (int s) const;
        int bitOfSlot (int s) const                  { return s == hatSlot ? hatBit : s == accSlot ? accBit : s / golpes; }

        // Lo que hay que calcular (protegido por desiredLock)
        mutable std::mutex desiredLock;
        Desired desired;
        std::array<uint32_t, 25> lastPlayed {};       // para elegir qué nota calcular primero
        std::vector<uint8_t> busy;                    // golpes que está calculando algún hilo

        // Golpes calculados: los publica el hilo de cálculo y los lee el de audio
        std::unique_ptr<std::atomic<Rendered*>[]> slots;
        std::array<std::atomic<const Rendered*>, maxVoices + 2> inUse;   // los que está tocando el audio

        struct Retired { Rendered* r; double time; };
        std::mutex retiredLock;
        std::vector<Retired> retired;

        juce::String parsedText;
        std::atomic<uint64_t> kickVersion { 0 };
        std::atomic<int> keyNote { 31 };
        std::atomic<bool> follow { false }, cutOn { false };
        std::atomic<double> toqueRango { 24.0 }, toqueCurva { 0.0 };
        std::atomic<uint32_t> revision { 0 }, playedMask { 0 };
        std::atomic<double> audioBpm { 0.0 };
        uint64_t versionCounter = 0;
        uint32_t clipNotesMask = 0, playSerial = 0;
        int clipScanCountdown = 0;

        class RenderThread;
        std::vector<std::unique_ptr<RenderThread>> renderThreads;

        void parseCurrentKick();
        std::shared_ptr<const SampleMap> findSamples (const Kick&);
        void retrySamples();
        bool samplesMissing = false;
        uint32_t samplesRevision = 0;
        int samplesCountdown = 0;
        void wakeRenderer();
        bool nextJob (int& slot, Desired&);
        void jobDone (int slot);
        std::unique_ptr<Rendered> renderOne (int slot, const Desired&) const;
        void publish (std::unique_ptr<Rendered>);
        const Rendered* renderNow (int slot, double bpm);   // al exportar: en el propio hilo de audio
        bool isStale (const Rendered*, const Desired&, int slot) const;
        void deleteRetired (bool all);
        uint32_t scanClipNotes() const;
        void timerCallback() override;
        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

        //==============================================================================
        // Hilo de audio
        struct Voice
        {
            const Rendered* r = nullptr;
            int pos = 0, fadeLeft = -1, fadeTotal = 1;
            float gain = 1;
            bool preview = false;
        };

        struct Event { int pos = 0, type = 0, note = 0; float vel = 1; int vari = 0; };
        enum EventType { noteOn, fadeAll, previewHit, hatHit, accHit };

        std::array<Voice, maxVoices> voices;
        Voice hat, acc;
        int roundRobin = 0;

        // Órdenes de la interfaz al audio
        struct Command { int type = 0, tr = 0; float a = 0, b = 0, vel = 1; uint32_t snare = 0, kick = 0; bool kickOn = false; uint64_t version = 0; };
        enum CommandType { cmdHit, cmdLoop, cmdMonitor, cmdPattern, cmdRoll };
        juce::AbstractFifo commandFifo { 64 };
        std::array<Command, 64> commands;
        std::mutex commandWriteLock;
        void pushCommand (const Command&);

        std::atomic<bool> panic { false }, previewLoopUi { false };
        bool previewLoop = false, previewHat = false;
        double previewPhase = 0;                      // muestras desde el último golpe de la vuelta
        int pendingTr = 0, pendingWait = 0;
        float pendingVel = 1.0f;
        // (Suricaja) la vuelta en semicorcheas y el redoble
        uint32_t loopSnare = 0, loopKick = 0;
        bool loopKickOn = false;
        float loopVel = 1.0f;
        int loopStep = 0, loopHits = 0, rollStep = -1;
        double loopNext = 0, rollNext = 0;
        uint64_t pendingVersion = 0;
        bool pendingHit = false;
        int monitorBand = 0;
        float monitorVolume = 1.0f;
        struct Biquad { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1[2] {}, z2[2] {}; };
        std::array<Biquad, 2> monitorFilters;
        void setMonitorFilters (int band);

        float previewL[chunk] {}, previewR[chunk] {};

        // Último golpe, para la interfaz
        std::atomic<uint32_t> hitCount { 0 };
        std::atomic<float> hitVelocity { 0 };
        std::atomic<int> hitTr { 0 };
        std::atomic<double> hitSeconds { 0.4 };

        void processChunk (float* L, float* R, int num, const Event* events, int numEvents, bool offline, double bpm);
        void startVoice (const Rendered*, float gain, bool preview, int tr, float velocity);
        void startHit (int tr, float velocity, int variant, bool preview, bool offline, double bpm);
        void renderVoices (float* L, float* R, int from, int to);
        void fadeAllVoices();
        const Rendered* rendererFor (int tr, int g, bool offline, double bpm);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Kickopotamus)
    };

    /** Suricaja: el constructor de cajas, el mismo instrumento con la página y los presets de Suricaja. */
    class Suricaja  : public Kickopotamus
    {
    public:
        static constexpr const char* xmlTypeName = "valleySuricaja";
        static const char* getPluginName()  { return "Suricaja"; }

        explicit Suricaja (te::PluginCreationInfo info)  : Kickopotamus (info, Family::caja) {}
    };

    /** Registra Kickopotamus y Suricaja en el motor (una vez, al arrancar). */
    void registerKickopotamus (te::Engine&);
}
