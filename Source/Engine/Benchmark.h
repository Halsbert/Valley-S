#pragma once

#include "AudioEngine.h"

namespace valley
{
    /** Banco de pruebas de rendimiento reproducible: monta proyectos de 10, 20, 40 y 60 pistas
        (instrumentos y audio con EQ Eight, Compressor, Saturator y Delay), los reproduce en tiempo real
        y mide la carga de audio (media y máxima), los cortes, el uso de núcleos y el tiempo de render offline.

        Si una etapa va mal (carga media > 90 %, cortes) para ahí. Se usa desde Ayuda → Prueba de rendimiento o con «Valley S --benchmark [informe.txt]».
        Sustituye el proyecto abierto: quien lo llama debe guardarlo antes. */
    class Benchmark  : private juce::Timer
    {
    public:
        explicit Benchmark (AudioEngine&);
        ~Benchmark() override;

        void start (std::vector<int> trackCounts = { 10, 20, 40, 60, 100, 150 }, double secondsPerStage = 6.0);

        /** Render offline al final de cada etapa (bloquea unos segundos: solo en línea de órdenes). */
        bool measureOfflineRender = true;

        /** Registro en vivo de la prueba (en el escritorio): si Valley S. se cierra, dice en qué paso iba. */
        static juce::File getLogFile();
        static void log (const juce::String&);

        std::function<void (const juce::String& line)> onProgress;
        std::function<void (const juce::String& report)> onFinished;

        struct Result
        {
            int tracks = 0;
            double avgLoad = 0, maxLoad = 0;     // carga del hilo de audio (0..1 del tiempo del búfer)
            int xruns = -1, overloads = 0;       // cortes del dispositivo y bloques por encima del 98 %
            double coresUsed = 0;                // tiempo de CPU del proceso / tiempo real
            double offlineRealtimeFactor = 0;    // segundos de audio renderizados por segundo (offline)
        };

        const std::vector<Result>& getResults() const   { return results; }

    private:
        void timerCallback() override;
        void buildProject (int tracks);
        double renderOffline (double seconds);
        void finishStage();
        juce::String makeReport() const;

        AudioEngine& audio;
        std::vector<int> counts;
        std::vector<Result> results;
        size_t stage = 0;
        double stageSeconds = 6.0, stageStart = 0, cpuStart = 0;
        int xrunStart = -1, samples = 0;
        double loadSum = 0, loadMax = 0;
        int overloads = 0;
        bool measuring = false, stoppedEarly = false;
        juce::File toneFile;
    };

    /** Tiempo de CPU (usuario + sistema) gastado por todo el proceso, en segundos. */
    double getProcessCpuSeconds();
    double nativeProcessCpuSeconds();
}
