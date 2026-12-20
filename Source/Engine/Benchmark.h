#pragma once

#include "AudioEngine.h"

namespace valley
{
    class VirtualAudioDriver;

    /** Banco de pruebas de rendimiento reproducible: monta proyectos de 10 a 150 pistas
        (instrumentos y audio con EQ Eight, Compressor, Saturator y Delay), los reproduce en tiempo real
        y mide la carga de audio (media y peor bloque), los cortes, el uso de núcleos y la memoria.

        Al final, el autoajuste prueba varias formas de repartir el trabajo entre los núcleos y se
        queda con la que menos carga da en este ordenador (se guarda en los ajustes).

        Si una etapa va mal (carga media > 90 %, cortes) para ahí. Se usa desde Ayuda → Prueba de
        rendimiento o con «Valley S --benchmark [informe.txt] [segundos] [--virtual]».
        Sustituye el proyecto abierto: quien lo llama debe guardarlo antes. */
    class Benchmark  : private juce::Timer
    {
    public:
        /** Con tarjeta virtual (driver no nulo) cada bloque se cronometra entero; si no, se usa la
            carga que da la tarjeta de verdad. */
        explicit Benchmark (AudioEngine&, VirtualAudioDriver* driver = nullptr);
        ~Benchmark() override;

        struct Options
        {
            std::vector<int> trackCounts { 10, 20, 40, 60, 100, 150 };
            double secondsPerStage = 6.0;
            bool offlineRender = false;   // bloquea unos segundos: solo en línea de órdenes
            bool autoTune = true;         // probar formas de repartir el trabajo y guardar la mejor
            bool saveTuning = true;
        };

        void start (const Options&);
        void start()    { start (Options()); }

        /** Para la prueba en cuanto se pueda (da el informe con lo medido hasta ahí). */
        void cancel();
        bool isRunning() const      { return isTimerRunning(); }

        /** Registro en vivo de la prueba (en el escritorio): si Valley S. se cierra, dice en qué paso iba. */
        static juce::File getLogFile();
        static void log (const juce::String&);

        std::function<void (const juce::String& line)> onProgress;
        std::function<void (const juce::String& report)> onFinished;

        struct Result
        {
            int tracks = 0;
            double avgLoad = 0, maxLoad = 0;     // carga del audio (0..1 del tiempo del búfer): media y peor bloque
            int xruns = -1, overloads = 0;       // cortes y bloques por encima del 98 %
            double coresUsed = 0;                // tiempo de CPU del proceso / tiempo real
            double memoryMB = 0;                 // memoria del proceso al acabar la etapa
            double offlineRealtimeFactor = 0;    // segundos de audio renderizados por segundo (offline)
        };

        const std::vector<Result>& getResults() const   { return results; }

        /** Monta el proyecto de prueba (n pistas) en el proyecto abierto (para perfilar o medir aparte). */
        void buildTestProject (int tracks)      { buildProject (tracks); }
        /** Exporta sin tarjeta los primeros segundos: segundos de audio por segundo de reloj. */
        double measureOfflineRender (double seconds)   { return renderOffline (seconds); }

    private:
        enum class Phase { stages, tuning, done };

        struct TuneCandidate
        {
            AudioEngine::EngineTuning tuning;
            double avgLoad = -1.0, maxLoad = 0.0;
            int overruns = 0;
        };

        void timerCallback() override;
        void buildProject (int tracks);
        double renderOffline (double seconds);
        void beginMeasure();
        bool measureReady (double now);
        void measureSample();
        Result endMeasure (int tracks);
        void finishStage();
        void startTuning();
        void tuningTick (double now);
        void finish();
        juce::String makeReport() const;
        static juce::String describe (const AudioEngine::EngineTuning&);

        AudioEngine& audio;
        VirtualAudioDriver* driver = nullptr;
        Options options;
        std::vector<Result> results;
        size_t stage = 0;
        Phase phase = Phase::stages;
        double stageStart = 0, cpuStart = -1.0;
        int xrunStart = -1, samples = 0;
        double loadSum = 0, loadMax = 0;
        int overloads = 0;
        bool measuring = false, stoppedEarly = false, cancelled = false;
        juce::File toneFile;

        // Autoajuste
        std::vector<TuneCandidate> candidates;
        size_t candidateIndex = 0;
        int tuneTracks = 0;
        AudioEngine::EngineTuning previousTuning;
        juce::String tuningSummary;
    };

    /** Tiempo de CPU (usuario + sistema) gastado por todo el proceso, en segundos. */
    double getProcessCpuSeconds();

    /** Audio de prueba fijo (2 s de tono con golpes, 48 kHz) para las pruebas de rendimiento y estrés. */
    juce::File getTestToneFile();
}
