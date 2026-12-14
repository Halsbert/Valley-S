/*
    Valley S. · detección de transitorios (golpes) de un archivo de audio.

    Se calcula una vez por archivo, en segundo plano, y lo usan:
    - Beats («Preservar: transitorios») para trocear el audio en cada golpe.
    - Complex Pro para reproducir los golpes fuertes tal cual.
    - La vista de clip para dibujarlos.
*/

#pragma once

#include <JuceHeader.h>
#include "StretchCommon.h"

#include <functional>
#include <map>
#include <mutex>

namespace valley::stretch
{
    /** Analiza audio ya leído (para pruebas). */
    std::shared_ptr<TransientAnalysis> analyseTransients (juce::AudioFormatReader&);

    class TransientCache
    {
    public:
        static TransientCache& getInstance();

        ~TransientCache();

        /** Cómo abrir archivos (la app usa los formatos de Tracktion). */
        void setReaderFactory (std::function<std::unique_ptr<juce::AudioFormatReader> (const juce::File&)>);

        /** El análisis del archivo; si no existe se empieza en segundo plano (ready == false). */
        std::shared_ptr<TransientAnalysis> get (const juce::File&);

        /** Para los análisis en marcha y olvida la forma de abrir archivos (al cerrar). */
        void stopAll();

        /** Espera a que termine (al exportar). */
        static bool waitUntilReady (const std::shared_ptr<TransientAnalysis>&, int timeoutMs);

        /** Se llama en el hilo de mensajes cuando termina un análisis. */
        std::function<void (const juce::File&)> onAnalysisFinished;

    private:
        TransientCache();

        std::mutex lock;
        std::map<juce::String, std::shared_ptr<TransientAnalysis>> entries;
        std::function<std::unique_ptr<juce::AudioFormatReader> (const juce::File&)> readerFactory;
        juce::ThreadPool pool { juce::ThreadPoolOptions{}.withNumberOfThreads (1).withThreadName ("Valley transitorios") };
    };
}
