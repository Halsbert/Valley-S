#pragma once

#include "Common.h"

namespace valley
{
    /** Opciones de exportación. */
    struct ExportSettings
    {
        enum class Format { wav, mp3 };
        enum class Range { song, cycle };

        Format format = Format::wav;
        Range range = Range::song;
        int bitDepth = 24;              // WAV: 16 o 24
        double sampleRate = 48000.0;    // 44100 o 48000
        int mp3Kbps = 320;              // 128, 192 o 320
    };

    /**
        Exporta el proyecto a WAV o MP3 en segundo plano.

        El MP3 se hace en dos pasos: primero se renderiza a un WAV temporal y luego
        se codifica con LAME.
    */
    class Exporter
    {
    public:
        explicit Exporter (te::Edit&);
        ~Exporter();

        /** true si esta compilación de Valley S. incluye el codificador de MP3. */
        static bool canExportMp3();

        /** Tramo que se exportará (en tiempo) según los ajustes. */
        te::TimeRange getRange (const ExportSettings&) const;

        /** Empieza a exportar. @p onFinished se llama en el hilo de mensajes con el error (vacío si todo fue bien). */
        void start (const juce::File& destination, const ExportSettings&, std::function<void (juce::String error)> onFinished);

        void cancel();
        bool isRunning() const      { return running; }

        /** 0..1 */
        float getProgress() const;
        juce::String getStage() const;

    private:
        te::Edit& edit;
        std::shared_ptr<te::EditRenderer::Handle> renderHandle;
        std::unique_ptr<juce::Thread> encoder;
        std::atomic<float> encodeProgress { 0.0f };
        std::atomic<bool> running { false }, encoding { false }, cancelled { false };
        juce::File tempWav;
        juce::WavAudioFormat wavFormat;
        std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>> (true);

        void finish (juce::String error, std::function<void (juce::String)> onFinished);

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Exporter)
    };

    /** Codifica un archivo de audio a MP3 con LAME. Devuelve el error (vacío si todo fue bien). */
    juce::String encodeToMp3 (const juce::File& source, const juce::File& dest, int kbps,
                              std::atomic<float>& progress, std::atomic<bool>& shouldStop);
}
