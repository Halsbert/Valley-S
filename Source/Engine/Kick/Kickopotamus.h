#pragma once

#include "Common.h"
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
*/
namespace valley::kick
{
    /** Presets de fábrica de Bombo, ya desempaquetados (Resources/Kick/KickPresets.json.gz). */
    struct PresetLibrary
    {
        struct Style  { juce::String id, name; };
        struct Preset { juce::String name, style, json; };

        std::vector<Style> styles;
        std::vector<Preset> presets;

        static const PresetLibrary& get();
        juce::String styleName (const juce::String& id) const;
        /** El que carga Bombo la primera vez: el primero de RUMBLE. */
        int defaultIndex() const;
    };

    /** Un golpe ya calculado: el bombo en una nota, a un tempo y a una frecuencia de muestreo. */
    struct Rendered
    {
        std::vector<float> L, R;
        int n = 0, tr = 0, fadeSamples = 1;
        double bpm = 0, sr = 0, lenBeats = 1;
        uint64_t version = 0;
    };

    class Kickopotamus  : public te::Plugin,
                          private juce::Timer
    {
    public:
        static constexpr const char* xmlTypeName = "valleyKickopotamus";
        static const char* getPluginName()  { return "Kickopotamus"; }

        explicit Kickopotamus (te::PluginCreationInfo);
        ~Kickopotamus() override;

        juce::String getName() const override                    { return "Kickopotamus"; }
        juce::String getPluginType() override                    { return xmlTypeName; }
        juce::String getShortName (int) override                 { return "Kickopot"; }
        juce::String getSelectableDescription() override         { return "Kickopotamus"; }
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

        /** La ventana con la interfaz de Bombo (UI/KickEditor.cpp). */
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
        void auditionHit (int tr);
        void setPreviewLoop (bool on, bool hat);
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

    private:
        //==============================================================================
        struct Desired
        {
            std::shared_ptr<const Kick> kick;
            uint64_t version = 0;
            double bpm = 0, sr = 0;
            uint32_t wanted = 1u << 12;              // bit tr + 12; el 25 es el charles de la previsualización
        };

        static constexpr int numSlots = 26, hatSlot = 25, maxVoices = 4, chunk = 1024;

        // Lo que hay que calcular (protegido por desiredLock)
        mutable std::mutex desiredLock;
        Desired desired;
        std::array<uint32_t, 25> lastPlayed {};       // para elegir qué nota calcular primero

        // Golpes calculados: los publica el hilo de cálculo y los lee el de audio
        std::array<std::atomic<Rendered*>, numSlots> slots;
        std::array<std::atomic<const Rendered*>, maxVoices + 1> inUse;   // los que está tocando el audio

        struct Retired { Rendered* r; double time; };
        std::mutex retiredLock;
        std::vector<Retired> retired;

        juce::String parsedText;
        std::atomic<uint64_t> kickVersion { 0 };
        std::atomic<int> keyNote { 31 };
        std::atomic<bool> follow { false };
        std::atomic<uint32_t> revision { 0 }, playedMask { 0 };
        std::atomic<double> audioBpm { 0.0 };
        uint64_t versionCounter = 0;
        uint32_t clipNotesMask = 0, playSerial = 0;
        int clipScanCountdown = 0;

        class RenderThread;
        std::unique_ptr<RenderThread> renderThread;

        void parseCurrentKick();
        void wakeRenderer();
        bool nextJob (int& tr, Desired&);
        std::unique_ptr<Rendered> renderOne (int tr, const Desired&) const;
        void publish (std::unique_ptr<Rendered>);
        const Rendered* renderNow (int tr, double bpm);   // al exportar: en el propio hilo de audio
        static bool isStale (const Rendered*, const Desired&, int tr);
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

        struct Event { int pos = 0, type = 0, note = 0; float vel = 1; };
        enum EventType { noteOn, fadeAll, previewHit, hatHit };

        std::array<Voice, maxVoices> voices;
        Voice hat;

        // Órdenes de la interfaz al audio
        struct Command { int type = 0, tr = 0; float a = 0, b = 0; uint64_t version = 0; };
        enum CommandType { cmdHit, cmdLoop, cmdMonitor };
        juce::AbstractFifo commandFifo { 64 };
        std::array<Command, 64> commands;
        std::mutex commandWriteLock;
        void pushCommand (const Command&);

        std::atomic<bool> panic { false }, previewLoopUi { false };
        bool previewLoop = false, previewHat = false;
        double previewPhase = 0;                      // muestras desde el último golpe de la vuelta
        int pendingTr = 0, pendingWait = 0;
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
        void startVoice (const Rendered*, float gain, bool preview, int tr);
        void renderVoices (float* L, float* R, int from, int to);
        void fadeAllVoices();
        const Rendered* rendererFor (int tr, bool offline, double bpm);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Kickopotamus)
    };

    /** Registra Kickopotamus en el motor (una vez, al arrancar). */
    void registerKickopotamus (te::Engine&);
}
