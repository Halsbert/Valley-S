#pragma once

#include "AudioEngine.h"

namespace valley
{
    /**
        Tarjeta de sonido virtual: el motor procesa bloques sin tarjeta, como cuando Tracktion
        funciona dentro de un plugin (HostedAudioDeviceInterface).

        Sirve para las pruebas de estrés y de rendimiento en máquinas sin audio (la compilación de
        GitHub) y para medir el motor sin el ruido del driver: cada bloque se cronometra entero.

        Sustituye a la tarjeta de verdad mientras existe. Después de crearla hay que abrir o crear
        un proyecto (el anterior se quedó preparado para la tarjeta real).
    */
    class VirtualAudioDriver  : private juce::Thread
    {
    public:
        VirtualAudioDriver (AudioEngine&, double sampleRate = 48000.0, int blockSize = 256);
        ~VirtualAudioDriver() override;

        /** realTime: un bloque cada vez que le toca, como una tarjeta (si se retrasa, recupera).
            Si no, lo más rápido posible (como exportar, pero con el motor de reproducción). */
        void start (bool realTime);
        void stop();
        bool isRunning() const      { return isThreadRunning(); }

        double getSampleRate() const    { return sampleRate; }
        int getBlockSize() const        { return blockSize; }
        double getBlockSeconds() const  { return blockSize / sampleRate; }

        struct Stats
        {
            juce::int64 blocks = 0;        // bloques procesados
            juce::int64 overruns = 0;      // bloques que tardaron más que su duración (en una tarjeta, un corte)
            juce::int64 overloads = 0;     // bloques por encima del 98 %
            juce::int64 badBlocks = 0;     // bloques con valores no válidos (NaN o infinito)
            double sumLoad = 0.0;          // suma de cargas (tiempo de proceso / duración del bloque)
            double maxLoad = 0.0;          // peor bloque
            double peak = 0.0;             // pico de la salida
            double wallSeconds = 0.0;      // tiempo real que abarcan

            double averageLoad() const      { return blocks > 0 ? sumLoad / (double) blocks : 0.0; }
        };

        /** Estadísticas desde la última vez que se pusieron a cero. */
        Stats getStats (bool resetAfterwards);

        /** Segundos desde que terminó el último bloque (si crece mucho, el motor está colgado). */
        double secondsSinceLastBlock() const;
        /** Cuánto lleva el bloque que se está procesando ahora (0 si no hay ninguno en marcha). */
        double currentBlockSeconds() const;
        juce::int64 getTotalBlocks() const      { return totalBlocks.load(); }

        /** La tarjeta virtual que está funcionando (null si no hay). */
        static VirtualAudioDriver* getCurrent();

    private:
        void run() override;

        AudioEngine& audio;
        const double sampleRate;
        const int blockSize;
        std::atomic<bool> realTime { true };
        juce::SpinLock statsLock;
        Stats stats;
        double statsStart = 0.0;
        std::atomic<double> lastBlockEnd { 0.0 }, blockStart { 0.0 };
        std::atomic<juce::int64> totalBlocks { 0 };

        JUCE_DECLARE_NON_COPYABLE (VirtualAudioDriver)
    };
}
