#pragma once

#include "Common.h"

/*
    Valley S. · efectos nativos (inspirados en los de Ableton)

    Todos derivan de Effect, que se encarga de lo común: parámetros automatizables
    (se guardan con el proyecto), encendido/apagado, tempo para los LFO sincronizados
    y el paso a estéreo. Cada efecto solo describe sus parámetros y su sonido.
*/
namespace valley::fx
{
    enum class Unit { plain, dB, hz, ms, percent, degrees, choice, toggle, bits, ratio, semitones, times, amount, count, tenths,
                      steps, cents, pan, bipolar, pitch,         // steps: semitonos enteros; pitch: una nota MIDI que se escribe en Hz
                      perSecond, slope, oddEven };               // slope: dB por octava; oddEven: de solo pares (−100) a solo impares (100)

    struct ParamSpec
    {
        juce::String id, name;
        float min = 0.0f, max = 1.0f, def = 0.0f;
        Unit unit = Unit::plain;
        float centre = 0.0f;              // si > 0, valor que queda a mitad del mando
        juce::StringArray choices;        // para Unit::choice
    };

    /** Tempo y posición al empezar el bloque (para los LFO sincronizados). */
    struct BlockInfo
    {
        bool playing = false;
        double beat = 0.0;     // tiempos desde el inicio del proyecto
        double bpm = 120.0;
    };

    //==============================================================================
    class Effect  : public te::Plugin
    {
    public:
        Effect (te::PluginCreationInfo, std::vector<ParamSpec>);
        ~Effect() override;

        const std::vector<ParamSpec>& getSpecs() const      { return specs; }
        te::AutomatableParameter& getParam (int i)          { return *params[(size_t) i]; }
        int getNumParams() const                            { return (int) specs.size(); }

        /** Lo que le suma a un parámetro quien lleva el efecto dentro (la matriz de ORIGIN), en su recorrido de 0 a 1; 0 lo suelta. Solo cambia lo que suena: lo guardado
            se queda como estaba. Desde el hilo de audio, antes de cada trozo. */
        void push (int i, float offset);
        /** El valor con eso sumado: lo que está sonando, para dibujarlo. */
        float getMoved (int i) const;
        float getMovedNormalised (int i) const;

        /** Texto del valor de un parámetro con su unidad. */
        static juce::String format (const ParamSpec&, float value);
        /** Lo contrario: lo que alguien ha escrito a mano, con o sin unidad («1.2k», «-6 dB», «30 L», «A3», «Square»). Lo que no se entiende da `fallback`. */
        static float parse (const ParamSpec&, const juce::String& text, float fallback);

        // te::Plugin
        int getNumOutputChannelsGivenInputs (int) override  { return 2; }
        BusLayout getBusses() const override                { return BusLayout::singleStereoInOut(); }
        juce::String getSelectableDescription() override    { return getName(); }
        void initialise (const te::PluginInitialisationInfo&) override;
        void deinitialise() override {}
        void reset() override;
        void applyToBuffer (const te::PluginRenderContext&) override;
        void restorePluginStateFromValueTree (const juce::ValueTree&) override;
        void getChannelNames (juce::StringArray* ins, juce::StringArray* outs) override;

        /** Retardo que añade el efecto (sobremuestreo, anticipación). Tracktion lo compensa en las demás
            pistas para que todo siga alineado: sin esto, una pista con Limiter o Saturator sonaría unos
            milisegundos tarde (y en paralelo, con filtro peine). Debe ser fijo mientras suena. */
        virtual void startNewInstance() {}  // Called on insert only, never on project restore.
        virtual int latencyInSamples() const     { return 0; }
        double getLatencySeconds() override      { const int n = latencyInSamples(); return n > 0 && rate > 0.0 ? n / rate : 0.0; }

        /** Efectos con entrada de sidechain (compresores): otra pista controla el detector. */
        virtual bool importSource (const juce::File&) { return false; }
        virtual bool wantsSidechain() const      { return false; }
        /** Efectos que enseñan cuánto están reduciendo (compresores). */
        virtual bool hasReductionMeter() const   { return false; }

        /** Reposo en silencio: si la entrada y la salida llevan en silencio más que la cola del efecto,
            no se procesa (como Ableton). Cada efecto dice cuánto dura su cola; los que no pueden dormir devuelven false. */
        virtual bool canSleep() const            { return true; }
        virtual double tailSeconds() const       { return 0.5; }
        bool isSleeping() const                  { return sleeping.load (std::memory_order_relaxed); }
        float getReductionDb() const             { return reductionDb.load(); }

        // Sólo visualización. El audio publica el último bloque sin esperar a la interfaz.
        struct DisplayState
        {
            static_assert (std::atomic<float>::is_always_lock_free);
            std::atomic<float> peak { 0 }, sampleRate { 48000 }, gLeft { 0 }, gRight { 0 };
            std::atomic<float> motion { 0 }, secondary { 0 }, input { 0 }, left { 0 }, right { 0 };
            std::atomic<unsigned> frame { 0 };
            std::atomic<float> modPosition[8] {};
            std::atomic<float> bodyPeak[3] {};
            std::atomic<float> originDepth[32] {};
            std::atomic<float> organismXYZ[3] {};
            std::atomic<float> modalPower[12] {};
            std::atomic<float> oscTrace[3][256] {};
            std::atomic<float> spectralPosition[3] {};
            std::atomic<float> scope[512] {};
            std::atomic<unsigned> scopePos { 0 };
            void capture (const float* leftIn, const float* rightIn, int length)
            {
                auto pos = scopePos.load (std::memory_order_relaxed);
                for (int i = 0; i < length; ++i)
                {
                    if ((pos & 3u) == 0)
                        scope[(pos >> 2) & 511u].store ((leftIn[i]+rightIn[i])*0.5f, std::memory_order_relaxed);
                    ++pos;
                }
                scopePos.store (pos, std::memory_order_release);
            }
        };
        const DisplayState& displayState() const noexcept { return display; }

        /** La onda que entra y la que sale, a frecuencia completa. Solo se copia mientras una cara la mira. */
        struct Traces
        {
            static constexpr unsigned size = 8192;
            std::array<std::atomic<float>, size> in {}, left {}, right {};
            std::atomic<unsigned> write { 0 };
        };
        /** Desde la pantalla: empieza o deja de mirar. La memoria se pide aquí, nunca en el hilo de audio. */
        void watch (bool on);
        const Traces* getTraces() const noexcept    { return traces.load (std::memory_order_acquire); }

    protected:
        /** El pico que se enseña. En un bloque pequeño (y dentro de ORIGIN, en trozos de 32) no cabe entera la onda de un grave, y el medidor temblaría: ahí se sostiene un momento. */
        float heldPeak (const std::atomic<float>& shown, float now, int n) const
        {
            return n >= 256 ? now : std::max (now, shown.load (std::memory_order_relaxed) * std::exp (-(float) n / (0.04f * (float) rate)));
        }

        /** Valor que debe usar el sonido: sigue al parámetro sin escalones (cada cambio de un mando se reparte en
            30 ms; la automatización, al momento y cada 32 muestras). Los selectores y botones cambian en seco. */
        float value (int i) const       { return smoothed[(size_t) i].load (std::memory_order_relaxed); }
        bool isOn (int i) const         { return value (i) >= 0.5f; }
        int choiceOf (int i) const      { return juce::roundToInt (value (i)); }

        void valueTreePropertyChanged (juce::ValueTree&, const juce::Identifier&) override;

        virtual void prepare (double sampleRate, int maxBlock) = 0;
        virtual void clear() {}
        virtual void process (float* left, float* right, int numSamples, const BlockInfo&) = 0;

        double rate = 44100.0;
        const float* scL = nullptr;   // sidechain del bloque (nulo si no hay)
        const float* scR = nullptr;
        void setReduction (float db)  { reductionDb.store (db); }
        bool isWatched() const noexcept     { return watchers.load (std::memory_order_relaxed) > 0; }

    private:
        std::atomic<float> reductionDb { 0.0f };
        std::atomic<bool> sleeping { false };
        std::unique_ptr<Traces> traceMemory;
        std::atomic<Traces*> traces { nullptr };
        std::atomic<int> watchers { 0 };
        double silentSeconds = 0.0;
        std::vector<ParamSpec> specs;
        std::vector<std::unique_ptr<juce::CachedValue<float>>> values;
        std::vector<te::AutomatableParameter::Ptr> params;
        juce::AudioBuffer<float> monoScratch;

        // Suavizado de parámetros (sin "zipper") y automatización por trozos de 32 muestras
        std::unique_ptr<std::atomic<float>[]> smoothed;
        std::vector<juce::NormalisableRange<float>> ranges;
        std::vector<char> smoothable;
        std::vector<float> rampTarget, rampStep;   // solo en el hilo de audio
        std::unique_ptr<std::atomic<float>[]> pushed;   // lo que suma quien lo lleva dentro
        std::atomic<bool> anyPushed { false };          // desde la primera vez: los que nadie mueve no miran nada más
        int preparedBlock = 64;                     // bloque máximo con el que se preparó el efecto
        bool parametersMoving() const;
        void stepSmoothing (int numSamples, bool automated);
        void snapSmoothing();
    protected:
        DisplayState display;
    private:

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Effect)
    };

    //==============================================================================
    /** Datos del afinador para la interfaz (se leen desde el hilo de la pantalla). */
    struct TunerReading
    {
        bool valid = false;
        double frequency = 0.0;
        int midiNote = 0;
        double cents = 0.0;
    };

    /** Efectos que se pueden añadir, en el orden del menú. */
    enum class EffectFamily
    {
        filter, dynamics, drive, modulation, space, rhythm, spectral, resonance, utility, count
    };

    juce::String effectFamilyName (EffectFamily);
    inline constexpr auto ergoModsName = "Ergo Mods";

    struct EffectType
    {
        const char* xmlType;
        juce::String name;
        juce::String description;
        EffectFamily family;
        bool ergoMods = false;
        juce::String keywords {};
    };

    const std::vector<EffectType>& getEffectTypes();

    /** Registra todos los efectos en el motor (una vez, al arrancar). */
    void registerEffects (te::Engine&);

    /** El afinador expone lo último que ha oído. */
    TunerReading readTuner (te::Plugin&);
    bool isTuner (te::Plugin&);

    /** Crossfader del máster y ganancia A/B de las pistas: piezas internas (no salen en la lista de efectos). */
    const char* crossfaderType();
    const char* xfadeGainType();
    bool isInternal (te::Plugin&);

    /** EQ Eight: respuesta (dB) para la gráfica y últimas muestras para el analizador. */
    bool isEqEight (te::Plugin&);
    double eqResponseDb (te::Plugin&, double hz, int onlyBand = -1);
    int eqReadSpectrum (te::Plugin&, float* dest, int numSamples);
    double eqSampleRate (te::Plugin&);
    juce::String noteName (int midiNote);
}
